#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

struct ByteBuilder {
    std::vector<std::byte> bytes;

    ByteBuilder& u8(std::uint8_t value) { return little_endian(value, 1); }
    ByteBuilder& u16(std::uint16_t value) { return little_endian(value, 2); }
    ByteBuilder& u32(std::uint32_t value) { return little_endian(value, 4); }
    ByteBuilder& i16(std::int16_t value) { return u16(static_cast<std::uint16_t>(value)); }
    ByteBuilder& i32(std::int32_t value) { return u32(static_cast<std::uint32_t>(value)); }
    ByteBuilder& f32(float value) { return u32(std::bit_cast<std::uint32_t>(value)); }

    ByteBuilder& append(const ByteBuilder& other) {
        bytes.insert(bytes.end(), other.bytes.begin(), other.bytes.end());
        return *this;
    }

    // Pairs of hexadecimal digits; anything else between them is skipped.
    ByteBuilder& hex(std::string_view digits) {
        const auto value_of = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
        const auto is_digit = [](char c) { return (c >= '0' && c <= '9') || ((c | 0x20) >= 'a' && (c | 0x20) <= 'f'); };
        for (std::size_t i = 0; i + 1 < digits.size();) {
            if (is_digit(digits[i]) && is_digit(digits[i + 1])) {
                bytes.push_back(static_cast<std::byte>(value_of(digits[i]) * 16 + value_of(digits[i + 1])));
                i += 2;
            } else {
                ++i;
            }
        }
        return *this;
    }

    ByteBuilder& text(std::string_view value) {
        for (const char c : value) {
            bytes.push_back(static_cast<std::byte>(c));
        }
        return *this;
    }

    ByteBuilder& c_string(std::string_view value) {
        text(value);
        bytes.push_back(std::byte{0});
        return *this;
    }

    ByteBuilder& fixed_text(std::string_view value, std::size_t width) {
        text(value);
        return fill(width - value.size(), 0);
    }

    ByteBuilder& pad_to(std::size_t size) { return fill(size - bytes.size(), 0); }

    ByteBuilder& fill(std::size_t count, std::uint8_t value) {
        bytes.insert(bytes.end(), count, std::byte{value});
        return *this;
    }

private:
    ByteBuilder& little_endian(std::uint32_t value, int width) {
        for (int i = 0; i < width; ++i) {
            bytes.push_back(static_cast<std::byte>((value >> (8 * i)) & 0xFF));
        }
        return *this;
    }
};
