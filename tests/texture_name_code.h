#pragma once

#include "x86_assembly.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

struct TestTextureName {
    std::string_view name;
    // The bits that the routine sets in its flags word for the name, not counting the surface.
    std::uint8_t flags = 0;
    // 1 for an alpha-tested surface, 2 for an alpha-blended one.
    std::uint8_t surface = 0;
};

struct TestTextureCode {
    // A tag the routine looks for besides the ones the game has.
    std::string_view extra_tag = {};
    // What the routine adds to its word of flags for a name that starts with MASK.
    std::uint8_t mask_tag_flags = 0;
    // The letter in front of a scroll amount that negates it.
    char backwards = 'N';
    std::uint32_t format_with_alpha = 0;
    std::uint32_t format_without_alpha = 2;
};

inline std::vector<TestTextureName> test_texture_names() {
    return {{"FENCEWIRE", 0x02, 1}, {"OakLeaves", 0x00, 1}, {"BANNERSILK", 0x02, 0},
            {"SMOKEPUFF", 0x00, 2}, {"REEDTOPS", 0x10, 1},  {"MILESTONE", 0x00, 0}};
}

// A caller, a routine shaped like the game's that reads a texture's traits from its name,
// the four helpers it leaves the work on the name to, and after them the tags and the
// names. The routine takes the name in ECX, a pointer to the flags in EDX, and on the stack
// pointers to the pixel format and the two scroll amounts. It keeps the name in EDI, the
// flags pointer in ESI, the surface in EBX and a pointer to the last dot in EBP.
inline std::vector<std::byte> build_texture_name_code(std::uint32_t address,
                                                      const std::vector<TestTextureName>& names,
                                                      const TestTextureCode& shape = {}) {
    struct Tag {
        std::string_view text;
        std::uint8_t flags = 0;
        std::uint8_t surface = 0;
        bool settles = true;
    };
    std::vector<Tag> tags{{"LITE", 0x40, 0, false}, {"GLOW", 0x40, 2},
                          {"GSRT", 0x60, 2},        {"ALPH", 0x00, 2},
                          {"ALPD", 0x02, 2},        {"SORT", 0x20, 2},
                          {"SORD", 0x22, 2},        {"MASK", shape.mask_tag_flags, 1},
                          {"MASD", 0x02, 1}};
    if (!shape.extra_tag.empty()) {
        tags.push_back({shape.extra_tag, 0, 0, false});
    }

    Assembler code(address);
    int blocks = 0;
    const auto new_label = [&blocks] { return "past_" + std::to_string(blocks++); };
    // OR BYTE [ESI], flags
    const auto add_flags = [&code](std::uint8_t flags) {
        if (flags != 0) {
            code.hex("80 0E").u8(flags);
        }
    };
    // OR EBX, surface
    const auto set_surface = [&code](std::uint8_t surface) {
        if (surface != 0) {
            code.hex("83 CB").u8(surface);
        }
    };
    // PUSH length / PUSH tag / PUSH EDI / CALL / ADD ESP, 12 / TEST EAX, EAX / JNE past
    const auto when_tagged = [&](std::string_view tag, const auto& then) {
        const auto past = new_label();
        code.hex("6A").u8(static_cast<std::uint8_t>(tag.size())).hex("68").absolute("tag_" + std::string(tag));
        code.hex("57").call("compare_counted").hex("83 C4 0C  85 C0  0F 85").relative(past);
        then();
        code.label(past);
    };
    // MOVSX EAX, BYTE [EDI + index] / PUSH EAX / CALL / ADD ESP, 4
    const auto capital_at = [&code](std::uint8_t index) {
        code.hex("0F BE 47").u8(index).hex("50").call("capital").hex("83 C4 04");
    };
    // Stores the digit at `index` through the pointer in the stack slot, and negates it when
    // the letter in front of it says so.
    const auto scroll_amount = [&](std::uint8_t index, std::uint8_t slot) {
        const auto past = new_label();
        code.hex("0F BE 47").u8(index).hex("83 E8 30  8B 4C 24").u8(slot).hex("89 01");
        capital_at(static_cast<std::uint8_t>(index - 1));
        code.hex("83 F8").u8(static_cast<std::uint8_t>(shape.backwards)).hex("0F 85").relative(past);
        code.hex("8B 4C 24").u8(slot).hex("8B 01  F7 D8  89 01");
        code.label(past);
    };

    code.call("reader").hex("C3  CC CC");
    code.label("reader").hex("53 55 56 57  8B F9  8B F2  33 DB  66 C7 06 00 00");
    code.hex("8B 44 24 18  89 18  8B 44 24 1C  89 18");
    code.hex("6A 2E  57").call("last_dot").hex("83 C4 08  8B E8");
    when_tagged("SCR", [&] {
        capital_at(3);
        // G is unlit and alpha-blended, A is alpha-blended.
        code.hex("83 F8 47  75 03  80 0E 40");
        code.hex("83 F8 41  74 05  83 F8 47  75 03  83 CB 02");
        scroll_amount(5, 0x18);
        scroll_amount(7, 0x1C);
    });
    for (const auto& tag : tags) {
        when_tagged(tag.text, [&] {
            add_flags(tag.flags);
            set_surface(tag.surface);
            if (tag.settles) {
                code.jump("pick_format");
            }
        });
    }
    // TEST EBP, EBP / JE +4 / MOV BYTE [EBP], 0 or '.'
    code.hex("85 ED  74 04  C6 45 00 00");
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto past = new_label();
        code.hex("68").absolute("name_" + std::to_string(i)).hex("57").call("compare_whole");
        code.hex("83 C4 08  85 C0  0F 85").relative(past);
        add_flags(names[i].flags);
        set_surface(names[i].surface);
        code.label(past);
    }
    code.hex("85 ED  74 04  C6 45 00 2E");

    code.label("pick_format").hex("8B 4C 24 14");
    code.hex("8B C3  83 E0 02  0F 84").relative("not_blended");
    code.hex("80 0E 08  C7 01").u32(shape.format_with_alpha).jump("leave");
    code.label("not_blended").hex("8B C3  83 E0 01  0F 84").relative("plain");
    code.hex("80 0E 01  C7 01").u32(shape.format_with_alpha).jump("leave");
    code.label("plain").hex("C7 01").u32(shape.format_without_alpha);
    code.label("leave").hex("5F 5E 5D 5B  C2 0C 00");
    code.label("last_dot").hex("C3");
    code.label("capital").hex("C3");
    code.label("compare_counted").hex("C3");
    code.label("compare_whole").hex("C3  00");

    const auto text = [&code](std::string_view characters) {
        for (const char c : characters) {
            code.u8(static_cast<std::uint8_t>(c));
        }
        code.u8(0);
    };
    code.label("tag_SCR");
    text("SCR");
    for (const auto& tag : tags) {
        code.label("tag_" + std::string(tag.text));
        text(tag.text);
    }
    for (std::size_t i = 0; i < names.size(); ++i) {
        code.label("name_" + std::to_string(i));
        text(names[i].name);
    }
    return code.build();
}
