#include "world/character.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>

#include "core/error.h"
#include "core/text.h"

namespace garfield::world {
namespace {

using core::Frame;
using core::Vec3;

// In der Reihenfolge von Clip.
constexpr std::array<std::string_view, kClipCount> kFiles{
    "garfield/idle1.rws",      "garfield/walk.rws",     "garfield/run.rws",        "garfield/jump.rws",
    "garfield/climb/idle.rws", "garfield/climb/up.rws", "garfield/climb/down.rws", "garfield/door.rws"};

// Selbst gewähltes Licht, weil das Modell keines gespeichert hat.
std::uint32_t shade(Vec3 normal) {
    const Vec3 light{0.35F, 0.8F, 0.49F};
    const float length = std::sqrt(core::dot(normal, normal));
    const float facing = length > 0.0F ? std::max(0.0F, core::dot(normal, light) / length) : 1.0F;
    const auto grey = static_cast<std::uint32_t>(std::min(1.0F, 0.6F + 0.4F * facing) * 255.0F);
    return 0xFF000000 | (grey << 16) | (grey << 8) | grey;
}

formats::RwKeyFrame sample(const std::pmr::vector<formats::RwKeyFrame>& track, float time) {
    const auto next = std::ranges::find_if(track, [time](const formats::RwKeyFrame& key) { return key.time > time; });
    if (next == track.begin()) {
        return track.front();
    }
    const auto& from = *(next - 1);
    if (next == track.end() || next->time <= from.time) {
        return from;
    }
    const float t = (time - from.time) / (next->time - from.time);
    return {time, core::blend(from.rotation, next->rotation, t),
            from.translation + (next->translation - from.translation) * t};
}

}  // namespace

std::string_view clipFile(Clip clip) { return kFiles[static_cast<std::size_t>(clip)]; }

std::unique_ptr<Character> Character::load(const formats::PakArchive& archive) {
    return load(archive, kFiles);
}

std::unique_ptr<Character> Character::load(const formats::PakArchive& archive,
                                           std::span<const std::string_view> files) {
    if (files.empty()) {
        throw core::FormatError("Figur ohne Datei");
    }
    std::unique_ptr<Character> character(new Character());
    const auto model = archive.file(files.front());
    character->clumps_ = formats::parseRwClumps(model, &character->arena_);
    character->textures_ = formats::parseRwTextures(model, &character->arena_);

    const std::size_t nodes = character->clumps_.front().boneParents.size();
    for (const auto& geometry : character->clumps_.front().geometries) {
        if (geometry.skin.empty() || geometry.inverseBind.size() != nodes) {
            throw core::FormatError("Figur: Skin passt nicht zum Skelett");
        }
    }
    for (const auto file : files) {
        character->animations_.push_back(formats::parseRwAnimation(archive.file(file), nodes, &character->arena_));
    }
    float lowest = std::numeric_limits<float>::max();
    for (const auto& triangle : character->skinned(character->bones(character->animations_.front(), 0.0F))) {
        for (const auto& vertex : triangle.vertices) {
            lowest = std::min(lowest, vertex.y);
        }
    }
    character->floor_ = lowest < std::numeric_limits<float>::max() ? lowest : 0.0F;
    return character;
}

std::array<float, kClipCount> Character::durations() const {
    std::array<float, kClipCount> result{};
    for (std::size_t i = 0; i < kClipCount; ++i) {
        result[i] = animations_[i].duration;
    }
    return result;
}

std::vector<Frame> Character::bones(const formats::RwAnimation& animation, float time) const {
    const auto& parents = clumps_.front().boneParents;
    Frame root{};
    if (clumps_.front().frames.size() > parents.size()) {
        root = clumps_.front().frames.front().local;
        root.position = {};
    }
    std::vector<Frame> result(parents.size());
    for (std::size_t i = 0; i < parents.size(); ++i) {
        const auto key = sample(animation.tracks[i], time);
        const Frame local = core::quatFrame(key.rotation, key.translation);
        result[i] = parents[i] < 0 ? local.then(root)
                                   : local.then(result[static_cast<std::size_t>(parents[i])]);
    }
    return result;
}

std::vector<GeometryTriangle> Character::skinned(const std::vector<Frame>& bones) const {
    std::vector<GeometryTriangle> result;
    for (const auto& geometry : clumps_.front().geometries) {
        std::vector<Frame> skin(bones.size());
        for (std::size_t i = 0; i < bones.size(); ++i) {
            skin[i] = geometry.inverseBind[i].then(bones[i]);
        }
        std::vector<Vec3> positions(geometry.positions.size());
        std::vector<Vec3> normals(geometry.positions.size());
        for (std::size_t v = 0; v < positions.size(); ++v) {
            const auto& binding = geometry.skin[v];
            for (std::size_t k = 0; k < binding.bones.size(); ++k) {
                if (binding.weights[k] <= 0.0F) {
                    continue;
                }
                const Frame& frame = skin[binding.bones[k]];
                positions[v] = positions[v] + frame.point(geometry.positions[v]) * binding.weights[k];
                if (!geometry.normals.empty()) {
                    normals[v] = normals[v] + frame.direction(geometry.normals[v]) * binding.weights[k];
                }
            }
        }

        // Glatte Vertex-Normalen (Smooth Shading): Normalen an identischen Positionen mitteln.
        if (!geometry.normals.empty()) {
            struct Quantized {
                std::int64_t x;
                std::int64_t y;
                std::int64_t z;
                bool operator==(const Quantized&) const = default;
            };
            struct QuantizedHash {
                std::size_t operator()(const Quantized& q) const noexcept {
                    return static_cast<std::size_t>(q.x * 73856093LL) ^
                           static_cast<std::size_t>(q.y * 19349663LL) ^
                           static_cast<std::size_t>(q.z * 83492791LL);
                }
            };
            std::unordered_map<Quantized, Vec3, QuantizedHash> smooth;
            smooth.reserve(positions.size());
            const auto keyOf = [](Vec3 p) -> Quantized {
                return {static_cast<std::int64_t>(std::llround(p.x * 4.0F)),
                        static_cast<std::int64_t>(std::llround(p.y * 4.0F)),
                        static_cast<std::int64_t>(std::llround(p.z * 4.0F))};
            };
            for (std::size_t v = 0; v < positions.size(); ++v) {
                auto& acc = smooth[keyOf(positions[v])];
                acc = acc + normals[v];
            }
            for (std::size_t v = 0; v < positions.size(); ++v) {
                const Vec3 sum = smooth[keyOf(positions[v])];
                if (core::dot(sum, sum) > 1.0e-6F) {
                    normals[v] = sum;
                }
            }
        }

        std::vector<std::size_t> textureOf;
        for (const auto& name : geometry.materials.textureNames) {
            const auto found = std::ranges::find_if(textures_, [&name](const formats::RwTexture& texture) {
                return core::equalsIgnoreCase(texture.name, name);
            });
            textureOf.push_back(found == textures_.end() ? kNoTexture
                                                         : static_cast<std::size_t>(found - textures_.begin()));
        }

        for (const auto& triangle : geometry.triangles) {
            GeometryTriangle out;
            for (std::size_t corner = 0; corner < 3; ++corner) {
                const std::size_t vertex = triangle.indices[corner];
                out.vertices[corner] = positions[vertex];
                out.normals[corner] = normals[vertex];
                if (!geometry.texCoords.empty()) {
                    out.texCoords[corner] = geometry.texCoords[vertex];
                }
                out.prelight[corner] = shade(normals[vertex]);
            }
            out.texture = geometry.materials.textureNames[triangle.material];
            out.textureIndex = textureOf[triangle.material];
            out.materialColor = geometry.materials.colors[triangle.material];
            result.push_back(out);
        }
    }
    return result;
}

std::vector<GeometryTriangle> Character::pose(std::size_t index, float time) const {
    const auto& animation = animations_.at(index);
    auto triangles = skinned(bones(animation, std::clamp(time, 0.0F, animation.duration)));
    for (auto& triangle : triangles) {
        for (auto& vertex : triangle.vertices) {
            vertex.y -= floor_;
        }
    }
    return triangles;
}

}  // namespace garfield::world
