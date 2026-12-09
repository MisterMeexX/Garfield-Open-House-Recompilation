#include "core/file.h"

#include <fstream>
#include <stdexcept>

namespace garfield::core {

std::vector<std::byte> readFile(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) {
        throw std::runtime_error("Datei nicht lesbar: " + path.string());
    }
    const auto size = static_cast<std::streamsize>(stream.tellg());
    std::vector<std::byte> data(static_cast<std::size_t>(size));
    stream.seekg(0);
    if (!stream.read(reinterpret_cast<char*>(data.data()), size)) {
        throw std::runtime_error("Lesefehler: " + path.string());
    }
    return data;
}

}  // namespace garfield::core
