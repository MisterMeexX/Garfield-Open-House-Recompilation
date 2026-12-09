#pragma once

#include <memory_resource>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/math.h"

namespace garfield::formats {

struct ApeProperty {
    std::pmr::string key;
    std::pmr::string value;  // Rohtext, ggf. in Anführungszeichen
};

// Ein Block einer .ape-Datei, z. B. AI_PORTAL oder CHECKPOINT.
struct ApeObject {
    explicit ApeObject(std::pmr::memory_resource* memory) : type(memory), properties(memory) {}

    std::pmr::string type;
    std::pmr::vector<ApeProperty> properties;

    // Wert ohne umschließende Anführungszeichen.
    std::optional<std::string_view> text(std::string_view key) const;
    // Wert der Form "x, y, z". Wirft FormatError, wenn er vorhanden, aber ungültig ist.
    std::optional<core::Vec3> vec3(std::string_view key) const;
    // Einzelne Zahl. Wirft FormatError, wenn sie vorhanden, aber ungültig ist.
    std::optional<float> number(std::string_view key) const;
    std::string_view name() const { return text("NAME").value_or(std::string_view{}); }
};

struct ApeScene {
    explicit ApeScene(std::pmr::memory_resource* memory) : objects(memory) {}

    std::pmr::vector<ApeObject> objects;
};

ApeScene parseApe(std::string_view source, std::pmr::memory_resource* memory);

}  // namespace garfield::formats
