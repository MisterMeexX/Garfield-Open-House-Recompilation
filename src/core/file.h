#pragma once

#include <cstddef>
#include <filesystem>
#include <vector>

namespace garfield::core {

// Liest eine Datei vollständig. Wirft std::runtime_error bei Fehlern.
std::vector<std::byte> readFile(const std::filesystem::path& path);

}  // namespace garfield::core
