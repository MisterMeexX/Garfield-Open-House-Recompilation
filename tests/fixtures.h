#pragma once

// Erzeugt kleine, selbst ausgedachte Testdaten in den Dateiformaten des Spiels.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fixtures {

using Bytes = std::vector<std::byte>;

template <typename T>
void put(Bytes& out, T value) {
    std::byte raw[sizeof(T)];
    std::memcpy(raw, &value, sizeof(T));
    out.insert(out.end(), raw, raw + sizeof(T));
}

inline void putText(Bytes& out, std::string_view text) {
    for (const char c : text) {
        out.push_back(static_cast<std::byte>(c));
    }
}

inline Bytes bytesOf(std::string_view text) {
    Bytes out;
    putText(out, text);
    return out;
}

// Ein Dreieck: (100,0,0), (200,0,0), (100,0,50). `thirdIndex` erlaubt ungültige Daten.
inline Bytes mesh(std::uint16_t thirdIndex = 2) {
    Bytes out;
    put<std::uint32_t>(out, 3);
    put<std::uint32_t>(out, 1);
    for (const float v : {100.F, 0.F, 0.F, 200.F, 0.F, 0.F, 100.F, 0.F, 50.F}) {
        put(out, v);
    }
    for (const std::uint16_t v : {std::uint16_t{0}, std::uint16_t{1}, thirdIndex, std::uint16_t{1}}) {
        put(out, v);
    }
    put<std::uint32_t>(out, 7);
    for (const float v : {0.F, -5000.F, 0.F, 150.F, 0.F, 25.F, 50.F, 0.F, 25.F}) {
        put(out, v);
    }
    put<std::uint32_t>(out, 5);
    return out;
}

// Kollisionsmesh aus beliebigen Dreiecken. Normale und Hülle bleiben leer.
template <typename Triangles>
Bytes collisionMesh(const Triangles& triangles) {
    Bytes out;
    put(out, static_cast<std::uint32_t>(triangles.size() * 3));
    put(out, static_cast<std::uint32_t>(triangles.size()));
    for (const auto& triangle : triangles) {
        for (const auto& corner : triangle) {
            put(out, corner.x);
            put(out, corner.y);
            put(out, corner.z);
        }
    }
    for (std::size_t i = 0; i < triangles.size(); ++i) {
        for (std::size_t corner = 0; corner < 3; ++corner) {
            put(out, static_cast<std::uint16_t>(i * 3 + corner));
        }
        put<std::uint16_t>(out, 0);
        put<std::uint32_t>(out, 0);
        for (int value = 0; value < 9; ++value) {
            put(out, 0.F);
        }
        put<std::uint32_t>(out, 0);
    }
    return out;
}

inline Bytes chunk(std::uint32_t type, const Bytes& content) {
    Bytes out;
    put(out, type);
    put(out, static_cast<std::uint32_t>(content.size()));
    put<std::uint32_t>(out, 0x1400FFFF);
    out.insert(out.end(), content.begin(), content.end());
    return out;
}

inline Bytes join(std::initializer_list<Bytes> parts) {
    Bytes out;
    for (const auto& part : parts) {
        out.insert(out.end(), part.begin(), part.end());
    }
    return out;
}

// Material mit Farbe und Texturname.
inline Bytes rwMaterial(std::string_view texture, std::uint32_t color = 0xFFFFFFFF) {
    Bytes header;
    put<std::uint32_t>(header, 0);  // Flags
    put(header, color);
    const auto name = chunk(0x06, join({chunk(0x01, Bytes(4)), chunk(0x02, bytesOf(texture))}));
    return chunk(0x07, join({chunk(0x01, header), name}));
}

// Atomic-Sektor mit einem Dreieck in der Höhe 0, beginnend bei x = `x`.
inline Bytes rwSector(float x, std::uint16_t thirdIndex = 2) {
    Bytes data;
    for (const std::uint32_t v : {0U, 1U, 3U}) {  // Materialbasis, Dreiecke, Vertices
        put(data, v);
    }
    for (const float v : {x, 0.F, 0.F, x + 10.F, 0.F, 10.F}) {  // Box: min, max
        put(data, v);
    }
    put<std::uint64_t>(data, 0);
    for (const float v : {x, 0.F, 0.F, x + 10.F, 0.F, 0.F, x, 0.F, 10.F}) {
        put(data, v);
    }
    for (int i = 0; i < 3; ++i) {
        put<std::uint32_t>(data, 0x0000007F);  // Normale (1,0,0)
    }
    for (const std::uint16_t v : {std::uint16_t{0}, std::uint16_t{0}, std::uint16_t{1}, thirdIndex}) {
        put(data, v);
    }
    return chunk(0x09, chunk(0x01, data));
}

// Welt mit einer Trennebene bei x = 100 und zwei Sektoren (bei x = 0 und x = 200).
inline Bytes rwWorld(std::uint16_t thirdIndex = 2, std::string_view texture = "wall") {
    Bytes header;
    put<std::uint32_t>(header, 0);  // Wurzel ist ein Plane-Sektor
    for (int i = 0; i < 3; ++i) {
        put(header, 0.F);
    }
    // Dreiecke, Vertices, Plane-Sektoren, Atomic-Sektoren, Kollisionsgröße, Format (Normalen)
    for (const std::uint32_t v : {2U, 6U, 1U, 2U, 0U, 0x10U}) {
        put(header, v);
    }

    Bytes materialIndices;
    put<std::uint32_t>(materialIndices, 1);
    put<std::int32_t>(materialIndices, -1);
    const auto materials = chunk(0x08, join({chunk(0x01, materialIndices), rwMaterial(texture)}));

    Bytes plane;
    put<std::uint32_t>(plane, 0);  // X-Achse
    put(plane, 100.F);
    put<std::uint32_t>(plane, 1);
    put<std::uint32_t>(plane, 1);
    put(plane, 100.F);
    put(plane, 100.F);
    const auto tree =
        chunk(0x0A, join({chunk(0x01, plane), rwSector(0.F), rwSector(200.F, thirdIndex)}));

    return chunk(0x0B, join({chunk(0x01, header), materials, tree}));
}

