#include "world/model_resolver.h"

#include <algorithm>
#include <array>
#include <memory_resource>
#include <optional>

#include "core/text.h"

namespace garfield::world {
namespace {

constexpr std::string_view kExtension = ".rws";

// Typen, deren Modell fest im Programm steht (Pfade aus den ELF-Strings "GRA:...").
struct BuiltIn {
    std::string_view type;
    std::string_view file;
    ModelMount mount = ModelMount::Origin;
};

constexpr std::array<BuiltIn, 7> kBuiltIn{{
    {"AI_JIGSAWPIECE", "collect/jigsaw.rws"},
    {"AI_KEY", "collect/jskey01.rws"},
    {"AI_BALL", "ai/bball.rws"},
    {"AI_PERCOLATOR", "ai/perc.rws"},
    {"AI_PERCOLATOR", "ai/perc_jar.rws"},
    {"AI_CHEST", "chest/chbase.rws"},
    {"AI_CHEST", "chest/chlid.rws", ModelMount::ChestLid},
}};

// AI_ARLENEFLOWER: TYPE 0, 1, 2 entspricht den Namen FGdaff.., FGrose.., FGorch.. der Objekte.
constexpr std::array<std::string_view, 3> kFlowers{"garden/fgdaff01.rws", "garden/fgrose01.rws",
                                                   "garden/fgorch01.rws"};

// Sucht `mesh` im Ordner der .ape-Datei, dann in den Elternordnern, dann in ai2/ und ai/.
std::optional<std::string> findMesh(std::string_view mesh, std::string_view apeFile,
                                    const formats::PakArchive& archive) {
    std::string name(mesh);
    std::ranges::replace(name, '\\', '/');
    if (name.size() > kExtension.size() &&
        core::equalsIgnoreCase(std::string_view(name).substr(name.size() - kExtension.size()), kExtension)) {
        name.resize(name.size() - kExtension.size());
    }
    name += kExtension;

    std::string_view folder = apeFile;
    while (!folder.empty()) {
        const auto slash = folder.rfind('/');
        folder = slash == std::string_view::npos ? std::string_view{} : folder.substr(0, slash);
        std::string candidate = folder.empty() ? name : std::string(folder) + "/" + name;
        if (archive.contains(candidate)) {
            return candidate;
        }
    }
    for (const std::string_view shared : {"ai2/", "ai/"}) {
        std::string candidate = std::string(shared) + name;
        if (archive.contains(candidate)) {
            return candidate;
        }
    }
    return std::nullopt;
}

// Für eine Raumtür, deren Ordnerangabe ins Leere zeigt ("Kitchen2/door"), gilt das gemeinsame
// Modell gleichen Namens aus ai2/. Das ist eine Annahme.
std::optional<std::string> findSharedDoor(std::string_view mesh, const formats::PakArchive& archive) {
    const auto slash = mesh.find_last_of("/\\");
    if (slash == std::string_view::npos) {
        return std::nullopt;
    }
    return findMesh(mesh.substr(slash + 1), {}, archive);
}

}  // namespace

CollectTable CollectTable::parse(std::string_view source) {
    std::pmr::monotonic_buffer_resource scratch;
    CollectTable table;
    for (const auto& object : formats::parseApe(source, &scratch).objects) {
        const auto mesh = object.text("MESH");
        if (object.type == "COLLECT_DEF" && mesh) {
            table.entries_.push_back({std::string(object.name()), std::string(*mesh),
                                      std::string(object.text("INV_TEX").value_or(std::string_view{}))});
        }
    }
    return table;
}

std::string_view CollectTable::mesh(std::string_view name) const {
    const auto found = std::ranges::find_if(
        entries_, [name](const Entry& entry) { return core::equalsIgnoreCase(entry.name, name); });
    return found == entries_.end() ? std::string_view{} : std::string_view(found->mesh);
}

ModelReferences resolveModels(const formats::ApeObject& object, std::string_view apeFile,
                              const formats::PakArchive& archive, const CollectTable& collectables) {
    ModelReferences result;

    const auto fixed = [&](std::string_view file, ModelMount mount) {
        if (archive.contains(file)) {
            result.models.push_back({std::string(file), mount});
        } else {
            result.missing.emplace_back(file);
        }
    };
    const auto search = [&](std::string_view mesh) {
        auto file = findMesh(mesh, apeFile, archive);
        if (!file && object.type == "AI_LOCKEDDOOR") {
            file = findSharedDoor(mesh, archive);
        }
        if (file) {
            result.models.push_back({*file});
        } else {
            result.missing.emplace_back(mesh);
        }
    };

    if (object.type == "COLLECTABLE" || object.type == "AI_COLLECTGEN" || object.type == "SCRIPT_COLLECT") {
        // Der Spender zeigt das Modell dessen, was er ausgibt.
        const auto mesh = collectables.mesh(object.type == "AI_COLLECTGEN"
                                                ? object.text("COLLECT").value_or(std::string_view{})
                                                : object.name());
        if (mesh.empty()) {
            result.missing.emplace_back(object.name());
        } else {
            search(mesh);
        }
    } else if (object.type == "AI_ARLENEFLOWER") {
        const float type = object.number("TYPE").value_or(0.0F);
        if (type >= 0.0F && type < static_cast<float>(kFlowers.size())) {
            fixed(kFlowers[static_cast<std::size_t>(type)], ModelMount::Origin);
        } else {
            result.missing.emplace_back(object.name());
        }
    } else if (const auto mesh = object.text("MESH"); mesh && !mesh->empty()) {
        search(*mesh);
    } else {
        for (const auto& entry : kBuiltIn) {
            if (object.type == entry.type) {
                fixed(entry.file, entry.mount);
            }
        }
    }
    return result;
}

}  // namespace garfield::world
