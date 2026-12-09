#include "world/static_model.h"

#include <algorithm>
#include <limits>

#include "core/error.h"
#include "core/text.h"

namespace garfield::world {
namespace {

// Wie in Level: Der Wurzel-Frame enthält nur die Platzierung aus dem 3D-Programm und zählt nicht.
core::Frame modelFrame(const formats::RwClump& clump, std::size_t index) {
    core::Frame result;
    while (clump.frames[index].parent >= 0) {
        result = result.then(clump.frames[index].local);
        index = static_cast<std::size_t>(clump.frames[index].parent);
    }
    return result;
}

bool needsRuntimeLight(const formats::RwGeometry& geometry) {
    if (geometry.prelight.empty()) {
        return true;
    }
    return (geometry.format & formats::kRwLit) != 0 &&
           std::ranges::all_of(geometry.prelight, [](std::uint32_t color) { return (color & 0x00FFFFFF) == 0; });
}

}  // namespace

std::unique_ptr<StaticModel> StaticModel::load(std::span<const std::byte> file) {
    std::unique_ptr<StaticModel> model(new StaticModel());
    model->clumps_ = formats::parseRwClumps(file, &model->arena_);
    if (model->clumps_.empty()) {
        throw core::FormatError("kein Modell in der Datei");
    }
    model->textures_ = formats::parseRwTextures(file, &model->arena_);
    return model;
}

std::vector<GeometryTriangle> StaticModel::triangles(const core::Frame& placement) const {
    std::vector<GeometryTriangle> result;
    for (const auto& clump : clumps_) {
        for (const auto& atomic : clump.atomics) {
            const auto& geometry = clump.geometries[atomic.geometry];
            const auto frame = modelFrame(clump, atomic.frame).then(placement);
            const bool unlit = needsRuntimeLight(geometry);
            for (const auto& triangle : geometry.triangles) {
                GeometryTriangle out;
                for (std::size_t corner = 0; corner < 3; ++corner) {
                    const std::size_t vertex = triangle.indices[corner];
                    out.vertices[corner] = frame.point(geometry.positions[vertex]);
                    if (!geometry.normals.empty()) {
                        out.normals[corner] = frame.direction(geometry.normals[vertex]);
                    }
                    if (!geometry.texCoords.empty()) {
                        out.texCoords[corner] = geometry.texCoords[vertex];
                    }
                    out.prelight[corner] = unlit ? 0xFFFFFFFF : geometry.prelight[vertex];
                }
                const auto& names = geometry.materials.textureNames;
                const std::string_view name = names[triangle.material];
                out.textureIndex = kNoTexture;
                for (std::size_t i = 0; i < textures_.size(); ++i) {
                    if (!name.empty() && core::equalsIgnoreCase(textures_[i].name, name)) {
                        out.textureIndex = i;
                        break;
                    }
                }
                out.materialColor = geometry.materials.colors[triangle.material];
                result.push_back(out);
            }
        }
    }
    return result;
}

Box StaticModel::bounds() const {
    constexpr float huge = std::numeric_limits<float>::max();
    core::Vec3 low{huge, huge, huge};
    core::Vec3 high{-huge, -huge, -huge};
    for (const auto& clump : clumps_) {
        for (const auto& atomic : clump.atomics) {
            const auto frame = modelFrame(clump, atomic.frame);
            for (const auto& position : clump.geometries[atomic.geometry].positions) {
                const auto point = frame.point(position);
                low = {std::min(low.x, point.x), std::min(low.y, point.y), std::min(low.z, point.z)};
                high = {std::max(high.x, point.x), std::max(high.y, point.y), std::max(high.z, point.z)};
            }
        }
    }
    if (low.x > high.x) {
        return {};
    }
    return {(low + high) * 0.5F, (high - low) * 0.5F};
}

}  // namespace garfield::world