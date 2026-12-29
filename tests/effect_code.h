#pragma once

#include "x86_assembly.h"

#include "engine/data/effect_table.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct TestEffectCode {
    std::string_view message = "ERROR: EFXCACHE GetItemData( %d ) == NULL";
    // The Collector's Edition takes the number of a texture in ECX and the buffer for its path
    // in EDX; the Steam release takes them in EAX and ECX.
    bool steam_registers = false;
    // What the set-up routine stores as the number of the second kind.
    std::uint32_t second_number = 1;
    // If set, the blend value that it stores for the first kind instead of that kind's own.
    std::optional<std::uint32_t> first_blend;
    bool set_up_calls = false;
};

// Indexed by texture number: a path that the game would build, or empty.
inline std::vector<std::string_view> test_effect_textures() {
    return {"",
            "sparks\\ember.al8",
            "sparks\\ember2.al8",
            "",
            "sparks\\smoke.al4",
            "sparks\\ring.al8",
            "sparks\\glow.al8",
            "sparks\\star.al8",
            "sparks\\dust.al8",
            "sparks\\flash.al8",
            "sparks\\bolt.al8",
            "sparks\\haze.al8"};
}

inline std::vector<odl::data::EmitterKind> test_emitter_kinds() {
    using odl::data::EmitterKind;
    EmitterKind sparks{0x100004,     64,   {0.0F, 1.0F, 0.0F}, 64, 128, 30.0F, 32.0F, 0.01F, {0.0F, 0.05F, 0.25F},
                       1204,         256,  28,                 8,  2,   {1},   EmitterKind::Blend::Additive};
    EmitterKind smoke{0x8010, 32, {0.0F, -1.0F, 0.0F}, 0, 64, 0.25F, -5.0F, 0.05F, {0.25F, 0.05F, 1.25F}, 256, 128,
                      380,    48, std::nullopt,        {4, 5, 6}, EmitterKind::Blend::Alpha};
    EmitterKind dust{0x80000, 8, {1.0F, 0.0F, 0.0F}, 16, 0, 1.0F, 0.0F, 0.5F, {0.1F, 0.2F, 0.8F}, 128, 32,
                     64,      32, std::nullopt,      {8, 9}, EmitterKind::Blend::Multiply};
    return {sparks, smoke, dust};
}

// A caller, a routine shaped like the game's that keeps the effect textures and reports one it
// cannot load, the routine it calls for the path of a texture, and a routine that sets up the
// kinds of emitter at `table`, which the image must hold.
inline std::vector<std::byte> build_effect_code(std::uint32_t address, std::uint32_t table,
                                                const std::vector<std::string_view>& textures,
                                                const std::vector<odl::data::EmitterKind>& kinds,
                                                const TestEffectCode& shape = {}) {
    constexpr std::uint32_t path_buffer = 0x00500000;
    constexpr std::uint32_t record_size = 0x60;
    Assembler code(address);
    code.call("keep").call("set up").hex("C3");

    // keep: PUSH ECX; MOV EDX, buffer (or MOV EAX, ECX; MOV ECX, buffer); CALL name; POP ECX
    code.label("keep").hex("51");
    if (shape.steam_registers) {
        code.hex("8B C1  B9").u32(path_buffer);
    } else {
        code.hex("BA").u32(path_buffer);
    }
    code.call("name").hex("59");
    // PUSH ECX; PUSH message; CALL report; ADD ESP, 8; RET
    code.hex("51  68").absolute("message").call("report").hex("83 C4 08  C3");
    code.label("report").hex("C3");

    code.label("name");
    for (std::size_t number = 0; number < textures.size(); ++number) {
        if (textures[number].empty()) {
            continue;
        }
        std::string path(textures[number]);
        path.resize((path.size() / 4 + 1) * 4, '\0');
        // CMP number-register, number; JNE past the stores and the RET
        code.hex(shape.steam_registers ? "83 F8" : "83 F9").u8(static_cast<std::uint8_t>(number));
        code.hex("75").u8(static_cast<std::uint8_t>(path.size() / 4 * 7 + 1));
        for (std::size_t at = 0; at < path.size(); at += 4) {
            // MOV DWORD PTR [buffer-register + at], four characters
            code.hex(shape.steam_registers ? "C7 41" : "C7 42").u8(static_cast<std::uint8_t>(at));
            for (std::size_t i = 0; i < 4; ++i) {
                code.u8(static_cast<std::uint8_t>(path[at + i]));
            }
        }
        code.hex("C3");
    }
    // MOV BYTE PTR [buffer-register], 0; RET
    code.hex(shape.steam_registers ? "C6 01 00" : "C6 02 00").hex("C3");

    code.label("set up");
    if (shape.set_up_calls) {
        code.call("report");
    }
    const auto store = [&](std::uint32_t at, std::uint32_t value) {
        // MOV DWORD PTR [at], value
        code.hex("C7 05").u32(at).u32(value);
    };
    const auto bits = [](float value) { return std::bit_cast<std::uint32_t>(value); };
    for (std::size_t number = 0; number < kinds.size(); ++number) {
        const auto& kind = kinds[number];
        const auto record = table + static_cast<std::uint32_t>(number) * record_size;
        store(record, number == 1 ? shape.second_number : static_cast<std::uint32_t>(number));
        store(record + 0x04, kind.flags);
        store(record + 0x08, kind.max_particles);
        for (std::uint32_t axis = 0; axis < 3; ++axis) {
            store(record + 0x0C + 4 * axis, bits(kind.direction[axis]));
        }
        store(record + 0x18, static_cast<std::uint32_t>(kind.spread));
        store(record + 0x1C, static_cast<std::uint32_t>(kind.jitter));
        store(record + 0x20, bits(kind.seconds));
        store(record + 0x24, bits(kind.gravity));
        store(record + 0x28, bits(kind.interval));
        for (std::uint32_t phase = 0; phase < 3; ++phase) {
            store(record + 0x2C + 4 * phase, bits(kind.phase_seconds[phase]));
        }
        store(record + 0x38, static_cast<std::uint32_t>(kind.speed));
        store(record + 0x3C, static_cast<std::uint32_t>(kind.speed_range));
        store(record + 0x40, static_cast<std::uint32_t>(kind.size));
        store(record + 0x44, static_cast<std::uint32_t>(kind.size_range));
        store(record + 0x48, kind.next ? std::uint32_t{*kind.next} : 0xFFFFFFFFU);
        store(record + 0x4C, static_cast<std::uint32_t>(kind.textures.size()));
        for (std::uint32_t slot = 0; slot < 3; ++slot) {
            store(record + 0x50 + 4 * slot,
                  slot < kind.textures.size() ? std::uint32_t{kind.textures[slot]} : 0xFFFFFFFFU);
        }
        const auto blend = static_cast<std::uint32_t>(kind.blend);
        store(record + 0x5C, number == 0 ? shape.first_blend.value_or(blend) : blend);
    }
    code.hex("C3 00");

    code.label("message");
    for (const char c : shape.message) {
        code.u8(static_cast<std::uint8_t>(c));
    }
    code.u8(0);
    return code.build();
}
