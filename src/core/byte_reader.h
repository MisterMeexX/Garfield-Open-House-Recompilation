#pragma once

#include <bit>
#include <cstddef>
#include <cstring>
#include <span>
#include <type_traits>

#include "core/error.h"
#include "core/math.h"

namespace garfield::core {

static_assert(std::endian::native == std::endian::little, "Spieldaten sind Little Endian");

// Sequenzielles, grenzgeprüftes Lesen aus einem Speicherbereich.
class ByteReader {
public:
    explicit ByteReader(std::span<const std::byte> data) : data_(data) {}

    template <typename T>
        requires std::is_arithmetic_v<T>
    T read() {
        T value;
        std::memcpy(&value, bytes(sizeof(T)).data(), sizeof(T));
        return value;
    }

    Vec3 readVec3() {
        const auto x = read<float>();
        const auto y = read<float>();
        const auto z = read<float>();
        return {x, y, z};
    }

    std::span<const std::byte> bytes(std::size_t count) {
        if (count > remaining()) {
            throw FormatError("unerwartetes Datenende");
        }
        const auto result = data_.subspan(position_, count);
        position_ += count;
        return result;
    }

    std::size_t remaining() const { return data_.size() - position_; }

private:
    std::span<const std::byte> data_;
    std::size_t position_ = 0;
};

}  // namespace garfield::core
