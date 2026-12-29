#pragma once

#include "x86_assembly.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

struct TestPropCode {
    // The sine, the cosine and the square root come from routines shaped like a C library's
    // rather than from x87 instructions.
    bool library_functions = false;
    // Kind 6's light gets the number that marks a light as special.
    bool special_light = false;
    // The routine that is passed the lights stores nothing.
    bool keeps_lights = true;
    // The code path to kind 5's light holds an instruction that the importer does not support.
    bool unknown_instruction = false;
    // Kind 6 gets one more light when a global is set that is 0 as the importer runs the code.
    bool light_behind_a_setting = false;
    // Likewise one more light painted on walls.
    bool paint_behind_a_setting = false;
    // Kind 5's light is painted on walls too. Without it the code has no routine that paints.
    bool paints_walls = true;
    // The second argument that the routine that paints is passed, and the green of the light.
    float painted_extra = 0.0F;
    float painted_green = 180.0F;
    // The routine that makes a prop notes the prop's kind by its slot.
    bool notes_kinds = true;
    // The code has the routine that sets the light factors of a prop.
    bool sets_factors = true;
    // That routine gives kind 6 its second and third factors swapped.
    bool factors_out_of_order = false;
    // The factor routine's code path for kind 6 holds an instruction that the importer does not support.
    bool unknown_factor_instruction = false;
    // The factor routine zeroes the diffuse factor of kind 2 instead of the specular one.
    bool takes_light_off = false;
    // The factor routine takes another branch where there is terrain, and tests for terrain by comparing the global
    // with 0 in memory instead of loading it.
    bool lights_outdoors = true;
    bool compares_for_terrain = false;
    // A third branch, on one more global, in which every prop has factors of its own.
    bool lights_a_third_way = false;
    // The third of the factors the code starts with.
    float usual_ambient = 0.75F;
    // The second texture of the second of the emitters that the records name.
    std::int16_t emitter_texture = 22;
};

