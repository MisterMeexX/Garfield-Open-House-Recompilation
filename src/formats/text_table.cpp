#include "formats/text_table.h"

#include "core/byte_reader.h"
#include "core/error.h"
#include "core/unicode.h"

namespace garfield::formats {

std::vector<std::string> parseTextTable(std::span<const std::byte> data) {
    if (data.size() % 2 != 0) {
        throw core::FormatError("Texttabelle: ungerade Länge");
    }
    core::ByteReader reader(data);
    std::vector<std::string> entries;
    std::string current;
    while (reader.remaining() > 0) {
        char32_t code = reader.read<std::uint16_t>();
        if (code == 0) {
            entries.push_back(std::move(current));
            current.clear();
            continue;
        }
        if (code >= 0xD800 && code < 0xDC00 && reader.remaining() > 0) {
            code = 0x10000 + ((code - 0xD800) << 10) + (reader.read<std::uint16_t>() - 0xDC00U);
        }
        core::appendUtf8(current, code);
    }
    if (!current.empty()) {
        entries.push_back(std::move(current));
    }
    return entries;
}

}  // namespace garfield::formats
