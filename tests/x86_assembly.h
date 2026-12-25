#pragma once

#include "byte_builder.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// Machine code with labels, for routines that call, jump and hold jump tables.
class Assembler {
public:
    explicit Assembler(std::uint32_t address) : address_(address) {}

    std::uint32_t here() const { return address_ + static_cast<std::uint32_t>(code_.bytes.size()); }

    Assembler& label(const std::string& name) {
        labels_[name] = here();
        return *this;
    }
    Assembler& hex(std::string_view digits) {
        code_.hex(digits);
        return *this;
    }
    Assembler& u8(std::uint8_t value) {
        code_.u8(value);
        return *this;
    }
    Assembler& u32(std::uint32_t value) {
        code_.u32(value);
        return *this;
    }
    // A 32-bit absolute address of a label, filled in when the code is built.
    Assembler& absolute(const std::string& target, std::uint32_t offset = 0) { return reference(target, offset, false); }
    // A 32-bit displacement to a label, relative to the end of the field (rel32).
    Assembler& relative(const std::string& target, std::uint32_t offset = 0) { return reference(target, offset, true); }
    Assembler& call(const std::string& target, std::uint32_t offset = 0) { return u8(0xE8).relative(target, offset); }
    Assembler& jump(const std::string& target) { return u8(0xE9).relative(target); }

    std::vector<std::byte> build() const {
        auto bytes = code_.bytes;
        for (const auto& reference : references_) {
            const auto field_end = address_ + static_cast<std::uint32_t>(reference.position) + 4;
            const auto target = labels_.at(reference.target) + reference.offset;
            const auto value = reference.relative ? target - field_end : target;
            for (std::size_t i = 0; i < 4; ++i) {
                bytes[reference.position + i] = static_cast<std::byte>((value >> (8 * i)) & 0xFF);
            }
        }
        return bytes;
    }

private:
    struct Reference {
        std::size_t position = 0;
        std::string target;
        std::uint32_t offset = 0;
        bool relative = false;
    };

    Assembler& reference(const std::string& target, std::uint32_t offset, bool relative) {
        references_.push_back({code_.bytes.size(), target, offset, relative});
        code_.u32(0);
        return *this;
    }

    std::uint32_t address_;
    ByteBuilder code_;
    std::map<std::string, std::uint32_t> labels_;
    std::vector<Reference> references_;
};
