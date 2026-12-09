#include "assets.h"

#include <algorithm>
#include <stdexcept>

#include "images.h"

namespace garfield::app {

Assets::Assets(platform::D3dRenderer& renderer, const std::filesystem::path& dataDirectory)
    : renderer_(renderer), frontend_(formats::PakArchive::open(dataDirectory / "FRONTEND.PAK")),
      icons_(dataDirectory) {
    for (const auto* texture : icons_.textures()) {
        const std::size_t index = renderer_.addOverlayTexture(*texture);
        if (firstIcon_ == render::kNoImage) {
            firstIcon_ = index;
        }
    }
    titleArt_ = image(frontend_, "frontend/garload.png");
    menuBackground_ = image(frontend_, "frontend/langsel.png");
    const auto jigsaw = formats::PakArchive::open(dataDirectory / "JIGSAW.PAK");
    jigsawBackground_ = image(jigsaw, "jigsaw/jigbak01.png");
    for (std::size_t board = 0; board < jigsaw_.size(); ++board) {
        loadJigsaw(jigsaw, board);
    }
    hands_[0] = image(jigsaw, "jigsaw/jighnd01.png");
    hands_[1] = image(jigsaw, "jigsaw/jighnd02.png");
    if (!font(game::Language::English).glyphs) {
        throw std::runtime_error("The menu font is missing in FRONTEND.PAK");
    }
}

// Schneidet die Teile eines Bretts aus seiner Maske und legt jedes mit seinem Umriss als eigene Textur an.
void Assets::loadJigsaw(const formats::PakArchive& archive, std::size_t board) {
    const std::string number = "0" + std::to_string(board + 1);
    auto& art = jigsaw_[board];
    art.picture = image(archive, "jigsaw/jigpic" + number + ".png");
    art.board = image(archive, "jigsaw/jigplc" + number + ".png");
    const auto mask = archive.contains("jigsaw/jigbit" + number + ".png")
                          ? platform::decodePng(archive.file("jigsaw/jigbit" + number + ".png"), &memory_)
                          : std::nullopt;
    const auto picture = archive.contains("jigsaw/jigpic" + number + ".png")
                             ? platform::decodePng(archive.file("jigsaw/jigpic" + number + ".png"), &memory_)
                             : std::nullopt;
    if (!mask || !picture || mask->levels.empty() || picture->levels.empty()) {
        return;
    }
    const auto& maskPixels = mask->levels.front();
    const auto& source = picture->levels.front();
    const auto shapes = game::cutPieces(maskPixels.pixels, static_cast<int>(maskPixels.width),
                                        static_cast<int>(maskPixels.height));
    for (const auto& shape : shapes) {
        formats::RwTexture texture(&memory_);
        texture.addressU = formats::RwAddressMode::Clamp;
        texture.addressV = formats::RwAddressMode::Clamp;
        auto& level = texture.levels.emplace_back(&memory_);
        level.width = static_cast<std::uint32_t>(shape.width);
        level.height = static_cast<std::uint32_t>(shape.height);
        level.pixels.assign(shape.coverage.size(), 0U);
        for (int y = 0; y < shape.height; ++y) {
            for (int x = 0; x < shape.width; ++x) {
                const auto at = static_cast<std::size_t>(y * shape.width + x);
                if (shape.coverage[at] == 0) {
                    continue;
                }
                // Die Vorlage hat dieselbe Größe wie die Maske; sonst wird der Rand geklemmt.
                const auto sx = std::min<std::uint32_t>(static_cast<std::uint32_t>(shape.x + x), source.width - 1);
                const auto sy = std::min<std::uint32_t>(static_cast<std::uint32_t>(shape.y + y), source.height - 1);
                level.pixels[at] = source.pixels[static_cast<std::size_t>(sy) * source.width + sx] | 0xFF000000U;
            }
        }
        art.pieces.push_back({renderer_.addOverlayTexture(texture), shape.x, shape.y, shape.width, shape.height});
        targets_[board].push_back(shape.center());
    }
}

std::size_t Assets::image(const formats::PakArchive& archive, std::string_view file) {
    if (archive.contains(file)) {
        if (const auto texture = platform::decodePng(archive.file(file), &memory_)) {
            return renderer_.addOverlayTexture(*texture);
        }
    }
    return render::kNoImage;
}

render::Font Assets::font(game::Language language) {
    auto found = faces_.find(language);
    if (found == faces_.end()) {
        const std::string base = "fonts/cng/" + std::string(game::infoOf(language).file) + "l";
        Face face;
        if (frontend_.contains(base + ".cng")) {
            face.glyphs = formats::CngFont::parse(frontend_.file(base + ".cng"));
            face.texture = image(frontend_, base + ".png");
        }
        found = faces_.emplace(language, std::move(face)).first;
    }
    if (found->second.texture == render::kNoImage) {
        return language == game::Language::English ? render::Font{} : font(game::Language::English);
    }
    return {&found->second.glyphs, found->second.texture};
}

std::size_t Assets::icon(std::string_view item) const {
    const auto index = icons_.index(item);
    return index && firstIcon_ != render::kNoImage ? firstIcon_ + *index : render::kNoImage;
}

}  // namespace garfield::app
