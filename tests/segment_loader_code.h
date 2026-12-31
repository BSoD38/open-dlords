#pragma once

#include "x86_assembly.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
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

struct TestSettings {
    // Which of `test_water_textures`, when the loader sets one.
    std::optional<std::uint32_t> water;
    std::optional<float> view_distance = 65536.0F;
    std::uint32_t fog_colour = 2;
    std::uint32_t fog_opacity = 255;
    // start, end, Direct3D's start and end, and the fifth number
    std::array<float, 5> fog{4096.0F, 6552.0F, 40960.0F, 82178.0F, 1.0F};
};

struct TestPlace {
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t z = 0;
    std::uint32_t heading = 0;
};

// Where the player arrives in a segment of levels: `offset` from the origin of `level`.
struct TestArrival {
    std::array<float, 3> offset{};
    std::uint32_t level = 1;
    std::uint32_t heading = 0;
};

// What the frame routine sets while the player is on `from_level` or on a later one.
struct TestLevelSettings {
    std::uint8_t from_level = 2;
    std::vector<float> view_distances{32768.0F};
    std::optional<std::uint32_t> fog_colour = 3;
    // Each is start, end, Direct3D's start and end, and the fifth number.
    std::vector<std::array<float, 5>> fog{{1024.0F, 7370.0F, 12384.0F, 33179.0F, 1.0F}};
    // With an opacity, the colour rule and the numbers go to the fog routine. Without one, the rule is stored in its
    // global and the numbers go to the routine that takes only them.
    std::optional<std::uint32_t> fog_opacity;
};

// Whether random encounters are on, and their four parameters.
struct TestEncounters {
    bool on = false;
    std::array<std::uint32_t, 4> numbers{9000, 6000, 200000, 25000};
};

struct TestSegment {
    std::vector<TestLevelCall> levels;
    std::vector<TestObjectCall> objects;
    std::optional<TestSettings> settings = TestSettings{};
    std::optional<TestArrival> arrival;
    std::optional<TestLevelSettings> level_settings;
    // The loader first sets the values of `TestEncounters{}` for every segment.
    std::optional<TestEncounters> encounters;
};

struct TestTerrainArrivals {
    // By entry number, for segment 0.
    std::vector<std::optional<TestPlace>> entries{TestPlace{108000, 0, 149000, 768}, std::nullopt,
                                                  TestPlace{105600, 0, 121000, 295}};
    TestPlace other_segments{4096, 0, 8192, 0};
    bool called = true;
};

struct TestFog {
    // By colour rule: red, green and blue without daylight, then in full daylight.
    std::vector<std::array<std::int16_t, 6>> colours{
        {11, 15, 24, 48, 108, 120}, {11, 15, 24, 48, 108, 120}, {0, 0, 0, 0, 0, 0}, {30, 20, 10, 30, 20, 10}};
    std::array<float, 24> daylight{0.0F, 0.0F, 0.0F, 0.0F, 0.0F,  0.0F, 0.25F, 0.5F, 0.75F, 1.0F, 1.0F, 1.0F,
                                   1.0F, 1.0F, 1.0F, 1.0F, 1.0F,  1.0F, 0.75F, 0.5F, 0.25F, 0.0F, 0.0F, 0.0F};
    // What the colour routine tells the renderer it sets.
    std::uint8_t render_state = 34;
    bool rule_kept_in_a_global = true;
    bool called = true;
};

struct TestLoader {
    std::vector<std::byte> code;
    std::vector<std::byte> data;
};

constexpr std::uint32_t first_test_segment = 4;
// Offset of a level's origin inside the level data, chosen so that the origin straddles two pages.
constexpr std::uint32_t test_origin_offset = 0x2FF8;
constexpr std::array<const char*, 3> test_water_textures{"sky.bmp", "pool00.bmp", "lava00.bmp"};

inline constexpr TestEncounters test_terrain_encounters{true, {7000, 4000, 80000, 35000}};

inline TestSettings test_terrain_settings() {
    return {0, 71680.0F, 0, 255, {2560.0F, 6540.0F, 25600.0F, 65400.0F, 1.0F}};
}

