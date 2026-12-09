#include "arcade_scene.h"

#include <algorithm>

#include "core/error.h"
#include "formats/pak_archive.h"

namespace garfield::app {
namespace {

constexpr std::array<std::string_view, static_cast<std::size_t>(ArcadeModel::Count)> kFiles{
    "vidgame/aster1.rws", "vidgame/aster2.rws", "vidgame/block1.rws", "vidgame/block2.rws", "vidgame/block3.rws",
    "vidgame/block4.rws", "vidgame/block5.rws", "vidgame/block6.rws", "vidgame/block7.rws", "vidgame/block8.rws",
    "vidgame/gasring.rws", "vidgame/planet1.rws", "vidgame/planet2.rws", "vidgame/planet3.rws",
    "vidgame/skydome.rws", "vidgame/frame.rws"};

// Platzierung eines Modells: Größe je Achse, Drehung in Grad, Mitte des Modells auf `position`.
ArcadePlacement place(const ArcadeScene& scene, ArcadeModel model, core::Vec3 position, core::Vec3 scale,
                      core::Vec3 degrees = {}) {
    const auto rotation = core::eulerFrame(degrees, {});
    const auto centre = scene.bounds(model).center;
    core::Frame frame{rotation.right * scale.x, rotation.up * scale.y, rotation.at * scale.z, {}};
    frame.position = position - frame.direction(centre);
    // direction() wendet die Größe bereits an, deshalb hier `centre` unskaliert.
    return {model, frame};
}

}  // namespace

core::Vec3 ArcadeScene::cameraPosition() { return {0.0F, 0.0F, 1080.0F}; }

std::vector<ArcadePlacement> ArcadeScene::placements(const game::ArcadeGame& game, float seconds) const {
    std::vector<ArcadePlacement> result;
    const auto add = [&](ArcadeModel model, core::Vec3 position, core::Vec3 scale, core::Vec3 degrees = {}) {
        if (has(model)) {
            result.push_back(place(*this, model, position, scale, degrees));
        }
    };
    // Hintergrund: Himmelskugel um alles, Planeten weit hinten, langsam drehend (die Klassen des Programms
    // bewegen Planeten und Asteroiden ebenfalls; die Bahnen sind hier eigene Wahl).
    add(ArcadeModel::Skydome, {}, {1.0F, 1.0F, 1.0F});
    add(ArcadeModel::Planet1, {-1500.0F, 600.0F, -2600.0F}, {0.8F, 0.8F, 0.8F}, {10.0F, seconds * 2.0F, 0.0F});
    add(ArcadeModel::Planet3, {1700.0F, -900.0F, -3200.0F}, {1.4F, 1.4F, 1.4F}, {-20.0F, seconds * 1.5F, 0.0F});
    add(ArcadeModel::Planet2, {1300.0F, 1000.0F, -1800.0F}, {0.9F, 0.9F, 0.9F}, {0.0F, seconds * 3.0F, 15.0F});
    add(ArcadeModel::Asteroid1, {-900.0F, -500.0F, -600.0F}, {0.8F, 0.8F, 0.8F}, {seconds * 20.0F, seconds * 35.0F, 0.0F});
    add(ArcadeModel::Asteroid2, {850.0F, 150.0F, -500.0F}, {0.25F, 0.25F, 0.25F}, {seconds * 30.0F, seconds * 15.0F, 0.0F});
    // Der Brunnen sitzt in der Rakete aus frame.rws (Öffnung 250 x 800 Einheiten).
    add(ArcadeModel::Frame, {0.0F, 0.0F, -25.0F}, {1.0F, 1.0F, 1.0F});

    const auto block = [](int type) {
        return static_cast<ArcadeModel>(static_cast<std::size_t>(ArcadeModel::Block1) +
                                        static_cast<std::size_t>(std::clamp(type, 0, 7)));
    };
    // Die farbige Kachel (TILESET) liegt in den Modellen auf der Rückseite, die fünf anderen Seiten sind das
    // Metallglas metal1. Das Spiel zeichnet die Würfel durchscheinend; hier steht die farbige Seite vorn.
    constexpr float kFill = 0.96F;  // kleine Fugen zwischen den Würfeln
    for (int row = 0; row < game::kWellRows; ++row) {
        for (int column = 0; column < game::kWellColumns; ++column) {
            const int type = game.cell(column, row);
            if (type < 0) {
                continue;
            }
            // Würfel, die gerade verschwinden, drehen sich.
            const bool leaving = std::ranges::any_of(game.clearing(), [&](const game::ArcadeCell& cell) {
                return cell.col == column && cell.row == row;
            });
            add(block(type), {game::cellX(column), game::cellY(row), -25.0F}, {kFill, kFill, kFill},
                {0.0F, 180.0F + (leaving ? seconds * 720.0F : 0.0F), 0.0F});
        }
    }
    if (game.hasStack()) {
        for (int i = 0; i < game::kStackSize; ++i) {
            add(block(game.stackTypes()[static_cast<std::size_t>(i)]),
                {game::cellX(game.stackColumn()), game.stackY() - static_cast<float>(i) * game::kCell, -25.0F},
                {kFill, kFill, kFill});
        }
    }
    return result;
}
ArcadeScene::ArcadeScene(const std::filesystem::path& vidgamePak) {
    const auto archive = formats::PakArchive::open(vidgamePak);
    std::size_t next = 0;
    for (std::size_t i = 0; i < kFiles.size(); ++i) {
        if (!archive.contains(kFiles[i])) {
            continue;
        }
        try {
            models_[i] = world::StaticModel::load(archive.file(kFiles[i]));
        } catch (const core::FormatError&) {
            continue;
        }
        bounds_[i] = models_[i]->bounds();
        firstTexture_[i] = next;
        next += models_[i]->textureCount();
        local_[i] = models_[i]->triangles();
    }
    if (std::ranges::none_of(models_, [](const auto& model) { return model != nullptr; })) {
        throw core::FormatError("VIDGAME.PAK enthält keines der Modelle des Minispiels");
    }
}

std::vector<const formats::RwTexture*> ArcadeScene::textures() const {
    std::vector<const formats::RwTexture*> result;
    for (const auto& model : models_) {
        for (std::size_t i = 0; model && i < model->textureCount(); ++i) {
            result.push_back(&model->texture(i));
        }
    }
    return result;
}

render::TriangleList ArcadeScene::build(std::span<const ArcadePlacement> placements) const {
    std::vector<world::GeometryTriangle> all;
    for (const auto& placement : placements) {
        const auto index = static_cast<std::size_t>(placement.model);
        for (auto triangle : local_[index]) {
            for (std::size_t corner = 0; corner < 3; ++corner) {
                triangle.vertices[corner] = placement.frame.point(triangle.vertices[corner]);
                triangle.normals[corner] = placement.frame.direction(triangle.normals[corner]);
            }
            if (triangle.textureIndex != world::kNoTexture) {
                triangle.textureIndex += textureBase_ + firstTexture_[index];
            }
            all.push_back(triangle);
        }
    }
    return render::buildFigure(all, core::Transform{});
}

}  // namespace garfield::app