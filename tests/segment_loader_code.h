#pragma once

#include "x86_assembly.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

struct TestLevelCall {
    std::string name;
    // x, z, width, depth, three origin offsets, footprint corner x and z, deferred
    std::array<std::int32_t, 10> arguments{};
};

struct TestObjectCall {
    std::string name;
    std::uint32_t level = 0;
};

struct TestSegment {
    std::vector<TestLevelCall> levels;
    std::vector<TestObjectCall> objects;
};

struct TestLoader {
    std::vector<std::byte> code;
    std::vector<std::byte> data;
};

constexpr std::uint32_t first_test_segment = 4;

inline std::vector<TestSegment> test_segments() {
    return {
        {{{"DOJO02", {150, 150, 33, 44, 0, 0, 0, -17, -22, 0}}}, {{"DOJO02", 1}}},
        {{{"TOWNMAIN72", {200, 100, 142, 112, 0, 0, 0, -46, -45, 0}},
          {"INTERIOR_INN23", {50, 50, 27, 25, 0, 0, 0, -14, -8, 0}}},
         {{"TOWNMAIN72", 1}, {"INN_AT_NIGHT", 2}}},
        {},
    };
}

// A caller and a routine shaped like the game's segment loader, with one case for each of
// `segments` from `first_test_segment` on. It logs its segment number, stores through an
// unset pointer for the segments below the first, reads levels through one routine and,
// when another routine answers -1, object files through a third.
inline TestLoader build_segment_loader(std::uint32_t code_address, std::uint32_t data_address,
                                       const std::vector<TestSegment>& segments) {
    ByteBuilder data;
    const auto place = [&data, data_address] { return data_address + static_cast<std::uint32_t>(data.bytes.size()); };
    const auto segment_variable = place();
    data.u32(0);
    const auto unset_pointer = place();
    data.u32(0).u32(0);
    const auto text = [&data, &place](const std::string& value) {
        const auto address = place();
        data.c_string(value);
        return address;
    };
    const auto message = text("LOAD SEGMENT: %d START");
    const auto level_pattern = text("%s.bsp");
    const auto object_pattern = text("%s.BOL");
    std::map<std::string, std::uint32_t> names;
    const auto name = [&names, &text](const std::string& value) {
        if (!names.contains(value)) {
            names[value] = text(value);
        }
        return names[value];
    };

    const auto count = static_cast<std::uint8_t>(segments.size());
    Assembler code(code_address);
    // The second call is never run: read as raw bytes it names a place inside the loader.
    code.call("loader").hex("c3").call("loader", 3).hex("cc cc cc cc cc cc");
    code.label("loader")
        .hex("83 ec 40") // sub esp,0x40
        .hex("a1").u32(segment_variable) // mov eax,[segment]
        .hex("50 68").u32(message) // push eax; push message
        .call("log")
        .hex("83 c4 08") // add esp,8
        .hex("a1").u32(segment_variable)
        .hex("83 f8").u8(first_test_segment) // cmp eax,first
        .hex("0f 8d").relative("levels") // jge levels
        .hex("8b 0d").u32(unset_pointer) // mov ecx,[unset pointer]
        .hex("89 01") // mov [ecx],eax
        .jump("done");
    code.label("levels")
        .hex("83 e8").u8(first_test_segment) // sub eax,first
        .hex("83 f8").u8(static_cast<std::uint8_t>(count - 1)) // cmp eax,count-1
        .hex("0f 87").relative("done") // ja done
        .hex("ff 24 85").absolute("level cases"); // jmp [eax*4+cases]
    for (std::size_t i = 0; i < segments.size(); ++i) {
        code.label("levels " + std::to_string(i))
            .call("allocate")
            .hex("85 c0 75 05") // test eax,eax; jnz past the next call
            .call("fatal");
        for (const auto& level : segments[i].levels) {
            for (auto argument = level.arguments.rbegin(); argument != level.arguments.rend(); ++argument) {
                code.hex("68").u32(static_cast<std::uint32_t>(*argument)); // push argument
            }
            code.hex("ba").u32(name(level.name)).call("read level"); // mov edx,name
        }
        code.jump("objects");
    }
    code.label("objects")
        .call("saved objects")
        .hex("83 f8 ff") // cmp eax,-1
        .hex("0f 85").relative("done") // jne done
        .hex("a1").u32(segment_variable)
        .hex("83 e8").u8(first_test_segment)
        .hex("ff 24 85").absolute("object cases");
    for (std::size_t i = 0; i < segments.size(); ++i) {
        code.label("objects " + std::to_string(i));
        for (const auto& objects : segments[i].objects) {
            // mov ecx,name; mov edx,level
            code.hex("b9").u32(name(objects.name)).hex("ba").u32(objects.level).call("read objects");
        }
        code.jump("done");
    }
    code.label("done").hex("83 c4 40 c3"); // add esp,0x40; ret
    code.label("level cases");
    for (std::size_t i = 0; i < segments.size(); ++i) {
        code.absolute("levels " + std::to_string(i));
    }
    code.label("object cases");
    for (std::size_t i = 0; i < segments.size(); ++i) {
        code.absolute("objects " + std::to_string(i));
    }
    code.label("log").hex("c3");
    code.label("allocate").hex("33 c0 c3"); // xor eax,eax; ret
    code.label("fatal").hex("c3");
    code.label("saved objects").hex("33 c0 c3");
    code.label("read level").hex("68").u32(level_pattern).hex("83 c4 04 c2 28 00"); // push pattern; add esp,4; ret 40
    code.label("read objects").hex("68").u32(object_pattern).hex("83 c4 04 c3");
    return {code.build(), data.bytes};
}
