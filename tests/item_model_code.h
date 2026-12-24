#pragma once

#include "x86_assembly.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

struct TestItemModel {
    std::string_view file;
    float scale = 1;
};

struct TestItemModelCode {
    std::uint8_t record_size = 84;
    bool reads_scale = true;
    // The number from which the routine that calls the loader refuses models: by default
    // the number of models.
    std::optional<std::uint32_t> refused_from = {};
    // The number from which the loader says it is out of room.
    std::uint32_t room = 64;
    std::string_view message = "DAKGRANNY_MAX_ITEMMODELS EXCEEDED";
};

inline std::vector<TestItemModel> test_item_models() {
    return {{"", 0.0F}, {"tin_cup.grn", 5.5F}, {"RustyKey.GR2", 6.0F}, {"lantern_small", 7.25F}};
}

// A routine that refuses numbers past the table and calls the loader with a model's scale, a
// loader shaped like the game's, and behind them the loader's message and the table of item
// models, which a nameless record follows. The loader keeps each model in 0x80 bytes of `memory`.
inline std::vector<std::byte> build_item_model_code(std::uint32_t address, std::uint32_t memory,
                                                    const std::vector<TestItemModel>& models,
                                                    const TestItemModelCode& shape = {}) {
    constexpr std::size_t name_size = 0x50;
    constexpr std::size_t known_record_size = 84;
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

    // CMP ECX, bound / JL / RET / IMUL EAX, ECX, size / MOV EDX, [EAX + scale]
    code.hex("81 F9").u32(shape.refused_from.value_or(static_cast<std::uint32_t>(models.size())));
    code.hex("7C 01  C3  6B C1").u8(shape.record_size);
    code.hex("8B 90").absolute("table", shape.reads_scale ? 0x50 : 0x4C);
    code.hex("6A 00  6A 00  52  33 D2").call("loader").hex("C3");

    code.label("loader").hex("53 56 57  8B F1  81 FE").u32(shape.room).hex("7C 0A  B9").absolute("message");
    code.call("complain");
    // EBX = the record's offset, EDI = the model's memory, to which the name is copied
    code.hex("6B DE").u8(shape.record_size).hex("8B FE  C1 E7 07  81 C7").u32(memory).hex("33 C9");
    code.label("copy").hex("8A 84 0B").absolute("table").hex("88 04 0F  83 C1 01  84 C0  0F 85").relative("copy");
    code.hex("57  33 D2  8B CF").call("keep_file");
    code.hex("8B CE").call("make_object").hex("5F 5E 5B  C2 0C 00");
    code.label("keep_file").hex("C2 04 00");
    code.label("make_object").hex("C3");
    code.label("complain").hex("C3  00");

    code.label("message");
    text(shape.message);
    zeros(3);

    code.label("table");
    for (const auto& model : models) {
        text(model.file);
        zeros(name_size - model.file.size());
        code.u32(std::bit_cast<std::uint32_t>(model.scale));
        zeros(shape.record_size - known_record_size);
    }
    zeros(0x80);
    return code.build();
}
