#pragma once

#include <algorithm>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>

namespace odl::formats {

class FormatError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Bounds-checked cursor over little-endian game data.
class ByteReader {
public:
    explicit ByteReader(std::span<const std::byte> data) : data_(data) {}

    std::size_t size() const { return data_.size(); }
    std::size_t position() const { return position_; }
    std::size_t remaining() const { return data_.size() - position_; }
    bool at_end() const { return position_ == data_.size(); }

    void seek(std::size_t offset) {
        if (offset > data_.size()) {
            throw FormatError("seek past end of data");
        }
        position_ = offset;
    }

    template <typename T>
        requires std::integral<T> || std::floating_point<T>
    T read() {
        std::byte raw[sizeof(T)];
        const auto bytes = read_bytes(sizeof(T));
        std::copy(bytes.begin(), bytes.end(), raw);
        if constexpr (std::endian::native == std::endian::big) {
            std::reverse(std::begin(raw), std::end(raw));
        }
        T value;
        std::memcpy(&value, raw, sizeof(T));
        return value;
    }

    std::span<const std::byte> read_bytes(std::size_t count) {
        const auto bytes = slice(position_, count);
        position_ += count;
        return bytes;
    }

    std::span<const std::byte> slice(std::size_t offset, std::size_t count) const {
        if (offset > data_.size() || count > data_.size() - offset) {
            throw FormatError("range outside data");
        }
        return data_.subspan(offset, count);
    }

private:
    std::span<const std::byte> data_;
    std::size_t position_ = 0;
};

// Text up to the first NUL, or the whole span when there is none.
inline std::string c_string(std::span<const std::byte> bytes) {
    const auto end = std::find(bytes.begin(), bytes.end(), std::byte{0});
    return {reinterpret_cast<const char*>(bytes.data()), static_cast<std::size_t>(end - bytes.begin())};
}

} // namespace odl::formats