inline std::vector<TestSegment> test_segments() {
    return {
        {{{"DOJO02", {150, 150, 33, 44, 0, 0, 0, -17, -22, 0}}},
         {{"DOJO02", 1}},
         TestSettings{},
         TestArrival{{-2560.5F, 512.0F, 1024.25F}, 1, 256},
         std::nullopt,
         std::nullopt},
        {{{"TOWNMAIN72", {200, 100, 142, 112, 0, 0, 0, -46, -45, 0}},
          {"INTERIOR_INN23", {50, 50, 27, 25, 0, 0, 0, -14, -8, 0}}},
         {{"TOWNMAIN72", 1}, {"INN_AT_NIGHT", 2}},
         TestSettings{1, 49152.0F, 1, 255, {1536.0F, 7192.0F, 14336.0F, 50272.0F, 1.0F}},
         TestArrival{{1500.75F, -64.5F, -700.3F}, 2, 0},
         TestLevelSettings{},
         TestEncounters{true, {3000, 2000, 50000, 12000}}},
        {},
    };
}

// Builds test code: a caller and a routine like the game's segment loader, with one case for each of `segments` from
// `first_test_segment` on. The loader logs its segment number and treats the segments below the first as terrain,
// where it stores through an unset pointer. It reads levels through one routine and, when another routine returns -1,
// object files through a third. Each kind of setting goes through its own routine. One more routine sets where the
// player arrives: by entry number in segment 0, at one position in the other terrain segments, and relative to a
// level's origin elsewhere. The last routine computes the fog colour, between the two colours of the rule according
// to the daylight of the hour, and passes it to a renderer that it reaches through a pointer that nothing has set. A
// frame routine, which the caller calls unless `frame_called` is false, asks for the level under the player, changes
// the settings according to it and calls the colour routine.
inline TestLoader build_segment_loader(std::uint32_t code_address, std::uint32_t data_address,
                                       const std::vector<TestSegment>& segments,
                                       const TestSettings& terrain = test_terrain_settings(),
                                       const TestTerrainArrivals& terrain_arrivals = {}, const TestFog& fog = {},
                                       bool frame_called = true) {
    ByteBuilder data;
    const auto place = [&data, data_address] { return data_address + static_cast<std::uint32_t>(data.bytes.size()); };
    const auto segment_variable = place();
    data.u32(0);
    const auto unset_pointer = place();
    data.u32(0).u32(0);
    const auto global = [&data, &place] {
        const auto address = place();
        data.u32(0);
        return address;
    };
    const auto entry_variable = global();
    const auto arrival_flag = global();
    // Not adjacent to the other arrival globals, as in the Steam release.
    const auto arrival_z = global();
    const auto arrival_heading = global();
    const auto arrival_x = global();
    data.u32(0);
    const auto arrival_y = global();
    const auto level_table = place();
    data.fill(4 * 16, 0);
    const auto encounters_off = global();
    const auto colour_rule = global();
    const std::array<std::uint32_t, 4> encounter_numbers{global(), global(), global(), global()};
    const auto hour = global();
    const auto renderer = global();
    const auto colour_table = place();
    for (const auto& colours : fog.colours) {
        for (const auto part : colours) {
            data.i16(part);
        }
    }
    const auto daylight_table = place();
    for (const float share : fog.daylight) {
        data.f32(share);
    }
    const auto text = [&data, &place](const std::string& value) {
        const auto address = place();
        data.c_string(value);
        return address;
    };
    const auto message = text("LOAD SEGMENT: %d START");
    // As in the Steam release, a constant lies right up against this message.
    data.pad_to((data.bytes.size() + 3) / 4 * 4).f32(104.0F);
    const auto terrain_message = text("LOAD SEGMENT: %d TERRAIN BEGIN");
    const auto level_pattern = text("%s.bsp");
    const auto object_pattern = text("%s.BOL");
    const auto water_pattern = text("waterart/%s");
    std::array<std::uint32_t, test_water_textures.size()> water_names{};
    for (std::size_t i = 0; i < water_names.size(); ++i) {
        water_names[i] = text(test_water_textures[i]);
    }
    data.pad_to((data.bytes.size() + 3) / 4 * 4);
    const auto water_table = place();
    for (const auto water_name : water_names) {
        data.u32(water_name);
    }
    data.u32(0);
    std::map<std::string, std::uint32_t> names;
    const auto name = [&names, &text](const std::string& value) {
        if (!names.contains(value)) {
            names[value] = text(value);
        }
        return names[value];
    };

    const auto count = static_cast<std::uint8_t>(segments.size());
    Assembler code(code_address);
    const auto push = [&code](float value) { code.hex("68").u32(std::bit_cast<std::uint32_t>(value)); };
    const auto set_view = [&code, &push](const TestSettings& settings) {
        if (settings.water) {
            code.hex("b9").u32(*settings.water).call("water texture"); // mov ecx,number
        }
        push(1.6F);
        code.call("zoom");
        if (settings.view_distance) {
            push(*settings.view_distance);
            code.call("view distance");
        }
    };
    const auto push_fog = [&push](const std::array<float, 5>& numbers) {
        for (auto number = numbers.rbegin(); number != numbers.rend(); ++number) {
            push(*number);
        }
    };
    const auto set_fog = [&](const TestSettings& settings) {
        push_fog(settings.fog);
        code.hex("b9").u32(settings.fog_colour); // mov ecx,colour
        if (fog.rule_kept_in_a_global) {
            code.hex("89 0d").u32(colour_rule); // mov [rule],ecx
        }
        code.hex("ba").u32(settings.fog_opacity).call("fog"); // mov edx,opacity
        if (fog.called) {
            code.call("fog colour");
        }
    };
    const auto set_encounters = [&](const TestEncounters& encounters) {
        code.hex("c7 05").u32(encounters_off).u32(encounters.on ? 0 : 1); // mov [off],number
        for (std::size_t i = 0; i < encounter_numbers.size(); ++i) {
            code.hex("c7 05").u32(encounter_numbers[i]).u32(encounters.numbers[i]);
        }
    };
    code.call("loader");
    if (frame_called) {
        code.call("frame");
    }
    // The call after the return is never run: decoded as raw bytes it targets an address inside
    // the loader.
    code.hex("c3").call("loader", 3).hex("cc cc cc cc cc cc");
    code.label("loader")
        .hex("83 ec 40") // sub esp,0x40
        .hex("a1").u32(segment_variable) // mov eax,[segment]
        .hex("50 68").u32(message) // push eax; push message
        .call("log")
        .hex("83 c4 08"); // add esp,8
    set_encounters({});
    code.hex("a1").u32(segment_variable)
        .hex("83 f8").u8(first_test_segment) // cmp eax,first
        .hex("0f 8d").relative("levels") // jge levels
        .hex("50 68").u32(terrain_message) // push eax; push message
        .call("log")
        .hex("83 c4 08");
    set_view(terrain);
    set_encounters(test_terrain_encounters);
    if (terrain_arrivals.called) {
        code.call("arrival");
    }
    code.hex("8b 0d").u32(unset_pointer) // mov ecx,[unset pointer]
        .hex("89 01"); // mov [ecx],eax
    // A float in the range of a view distance, passed to a routine that does not set the view distance.
    push(1024.0F);
    code.call("scale model");
    set_fog(terrain);
    code.jump("done");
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
        if (segments[i].settings) {
            set_view(*segments[i].settings);
        }
        for (const auto& level : segments[i].levels) {
            for (auto argument = level.arguments.rbegin(); argument != level.arguments.rend(); ++argument) {
                code.hex("68").u32(static_cast<std::uint32_t>(*argument)); // push argument
            }
            code.hex("ba").u32(name(level.name)).call("read level"); // mov edx,name
        }
        if (segments[i].settings) {
            set_fog(*segments[i].settings);
        }
        if (segments[i].encounters) {
            set_encounters(*segments[i].encounters);
        }
        code.jump("objects");
    }
    code.label("objects");
    if (terrain_arrivals.called) {
        code.call("arrival");
    }
    code.call("saved objects")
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
    // push pattern; add esp,4; mov [ebx*4+levels],esi; ret 40
    code.label("read level").hex("68").u32(level_pattern).hex("83 c4 04 89 34 9d").u32(level_table).hex("c2 28 00");
    code.label("read objects").hex("68").u32(object_pattern).hex("83 c4 04 c3");
    // push pattern; mov eax,[ecx*4+table]; add esp,4; ret
    code.label("water texture").hex("68").u32(water_pattern).hex("8b 04 8d").u32(water_table).hex("83 c4 04 c3");
    code.label("zoom").hex("c2 04 00"); // ret 4
    code.label("projection").hex("ff 74 24 04").call("zoom").hex("c2 04 00"); // push [esp+4]
    code.label("view distance").hex("ff 74 24 04").call("projection").hex("c2 04 00");
    code.label("scale model").call("log").hex("c2 04 00");
    // push dword [esp+20], five times; call; ret 20
    code.label("fog").hex("ff 74 24 14 ff 74 24 14 ff 74 24 14 ff 74 24 14 ff 74 24 14").call("fog numbers").hex("c2 14 00");
    code.label("fog numbers").hex("c2 14 00");

    const auto leave_arrival = [&code] { code.hex("5e 83 c4 0c c3"); }; // pop esi; add esp,12; ret
    const auto set_place = [&](const TestPlace& where) {
        // mov dword [global],value, four times
        code.hex("c7 05").u32(arrival_x).u32(static_cast<std::uint32_t>(where.x));
        code.hex("c7 05").u32(arrival_y).u32(static_cast<std::uint32_t>(where.y));
        code.hex("c7 05").u32(arrival_z).u32(static_cast<std::uint32_t>(where.z));
        code.hex("c7 05").u32(arrival_heading).u32(where.heading);
        leave_arrival();
    };
    const auto entry_count = static_cast<std::uint8_t>(terrain_arrivals.entries.size());
    code.label("arrival")
        .hex("a1").u32(segment_variable)
        .hex("83 ec 0c 56 33 f6") // sub esp,12; push esi; xor esi,esi
        .hex("89 35").u32(arrival_flag) // mov [flag],esi
        .hex("83 f8").u8(first_test_segment)
        .hex("0f 8d").relative("arrival levels") // jge
        .hex("85 c0 0f 85").relative("arrival elsewhere") // test eax,eax; jne
        .hex("a1").u32(entry_variable)
        .hex("83 f8").u8(static_cast<std::uint8_t>(entry_count - 1))
        .hex("0f 87").relative("arrival nowhere") // ja
        .hex("ff 24 85").absolute("arrival entries"); // jmp [eax*4+entries]
    for (std::size_t i = 0; i < terrain_arrivals.entries.size(); ++i) {
        if (const auto& entry = terrain_arrivals.entries[i]) {
            code.label("arrival entry " + std::to_string(i));
            set_place(*entry);
        }
    }
    code.label("arrival elsewhere");
    set_place(terrain_arrivals.other_segments);
    code.label("arrival levels")
        .hex("83 e8").u8(first_test_segment)
        .hex("83 f8").u8(static_cast<std::uint8_t>(count - 1))
        .hex("0f 87").relative("arrival nowhere")
        .hex("ff 24 85").absolute("arrival level cases");
    for (std::size_t i = 0; i < segments.size(); ++i) {
        if (const auto& arrival = segments[i].arrival) {
            code.label("arrival level " + std::to_string(i));
            for (std::size_t axis = 0; axis < 3; ++axis) {
                // mov dword [esp+4+4*axis],offset
                code.hex("c7 44 24").u8(static_cast<std::uint8_t>(4 + 4 * axis)).u32(std::bit_cast<std::uint32_t>(arrival->offset[axis]));
            }
            code.hex("be").u32(arrival->heading) // mov esi,heading
                .hex("8b 15").u32(level_table + 4 * arrival->level) // mov edx,[levels+4*level]
                .hex("81 c2").u32(test_origin_offset) // add edx,offset of the origin
                .jump("arrival from level");
        }
    }
    code.label("arrival from level").hex("8d 4c 24 04").call("add vector"); // lea ecx,[esp+4]
    for (const auto [slot, target] : {std::pair{4, arrival_x}, std::pair{8, arrival_y}, std::pair{12, arrival_z}}) {
        // fld dword [esp+slot]; call; mov [global],eax
        code.hex("d9 44 24").u8(static_cast<std::uint8_t>(slot)).call("to integer").hex("a3").u32(target);
    }
    code.hex("89 35").u32(arrival_heading); // mov [heading],esi
    code.label("arrival nowhere");
    leave_arrival();
    code.label("arrival entries");
    for (std::size_t i = 0; i < terrain_arrivals.entries.size(); ++i) {
        code.absolute(terrain_arrivals.entries[i] ? "arrival entry " + std::to_string(i) : "arrival nowhere");
    }
    code.label("arrival level cases");
    for (std::size_t i = 0; i < segments.size(); ++i) {
        code.absolute(segments[i].arrival ? "arrival level " + std::to_string(i) : "arrival nowhere");
    }
    // [ecx] += [edx], three floats
    code.label("add vector").hex("d9 01 d8 02 d9 19 d9 41 04 d8 42 04 d9 59 04 d9 41 08 d8 42 08 d9 59 08 c3");
    // The value on the x87 stack, truncated towards zero:
    // push ebp; mov ebp,esp; sub esp,12; fnstcw [ebp-4]; fwait; mov ax,[ebp-4]; or ah,0x0c; mov [ebp-2],ax
    // fldcw [ebp-2]; fistp qword [ebp-12]; fldcw [ebp-4]; mov eax,[ebp-12]; leave; ret
    code.label("to integer")
        .hex("55 8b ec 83 ec 0c d9 7d fc 9b 66 8b 45 fc 80 cc 0c 66 89 45 fe d9 6d fe df 7d f4 d9 6d fc 8b 45 f4 c9 c3");

    code.label("daylight").hex("8b 0d").u32(hour).hex("d9 04 8d").u32(daylight_table).hex("c3"); // fld [ecx*4+table]
    code.label("fog colour")
        .hex("a1").u32(colour_rule)
        .hex("83 f8").u8(static_cast<std::uint8_t>(fog.colours.size() - 1))
        .hex("0f 87").relative("fog colour none") // ja
        .hex("8d 34 40 c1 e6 02 81 c6").u32(colour_table) // lea esi,[eax+eax*2]; shl esi,2; add esi,table
        .call("daylight")
        .hex("33 c9"); // xor ecx,ecx
    for (std::uint8_t part = 0; part < 3; ++part) {
        code.hex("0f bf 46").u8(static_cast<std::uint8_t>(2 * part)) // movsx eax,word [esi+night]
            .hex("0f bf 56").u8(static_cast<std::uint8_t>(6 + 2 * part)) // movsx edx,word [esi+day]
            .hex("2b d0 52") // sub edx,eax; push edx
            .hex("db 04 24 d8 c9") // fild dword [esp]; fmul st,st(1)
            .hex("89 04 24 da 04 24") // mov [esp],eax; fiadd dword [esp]
            .hex("83 c4 04 51") // add esp,4; push ecx
            .call("to integer")
            .hex("59 c1 e1 08 0b c8"); // pop ecx; shl ecx,8; or ecx,eax
    }
    code.hex("dd d8").jump("fog colour set"); // fstp st(0)
    code.label("fog colour none").hex("33 c9");
    code.label("fog colour set")
        .hex("81 c9 00 00 00 ff") // or ecx,0xff000000
        .hex("8b 15").u32(renderer) // mov edx,[renderer]
        .hex("8b 42 04 8b 10") // mov eax,[edx+4]; mov edx,[eax]
        .hex("51 6a").u8(fog.render_state) // push ecx; push state
        .hex("50 ff 92 e4 00 00 00 c3"); // push eax; call [edx+0xe4]; ret

    code.label("level under the player").hex("33 c0 c3");
    code.label("frame")
        .call("log")
        .call("level under the player")
        .hex("8b 0d")
        .u32(segment_variable); // mov ecx,[segment]
    for (std::size_t i = 0; i < segments.size(); ++i) {
        const auto& settings = segments[i].level_settings;
        if (!settings) {
            continue;
        }
        const auto next = "frame past " + std::to_string(i);
        code.hex("83 f9").u8(static_cast<std::uint8_t>(first_test_segment + i)) // cmp ecx,segment
            .hex("0f 85").relative(next) // jne
            .hex("83 f8").u8(settings->from_level) // cmp eax,level
            .hex("0f 8c").relative("frame done"); // jl
        for (const float view_distance : settings->view_distances) {
            push(view_distance);
            code.call("projection");
        }
        if (settings->fog_colour && !settings->fog_opacity) {
            code.hex("c7 05").u32(colour_rule).u32(*settings->fog_colour); // mov dword [rule],colour
        }
        for (const auto& numbers : settings->fog) {
            push_fog(numbers);
            if (settings->fog_opacity) {
                // mov ecx,colour; mov edx,opacity
                code.hex("b9").u32(settings->fog_colour.value_or(0)).hex("ba").u32(*settings->fog_opacity).call("fog");
            } else {
                code.call("fog numbers");
            }
        }
        code.jump("frame done");
        code.label(next);
    }
    code.label("frame done").call("fog colour").hex("c3");
    return {code.build(), data.bytes};
}
