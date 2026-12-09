#include "inventory_icons.h"

#include "core/text.h"
#include "formats/pak_archive.h"
#include "images.h"
#include "world/model_resolver.h"

namespace garfield::platform {

InventoryIcons::InventoryIcons(const std::filesystem::path& dataDirectory) {
    const auto archive = formats::PakArchive::open(dataDirectory / "STARTUP.PAK");
    const auto list = archive.file("collect.txt");
    const auto table = world::CollectTable::parse({reinterpret_cast<const char*>(list.data()), list.size()});

    for (const auto& entry : table.entries()) {
        const std::string file = entry.icon + ".png";
        if (entry.icon.empty() || !archive.contains(file)) {
            continue;
        }
        if (auto texture = decodePng(archive.file(file), &memory_)) {
            items_.push_back(entry.name);
            textures_.push_back(std::move(*texture));
        }
    }
}

std::vector<const formats::RwTexture*> InventoryIcons::textures() const {
    std::vector<const formats::RwTexture*> result;
    for (const auto& texture : textures_) {
        result.push_back(&texture);
    }
    return result;
}

std::optional<std::size_t> InventoryIcons::index(std::string_view item) const {
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (core::equalsIgnoreCase(items_[i], item)) {
            return i;
        }
    }
    return std::nullopt;
}

}  // namespace garfield::platform
