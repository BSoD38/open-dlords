#pragma once

#include "x86_assembly.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct TestActionCode {
    std::string_view over_message = "SetDAKModelPartAnimation: AddAnimation Failure %d";
    // The number of loops that the routine for single actions passes for action 2.
    std::uint8_t times = 1;
    // The first action number that the routine for states handles.
    std::uint8_t first_state = 3;
    // The animation of the resting state and how many times it plays, 0 for endlessly.
    std::uint32_t resting = 52;
    std::uint8_t resting_times = 0;
};

inline constexpr std::uint32_t test_action_memory_size = 0x2000;

// Two routines shaped like the game's that make a creature perform an action, chosen by a jump table or by comparing
// the action number. Also the routines that they call, and the messages that identify those. `memory` is the address
// of the creature records and of the random number state.
inline std::vector<std::byte> build_action_code(std::uint32_t address, std::uint32_t memory,
                                                const TestActionCode& shape = {}) {
    const std::uint32_t seed = memory + 0x1800;
    Assembler code(address);
    // PUSH ease; PUSH loops; MOV EDX, animation, or EBP for the idle animation; MOV ECX, EDI; CALL
    const auto play = [&](const std::string& routine, std::uint8_t loops, float ease,
                          std::optional<std::uint32_t> animation) {
        code.hex("68").u32(std::bit_cast<std::uint32_t>(ease)).hex("6A").u8(loops);
        if (animation) {
            code.hex("BA").u32(*animation);
        } else {
            code.hex("8B D5");
        }
        code.hex("8B CF").call(routine);
    };
    const auto play_on_what_is_worn = [&] { code.hex("6A 00  6A 01  6A 02  8B CE").call("worn"); };

    code.call("single").hex("C3");

    // PUSH EBX, EBP, ESI and EDI; MOV EBX, EDX; MOV ESI, ECX; SHL ESI, 6
    const auto start = [&] {
        code.hex("53 55 56 57  8B DA  8B F1  C1 E6 06");
        // CMP WORD [ESI + valid], 0; JE out
        code.hex("66 83 BE").u32(memory + 4).hex("00  0F 84");
    };
    // MOV EDI, [ESI + object]; MOV EDI, [EDI + 0x10]; MOVSX ESI, WORD [ESI + body type]; CALL idle; MOV EBP, EAX
    const auto look = [&] {
        code.hex("8B BE").u32(memory).hex("8B 7F 10  0F BF B6").u32(memory + 10).call("idle").hex("8B E8");
    };

    code.label("single");
    start();
    code.relative("single out");
    look();
    // CMP EBX, 2; JA others; JMP [EBX * 4 + table]
    code.hex("83 FB 02  0F 87").relative("others").hex("FF 24 9D").absolute("table");
    // Plays over the current animation, except for body types 3 and 5. CMP ESI, 3; JE; CMP ESI, 5; JE
    code.label("action 0").hex("83 FE 03  0F 84").relative("whole").hex("83 FE 05  0F 84").relative("whole");
    play("over", 1, 0.5F, 33);
    play_on_what_is_worn();
    code.jump("single out");
    code.label("whole");
    play("base", 1, 0.25F, 33);
    play("next", 0, 0.125F, std::nullopt);
    code.jump("single out");
    code.label("action 1");
    play("held", 0, 0.75F, 34);
    code.jump("single out");
    // XOR EAX, EAX; CMP BYTE [EDI + mirrored], 0; SETNE AL; LEA EDX, [EAX + 35]
    code.label("action 2").hex("68").u32(std::bit_cast<std::uint32_t>(0.5F)).hex("6A").u8(shape.times);
    code.hex("33 C0  80 7F 20 00  0F 95 C0  8D 50 23  8B CF").call("base");
    play("next", 0, 0.25F, 0);
    code.jump("single out");
    // PUSH 0; MOV EDX, EBX; CALL state, with action 9
    code.label("others").hex("83 FB 09  0F 85").relative("single out");
    code.hex("6A 00  8B D3").call("state");
    code.label("single out").hex("5F 5E 5D 5B  C2 08 00");

    code.label("state");
    start();
    code.relative("state out");
    look();
    // CMP EBX, first; JNE
    code.hex("83 FB").u8(shape.first_state).hex("0F 85").relative("dies");
    play("base", 0, 0.5F, std::nullopt);
    code.jump("state out");
    // CMP EBX, 4; JNE; IMUL EAX, [seed], 0x10DCD; MOV [seed], EAX; TEST EAX, EAX; JS
    code.label("dies").hex("83 FB 04  0F 85").relative("rests");
    code.hex("69 05").u32(seed).u32(0x10DCD).hex("A3").u32(seed).hex("85 C0  0F 88").relative("other way");
    play("base", 1, 0.5F, 41);
    play("next", 0, 0.5F, 43);
    code.jump("state out");
    code.label("other way");
    play("base", 1, 0.5F, 42);
    play("next", 0, 0.5F, 44);
    code.jump("state out");
    // CMP EBX, 6; JNE
    code.label("rests").hex("83 FB 06  0F 85").relative("state out");
    play("base", shape.resting_times, 0.0F, shape.resting);
    code.label("state out").hex("5F 5E 5D 5B  C2 04 00");

    code.label("idle").hex("33 C0 C3");
    code.label("worn").hex("68 00 00 00 00  6A 01  33 D2").call("over");
    code.hex("68 00 00 00 00  6A 00  33 D2").call("held").hex("C2 0C 00");
    // PUSH message; CALL report; RET 8
    for (const auto* routine : {"base", "next", "over", "held"}) {
        const std::string name = routine;
        const auto message = name == "held" ? "over text" : name + " text";
        code.label(name).hex("68").absolute(message).call("report").hex("C2 08 00");
    }
    code.label("report").hex("C2 04 00");

    const auto align = [&] {
        while (code.here() % 4 != 0) {
            code.u8(0);
        }
    };
    align();
    code.label("table").absolute("action 0").absolute("action 1").absolute("action 2").u32(0);
    const auto text = [&](const std::string& name, std::string_view characters) {
        code.label(name);
        for (const char c : characters) {
            code.u8(static_cast<std::uint8_t>(c));
        }
        code.u8(0);
        align();
    };
    text("base text", "SetDAKModelBaseAnimation: AddAnimation Failure %d");
    text("next text", "AppendDAKModelBaseAnimation: AddAnimation Failure %d");
    text("over text", shape.over_message);
    return code.build();
}
