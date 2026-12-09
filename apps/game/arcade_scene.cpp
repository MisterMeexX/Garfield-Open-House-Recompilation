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

core::Vec3 ArcadeScene::cameraPosition() { return {0.0F, 0.0F, 880.0F}; }

std::vector<ArcadePlacement> ArcadeScene::placements(const game::ArcadeGame& game, float seconds) const {
    std::vector<ArcadePlacement> result;
    const auto add = [&](ArcadeModel model, core::Vec3 position, core::Vec3 scale, core::Vec3 degrees = {}) {
        if (has(model)) {
            result.push_back(place(*this, model, position, scale, degrees));
        }
    };
    // Hintergrund: Himmelskugel um alles, Planeten weit hinten, langsam drehend.
    add(ArcadeModel::Skydome, {}, {1.0F, 1.0F, 1.0F});
    add(ArcadeModel::Planet1, {-1500.0F, 600.0F, -2600.0F}, {0.8F, 0.8F, 0.8F}, {10.0F, seconds * 2.0F, 0.0F});
    add(ArcadeModel::Planet3, {1700.0F, -900.0F, -3200.0F}, {1.4F, 1.4F, 1.4F}, {-20.0F, seconds * 1.5F, 0.0F});
    add(ArcadeModel::Planet2, {1300.0F, 1000.0F, -1800.0F}, {0.9F, 0.9F, 0.9F}, {0.0F, seconds * 3.0F, 15.0F});
    // Die Rakete aus frame.rws ist Kulisse; ihr Innenraum ist zu schmal für das Spielfeld.
    add(ArcadeModel::Frame, {-1050.0F, -250.0F, -900.0F}, {1.1F, 1.1F, 1.1F}, {0.0F, 25.0F, 12.0F});
    // Wände aus gestreckten Würfeln: links, rechts und oben.
    constexpr float kWall = 24.0F;
    const float halfWidth = game::kFieldWidth / 2.0F + kWall / 2.0F;
    const float halfHeight = game::kFieldHeight / 2.0F + kWall / 2.0F;
    add(ArcadeModel::Block8, {-halfWidth, 0.0F, -15.0F}, {kWall / 50.0F, (game::kFieldHeight + 2 * kWall) / 50.0F, 0.6F});
    add(ArcadeModel::Block8, {halfWidth, 0.0F, -15.0F}, {kWall / 50.0F, (game::kFieldHeight + 2 * kWall) / 50.0F, 0.6F});
    add(ArcadeModel::Block8, {0.0F, halfHeight, -15.0F}, {game::kFieldWidth / 50.0F, kWall / 50.0F, 0.6F});

    for (const auto& brick : game.bricks()) {
        if (!brick.alive) {
            continue;
        }
        const auto model = static_cast<ArcadeModel>(static_cast<std::size_t>(ArcadeModel::Block1) +
                                                    static_cast<std::size_t>(std::clamp(brick.type, 1, 8) - 1));
        // Zähe Würfel sind etwas tiefer, damit man sie erkennt.
        const float depth = brick.hits > 1 ? 0.9F : 0.5F;
        add(model, {brick.x, brick.y, -depth * 25.0F}, {game::kBrick / 50.0F - 0.02F, game::kBrickHeight / 50.0F - 0.02F, depth});
    }
    add(ArcadeModel::Block4, {game.paddleX(), game::kPaddleY, -15.0F},
        {game.paddleWidth() / 50.0F, game::kPaddleHeight / 50.0F, 0.6F});
    const float radius = game::kBallRadius / 236.0F;
    add(ArcadeModel::Asteroid1, {game.ballX(), game.ballY(), -15.0F}, {radius, radius, radius},
        {seconds * 90.0F, seconds * 140.0F, 0.0F});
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