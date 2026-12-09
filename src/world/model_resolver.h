#pragma once

// Ordnet .ape-Objekten ihre Modelldateien zu (Regeln siehe WORLD_ARCHITECTURE.md).

#include <string>
#include <string_view>
#include <vector>

#include "formats/ape_scene.h"
#include "formats/pak_archive.h"

namespace garfield::world {

// COLLECT_DEF-Tabelle aus STARTUP.PAK/collect.txt: Objektname -> MESH und Inventarbild (INV_TEX).
class CollectTable {
public:
    struct Entry {
        std::string name;
        std::string mesh;
        std::string icon;  // Pfad in STARTUP.PAK ohne Endung, auch leer
    };

    static CollectTable parse(std::string_view source);

    // Name ohne Beachtung der Groß-/Kleinschreibung; leer, wenn er nicht definiert ist.
    std::string_view mesh(std::string_view name) const;
    const std::vector<Entry>& entries() const { return entries_; }

private:
    std::vector<Entry> entries_;
};

enum class ModelMount {
    Origin,   // am Ursprung des Objekts
    ChestLid  // Deckel: Scharnier an der hinteren Oberkante des zuvor genannten Modells
};

struct ModelReference {
    std::string file;  // Name im Level-Archiv
    ModelMount mount = ModelMount::Origin;
};

struct ModelReferences {
    std::vector<ModelReference> models;
    std::vector<std::string> missing;  // verlangt, aber nicht gefunden
};

// `apeFile` ist der Archivname der .ape-Datei, aus der das Objekt stammt; von seinem Ordner aus
// wird gesucht. Objekte ohne sichtbares Modell (Portale, Kontrollpunkte, ...) ergeben nichts.
ModelReferences resolveModels(const formats::ApeObject& object, std::string_view apeFile,
                              const formats::PakArchive& archive, const CollectTable& collectables);

}  // namespace garfield::world
