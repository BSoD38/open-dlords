#pragma once

#include "x86_assembly.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

struct TestAnimation {
    std::string_view file;
    std::uint16_t number = 0;
    // The animation that follows it in a model's chain, or 0.
    std::uint16_t next = 0;
};

struct TestModel {
    std::string_view file;
    float scale = 1;
    std::uint16_t first_animation = 0;
    std::uint16_t leaves = 0;
    std::array<float, 3> light{0.0F, 1.0F, 0.5F};
};

struct TestModelCode {
    std::uint8_t record_size = 100;
    bool reads_scale = true;
    // How many of a model's three light factors the code reads from the table.
    std::uint32_t factors_read = 3;
    // The routine that calls the loader rejects model numbers from this one on. Defaults to the number of models.
    std::optional<std::uint32_t> refused_from = {};
    // From this model number on, the loader reports that it is out of room.
    std::uint32_t room = 64;
};

// The loader gives this model the sprite kind after its own as a second kind of leaves.
constexpr std::uint8_t test_model_with_two_leaf_kinds = 2;

inline std::vector<TestModel> test_models() {
    return {{"", 8.0F},
            {"gate_post.grn", 7.5F},
            {"OldOak.GR2", 12.25F, 0, 1, {0.6F, 0.0F, 1.9F}},
            {"well_base.grn", 30.0F, 1},
            {"signboard", 2.0F},
            {"reed_bed.grn", 9.0F, 0, 2}};
}

inline std::vector<TestAnimation> test_animations() {
    return {{}, {"well_idle.grn", 100, 2}, {"well_crank.grn", 90, 0}};
}

// A routine that refuses numbers past the table and calls the loader with a model's scale,
// a loader shaped like the game's, a routine that reads a model's light factors, and after
// them the message of the loader, the table of models and the table of animations. The loader
// keeps each model in 0x80 bytes of `memory`.
inline std::vector<std::byte> build_model_code(std::uint32_t address, std::uint32_t memory,
                                               const std::vector<TestModel>& models,
                                               const std::vector<TestAnimation>& animations,
                                               const TestModelCode& shape = {}) {
    constexpr std::size_t name_size = 0x50;
    Assembler code(address);
    const auto text = [&code](std::string_view characters) {
        for (const char c : characters) {
            code.u8(static_cast<std::uint8_t>(c));
        }
    };
    const auto zeros = [&code](std::size_t count) {
        for (std::size_t i = 0; i < count; ++i) {
            code.u8(0);
        }
    };
    const auto u16 = [&code](std::uint16_t value) {
        code.u8(static_cast<std::uint8_t>(value & 0xFF)).u8(static_cast<std::uint8_t>(value >> 8));
    };

    // CMP ECX, bound / JL / RET / IMUL EAX, ECX, size / MOV EDX, [EAX + scale]
    code.hex("81 F9").u32(shape.refused_from.value_or(static_cast<std::uint32_t>(models.size())));
    code.hex("7C 01  C3  6B C1").u8(shape.record_size);
    code.hex("8B 90").absolute("table", shape.reads_scale ? 0x50 : 0x54);
    code.hex("6A 00  6A 00  52  33 D2").call("loader").hex("C3");

    code.label("loader").hex("53 56 57  8B F1  81 FE").u32(shape.room).hex("7C 0A  B9").absolute("message");
    code.call("complain");
    // EBX = the record's offset, EDI = the model's memory, to which the name is copied
    code.hex("6B DE").u8(shape.record_size).hex("8B FE  C1 E7 07  81 C7").u32(memory).hex("33 C9");
    code.label("copy").hex("8A 84 0B").absolute("table").hex("88 04 0F  83 C1 01  84 C0  0F 85").relative("copy");
    code.hex("57  33 D2  8B CF").call("keep_file");
    code.hex("0F BF 83").absolute("table", 0x60);
    code.label("animation").hex("85 C0  0F 84").relative("leaves");
    code.hex("6B C0 54  50  8D 88").absolute("animations").hex("51  0F BF 90").absolute("animations", 0x50);
    code.hex("8B CF").call("keep_file");
    code.hex("58  0F BF 80").absolute("animations", 0x52).jump("animation");
    code.label("leaves").hex("0F BF 93").absolute("table", 0x62).hex("85 D2  0F 84").relative("make");
    code.hex("33 C0  83 FE").u8(test_model_with_two_leaf_kinds).hex("75 03  8D 42 01");
    code.hex("8B 4C 24 10  51  50  8B CE").call("set_leaves");
    code.label("make").hex("8B CE").call("make_object").hex("5F 5E 5B  C2 0C 00");
    code.label("keep_file").hex("C2 04 00");
    code.label("set_leaves").hex("C2 08 00");
    code.label("make_object").hex("C3");
    // IMUL EAX, ECX, size / MOV EDX, [EAX + factor] for each / RET
    code.hex("6B C1").u8(shape.record_size);
    for (std::uint32_t factor = 0; factor < shape.factors_read; ++factor) {
        code.hex("8B 90").absolute("table", 0x54 + factor * 4);
    }
    code.hex("C3");
    code.label("complain").hex("C3  00");

    code.label("message");
    text("DAKGRANNY_MAX_PROPMODELS EXCEEDED");
    zeros(3);

    code.label("table");
    for (const auto& model : models) {
        text(model.file);
        zeros(name_size - model.file.size());
        code.u32(std::bit_cast<std::uint32_t>(model.scale));
        for (const float factor : model.light) {
            code.u32(std::bit_cast<std::uint32_t>(factor));
        }
        u16(model.first_animation);
        u16(model.leaves);
        zeros(shape.record_size - 100U);
    }

    code.label("animations");
    for (const auto& animation : animations) {
        text(animation.file);
        zeros(name_size - animation.file.size());
        u16(animation.number);
        u16(animation.next);
    }
    zeros(0x80);
    return code.build();
}
