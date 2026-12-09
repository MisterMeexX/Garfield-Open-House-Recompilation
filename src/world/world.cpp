#include "world/world.h"

#include <algorithm>
#include <charconv>
#include <stdexcept>

#include "core/error.h"

namespace garfield::world {
namespace {

struct Portal {
    std::string name;
    int from = 0;
    int to = 0;
    bool matched = false;
};

int targetLevel(const formats::ApeObject& portal) {
    const auto text = portal.text("LEVEL").value_or(std::string_view{});
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        throw core::FormatError("AI_PORTAL ohne gültiges LEVEL: " + std::string(portal.name()));
    }
    return value;
}

}  // namespace

Level& World::load(const LevelDescriptor& descriptor, const std::filesystem::path& dataDirectory) {
    if (Level* existing = find(descriptor.id)) {
        return *existing;
    }
    const auto archive = formats::PakArchive::open(dataDirectory / descriptor.archive);
    if (!collectables_) {
        // Die Fundstücke aller Level stehen gemeinsam in STARTUP.PAK.
        const auto startup = formats::PakArchive::open(dataDirectory / "STARTUP.PAK");
        const auto data = startup.file("collect.txt");
        collectables_ = CollectTable::parse({reinterpret_cast<const char*>(data.data()), data.size()});
    }
    return add(Level::load(descriptor, archive, *collectables_));
}

Level& World::add(std::unique_ptr<Level> level) {
    if (find(level->descriptor().id)) {
        throw std::logic_error("Level-ID ist bereits geladen");
    }
    levels_.push_back(std::move(level));
    return *levels_.back();
}

Level* World::find(int id) {
    const auto found =
        std::ranges::find_if(levels_, [id](const auto& level) { return level->descriptor().id == id; });
    return found == levels_.end() ? nullptr : found->get();
}

PortalReport World::portals() const {
    std::vector<Portal> portals;
    for (const auto& level : levels_) {
        for (std::size_t i = 0; i < level->objectCount(); ++i) {
            const auto placement = level->placement(i);
            if (placement.type == "AI_PORTAL") {
                portals.push_back({std::string(placement.name), level->descriptor().id,
                                   targetLevel(*placement.source)});
            }
        }
    }

    PortalReport report;
    for (std::size_t i = 0; i < portals.size(); ++i) {
        auto& a = portals[i];
        for (std::size_t j = i + 1; !a.matched && j < portals.size(); ++j) {
            auto& b = portals[j];
            if (!b.matched && a.name == b.name && a.to == b.from && b.to == a.from) {
                a.matched = b.matched = true;
                report.links.push_back({a.name, a.from, b.from});
            }
        }
        if (!a.matched) {
            report.unmatched.push_back(a.name);
        }
    }
    return report;
}

}  // namespace garfield::world
