#pragma once

#include "x86_assembly.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

struct TestSkyCode {
    // What the routine compares the clock with before it takes the sky for that of the day, of
    // dusk and of the night.
    std::uint32_t start_of_day = 600;
    std::uint32_t start_of_dusk = 1800;
    std::uint32_t start_of_night = 2000;
    // What ends the table.
    std::uint32_t after_table = 20;
};

inline std::vector<std::string_view> test_sky_models() {
    return {"DOME_FAIR.GR2", "DOME_WISPS.GR2", "DOME_HEAPS.GR2", "DOME_GREY.GR2",
            "DOME_EMBER.GR2", "DOME_EMBER.GR2", "DOME_ROSE.GR2", "DOME_GREY.GR2"};
}

// A caller, a routine shaped like the game's that takes the sky from the clock and the name of a
// file from a table by the sky and the weather, and after them the names and the table.
inline std::vector<std::byte> build_sky_code(std::uint32_t address, const std::vector<std::string_view>& files,
                                             const TestSkyCode& shape = {}) {
    constexpr std::uint32_t clock = 0x00500000;
    constexpr std::uint32_t weather = 0x00500004;
    Assembler code(address);
    code.call("sky").hex("C3").hex("CC CC");

    // MOV EAX, [clock]; XOR EBP, EBP
    code.label("sky").hex("A1").u32(clock).hex("33 ED");
    // CMP EAX, day; JB night
    code.hex("3D").u32(shape.start_of_day).hex("72 13");
    // CMP EAX, dusk; JB pick
    code.hex("3D").u32(shape.start_of_dusk).hex("72 11");
    // CMP EAX, night; MOV EBP, 1; JB pick
    code.hex("3D").u32(shape.start_of_night).hex("BD 01 00 00 00  72 05");
    // night: MOV EBP, 2
    code.hex("BD 02 00 00 00");
    // pick: MOV EDX, [weather]; LEA EAX, [EDX + EBP * 4]; MOV EAX, [EAX * 4 + table]; RET
    code.hex("8B 15").u32(weather).hex("8D 04 AA").hex("8B 04 85").absolute("table").hex("C3");

    for (std::size_t i = 0; i < files.size(); ++i) {
        code.label("file" + std::to_string(i));
        for (const char c : files[i]) {
            code.u8(static_cast<std::uint8_t>(c));
        }
        code.u8(0);
    }
    code.label("table");
    for (std::size_t i = 0; i < files.size(); ++i) {
        code.absolute("file" + std::to_string(i));
    }
    code.u32(shape.after_table);
    return code.build();
}