// Modell mit einem Dreieck (0,0,0), (10,0,0), (0,10,0). Der Wurzel-Frame ist gekippt und weit
// verschoben (wie beim Export), der Frame des Atomics liegt 5 Einheiten darüber. `size` streckt das Dreieck.
inline Bytes rwModel(std::uint32_t color = 0xFFFFFFFF, std::uint16_t thirdIndex = 2, float size = 10.F,
                     const Bytes& frameExtensions = {}, const Bytes& geometryExtension = {}) {
    Bytes frames;
    put<std::uint32_t>(frames, 2);
    for (const float v : {1.F, 0.F, 0.F, 0.F, 0.F, -1.F, 0.F, 1.F, 0.F, 900.F, 900.F, 900.F}) {
        put(frames, v);
    }
    put<std::int32_t>(frames, -1);
    put<std::uint32_t>(frames, 0);
    for (const float v : {1.F, 0.F, 0.F, 0.F, 1.F, 0.F, 0.F, 0.F, 1.F, 0.F, 5.F, 0.F}) {
        put(frames, v);
    }
    put<std::int32_t>(frames, 0);
    put<std::uint32_t>(frames, 0);

    Bytes geometry;
    for (const std::uint32_t v : {0U, 1U, 3U, 1U}) {  // Format, Dreiecke, Vertices, Morph-Targets
        put(geometry, v);
    }
    for (const std::uint16_t v : {std::uint16_t{1}, std::uint16_t{0}, std::uint16_t{0}, thirdIndex}) {
        put(geometry, v);
    }
    for (const float v : {0.F, 0.F, 0.F, 20.F}) {  // Hüllkugel
        put(geometry, v);
    }
    put<std::uint32_t>(geometry, 1);  // Positionen
    put<std::uint32_t>(geometry, 0);  // keine Normalen
    for (const float v : {0.F, 0.F, 0.F, size, 0.F, 0.F, 0.F, size, 0.F}) {
        put(geometry, v);
    }

    Bytes one;
    put<std::uint32_t>(one, 1);
    Bytes materialIndices = one;
    put<std::int32_t>(materialIndices, -1);
    const auto materials = chunk(0x08, join({chunk(0x01, materialIndices), rwMaterial("wood", color)}));

    Bytes atomic;
    for (const std::uint32_t v : {1U, 0U, 5U, 0U}) {  // Frame, Geometrie, Flags, ungenutzt
        put(atomic, v);
    }

    return chunk(0x10, join({chunk(0x01, Bytes(12)), chunk(0x0E, join({chunk(0x01, frames), frameExtensions})),
                             chunk(0x1A, join({chunk(0x01, one), chunk(0x0F, join({chunk(0x01, geometry), materials,
                                                                                   geometryExtension}))})),
                             chunk(0x14, chunk(0x01, atomic))}));
}

// Wörterbuch mit einer 8-Bit-Textur von 2x2 Pixeln (Zeilen auf 4 Byte aufgefüllt).
// Palette: 0 = deckend rot, 1 = grün mit `secondAlpha`.
inline Bytes rwDictionary(std::string_view name, std::uint8_t secondAlpha = 255, std::uint32_t depth = 8) {
    Bytes header;
    for (const std::uint32_t v : {2U, 2U, depth, 4U}) {  // Breite, Höhe, Farbtiefe, Zeilenlänge
        put(header, v);
    }
    Bytes image = chunk(0x01, header);
    for (const int v : {0, 1, 0, 0, 1, 0, 0, 0}) {
        put(image, static_cast<std::uint8_t>(v));
    }
    put<std::uint32_t>(image, 0xFF0000FF);
    put<std::uint32_t>(image, (std::uint32_t{secondAlpha} << 24) | 0x0000FF00);
    image.resize(image.size() + 254 * 4);

    Bytes flags;
    put<std::uint32_t>(flags, 0x1306);  // U = Clamp, V = Wrap
    const auto texture =
        chunk(0x06, join({chunk(0x01, flags), chunk(0x02, bytesOf(name)), chunk(0x02, Bytes(4))}));

    Bytes content;
    put<std::uint16_t>(content, 1);  // eine Textur
    put<std::uint16_t>(content, 1);
    put<std::uint32_t>(content, 1);  // eine Mipmap-Stufe
    return chunk(0x23, join({content, chunk(0x18, image), texture}));
}

inline Bytes pak(const std::vector<std::pair<std::string, Bytes>>& files) {
    Bytes data;
    Bytes table;
    for (const auto& [name, content] : files) {
        std::string padded = name;
        padded.resize(52, '\0');
        putText(table, padded);
        const auto offset = static_cast<std::uint32_t>(12 + data.size());
        const auto size = static_cast<std::uint32_t>(content.size());
        put(table, offset);
        put(table, size);
        put(table, size);
        data.insert(data.end(), content.begin(), content.end());
    }
    Bytes out;
    putText(out, "PACK");
    put(out, static_cast<std::uint32_t>(12 + data.size()));
    put(out, static_cast<std::uint32_t>(files.size()));
    out.insert(out.end(), data.begin(), data.end());
    out.insert(out.end(), table.begin(), table.end());
    return out;
}

}  // namespace fixtures
