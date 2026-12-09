#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "world/level.h"

namespace garfield::world {

// Zwei gleichnamige Portale, die aufeinander verweisen.
struct PortalLink {
    std::string name;
    int levelA = 0;
    int levelB = 0;
};

struct PortalReport {
    std::vector<PortalLink> links;
    std::vector<std::string> unmatched;  // Portale ohne passendes Gegenstück
};

// Mehrere gleichzeitig geladene Level.
class World {
public:
    // Lädt ein Level aus `dataDirectory`. Ein bereits geladenes Level wird nicht erneut geladen.
    Level& load(const LevelDescriptor& descriptor, const std::filesystem::path& dataDirectory);
    Level& add(std::unique_ptr<Level> level);

    Level* find(int id);
    std::span<const std::unique_ptr<Level>> levels() const { return levels_; }

    // Paart die AI_PORTAL-Objekte aller geladenen Level.
    PortalReport portals() const;

private:
    std::vector<std::unique_ptr<Level>> levels_;
    std::optional<CollectTable> collectables_;  // beim ersten load() gelesen
};

}  // namespace garfield::world
