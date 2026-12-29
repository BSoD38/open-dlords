#pragma once

#include "x86_assembly.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct TestBodyAnimation {
    std::uint8_t number = 0;
    std::string_view file;
    // The routine overwrites the start of the name with the body type's prefix before it passes it on.
    bool prefixed = false;
};

struct TestBodyType {
    // Empty for a body type whose set-up names no model.
    std::string_view file;
    float scale = 1;
    std::vector<TestBodyAnimation> animations;
    std::optional<std::uint8_t> style = {};
    // The set-up calls the style routine through the routine that swaps one style for another.
    bool style_by_swap = false;
    std::uint16_t leaves = 0;
    std::string_view prefix = "MANA";
};

using TestStyles = std::array<std::vector<TestBodyAnimation>, 7>;

struct TestBodyCode {
    std::string_view message = "DAKGRANNY_MAX_MODELINFO EXCEEDED";
    // The style routine references the message as the set-up does.
    bool style_routine_complains = true;
    // Whether the style routine also passes file names on when it removes a style's animations.
    bool taking_away_hands_on_files = false;
};

inline std::vector<TestBodyType> test_body_types() {
    return {{"guard_base.grn", 7.5F, {{0, "guard_idle.grn"}, {1, "guard_walk.grn"}, {40, "guard_hit.grn"}}},
            {"MANA_base.gr2", 7.2F, {{1, "MANA_walk.grn", true}, {0, "MANA_idle.grn", true}, {70, "MANA_look.grn"}}},
            {},
            {"WOMA_base.gr2", 7.0F, {{0, "MANA_idle.grn", true}}, 2, false, 0, "WOMA"},
            {"oak_walker.GR2", 10.0F, {{0, "oak_idle.grn"}, {131, "oak_wake.grn"}}, {}, false, 2},
            {"", 7.2F, {{0, "MANA_idle.grn", true}}},
            {"captain.GR2", 7.2F, {{0, "MANA_idle.grn", true}, {9, "MANA_guard.grn", true}}, 5, true},
            {"guard_base.grn", 7.5F, {{0, "guard_idle.grn"}, {1, "guard_walk.grn"}, {40, "guard_hit.grn"}}}};
}

inline TestStyles test_styles() {
    TestStyles styles;
    styles[0] = {{9, "MANA_fists.grn"}, {11, "MANA_punch.grn"}};
    styles[2] = {{10, "MANA_long_swing.grn"}, {9, "MANA_long_stance.grn"}};
    styles[5] = {{9, "MANA_staff_stance.grn"}};
    return styles;
}

// The offset in `build_body_code` of the routine that sets up the model of a body type.
inline constexpr std::uint32_t body_set_up_at = 16;

