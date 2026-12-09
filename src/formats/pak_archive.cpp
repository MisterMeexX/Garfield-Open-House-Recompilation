#include "formats/pak_archive.h"

#include <algorithm>
#include <cstdint>

#include "core/byte_reader.h"
#include "core/file.h"
#include "core/text.h"

namespace garfield::formats {
namespace {

constexpr std::size_t kHeaderSize = 12;
constexpr std::size_t kEntrySize = 64;
constexpr std::size_t kNameSize = 52;

std::string_view asText(std::span<const std::byte> bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

}  // namespace

PakArchive PakArchive::open(const std::filesystem::path& path) {
    return fromBytes(core::readFile(path));
}

PakArchive PakArchive::fromBytes(std::vector<std::byte> data) {
    PakArchive archive;
    archive.data_ = std::move(data);
    const std::span<const std::byte> all(archive.data_);

    core::ByteReader header(all);
    if (asText(header.bytes(4)) != "PACK") {
        throw core::FormatError("keine PACK-Signatur");
    }
    const std::size_t table = header.read<std::uint32_t>();
    const std::size_t count = header.read<std::uint32_t>();
    if (table < kHeaderSize || table > all.size() || count > (all.size() - table) / kEntrySize) {
        throw core::FormatError("PAK-Dateitabelle liegt außerhalb des Archivs");
    }

    core::ByteReader reader(all.subspan(table));
    archive.entries_.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto rawName = asText(reader.bytes(kNameSize));
        PakEntry entry;
        entry.name = rawName.substr(0, rawName.find('\0'));
        entry.offset = reader.read<std::uint32_t>();
        entry.size = reader.read<std::uint32_t>();
        if (reader.read<std::uint32_t>() != entry.size) {
            throw core::FormatError("widersprüchliche Größenangaben: " + entry.name);
        }
        if (entry.offset < kHeaderSize || entry.offset > table || entry.size > table - entry.offset) {
            throw core::FormatError("PAK-Eintrag außerhalb des Datenbereichs: " + entry.name);
        }
        archive.entries_.push_back(std::move(entry));
    }
    return archive;
}

const PakEntry* PakArchive::find(std::string_view name) const {
    const auto found = std::ranges::find_if(
        entries_, [name](const PakEntry& e) { return core::equalsIgnoreCase(e.name, name); });
    return found == entries_.end() ? nullptr : &*found;
}

std::span<const std::byte> PakArchive::file(std::string_view name) const {
    const PakEntry* entry = find(name);
    if (!entry) {
        throw core::FormatError("Datei fehlt im Archiv: " + std::string(name));
    }
    return std::span<const std::byte>(data_).subspan(entry->offset, entry->size);
}

}  // namespace garfield::formats
