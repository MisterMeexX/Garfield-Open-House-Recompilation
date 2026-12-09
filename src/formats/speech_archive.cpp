#include "formats/speech_archive.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>

#include "core/error.h"
#include "core/text.h"

namespace garfield::formats {
namespace {

constexpr std::uint64_t kSector = 2048;
constexpr std::size_t kHeader = 48;
constexpr std::size_t kNameOffset = 32;

}  // namespace

SpeechArchive SpeechArchive::open(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        throw core::FormatError("Sprachdatei fehlt: " + file.string());
    }
    const auto total = std::filesystem::file_size(file);
    SpeechArchive archive;
    archive.file_ = file;
    std::array<char, kHeader> header{};
    for (std::uint64_t offset = 0; offset + kHeader <= total; offset += kSector) {
        in.seekg(static_cast<std::streamoff>(offset));
        in.read(header.data(), header.size());
        if (!in || std::memcmp(header.data(), "VAGp", 4) != 0) {
            continue;
        }
        const char* name = header.data() + kNameOffset;
        const char* limit = header.data() + header.size();
        const char* end = std::find(name, limit, '\0');
        if (!archive.clips_.empty()) {
            archive.clips_.back().length = offset - archive.clips_.back().offset;
        }
        archive.clips_.push_back({std::string(name, end), offset, total - offset});
    }
    return archive;
}

const SpeechArchive::Clip* SpeechArchive::find(std::string_view name) const {
    const auto found = std::ranges::find_if(
        clips_, [name](const Clip& clip) { return core::equalsIgnoreCase(clip.name, name); });
    return found == clips_.end() ? nullptr : &*found;
}

Sound SpeechArchive::load(std::string_view name) const {
    const auto* clip = find(name);
    if (!clip) {
        return {};
    }
    std::ifstream in(file_, std::ios::binary);
    std::vector<std::byte> data(static_cast<std::size_t>(clip->length));
    in.seekg(static_cast<std::streamoff>(clip->offset));
    in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!in) {
        throw core::FormatError("Sprachdatei zu kurz: " + file_.string());
    }
    return decodeVag(data);
}

}  // namespace garfield::formats