// A routine shaped like the game's that makes a prop, with the routines it calls, its strings and
// its constants after it. `data` is the address of 0x800 zeroed bytes that the code may write.
//
// Kind 3 gets a light 96 above the prop's position, twice its height higher and 40 ahead of it,
// and with an emitter one more 12 to its side. Kind 5 gets one 24 under the bone Wick, with an
// emitter only, and paints it on the walls 40 level units around in a colour of its own. Kind 6
// gets one half-way between the bone Wick02 and the prop, 10 along X.
//
// A prop whose record names an emitter gets it where the last of its lights is, or at its own
// position, by the record of that number in a table of three emitters and a record of zeroes.
//
// Another routine, shaped like the game's that sets the light factors of an object before it is
// drawn, gives a prop of kind 4 or 6 three factors of its own for the three the code starts with,
// 1.25, 0.5 and 0.75, and sets the second to 0 for kind 2. Where there is terrain, which a global
// at `data` + 0x7E0 says, it does so for kinds 5 and 6 and for kind 3, and for kind 6 it goes on
// by a length that a routine works out. With a global at `data` + 0x7E4 set it does none of it.
// It also tests a global that changes nothing, at `data` + 0x7EC, and a setting that is 2 in the
// code and would give every prop factors of its own at 1, and for kind 4 it calls a routine that
// keeps a note at `data` + 0x7D0.
inline std::vector<std::byte> build_prop_code(std::uint32_t address, std::uint32_t data,
                                              const TestPropCode& shape = {}) {
    const std::uint32_t records = data;
    const std::uint32_t light_count = data + 0x100;
    const std::uint32_t lights = data + 0x110;
    const std::uint32_t kinds_by_slot = data + 0x400;
    const std::uint32_t outside = data + 0x7F0;
    const std::uint32_t has_terrain = data + 0x7E0;
    const std::uint32_t lights_nothing = data + 0x7E4;
    const std::uint32_t third_way = data + 0x7E8;
    const std::uint32_t unrelated = data + 0x7EC;
    const std::uint32_t note = data + 0x7D0;
    Assembler code(address);
    const auto number = [&code](float value) { code.u32(std::bit_cast<std::uint32_t>(value)); };
    const auto function = [&](const std::string& library_routine, std::string_view instruction) {
        if (shape.library_functions) {
            code.call(library_routine);
        } else {
            code.hex(instruction);
        }
    };
    // lea edx,[ebp-0x10]; lea ecx,[ebp-0x10]; call ahead
    const auto move_ahead = [&] { code.hex("8D 55 F0  8D 4D F0").call("ahead"); };
    // mov edx,colour; lea ecx,[ebp-0x10]; call light
    const auto keep_light = [&](std::uint32_t colour) { code.hex("BA").u32(colour).hex("8D 4D F0").call("light"); };
    // push blue; push green; push red; push extra; push reach; lea ecx,[ebp-0x10]; call paint
    const auto paint_light = [&](float reach, float extra, float red, float green, float blue) {
        for (const float pushed : {blue, green, red, extra, reach}) {
            code.hex("68");
            number(pushed);
        }
        code.hex("8D 4D F0").call("paint");
    };
    // mov eax,[ebp+0xC]; mov eax,[eax+4]; push eax
    const auto push_y_angle = [&] { code.hex("8B 45 0C  8B 40 04  50"); };
    // lea eax,[ebp-0x20]; push eax; lea eax,[ebp-0x10]; push eax; xor ecx,ecx; mov edx,name; call find_bone
    const auto find_bone = [&](const std::string& name) {
        code.hex("8D 45 E0  50  8D 45 F0  50  33 C9  BA").absolute(name).call("find_bone");
    };

    code.call("make").hex("C3").hex("CC CC");
    if (shape.sets_factors) {
        code.call("set_factors").hex("C3").hex("CC CC");
    }

    // push ebp; mov ebp,esp; sub esp,0x20; push esi; push edi; mov edi,edx
    code.label("make").hex("55  8B EC  83 EC 20  56  57  8B FA");
    if (shape.notes_kinds) {
        // mov [ecx*4 + kinds_by_slot],edx
        code.hex("89 14 8D").u32(kinds_by_slot);
    }
    // test eax,eax; jz over; push edi; push message; call complain; add esp,8; jmp done
    code.call("load_record").hex("85 C0  74 13  57  68").absolute("message");
    code.call("complain").hex("83 C4 08").jump("done");
    // mov esi,[edi*4 + records]
    code.hex("8B 34 BD").u32(records);

    // cmp edi,3; jne kind5
    code.hex("83 FF 03  0F 85").relative("kind5");
    // mov eax,[ebp+8]; mov ecx,[eax]; mov [ebp-0x10],ecx; mov ecx,[eax+8]; mov [ebp-8],ecx
    code.hex("8B 45 08  8B 08  89 4D F0  8B 48 08  89 4D F8");
    // fld [eax+4]; fld [squared]; the square root; faddp
    code.hex("D9 40 04  D9 05").absolute("squared");
    function("library_root", "D9 FA");
    code.hex("DE C1");
    // fld [esi+0x28]; fadd st0,st0; faddp; fstp [ebp-0xC]
    code.hex("D9 46 28  D8 C0  DE C1  D9 5D F4");
    code.hex("6A 00  68");
    number(40.0F);
    push_y_angle();
    move_ahead();
    code.hex("6A 00  68");
    number(32.0F);
    code.hex("68");
    number(1024.0F);
    keep_light(0x306090);
    // cmp word [esi+0x3C],0; jle done
    code.hex("66 83 7E 3C 00  0F 8E").relative("done");
    // mov eax,[ebp+8]; then x, y and z from there to [ebp-0x10]
    code.hex("8B 45 08  8B 08  89 4D F0  8B 48 04  89 4D F4  8B 48 08  89 4D F8");
    code.hex("68");
    number(256.0F);
    code.hex("68");
    number(12.0F);
    push_y_angle();
    move_ahead();
    code.hex("6A 00  6A 00  68");
    number(320.0F);
    keep_light(0x102030);
    code.jump("emitter");

    // cmp edi,5; jne kind6; cmp word [esi+0x3C],0; jle done
    code.label("kind5").hex("83 FF 05  0F 85").relative("kind6");
    code.hex("66 83 7E 3C 00  0F 8E").relative("done");
    if (shape.unknown_instruction) {
        code.hex("0F 0B");
    }
    find_bone("wick");
    // fld [ebp-0xC]; fsub [drop]; fstp [ebp-0xC]
    code.hex("D9 45 F4  D8 25").absolute("drop").hex("D9 5D F4");
    code.hex("6A 00  6A 00  68");
    number(640.0F);
    keep_light(0xF0A020);
    if (shape.paints_walls) {
        paint_light(40.0F, shape.painted_extra, 255.0F, shape.painted_green, 80.0F);
    }
    code.jump("emitter");

    // cmp edi,6; jne others
    code.label("kind6").hex("83 FF 06  0F 85").relative("others");
    find_bone("wick02");
    // mov eax,[ebp+8]
    code.hex("8B 45 08");
    for (std::uint8_t axis = 0; axis < 3; ++axis) {
        const auto local = static_cast<std::uint8_t>(0xF0 + 4 * axis);
        // fld [ebp-0x10+4*axis]; fadd [eax+4*axis]; fmul [half]; fstp [ebp-0x10+4*axis]
        code.hex("D9 45").u8(local).hex("D8 40").u8(static_cast<std::uint8_t>(4 * axis));
        code.hex("D8 0D").absolute("half").hex("D9 5D").u8(local);
    }
    // fld [ebp-0x10]; fadd [ten]; fstp [ebp-0x10]
    code.hex("D9 45 F0  D8 05").absolute("ten").hex("D9 5D F0");
    code.hex("6A").u8(shape.special_light ? 1 : 0).hex("6A 00  68");
    number(2048.0F);
    keep_light(0x0080FF);
    if (shape.light_behind_a_setting) {
        // cmp dword [outside+8],0; je emitter
        code.hex("83 3D").u32(outside + 8).hex("00  0F 84").relative("emitter");
        code.hex("6A 00  6A 00  68");
        number(512.0F);
        keep_light(0x404040);
    }
    if (shape.paint_behind_a_setting) {
        code.hex("83 3D").u32(outside + 8).hex("00  0F 84").relative("emitter");
        paint_light(128.0F, 0.0F, 64.0F, 64.0F, 64.0F);
    }
    code.jump("emitter");

    // mov eax,[ebp+8]; then x, y and z from there to [ebp-0x10]
    code.label("others").hex("8B 45 08  8B 08  89 4D F0  8B 48 04  89 4D F4  8B 48 08  89 4D F8");
    // movsx eax,word [esi+0x3C]; test eax,eax; jle done; lea eax,[eax+eax*2]; shl eax,2
    code.label("emitter").hex("0F BF 46 3C  85 C0  0F 8E").relative("done").hex("8D 04 40  C1 E0 02");
    // mov dword [ebp-0x20],0; mov dword [ebp-0x1C],1.0; mov dword [ebp-0x18],0
    code.hex("C7 45 E0").u32(0).hex("C7 45 E4");
    number(1.0F);
    code.hex("C7 45 E8").u32(0);
    // push 1; push dword [eax+setups+2]
    code.hex("6A 01  FF B0").absolute("setups", 2);
    // movsx ecx,word [eax+setups+n]; push ecx: the third texture, the second and the first
    for (const std::uint32_t field : {10U, 8U, 6U}) {
        code.hex("0F BF 88").absolute("setups", field).hex("51");
    }
    // lea edx,[ebp-0x20]; push edx; lea edx,[ebp-0x10]; movsx ecx,word [eax+setups]; call make_emitter
    code.hex("8D 55 E0  52  8D 55 F0  0F BF 88").absolute("setups").call("make_emitter");

    // pop edi; pop esi; mov esp,ebp; pop ebp; ret 0xC
    code.label("done").hex("5F  5E  8B E5  5D  C2 0C 00").hex("CC CC");

    // Each makes an indirect call through memory, which static analysis cannot follow.
    code.label("load_record").hex("FF 15").u32(outside).hex("C3");
    code.label("complain").hex("FF 15").u32(outside).hex("C3");
    code.label("find_bone").hex("FF 15").u32(outside).hex("C2 08 00");
    code.label("make_emitter").hex("FF 15").u32(outside).hex("C2 18 00");

    code.label("light");
    if (shape.keeps_lights) {
        // push ecx; push edx; mov eax,[light_count]; imul eax,eax,0x1C; add eax,lights
        code.hex("51  52  A1").u32(light_count).hex("6B C0 1C  05").u32(lights);
        // the position, then the range from [esp+0xC]
        code.hex("8B 11  89 10  8B 51 04  89 50 04  8B 51 08  89 50 08  8B 54 24 0C  89 50 0C");
        // each byte of the colour: movzx edx,byte [esp+n]; mov [esp+4],edx; fild [esp+4]; fstp [eax+m]
        code.hex("0F B6 54 24 02  89 54 24 04  DB 44 24 04  D9 58 10");
        code.hex("0F B6 54 24 01  89 54 24 04  DB 44 24 04  D9 58 14");
        code.hex("0F B6 14 24  89 54 24 04  DB 44 24 04  D9 58 18");
        // inc [light_count]; add esp,8
        code.hex("FF 05").u32(light_count).hex("83 C4 08");
    }
    code.hex("C2 0C 00");

    if (shape.paints_walls) {
        // sub esp,0x14; the five numbers from [esp+0x18] on to [esp] on; mov ecx,esp; call walk
        code.label("paint").hex("83 EC 14  8B 44 24 18  89 04 24");
        for (std::uint8_t at = 4; at < 0x14; at = static_cast<std::uint8_t>(at + 4)) {
            code.hex("8B 44 24").u8(static_cast<std::uint8_t>(0x18 + at)).hex("89 44 24").u8(at);
        }
        code.hex("8B CC").call("walk");
        // add esp,0x14; ret 0x14
        code.hex("83 C4 14  C2 14 00");
        code.label("walk").hex("FF 15").u32(outside).hex("C3");
    }

    if (shape.sets_factors) {
        // mov ecx,[esi+field]; mov [to],ecx
        const auto copy = [&](std::uint8_t field, const std::string& to) {
            code.hex("8B 4E").u8(field).hex("89 0D").absolute(to);
        };
        // push esi; mov esi,ecx; call choose; mov dword [outside+0xC],0
        code.label("set_factors").hex("56  8B F1").call("choose").hex("C7 05").u32(outside + 0xC).u32(0);
        // cmp dword [lights_nothing],0; jne factors_set
        code.hex("83 3D").u32(lights_nothing).hex("00  0F 85").relative("factors_set");
        // cmp dword [unrelated],0; jne to the next instruction
        code.hex("83 3D").u32(unrelated).hex("00  75 00");
        // cmp dword [setting],1; je own_for_all
        code.hex("83 3D").absolute("setting").hex("01  0F 84").relative("own_for_all");
        if (shape.lights_outdoors && shape.compares_for_terrain) {
            // cmp dword [has_terrain],0; jne outdoors
            code.hex("83 3D").u32(has_terrain).hex("00  0F 85").relative("outdoors");
        } else if (shape.lights_outdoors) {
            // mov eax,[has_terrain]; test eax,eax; jnz outdoors
            code.hex("A1").u32(has_terrain).hex("85 C0  0F 85").relative("outdoors");
        }
        if (shape.lights_a_third_way) {
            // cmp dword [third_way],0; jne own
            code.hex("83 3D").u32(third_way).hex("00  0F 85").relative("own");
        }
        // mov eax,[esi+0x30]; test eax,0x08000000; jz factors_set
        code.hex("8B 46 30  A9 00 00 00 08  0F 84").relative("factors_set");
        // and eax,0xFFFF; mov eax,[eax*4 + kinds_by_slot]
        code.hex("25 FF FF 00 00  8B 04 85").u32(kinds_by_slot);
        // cmp eax,4; je own; cmp eax,6; je own_of_6; cmp eax,2; jne factors_set
        code.hex("83 F8 04  0F 84").relative("own");
        code.hex("83 F8 06  0F 84").relative("own_of_6");
        code.hex("83 F8 02  0F 85").relative("factors_set");
        // mov dword [the factor],0
        code.hex("C7 05").absolute(shape.takes_light_off ? "lit" : "highlight").u32(0).jump("factors_set");
        code.label("own").call("keep_note");
        code.label("own_for_all");
        copy(0x40, "lit");
        copy(0x44, "highlight");
        copy(0x48, "ambient");
        code.jump("factors_set");
        // mov dword [note],7; ret
        code.label("keep_note").hex("C7 05").u32(note).u32(7).hex("C3");
        code.label("own_of_6");
        if (shape.unknown_factor_instruction) {
            code.hex("0F 0B");
        }
        copy(0x40, "lit");
        copy(shape.factors_out_of_order ? 0x48 : 0x44, "highlight");
        copy(shape.factors_out_of_order ? 0x44 : 0x48, "ambient");
        code.jump("factors_set");
        if (shape.lights_outdoors) {
            // mov eax,[esi+0x30]; test eax,0x08000000; jz factors_set
            code.label("outdoors").hex("8B 46 30  A9 00 00 00 08  0F 84").relative("factors_set");
            // and eax,0xFFFF; mov eax,[eax*4 + kinds_by_slot]
            code.hex("25 FF FF 00 00  8B 04 85").u32(kinds_by_slot);
            // cmp eax,3; je outdoors_plain; cmp eax,5; je outdoors_own; cmp eax,6; jne factors_set
            code.hex("83 F8 03  0F 84").relative("outdoors_plain");
            code.hex("83 F8 05  0F 84").relative("outdoors_own");
            code.hex("83 F8 06  0F 85").relative("factors_set");
            code.label("outdoors_own");
            copy(0x40, "lit");
            copy(0x44, "highlight");
            copy(0x48, "ambient");
            // cmp eax,6; jne factors_set
            code.hex("83 F8 06  0F 85").relative("factors_set");
            // fld [esi+0x10]; fcomp [nothing]; fnstsw ax; test ah,0x41; jnz factors_set
            code.hex("D9 46 10  D8 1D").absolute("nothing").hex("DF E0  F6 C4 41  0F 85").relative("factors_set");
            // lea ecx,[esi+8]; call length; fmul [half]; fstp st0
            code.hex("8D 4E 08").call("length").hex("D8 0D").absolute("half").hex("DD D8").jump("factors_set");
            // mov dword [highlight],0
            code.label("outdoors_plain").hex("C7 05").absolute("highlight").u32(0).jump("factors_set");
            // fld [ecx]; fmul [ecx]; fld [ecx+4]; fmul [ecx+4]; faddp; the root of it; ret
            code.label("length").hex("D9 01  D8 09  D9 41 04  D8 49 04  DE C1");
            function("library_root", "D9 FA");
            code.hex("C3");
        }
        // pop esi; ret
        code.label("factors_set").hex("5E  C3");
        code.label("choose").hex("FF 15").u32(outside).hex("C3");
    }

    // fld [esp+4]; fadd [esp+0xC]; fmul [to_radians]; fld st0
    code.label("ahead").hex("D9 44 24 04  D8 44 24 0C  D8 0D").absolute("to_radians").hex("D9 C0");
    function("library_sine", "D9 FE");
    // fmul [esp+8]; fadd [ecx]; fstp [edx]
    code.hex("D8 4C 24 08  D8 01  D9 1A");
    function("library_cosine", "D9 FF");
    // fmul [esp+8]; fadd [ecx+8]; fstp [edx+8]; mov eax,[ecx+4]; mov [edx+4],eax; ret 0xC
    code.hex("D8 4C 24 08  D8 41 08  D9 5A 08  8B 41 04  89 42 04  C2 0C 00");

    if (shape.library_functions) {
        const auto library = [&](const std::string& name, std::string_view instruction) {
            // cmp dword [outside+4],0; jz plain; jmp eax; plain: call the instruction's routine; ret
            code.label(name).hex("83 3D").u32(outside + 4).hex("00  74 02  FF E0");
            code.call(name + " alone").hex("C3");
            code.label(name + " alone").hex(instruction).hex("C3");
        };
        library("library_sine", "D9 FE");
        library("library_cosine", "D9 FF");
        library("library_root", "D9 FA");
    }

    const auto text = [&code](const std::string& name, std::string_view characters) {
        code.u8(0).label(name);
        for (const char c : characters) {
            code.u8(static_cast<std::uint8_t>(c));
        }
        code.u8(0);
    };
    text("message", "DEEP6: Error Loading PROP RECNO# %d");
    text("wick", "Wick");
    text("wick02", "Wick02");
    code.label("squared");
    number(9216.0F);
    code.label("drop");
    number(24.0F);
    code.label("half");
    number(0.5F);
    code.label("nothing");
    number(0.0F);
    code.label("setting");
    code.u32(2);
    code.label("ten");
    number(10.0F);
    code.label("to_radians");
    number(2.0F * std::numbers::pi_v<float> / 1024.0F);
    code.label("lit");
    number(1.25F);
    code.label("highlight");
    number(0.5F);
    code.label("ambient");
    number(shape.usual_ambient);
    const auto word = [&code](int value) {
        code.u8(static_cast<std::uint8_t>(value & 0xFF)).u8(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    };
    const auto setup = [&](int kind, float scale, const std::array<int, 3>& textures) {
        word(kind);
        number(scale);
        for (const int texture : textures) {
            word(texture);
        }
    };
    code.label("setups");
    setup(0, 1.0F, {-1, -1, -1});
    setup(7, 1.0F, {20, -1, -1});
    setup(9, 2.5F, {21, shape.emitter_texture, -1});
    setup(0, 0.75F, {-1, -1, 5});
    setup(0, 0.0F, {0, 0, 0});
    return code.build();
}
