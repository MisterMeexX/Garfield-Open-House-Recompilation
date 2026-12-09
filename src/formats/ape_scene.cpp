#include "formats/ape_scene.h"

#include <charconv>

#include "core/error.h"
#include "core/text.h"

namespace garfield::formats {
namespace {

float parseNumber(std::string_view token) {
    token = core::trim(token);
    float value = 0.0F;
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
    if (error != std::errc{} || end != token.data() + token.size()) {
        throw core::FormatError(".ape: keine Zahl: " + std::string(token));
    }
    return value;
}

float parseComponent(std::string_view& rest, bool last) {
    const auto comma = rest.find(',');
    if (last != (comma == std::string_view::npos)) {
        throw core::FormatError(".ape: Vektor braucht genau drei Komponenten");
    }
    const float value = parseNumber(rest.substr(0, comma));
    rest = last ? std::string_view{} : rest.substr(comma + 1);
    return value;
}

}  // namespace

std::optional<std::string_view> ApeObject::text(std::string_view key) const {
    for (const auto& property : properties) {
        if (property.key == key) {
            std::string_view value = property.value;
            if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
                value = value.substr(1, value.size() - 2);
            }
            return value;
        }
    }
    return std::nullopt;
}

std::optional<core::Vec3> ApeObject::vec3(std::string_view key) const {
    const auto value = text(key);
    if (!value) {
        return std::nullopt;
    }
    std::string_view rest = *value;
    const float x = parseComponent(rest, false);
    const float y = parseComponent(rest, false);
    const float z = parseComponent(rest, true);
    return core::Vec3{x, y, z};
}

std::optional<float> ApeObject::number(std::string_view key) const {
    const auto value = text(key);
    return value ? std::optional(parseNumber(*value)) : std::nullopt;
}

ApeScene parseApe(std::string_view source, std::pmr::memory_resource* memory) {
    ApeScene scene(memory);
    std::optional<ApeObject> current;

    while (!source.empty()) {
        const auto newline = source.find('\n');
        const auto line = core::trim(source.substr(0, newline));
        source = newline == std::string_view::npos ? std::string_view{} : source.substr(newline + 1);

        if (line.empty()) {
            continue;
        }
        if (line.front() == '#') {
            if (!current && !scene.objects.empty() && line.substr(1).starts_with("CREATE_AI")) {
                const auto lastName = scene.objects.back().text("NAME");
                if (!lastName || line.find(*lastName) != std::string_view::npos) {
                    scene.objects.pop_back();
                }
            }
            continue;
        }
        const auto separator = line.find_first_of(" \t");
        const auto word = line.substr(0, separator);
        if (word == "CREATE_AI") {
            continue;  // Instanziierung; die Definition steht davor.
        }
        if (word == "END") {
            if (current) {
                scene.objects.push_back(std::move(*current));
                current.reset();
            }
        } else if (!current) {
            current.emplace(memory);
            current->type = word;
        } else {
            const auto value =
                separator == std::string_view::npos ? std::string_view{} : core::trim(line.substr(separator));
            current->properties.push_back(
                {std::pmr::string(word, memory), std::pmr::string(value, memory)});
        }
    }
    if (current) {
        throw core::FormatError(".ape: Block ohne END: " + std::string(current->type));
    }
    return scene;
}

}  // namespace garfield::formats
