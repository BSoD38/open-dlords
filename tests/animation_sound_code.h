#pragma once

#include "x86_assembly.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

struct TestAnimationSoundCode {
    std::string_view message = "MODEL:%d ANIM:%d TOO MANY SOUND CUES!";
    // The number of the only cue that the fill adds to the steps of body type 1.
    std::uint8_t index = 1;
};

// A routine shaped like the game's that fills in the cues of the model in a slot, by its body type, with the routines
// that it calls for the first cue of a track, for one more cue and for two cues at once. `terrain` is the address of
// the number that is 0 without terrain.
inline std::vector<std::byte> build_animation_sound_code(std::uint32_t address, std::uint32_t terrain,
                                                         const TestAnimationSoundCode& shape = {}) {
    Assembler code(address);
    // PUSH the four arguments, the last first; MOV EDX, track; MOV ECX, ESI; CALL
    const auto cue = [&](const std::string& routine, std::uint8_t track, std::uint8_t length_or_index,
                         std::uint32_t sound, std::uint8_t dust, std::uint32_t frame) {
        code.hex("68").u32(frame).hex("6A").u8(dust).hex("68").u32(sound).hex("6A").u8(length_or_index);
        code.hex("BA").u32(track).hex("8B CE").call(routine);
    };
    // CMP EDI, body type; JE
    const auto when = [&](std::uint32_t body_type, const std::string& target) {
        code.hex("81 FF").u32(body_type).hex("0F 84").relative(target);
    };

    code.call("fill").hex("C3");

    // PUSH ESI; PUSH EDI; MOV ESI, ECX; MOV EDI, EDX; CMP ESI, 172; JGE out; CALL clear
    code.label("fill").hex("56 57 8B F1 8B FA 81 FE AC 00 00 00 0F 8D").relative("out").call("clear");
    when(1, "player");
    when(2, "giant");
    when(154, "giant");
    when(155, "giant");
    code.jump("out");
    // CMP DWORD [terrain], 0; JE
    code.label("player").hex("83 3D").u32(terrain).hex("00 0F 84").relative("without terrain");
    cue("first", 0, 24, 370, 1, 5);
    cue("one more", 0, shape.index, 374, 1, 17);
    code.jump("out");
    code.label("without terrain");
    cue("first", 0, 24, 608, 1, 5);
    cue("one more", 0, shape.index, 612, 1, 17);
    code.jump("out");
    // PUSH frame, sound, frame, sound, length; MOV EDX, 5; MOV ECX, ESI; CALL
    code.label("giant").hex("6A 09 68 B7 00 00 00 6A 03 68 B6 00 00 00 6A 20 BA 05 00 00 00 8B CE").call("two");
    cue("first", 6, 99, 116, 0, 142);
    cue("one more", 6, 1, 0xFFFFFFFF, 0, 999);
    code.label("out").hex("5F 5E C3");

    code.label("clear").hex("33 C0 C3");
    code.label("first").hex("C2 10 00");
    code.label("one more").hex("68").absolute("message").call("report").hex("C2 10 00");
    code.label("report").hex("C2 04 00");

    // PUSH ESI; PUSH EDI; MOV ESI, EDX; MOV EDI, ECX
    code.label("two").hex("56 57 8B F2 8B F9");
    // MOV EAX, [ESP + offset]; PUSH EAX
    const auto pass = [&](std::uint8_t offset) { code.hex("8B 44 24").u8(offset).hex("50"); };
    pass(0x14);
    code.hex("6A 00");
    pass(0x18);
    pass(0x18);
    code.hex("8B D6 8B CF").call("first");
    pass(0x1C);
    code.hex("6A 00");
    pass(0x20);
    code.hex("6A 01 8B D6 8B CF").call("one more");
    code.hex("5F 5E C2 14 00");

    code.label("message");
    for (const char c : shape.message) {
        code.u8(static_cast<std::uint8_t>(c));
    }
    code.u8(0);
    return code.build();
}
