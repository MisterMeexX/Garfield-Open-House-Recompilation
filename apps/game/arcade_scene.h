#pragma once

// Die Modelle des Minispiels (VIDGAME.PAK) und der Zusammenbau eines Bildes daraus. Die Dreiecke gehen
// als „Figur“ an den Renderer (siehe D3dRenderer::setFigure); ihre Texturen hängen hinter denen der Figuren.

#include <array>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "core/math.h"
#include "game/arcade.h"
#include "formats/rw_texture.h"
#include "render/scene_builder.h"
#include "world/static_model.h"

namespace garfield::app {

enum class ArcadeModel : std::size_t {
    Asteroid1,
    Asteroid2,
    Block1,
    Block2,
    Block3,
    Block4,
    Block5,
    Block6,
    Block7,
    Block8,
    GasRing,
    Planet1,
    Planet2,
    Planet3,
    Skydome,
    Frame,
    Count
};

struct ArcadePlacement {
    ArcadeModel model = ArcadeModel::Asteroid1;
    core::Frame frame;  // darf Größe enthalten (Spalten von right, up, at)
};

class ArcadeScene {
public:
    // Fehlende Modelle bleiben leer; ohne eine einzige Datei wird geworfen.
    explicit ArcadeScene(const std::filesystem::path& vidgamePak);

    // Texturen aller Modelle, in der Reihenfolge ihres Index vor ``textureBase``.
    std::vector<const formats::RwTexture*> textures() const;
    // Index der ersten Textur der Szene in der Liste des Renderers (nach den Figuren).
    void setTextureBase(std::size_t base) { textureBase_ = base; }

    // Hülle des Modells im eigenen System.
    world::Box bounds(ArcadeModel model) const { return bounds_[static_cast<std::size_t>(model)]; }
    std::size_t triangleCount(ArcadeModel model) const { return local_[static_cast<std::size_t>(model)].size(); }
    bool has(ArcadeModel model) const { return models_[static_cast<std::size_t>(model)] != nullptr; }

    render::TriangleList build(std::span<const ArcadePlacement> placements) const;

    // Was das Spiel zeigt: Hintergrund, Rakete als Rahmen, die Würfel im Brunnen und der fallende Stapel. `seconds` lässt Ball und Planeten kreisen.
    std::vector<ArcadePlacement> placements(const game::ArcadeGame& game, float seconds) const;
    // Ort der Kamera, aus der das Spielfeld das Bild füllt.
    static core::Vec3 cameraPosition();

private:
    std::array<std::unique_ptr<world::StaticModel>, static_cast<std::size_t>(ArcadeModel::Count)> models_;
    std::array<world::Box, static_cast<std::size_t>(ArcadeModel::Count)> bounds_{};
    std::array<std::vector<world::GeometryTriangle>, static_cast<std::size_t>(ArcadeModel::Count)> local_;
    std::array<std::size_t, static_cast<std::size_t>(ArcadeModel::Count)> firstTexture_{};  // innerhalb der Szene
    std::size_t textureBase_ = 0;
};

}  // namespace garfield::app