// A routine that sets up the model of a body type, one that gives a body type the animations of a
// style or takes them away and one that swaps a style for another, each called once from a
// routine before them, and after them the routines they call and their strings. A slot's
// record is at the address `memory`, whatever the slot.
inline std::vector<std::byte> build_body_code(std::uint32_t address, std::uint32_t memory,
                                              const std::vector<TestBodyType>& body_types, const TestStyles& styles,
                                              const TestBodyCode& shape = {}) {
    Assembler code(address);
    const auto text = [&code](std::string_view characters) {
        for (const char c : characters) {
            code.u8(static_cast<std::uint8_t>(c));
        }
        code.u8(0);
    };
    const auto name_of = [](const char* kind, std::size_t a, std::size_t b = 0) {
        return std::string(kind) + std::to_string(a) + "_" + std::to_string(b);
    };
    // PUSH name / MOV EDX, number / MOV ECX, ESI
    const auto hand_on = [&code](const std::string& name, std::uint8_t number) {
        code.hex("68").absolute(name).hex("BA").u32(number).hex("8B CE");
    };
    const auto complain_past_the_room = [&code] {
        // CMP ECX, 0x818 / JLE / MOV ECX, message / CALL complain
        code.hex("81 F9").u32(0x818).hex("7E 0A  B9").absolute("message").call("complain");
    };

    code.call("set_up").call("styles").call("swap_style").hex("C3");

    code.label("set_up");
    complain_past_the_room();
    // EBX = slot, EDI = body type, ESI = record
    code.hex("53 56 57  8B D9  8B FA  BE").u32(memory).call("prepare");
    code.hex("81 FF").u32(static_cast<std::uint32_t>(body_types.size())).hex("72 02  33 FF");
    code.hex("FF 24 BD").absolute("bodies");
    for (std::size_t number = 0; number < body_types.size(); ++number) {
        const auto& body_type = body_types[number];
        code.label(name_of("body", number));
        if (!body_type.file.empty()) {
            code.hex("B9").absolute(name_of("file", number)).hex("8B D6").call("copy_text");
        }
        // MOV dword ptr [ESI + 0x4200], scale
        code.hex("C7 86 00 42 00 00").u32(std::bit_cast<std::uint32_t>(body_type.scale));
        for (std::size_t i = 0; i < body_type.animations.size(); ++i) {
            const auto& animation = body_type.animations[i];
            if (animation.prefixed) {
                code.hex("68").absolute(name_of("prefix", number));
                hand_on(name_of("animation", number, i), animation.number);
                code.call("keep_with_prefix").hex("83 C4 08");
            } else {
                hand_on(name_of("animation", number, i), animation.number);
                code.call("keep_file");
            }
        }
        if (body_type.style && body_type.style_by_swap) {
            code.hex("6A").u8(*body_type.style).hex("6A 00  8B D7  8B CB").call("swap_style");
        } else if (body_type.style) {
            code.hex("6A 01  6A").u8(*body_type.style).hex("8B D7  8B CB").call("styles");
        }
        if (body_type.leaves != 0) {
            code.hex("68").u32(std::bit_cast<std::uint32_t>(body_type.scale)).hex("6A 00  BA").u32(body_type.leaves);
            code.hex("8B CB").call("set_leaves");
        }
        code.jump("make");
    }
    // The routine's two arguments are passed on to the routine that makes the object.
    code.label("make").hex("8B 44 24 14  50  8B 54 24 14  8B CB").call("make_object");
    code.hex("5F 5E 5B  C2 08 00");

    code.label("styles");
    if (shape.style_routine_complains) {
        complain_past_the_room();
    }
    // ESI = record, EDI = the body type's prefix, EAX = style, EBX = whether to give
    code.hex("53 56 57  BE").u32(memory);
    code.hex("81 FA").u32(static_cast<std::uint32_t>(body_types.size())).hex("72 02  33 D2");
    code.hex("8B 3C 95").absolute("prefixes").hex("8B 44 24 10  8B 5C 24 14");
    code.hex("83 F8 06  0F 87").relative("styles_done").hex("FF 24 85").absolute("style_places");
    for (std::size_t style = 0; style < styles.size(); ++style) {
        code.label(name_of("style", style)).hex("85 DB  0F 84").relative(name_of("take", style));
        for (std::size_t i = 0; i < styles[style].size(); ++i) {
            code.hex("57");
            hand_on(name_of("styled", style, i), styles[style][i].number);
            code.call("keep_with_prefix").hex("83 C4 08");
        }
        code.jump("styles_done");
        code.label(name_of("take", style));
        for (std::size_t i = 0; i < styles[style].size(); ++i) {
            if (shape.taking_away_hands_on_files) {
                hand_on(name_of("styled", style, i), styles[style][i].number);
                code.call("keep_file");
            } else {
                code.hex("BA").u32(styles[style][i].number).hex("8B CE").call("forget_file");
            }
        }
        code.jump("styles_done");
    }
    code.label("styles_done").hex("5F 5E 5B  C2 08 00");

    // Removes the animations of the old style and adds those of the new one.
    code.label("swap_style").hex("53 57  8B D9  8B FA  6A 00  FF 74 24 10").call("styles");
    code.hex("6A 01  FF 74 24 14  8B D7  8B CB").call("styles").hex("5F 5B  C2 08 00");

    // Copies the name at [ESP + 4] to the stack, overwrites its start with the string at
    // [ESP + 8] and passes the copy on, with ECX and EDX unchanged.
    code.label("keep_with_prefix").hex("56 57  83 EC 40  8B 74 24 4C  8B FC");
    code.hex("8A 06  88 07  46  47  84 C0  75 F6");
    code.hex("8B 74 24 50  8B FC");
    code.hex("8A 06  84 C0  74 06  88 07  46  47  EB F4");
    code.hex("8B C4  50").call("keep_file").hex("83 C4 40  5F 5E  C3");

    // Copies the string at ECX to EDX.
    code.label("copy_text").hex("8A 01  88 02  41  42  84 C0  75 F6  C3");
    code.label("keep_file").hex("C2 04 00");
    code.label("forget_file").hex("C3");
    code.label("set_leaves").hex("C2 08 00");
    code.label("make_object").hex("C2 04 00");
    code.label("prepare").hex("C3");
    code.label("complain").hex("C3  00");

    code.label("bodies");
    for (std::size_t number = 0; number < body_types.size(); ++number) {
        code.absolute(name_of("body", number));
    }
    code.label("style_places");
    for (std::size_t style = 0; style < styles.size(); ++style) {
        code.absolute(name_of("style", style));
    }
    code.label("prefixes");
    for (std::size_t number = 0; number < body_types.size(); ++number) {
        code.absolute(name_of("prefix", number));
    }
    code.label("message");
    text(shape.message);
    for (std::size_t number = 0; number < body_types.size(); ++number) {
        code.label(name_of("file", number));
        text(body_types[number].file);
        code.label(name_of("prefix", number));
        text(body_types[number].prefix);
        for (std::size_t i = 0; i < body_types[number].animations.size(); ++i) {
            code.label(name_of("animation", number, i));
            text(body_types[number].animations[i].file);
        }
    }
    for (std::size_t style = 0; style < styles.size(); ++style) {
        for (std::size_t i = 0; i < styles[style].size(); ++i) {
            code.label(name_of("styled", style, i));
            text(styles[style][i].file);
        }
    }
    return code.build();
}
