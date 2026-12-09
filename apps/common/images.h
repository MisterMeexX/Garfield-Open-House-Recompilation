#pragma once

// PNG-Dateien aus den Archiven dekodieren. Das übernimmt Windows (WIC), deshalb liegt es beim
// Programm und nicht in src/formats.

#include <cstddef>
#include <memory_resource>
#include <optional>
#include <span>

#include "formats/rw_texture.h"

namespace garfield::platform {

// RGBA (R im niederwertigsten Byte), an den Rändern geklemmt; nullopt, wenn unlesbar oder größer
// als 2048 Pixel.
std::optional<formats::RwTexture> decodePng(std::span<const std::byte> data, std::pmr::memory_resource* memory);

}  // namespace garfield::platform
