#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "core/error.h"
#include "formats/iso9660.h"
#include "test_framework.h"

using garfield::formats::IsoImage;

namespace {

constexpr std::size_t kSector = 2048;

void putNumber(std::vector<char>& image, std::size_t at, std::uint32_t value) {
    std::memcpy(&image[at], &value, sizeof(value));
}

// Schreibt einen Verzeichniseintrag und liefert die Stelle dahinter.
std::size_t entry(std::vector<char>& image, std::size_t at, std::uint32_t sector, std::uint32_t size, bool directory,
                  const std::string& name) {
    const std::size_t length = 33 + name.size() + (name.size() % 2 == 0 ? 1 : 0);
    image[at] = static_cast<char>(length);
    putNumber(image, at + 2, sector);
    putNumber(image, at + 10, size);
    image[at + 25] = directory ? 2 : 0;
    image[at + 32] = static_cast<char>(name.size());
    std::memcpy(&image[at + 33], name.data(), name.size());
    return at + length;
}

// Sektor 16 Beschreibung, 18 Wurzel, 19 DATA, 20 Dateiinhalt.
std::vector<char> tinyImage(const std::string& fileName) {
    std::vector<char> image(21 * kSector, 0);
    image[16 * kSector] = 1;
    std::memcpy(&image[16 * kSector + 1], "CD001", 5);
    entry(image, 16 * kSector + 156, 18, kSector, true, std::string(1, '\0'));
    std::size_t at = entry(image, 18 * kSector, 18, kSector, true, std::string(1, '\0'));
    entry(image, at, 19, kSector, true, "DATA");
    at = entry(image, 19 * kSector, 19, kSector, true, std::string(1, '\0'));
    entry(image, at, 20, 5, false, fileName);
    std::memcpy(&image[20 * kSector], "hallo", 5);
    return image;
}

std::filesystem::path write(const std::string& name, const std::vector<char>& bytes) {
    const auto path = std::filesystem::temp_directory_path() / name;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return path;
}

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

}  // namespace

TEST_CASE(iso_image_lists_and_extracts_files) {
    const auto path = write("garfield_test.iso", tinyImage("A.BIN;1"));
    const auto image = IsoImage::open(path);
    CHECK(image.files().size() == 1);
    CHECK(image.files().front().path == "DATA/A.BIN");
    const auto out = std::filesystem::temp_directory_path() / "garfield_test_out" / "A.BIN";
    image.extract(image.files().front(), out);
    CHECK(read(out) == "hallo");
    std::filesystem::remove_all(out.parent_path());
    std::filesystem::remove(path);
}

TEST_CASE(raw_bin_image_is_read_through_its_cue_sheet) {
    // Jeder Sektor bekommt 24 Byte Kopf und den Rest bis 2352 Byte.
    const auto cooked = tinyImage("A.BIN;1");
    std::vector<char> raw(cooked.size() / kSector * 2352, 0);
    for (std::size_t i = 0; i < cooked.size() / kSector; ++i) {
        std::memcpy(&raw[i * 2352 + 24], &cooked[i * kSector], kSector);
    }
    const auto bin = write("garfield_raw.bin", raw);
    const std::string sheet = "FILE \"garfield_raw.bin\" BINARY\n  TRACK 01 MODE2/2352\n";
    const auto cue = write("garfield_raw.cue", {sheet.begin(), sheet.end()});
    const auto image = IsoImage::open(cue);
    CHECK(image.files().size() == 1);
    CHECK(image.files().front().size == 5);
    std::filesystem::remove(bin);
    std::filesystem::remove(cue);
}

TEST_CASE(iso_names_may_not_leave_the_target_folder) {
    const auto path = write("garfield_bad.iso", tinyImage(".."));
    CHECK_THROWS(IsoImage::open(path), garfield::core::FormatError);
    const auto escape = write("garfield_bad2.iso", tinyImage("a/b"));
    CHECK_THROWS(IsoImage::open(escape), garfield::core::FormatError);
    const auto junk = write("garfield_junk.iso", std::vector<char>(40 * kSector, 'x'));
    CHECK_THROWS(IsoImage::open(junk), garfield::core::FormatError);
    for (const auto& file : {path, escape, junk}) {
        std::filesystem::remove(file);
    }
}
