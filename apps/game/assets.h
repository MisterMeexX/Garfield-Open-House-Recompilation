#pragma once

// Bilder und Schriften der Oberfläche aus den Archiven der Disc, auf die Grafikkarte geladen.

#include <array>
#include <filesystem>
#include <map>
#include <memory_resource>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "d3d_renderer.h"
#include "formats/cng_font.h"
#include "formats/pak_archive.h"
#include "game/jigsaw_cut.h"
#include "game/language.h"
#include "game/tasks.h"
#include "inventory_icons.h"
#include "render/overlay.h"

namespace garfield::app {

// Ein Puzzle-Teil auf der Grafikkarte: Bild mit Umriss und Platz im Bild des Bretts.
struct PieceArt {
    std::size_t texture = render::kNoImage;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

struct JigsawArt {
    std::size_t board = render::kNoImage;  // leeres Brett mit den Umrissen (jigplc)
    std::size_t picture = render::kNoImage;
    std::vector<PieceArt> pieces;
};

class Assets {
public:
    // Fehlende Bilder bleiben leer (render::kNoImage); ohne englische Schrift wird geworfen.
    Assets(platform::D3dRenderer& renderer, const std::filesystem::path& dataDirectory);

    // Die Menüschrift der Sprache, beim ersten Mal geladen.
    render::Font font(game::Language language);
    std::size_t titleArt() const { return titleArt_; }
    std::size_t menuBackground() const { return menuBackground_; }
    std::size_t jigsawBackground() const { return jigsawBackground_; }
    std::size_t jigsawPicture(std::size_t board) const { return jigsaw_.at(board).picture; }
    const JigsawArt& jigsawArt(std::size_t board) const { return jigsaw_.at(board); }
    // Die Hand des Puzzles: 0 offen (blättern), 1 greifend.
    std::size_t jigsawHand(std::size_t kind) const { return hands_.at(kind); }
    // Plätze der Teile aus den Masken, für Session::setJigsawLayout.
    const std::vector<game::JigsawPoint>& jigsawTargets(std::size_t board) const { return targets_.at(board); }
    std::size_t icon(std::string_view item) const;

private:
    struct Face {
        formats::CngFont glyphs;
        std::size_t texture = render::kNoImage;
    };

    std::size_t image(const formats::PakArchive& archive, std::string_view file);
    void loadJigsaw(const formats::PakArchive& archive, std::size_t board);

    platform::D3dRenderer& renderer_;
    std::pmr::monotonic_buffer_resource memory_;
    formats::PakArchive frontend_;
    platform::InventoryIcons icons_;
    std::map<game::Language, Face> faces_;
    std::size_t firstIcon_ = render::kNoImage;
    std::size_t titleArt_ = render::kNoImage;
    std::size_t menuBackground_ = render::kNoImage;
    std::size_t jigsawBackground_ = render::kNoImage;
    std::array<JigsawArt, game::kJigsawBoards> jigsaw_;
    std::array<std::vector<game::JigsawPoint>, game::kJigsawBoards> targets_;
    std::array<std::size_t, 2> hands_{render::kNoImage, render::kNoImage};
};

}  // namespace garfield::app
