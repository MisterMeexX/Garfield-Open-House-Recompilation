#pragma once

// Alle bewegten Figuren eines Bildes: Garfield, die anderen Figuren und Spinnen am Ort, den die
// Spiellogik gerade nennt, im Wettrennen die laufenden Gegner und die Marke des nächsten Tors.

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <string_view>
#include <vector>

#include "render/scene_builder.h"
#include "world/character.h"
#include "world/explorer.h"
#include "world/world.h"

namespace garfield::platform {

class Cast {
public:
    // Garfields Texturen stehen vorn in textures(); seine Dreiecksliste braucht keine Umrechnung.
    Cast(const world::Character& garfield, const world::World& world, const std::filesystem::path& dataDirectory);

    std::span<const formats::RwTexture* const> textures() const { return textures_; }

    // `figure` (Garfield) plus alles Bewegte der Level, für die `shown` gilt, zur Zeit `seconds`.
    render::TriangleList frame(render::TriangleList figure, const world::Explorer& explorer, float seconds,
                               const std::function<bool(int)>& shown) const;

private:
    enum Role { kSpider, kArlene, kNermal, kOdie, kNermalRunning, kOdieRunning, kOdieWalking, kOdieKicked, kRoles };
    struct Actor {
        std::unique_ptr<world::Character> model;
        std::size_t firstTexture = 0;
    };

    void report() const;
    void load(Role role, std::string_view file, const std::filesystem::path& archive);
    void add(render::TriangleList& list, Role role, core::Vec3 position, float yawDegrees, float seconds) const;

    std::array<Actor, kRoles> actors_;
    std::vector<std::pair<Role, std::string>> failures_;
    std::vector<const formats::RwTexture*> textures_;
};

}  // namespace garfield::platform
