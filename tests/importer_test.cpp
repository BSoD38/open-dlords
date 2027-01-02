#include "action_code.h"
#include "animation_sound_code.h"
#include "attachment_code.h"
#include "body_code.h"
#include "byte_builder.h"
#include "item_model_code.h"
#include "model_code.h"
#include "pe_builder.h"
#include "prop_light_code.h"
#include "segment_loader_code.h"
#include "effect_code.h"
#include "encounter_code.h"
#include "font_code.h"
#include "icon_code.h"
#include "character_rules_data.h"
#include "scene_rules_data.h"
#include "spell_data.h"
#include "sky_model_code.h"
#include "sprite_kind_code.h"
#include "temporary_directory.h"
#include "texture_name_code.h"

#include "engine/data/action_table.h"
#include "engine/data/animation_sound_table.h"
#include "engine/data/attachment_table.h"
#include "engine/data/body_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/data/segment_table.h"
#include "engine/data/settings.h"
#include "engine/data/effect_table.h"
#include "engine/data/sky_model_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/texture_rules.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"
#include "engine/importer/attachment_extraction.h"
#include "engine/importer/body_extraction.h"
#include "engine/importer/body_texture_extraction.h"
#include "engine/importer/import.h"
#include "engine/importer/item_decoding.h"
#include "engine/importer/item_extraction.h"
#include "engine/importer/model_extraction.h"
#include "engine/importer/pe_image.h"
#include "engine/importer/prop_light_extraction.h"
#include "engine/importer/effect_extraction.h"
#include "engine/importer/encounter_extraction.h"
#include "engine/importer/font_extraction.h"
#include "engine/importer/icon_extraction.h"
#include "engine/importer/character_rules_extraction.h"
#include "engine/importer/scene_rules_extraction.h"
#include "engine/importer/spell_extraction.h"
#include "engine/importer/action_extraction.h"
#include "engine/importer/animation_sound_extraction.h"
#include "engine/importer/sky_model_extraction.h"
#include "engine/importer/sprite_extraction.h"
#include "engine/importer/texture_extraction.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <filesystem>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl::importer;
using odl::data::ActionTable;
using odl::data::AnimationSoundTable;
using odl::data::AttachmentTable;
using odl::data::BodyType;
using odl::data::BodyTable;
using odl::data::BodyTextureTable;
using odl::data::FontTable;
using odl::data::ItemModel;
using odl::data::ItemModelTable;
using odl::data::ItemTable;
using odl::data::LightFactors;
using odl::data::Look;
using odl::data::Model;
using odl::data::ModelTable;
using odl::data::PropAnchor;
using odl::data::PropEmitterSetup;
using odl::data::PropLight;
using odl::data::PropLightTable;
using odl::data::SegmentTable;
using odl::data::SkyModelTable;
using odl::data::SpriteKind;
using odl::data::SpriteKindTable;
using odl::data::TextureRules;
using odl::data::TextureTraits;
using odl::formats::ByteReader;
using odl::formats::FormatError;

namespace {

constexpr std::uint32_t image_base = 0x400000;
constexpr std::uint32_t code_address = 0x401000;
constexpr std::uint32_t data_address = 0x402000;
constexpr std::uint32_t constants_address = 0x402100;
constexpr std::uint64_t step_limit = 10'000;

std::vector<std::byte> from_hex(std::string_view text) {
    std::vector<std::byte> bytes;
    for (std::size_t i = 0; i + 1 < text.size(); i += 3) {
        bytes.push_back(static_cast<std::byte>(std::stoi(std::string(text.substr(i, 2)), nullptr, 16)));
    }
    return bytes;
}

// Code at 0x401000 and a zeroed data section at 0x402000 with `constants` at 0x402100.
PeImage image_with(std::string_view code_hex, const std::vector<std::byte>& constants = {}) {
    std::vector<std::byte> data(constants_address - data_address);
    data.insert(data.end(), constants.begin(), constants.end());
    return PeImage::parse(build_pe(image_base, {{".text", 0x1000, 0x1000, from_hex(code_hex), true},
                                                {".data", 0x2000, 0x1000, data, false}}));
}

std::uint32_t u32_at(const X86Machine& machine, std::uint32_t address) {
    const auto bytes = machine.read(address, 4);
    return ByteReader(bytes).read<std::uint32_t>();
}

float float_at(const X86Machine& machine, std::uint32_t address) {
    return std::bit_cast<float>(u32_at(machine, address));
}

double double_at(const X86Machine& machine, std::uint32_t address) {
    return std::bit_cast<double>(std::uint64_t{u32_at(machine, address)} |
                                 std::uint64_t{u32_at(machine, address + 4)} << 32);
}

} // namespace

TEST_CASE("PeImage") {
    SUBCASE("maps sections to addresses and zero-fills what the file does not back") {
        const auto image = PeImage::parse(build_pe(image_base, {{".text", 0x1000, 0x10, from_hex("90 C3"), true},
                                                                {".data", 0x2000, 0x100, from_hex("AA BB"), false}}));
        REQUIRE(image.sections().size() == 2);
        CHECK(image.sections()[0].name == ".text");
        CHECK(image.sections()[0].executable);
        CHECK(image.sections()[1].address == data_address);
        CHECK(!image.sections()[1].executable);
        CHECK(image.byte_at(code_address + 1) == 0xC3);
        CHECK(image.byte_at(data_address + 1) == 0xBB);
        CHECK(image.byte_at(data_address + 0xFF) == 0);
        CHECK(image.section_at(data_address + 0x100) == nullptr);
        CHECK_THROWS_AS(image.byte_at(image_base), FormatError);
    }
    SUBCASE("rejects files that are not 32-bit PE images") {
        CHECK_THROWS_AS(PeImage::parse(from_hex("7F 45 4C 46")), FormatError);
        auto file = build_pe(image_base, {{".text", 0x1000, 0x10, from_hex("C3"), true}});
        file[0x44] = std::byte{0x64};
        file[0x45] = std::byte{0x86};
        CHECK_THROWS_AS(PeImage::parse(file), FormatError);
        auto truncated = build_pe(image_base, {{".text", 0x1000, 0x10, from_hex("C3"), true}});
        truncated.pop_back();
        CHECK_THROWS_AS(PeImage::parse(truncated), FormatError);
    }
}

TEST_CASE("X86Machine") {
    SUBCASE("a value may cross pages, and none may run past the end of a section") {
        constexpr std::uint32_t second_page = data_address + 0x1000;
        constexpr std::uint32_t end = second_page + 0xFFE;
        const auto image = PeImage::parse(build_pe(image_base, {{".text", 0x1000, 0x1000, from_hex("C3"), true},
                                                                {".data", 0x2000, 0x1FFE, from_hex("AA BB CC"), false}}));
        X86Machine machine(image);
        CHECK(machine.read_u32(data_address) == 0x00CCBBAA);
        CHECK(machine.read_u32(second_page - 2) == 0);
        machine.write_u32(second_page - 2, 0x12345678);
        CHECK(machine.read_u32(second_page - 2) == 0x12345678);
        CHECK(machine.read_u32(second_page) == 0x1234);
        CHECK(machine.read_u32(data_address) == 0x00CCBBAA);

        const X86Machine untouched(image);
        try {
            untouched.read_u32(end - 2);
            FAIL("read past the end of the section");
        } catch (const odl::importer::X86MissingMemory& missing) {
            CHECK(missing.address == end);
        }
        CHECK_THROWS_AS(machine.write_u32(end - 2, 1), FormatError);
        CHECK_THROWS_AS(machine.write_u32(end, 1), FormatError);
    }
    SUBCASE("moves, arithmetic and a counted loop") {
        // mov ecx,5; xor eax,eax; again: add eax,ecx; sub ecx,1; jnz again; mov [0x402000],eax
        // mov word [0x402004],0x1234; mov bl,[0x402004]; movzx edx,bl; or dh,0x80; mov [0x402008],edx; ret
        const auto image = image_with("b9 05 00 00 00 31 c0 01 c8 83 e9 01 75 f9 a3 00 20 40 00 66 c7 05 04 20 40 00 34 12 "
                                      "8a 1d 04 20 40 00 0f b6 d3 80 ce 80 89 15 08 20 40 00 c3");
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        CHECK(u32_at(machine, 0x402000) == 15);
        CHECK(u32_at(machine, 0x402004) == 0x1234);
        CHECK(u32_at(machine, 0x402008) == 0x8034);
    }
    SUBCASE("INC and DEC leave the carry flag as it was") {
        // mov eax,0xffffffff; add eax,1; inc eax; adc eax,0; mov [0x402000],eax
        // mov ecx,1; dec ecx; jnz not_zero; mov dword [0x402004],1
        // not_zero: dec cx; mov [0x402008],ecx; inc byte [0x40200c]; inc byte [0x40200c]
        // dec dword [0x402010]; inc dword [0x402014]; ret
        const auto image = image_with("b8 ff ff ff ff 83 c0 01 40 83 d0 00 a3 00 20 40 00 "
                                      "b9 01 00 00 00 49 75 0a c7 05 04 20 40 00 01 00 00 00 "
                                      "66 49 89 0d 08 20 40 00 fe 05 0c 20 40 00 fe 05 0c 20 40 00 "
                                      "ff 0d 10 20 40 00 ff 05 14 20 40 00 c3");
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        CHECK(u32_at(machine, 0x402000) == 2);
        CHECK(u32_at(machine, 0x402004) == 1);
        CHECK(u32_at(machine, 0x402008) == 0xFFFF);
        CHECK(u32_at(machine, 0x40200C) == 2);
        CHECK(u32_at(machine, 0x402010) == 0xFFFFFFFF);
        CHECK(u32_at(machine, 0x402014) == 1);
    }
    SUBCASE("multiplies into EDX:EAX, and a register by a memory operand") {
        // mov eax,0x10000; mov ecx,0x10000; mul ecx; mov [0x402000],eax; mov [0x402004],edx
        // mov eax,-3; mov ecx,5; imul ecx; mov [0x402008],eax; mov [0x40200c],edx
        // mov dword [0x402010],6; mov eax,7; imul eax,[0x402010]; mov [0x402014],eax; ret
        const auto image = image_with("b8 00 00 01 00 b9 00 00 01 00 f7 e1 a3 00 20 40 00 89 15 04 20 40 00 "
                                      "b8 fd ff ff ff b9 05 00 00 00 f7 e9 a3 08 20 40 00 89 15 0c 20 40 00 "
                                      "c7 05 10 20 40 00 06 00 00 00 b8 07 00 00 00 0f af 05 10 20 40 00 "
                                      "a3 14 20 40 00 c3");
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        CHECK(u32_at(machine, 0x402000) == 0);
        CHECK(u32_at(machine, 0x402004) == 1);
        CHECK(u32_at(machine, 0x402008) == 0xFFFFFFF1);
        CHECK(u32_at(machine, 0x40200C) == 0xFFFFFFFF);
        CHECK(u32_at(machine, 0x402014) == 42);
    }
    SUBCASE("sets a byte by a condition") {
        // mov eax,-1; cmp ecx,ecx; sete al; mov [0x402000],eax; setb byte [0x402004]; setae ah; mov [0x402008],eax; ret
        const auto image = image_with("b8 ff ff ff ff 39 c9 0f 94 c0 a3 00 20 40 00 0f 92 05 04 20 40 00 "
                                      "0f 93 c4 a3 08 20 40 00 c3");
        X86Machine machine(image);
        machine.write_u32(0x402004, 0x55555555);
        machine.call(code_address, step_limit);
        CHECK(u32_at(machine, 0x402000) == 0xFFFFFF01);
        CHECK(u32_at(machine, 0x402004) == 0x55555500);
        CHECK(u32_at(machine, 0x402008) == 0xFFFF0101);
    }
    SUBCASE("takes square roots, sines and cosines, and stores doubles and integers") {
        // fld dword [0x402100]; fsqrt; fst qword [0x402000]; fistp dword [0x402008]
        // fldz; fcos; fchs; fabs; fstp qword [0x402010]; fldz; fsin; fstp dword [0x402018]
        // fld1; fldz; fucom st1; fnstsw ax; mov [0x40201c],eax; fucomp st1; fstp st0; ret
        const auto image = image_with("d9 05 00 21 40 00 d9 fa dd 15 00 20 40 00 db 1d 08 20 40 00 "
                                      "d9 ee d9 ff d9 e0 d9 e1 dd 1d 10 20 40 00 d9 ee d9 fe d9 1d 18 20 40 00 "
                                      "d9 e8 d9 ee dd e1 df e0 a3 1c 20 40 00 dd e9 dd d8 c3",
                                      from_hex("00 00 10 41"));
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        CHECK(double_at(machine, 0x402000) == 3.0);
        CHECK(u32_at(machine, 0x402008) == 3);
        CHECK(double_at(machine, 0x402010) == 1.0);
        CHECK(float_at(machine, 0x402018) == 0.0F);
        CHECK((u32_at(machine, 0x40201C) & 0x4500) == 0x0100);
        CHECK(machine.float_depth() == 0);
    }
    SUBCASE("calls with stack arguments") {
        // push 7; push 3; mov ecx,2; call f; ret
        // f: mov eax,[esp+4]; imul eax,ecx,16; add eax,[esp+8]; lea eax,[eax+eax*2+1]; ret 8
        const auto image = image_with("6a 07 6a 03 b9 02 00 00 00 e8 01 00 00 00 c3 8b 44 24 04 6b c1 10 03 44 24 08 8d 44 40 01 c2 08 00");
        X86Machine machine(image);
        const auto stack = machine.reg(X86Machine::ESP);
        machine.call(code_address, step_limit);
        CHECK(machine.reg(X86Machine::EAX) == 118);
        CHECK(machine.reg(X86Machine::ESP) == stack);
    }
    SUBCASE("string instructions, and fills are recorded") {
        // mov edi,0x402010; mov ecx,4; xor eax,eax; rep stosd
        // mov edi,0x402100; or ecx,-1; repne scasb; not ecx; sub edi,ecx; mov esi,edi; mov edi,0x402020
        // mov edx,ecx; shr ecx,2; rep movsd; mov ecx,edx; and ecx,3; rep movsb; ret
        const auto image = image_with("bf 10 20 40 00 b9 04 00 00 00 31 c0 f3 ab bf 00 21 40 00 83 c9 ff f2 ae f7 d1 29 cf 89 fe "
                                      "bf 20 20 40 00 89 ca c1 e9 02 f3 a5 89 d1 83 e1 03 f3 a4 c3",
                                      ByteBuilder().c_string("Sword").bytes);
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        REQUIRE(machine.fills().size() == 1);
        CHECK(machine.fills()[0].address == 0x402010);
        CHECK(machine.fills()[0].size == 16);
        CHECK(machine.fills()[0].value == 0);
        CHECK(odl::formats::c_string(machine.read(0x402020, 8)) == "Sword");
    }
    SUBCASE("floating point") {
        // fld dword [0x402100]; fmul dword [0x402104]; fstp dword [0x402000]
        // push 4; fld dword [0x402100]; fidiv dword [esp]; fstp dword [0x402004]
        // fld dword [0x402100]; fmul qword [0x402108]; fstp dword [0x402008]
        // fldz; fstp dword [0x40200c]; add esp,4; ret
        const auto image = image_with("d9 05 00 21 40 00 d8 0d 04 21 40 00 d9 1d 00 20 40 00 6a 04 d9 05 00 21 40 00 da 34 24 "
                                      "d9 1d 04 20 40 00 d9 05 00 21 40 00 dc 0d 08 21 40 00 d9 1d 08 20 40 00 d9 ee "
                                      "d9 1d 0c 20 40 00 83 c4 04 c3",
                                      ByteBuilder().u32(0x3FC00000).u32(0x3F000000).u32(0).u32(0x40080000).bytes);
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        CHECK(float_at(machine, 0x402000) == 0.75f);
        CHECK(float_at(machine, 0x402004) == 0.375f);
        CHECK(float_at(machine, 0x402008) == 4.5f);
        CHECK(float_at(machine, 0x40200C) == 0.0f);
    }
    SUBCASE("signed conditions, sign extension and shifts") {
        // mov ecx,1; test ecx,ecx; jge ok; or eax,-1; ret
        // ok: movsx eax,word [ecx*2+0x402100]; mov edx,eax; neg edx; mov [0x402000],edx
        // sar eax,1; cdq; cmp edx,-1; jz done; mov eax,0; done: ret
        const auto image = image_with("b9 01 00 00 00 85 c9 7d 04 83 c8 ff c3 0f bf 04 4d 00 21 40 00 89 c2 f7 da "
                                      "89 15 00 20 40 00 d1 f8 99 83 fa ff 74 05 b8 00 00 00 00 c3",
                                      ByteBuilder().u16(5).u16(0xFFFE).bytes);
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        CHECK(u32_at(machine, 0x402000) == 2);
        CHECK(machine.reg(X86Machine::EAX) == 0xFFFFFFFF);
        CHECK(machine.reg(X86Machine::EDX) == 0xFFFFFFFF);
    }
    SUBCASE("jump tables, pushes from memory and more floating point") {
        // mov eax,1; jmp [eax*4+0x402110]; ret
        // push dword [0x402100]; pop eax; mov [0x402000],eax; fild dword [0x402100]; fst dword [0x402004]
        // fld1; fmul st,st(1); fld qword [0x402108]; fstp dword [0x402008]; fstp dword [0x40200c]
        // fstp dword [0x402010]; ret
        const auto image = image_with("b8 01 00 00 00 ff 24 85 10 21 40 00 c3 ff 35 00 21 40 00 58 a3 00 20 40 00 "
                                      "db 05 00 21 40 00 d9 15 04 20 40 00 d9 e8 d8 c9 dd 05 08 21 40 00 d9 1d 08 20 40 00 "
                                      "d9 1d 0c 20 40 00 d9 1d 10 20 40 00 c3",
                                      ByteBuilder().u32(6).u32(0).u32(0).u32(0x40040000).u32(0x40100C).u32(0x40100D).bytes);
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        CHECK(u32_at(machine, 0x402000) == 6);
        CHECK(float_at(machine, 0x402004) == 6.0f);
        CHECK(float_at(machine, 0x402008) == 2.5f);
        CHECK(float_at(machine, 0x40200C) == 6.0f);
        CHECK(float_at(machine, 0x402010) == 6.0f);
    }
    SUBCASE("calls can be replaced") {
        // push 7; mov ecx,3; call f; mov [0x402000],eax; ret; int3
        // f: mov dword [0x402004],1; ret 4
        const auto image = image_with("6a 07 b9 03 00 00 00 e8 07 00 00 00 a3 00 20 40 00 c3 cc "
                                      "c7 05 04 20 40 00 01 00 00 00 c2 04 00");
        X86Machine machine(image);
        const auto stack = machine.reg(X86Machine::ESP);
        std::vector<std::uint32_t> seen;
        machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
            const auto top = m.reg(X86Machine::ESP);
            seen = {target, m.reg(X86Machine::ECX), m.read_u32(top)};
            m.set_reg(X86Machine::ESP, top + x86_read_routine(image, target).stack_release);
            m.set_reg(X86Machine::EAX, 99);
            return true;
        });
        machine.call(code_address, step_limit);
        CHECK(seen == std::vector<std::uint32_t>{0x401013, 3, 7});
        CHECK(u32_at(machine, 0x402000) == 99);
        CHECK(u32_at(machine, 0x402004) == 0);
        CHECK(machine.reg(X86Machine::ESP) == stack);
    }
    SUBCASE("a hook can let a call go ahead, also an indirect one through a register or through memory") {
        // mov eax,f; call eax; mov edx,[0x402100]; call [edx+4]; ret
        // f, at 0x401020: mov dword [0x402000],1; ret
        // g: mov dword [0x402004],2; ret
        const std::string_view code = "b8 20 10 40 00 ff d0 8b 15 00 21 40 00 ff 52 04 c3 "
                                      "cc cc cc cc cc cc cc cc cc cc cc cc cc cc cc "
                                      "c7 05 00 20 40 00 01 00 00 00 c3 c7 05 04 20 40 00 02 00 00 00 c3";
        const auto image = image_with(code, ByteBuilder().u32(0x402104).u32(0).u32(0x40102B).bytes);
        X86Machine plain(image);
        plain.call(code_address, step_limit);
        CHECK(u32_at(plain, 0x402000) == 1);
        CHECK(u32_at(plain, 0x402004) == 2);

        X86Machine machine(image);
        const auto stack = machine.reg(X86Machine::ESP);
        std::vector<std::uint32_t> seen;
        machine.replace_calls([&](X86Machine&, std::uint32_t target) {
            seen.push_back(target);
            return target == 0x40102B;
        });
        machine.call(code_address, step_limit);
        CHECK(seen == std::vector<std::uint32_t>{0x401020, 0x40102B});
        CHECK(u32_at(machine, 0x402000) == 1);
        CHECK(u32_at(machine, 0x402004) == 0);
        CHECK(machine.reg(X86Machine::ESP) == stack);
    }
    SUBCASE("a hook can end the run and tell the call site") {
        // call f; mov dword [0x402000],1; call f; mov dword [0x402004],2; ret; f: ret
        const auto image = image_with("e8 1a 00 00 00 c7 05 00 20 40 00 01 00 00 00 e8 0b 00 00 00 "
                                      "c7 05 04 20 40 00 02 00 00 00 c3 c3");
        X86Machine machine(image);
        std::vector<std::uint32_t> made_at;
        machine.replace_calls([&](X86Machine& m, std::uint32_t) {
            made_at.push_back(m.instruction());
            if (made_at.size() == 2) {
                m.stop();
            }
            return true;
        });
        machine.call(code_address, step_limit);
        CHECK(made_at == std::vector<std::uint32_t>{0x401000, 0x40100F});
        CHECK(u32_at(machine, 0x402000) == 1);
        CHECK(u32_at(machine, 0x402004) == 0);
    }
    SUBCASE("floating-point comparisons set the condition codes the game's jumps test") {
        // The value at 0x402100, clamped to 0..255:
        // fld dword [0x402100]; fcom dword [0x402104]; fnstsw ax; test ah,1; je not_below; fstp st(0); fldz
        // jmp kept; not_below: fcom qword [0x402108]; fnstsw ax; test ah,0x41; jne kept; fstp st(0)
        // fld dword [0x402110]; kept: fstp dword [0x402000]
        // 2 where 1 is less than the value, else 1:
        // fld dword [0x402100]; fld1; fcomp st(1); fnstsw ax; fstp st(0); mov dword [0x402004],1; test ah,5
        // jp done; mov dword [0x402004],2
        // What comparing 0 with the value leaves in the status word:
        // done: fld dword [0x402100]; fldz; fcompp; fnstsw ax; mov [0x402008],eax; ret
        const auto image = image_with(
            "d9 05 00 21 40 00 d8 15 04 21 40 00 df e0 f6 c4 01 74 06 dd d8 d9 ee eb 15 dc 15 08 21 40 00 df e0 f6 c4 41 "
            "75 08 dd d8 d9 05 10 21 40 00 d9 1d 00 20 40 00 d9 05 00 21 40 00 d9 e8 d8 d9 df e0 dd d8 c7 05 04 20 40 00 "
            "01 00 00 00 f6 c4 05 7a 0a c7 05 04 20 40 00 02 00 00 00 d9 05 00 21 40 00 d9 ee de d9 df e0 a3 08 20 40 00 "
            "c3",
            ByteBuilder().f32(0.0F).f32(0.0F).u32(0).u32(0x406FE000).f32(255.0F).bytes);
        X86Machine machine(image);
        const auto run_with = [&](float number) {
            machine.write_u32(0x402100, std::bit_cast<std::uint32_t>(number));
            machine.call(code_address, step_limit);
        };
        run_with(-3.0F);
        CHECK(float_at(machine, 0x402000) == 0.0F);
        CHECK(u32_at(machine, 0x402004) == 1);
        CHECK(u32_at(machine, 0x402008) == 0);
        run_with(100.5F);
        CHECK(float_at(machine, 0x402000) == 100.5F);
        CHECK(u32_at(machine, 0x402004) == 2);
        CHECK(u32_at(machine, 0x402008) == 0x0100);
        run_with(300.0F);
        CHECK(float_at(machine, 0x402000) == 255.0F);
        CHECK(u32_at(machine, 0x402004) == 2);
        run_with(0.0F);
        CHECK(float_at(machine, 0x402000) == 0.0F);
        CHECK(u32_at(machine, 0x402004) == 1);
        CHECK(u32_at(machine, 0x402008) == 0x4000);
        // A NaN compares as below, equal and unordered at once.
        run_with(std::numeric_limits<float>::quiet_NaN());
        CHECK(float_at(machine, 0x402000) == 0.0F);
        CHECK(u32_at(machine, 0x402004) == 1);
        CHECK(u32_at(machine, 0x402008) == 0x4500);
    }
    SUBCASE("arithmetic between the registers of the x87 stack") {
        // fld dword [0x402100]; fld dword [0x402104]; fld st(1); fsub st,st(1); fdiv st(1),st; fxch st(1)
        // fadd st,st(2); fmul st(2),st; fsubrp st(1),st; fdivp st(1),st
        // fldz; fld1; fstp st(1); fmulp st(1),st; fstp dword [0x402000]; ret
        const auto image = image_with("d9 05 00 21 40 00 d9 05 04 21 40 00 d9 c1 d8 e1 dc f9 d9 c9 d8 c2 dc ca de e1 de f9 "
                                      "d9 ee d9 e8 dd d9 de c9 d9 1d 00 20 40 00 c3",
                                      ByteBuilder().f32(6.0F).f32(2.0F).bytes);
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        // 6 - 2 is 4, 2 / 4 is 0.5, plus 6 is 6.5, 6 * 6.5 is 39, 6.5 - 4 is 2.5, and 39 / 2.5 is 15.6.
        CHECK(float_at(machine, 0x402000) == 15.6F);
    }
    SUBCASE("a routine returns a value on the x87 stack") {
        // fld1; ret; fstp dword [0x402000]; ret
        const auto image = image_with("d9 e8 c3 d9 1d 00 20 40 00 c3");
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        CHECK(machine.float_pop() == 1.0);
        CHECK_THROWS_AS(machine.float_pop(), FormatError);
        machine.float_push(2.5);
        machine.call(code_address + 3, step_limit);
        CHECK(float_at(machine, 0x402000) == 2.5F);
    }
    SUBCASE("signed and unsigned division") {
        // mov eax,-7; cdq; mov ecx,2; idiv ecx; mov [0x402000],eax; mov [0x402004],edx
        // mov eax,7; xor edx,edx; div ecx; mov [0x402008],eax; mov [0x40200c],edx; xor ecx,ecx; div ecx; ret
        const auto image = image_with("b8 f9 ff ff ff 99 b9 02 00 00 00 f7 f9 a3 00 20 40 00 89 15 04 20 40 00 b8 07 00 00 00 "
                                      "31 d2 f7 f1 a3 08 20 40 00 89 15 0c 20 40 00 31 c9 f7 f1 c3");
        X86Machine machine(image);
        CHECK_THROWS_WITH_AS(machine.call(code_address, step_limit), "x86: a division without a quotient", FormatError);
        CHECK(u32_at(machine, 0x402000) == 0xFFFFFFFD);
        CHECK(u32_at(machine, 0x402004) == 0xFFFFFFFF);
        CHECK(u32_at(machine, 0x402008) == 3);
        CHECK(u32_at(machine, 0x40200C) == 1);
    }
    SUBCASE("memory outside the image can be mapped") {
        // mov eax,[0]; add eax,5; mov [4],eax; ret
        const auto image = image_with("a1 00 00 00 00 83 c0 05 a3 04 00 00 00 c3");
        X86Machine machine(image);
        machine.map(0, 8);
        machine.call(code_address, step_limit);
        CHECK(machine.read_u32(4) == 5);
        CHECK_THROWS_AS(machine.read_u32(0x1000), FormatError);
        CHECK_THROWS_AS(machine.write_u32(0x1000, 1), FormatError);
    }
    SUBCASE("floating-point values are rounded in the control word's rounding mode") {
        // fld dword [0x402100]; call chop; mov [0x402000],eax; fld dword [0x402104]; call chop; mov [0x402004],eax
        // fld dword [0x402100]; call near; mov [0x402008],eax; fld dword [0x402104]; call near; mov [0x40200c],eax
        // fld dword [0x402108]; call near; mov [0x402010],eax; ret
        // chop: push ebp; mov ebp,esp; sub esp,12; fnstcw [ebp-4]; fwait; mov ax,[ebp-4]; or ah,0x0c; mov [ebp-2],ax
        //       fldcw [ebp-2]; fistp qword [ebp-12]; fldcw [ebp-4]; mov eax,[ebp-12]; leave; ret
        // near: sub esp,8; fld st(0); fistp qword [esp]; fild qword [esp]; fsubp st(1),st
        //       fstp dword [0x402020]; mov eax,[esp]; add esp,8; ret
        const auto image = image_with(
            "d9 05 00 21 40 00 e8 46 00 00 00 a3 00 20 40 00 d9 05 04 21 40 00 e8 36 00 00 00 a3 04 20 40 00 "
            "d9 05 00 21 40 00 e8 49 00 00 00 a3 08 20 40 00 d9 05 04 21 40 00 e8 39 00 00 00 a3 0c 20 40 00 "
            "d9 05 08 21 40 00 e8 29 00 00 00 a3 10 20 40 00 c3 "
            "55 8b ec 83 ec 0c d9 7d fc 9b 66 8b 45 fc 80 cc 0c 66 89 45 fe d9 6d fe df 7d f4 d9 6d fc 8b 45 f4 c9 c3 "
            "83 ec 08 d9 c0 df 3c 24 df 2c 24 de e9 d9 1d 20 20 40 00 8b 04 24 83 c4 08 c3",
            ByteBuilder().f32(2.75F).f32(-2.75F).f32(2.5F).bytes);
        X86Machine machine(image);
        machine.call(code_address, step_limit);
        CHECK(u32_at(machine, 0x402000) == 2);
        CHECK(u32_at(machine, 0x402004) == static_cast<std::uint32_t>(-2));
        CHECK(u32_at(machine, 0x402008) == 3);
        CHECK(u32_at(machine, 0x40200C) == static_cast<std::uint32_t>(-3));
        // Ties round to even, and the remainder is stored too.
        CHECK(u32_at(machine, 0x402010) == 2);
        CHECK(float_at(machine, 0x402020) == 0.5F);

        // fld dword [0x402100]; sub esp,8; fistp qword [esp]; add esp,8; ret
        const auto too_large = image_with("d9 05 00 21 40 00 83 ec 08 df 3c 24 83 c4 08 c3", ByteBuilder().f32(1e30F).bytes);
        X86Machine overflowing(too_large);
        CHECK_THROWS_WITH_AS(overflowing.call(code_address, step_limit), "x86: a number that is too large for an integer",
                             FormatError);
    }
    SUBCASE("stores outside the stack can be watched, one run after another") {
        // mov eax,[0x402100]; push eax; add eax,1; mov [0x402000],eax; mov [0x402004],ax; pop eax; ret
        const auto image = image_with("a1 00 21 40 00 50 83 c0 01 a3 00 20 40 00 66 a3 04 20 40 00 58 c3",
                                      ByteBuilder().u32(6).bytes);
        X86Machine machine(image);
        std::vector<std::pair<std::uint32_t, std::uint32_t>> stores;
        machine.watch_stores([&stores](std::uint32_t address, std::uint32_t value) { stores.push_back({address, value}); });
        machine.call(code_address, step_limit);
        machine.write_u32(0x402100, 40);
        machine.call(code_address, step_limit);
        CHECK(stores == std::vector<std::pair<std::uint32_t, std::uint32_t>>{{0x402000, 7}, {0x402000, 41}});
        CHECK(machine.reg(X86Machine::EAX) == 40);
    }
    SUBCASE("loads from outside the stack can be watched") {
        // push 5; mov eax,[esp]; mov ecx,[0x402100]; movzx edx,word ptr [ecx*2+0x402104]; pop eax; ret
        const auto image = image_with("6a 05 8b 04 24 8b 0d 00 21 40 00 0f b7 14 4d 04 21 40 00 58 c3",
                                      ByteBuilder().u32(3).bytes);
        X86Machine machine(image);
        std::vector<std::uint32_t> loads;
        machine.watch_loads([&loads](std::uint32_t address) { loads.push_back(address); });
        machine.call(code_address, step_limit);
        CHECK(loads == std::vector<std::uint32_t>{0x402100, 0x40210A});
    }
    SUBCASE("tells which memory a routine could not read") {
        // mov eax,[0x90001234]; ret
        const auto image = image_with("a1 34 12 00 90 c3");
        X86Machine machine(image);
        try {
            machine.call(code_address, step_limit);
            FAIL("the read went through");
        } catch (const X86MissingMemory& missing) {
            CHECK(missing.address == 0x90001234);
            CHECK(std::string(missing.what()) == "x86: read of memory that is not there, at 90001234");
        }
        X86Machine again(image);
        again.map(0x90001234, 4);
        again.write_u32(0x90001234, 9);
        again.call(code_address, step_limit);
        CHECK(again.reg(X86Machine::EAX) == 9);
    }
    SUBCASE("reads a text that ends in time, and the text that a pointer points to") {
        const auto image = image_with("c3", from_hex("41 78 65 00 00 21 40 00 00 00 00 7f"));
        const X86Machine machine(image);
        CHECK(machine.text(constants_address, 3) == "Axe");
        CHECK(machine.text(constants_address + 3, 0) == "");
        CHECK(!machine.text(constants_address, 2));
        CHECK(!machine.text(0x7F000000, 3));
        CHECK(machine.pointed_text(constants_address + 4, 3) == "Axe");
        CHECK(!machine.pointed_text(constants_address + 8, 3));
        CHECK(!machine.pointed_text(0x7F000000, 3));
    }
    SUBCASE("stops on what it cannot run") {
        const auto run = [](std::string_view code_hex) {
            const auto image = image_with(code_hex);
            X86Machine machine(image);
            machine.call(code_address, step_limit);
        };
        CHECK_THROWS_WITH_AS(run("f4"), "x86: unsupported instruction at 00401000 (first byte f4)", FormatError);
        // push word 0x1234; push word 1; push ax; cwd; push word [eax]
        for (const auto* sixteen_bits : {"66 68 34 12", "66 6a 01", "66 50", "66 99", "66 ff 30"}) {
            CAPTURE(sixteen_bits);
            CHECK_THROWS_WITH_AS(run(sixteen_bits), "x86: unsupported instruction at 00401000 (first byte 66)",
                                 FormatError);
        }
        // spin: jmp spin
        CHECK_THROWS_AS(run("eb fe"), FormatError);
        // mov eax,[0x10]; ret
        CHECK_THROWS_AS(run("a1 10 00 00 00 c3"), FormatError);
        // mov [0x500000],eax; ret
        CHECK_THROWS_AS(run("a3 00 00 50 00 c3"), FormatError);
        // fstp dword [0x402000]; ret
        CHECK_THROWS_AS(run("d9 1d 00 20 40 00 c3"), FormatError);
    }
}

TEST_CASE("x86 decoding") {
    SUBCASE("tells how long an instruction is") {
        const std::pair<std::string_view, std::size_t> instructions[] = {
            {"90", 1},                            // nop
            {"c2 08 00", 3},                      // ret 8
            {"6a 07", 2},                         // push 7
            {"68 00 20 40 00", 5},                // push 0x402000
            {"a1 cc 33 6a 00", 5},                // mov eax,[0x6a33cc]
            {"66 a1 60 5c 60 00", 6},             // mov ax,[0x605c60]
            {"81 ec 0c 01 00 00", 6},             // sub esp,0x10c
            {"83 c4 08", 3},                      // add esp,8
            {"8b 44 24 04", 4},                   // mov eax,[esp+4]
            {"89 84 24 10 01 00 00", 7},          // mov [esp+0x110],eax
            {"8d 44 40 01", 4},                   // lea eax,[eax+eax*2+1]
            {"c7 05 04 20 40 00 01 00 00 00", 10}, // mov dword [0x402004],1
            {"66 c7 05 04 20 40 00 34 12", 9},    // mov word [0x402004],0x1234
            {"f6 05 0c 35 6a 00 01", 7},          // test byte [0x6a350c],1
            {"f7 05 00 20 40 00 01 00 00 00", 10}, // test dword [0x402000],1
            {"f7 d1", 2},                         // not ecx
            {"ff 24 85 10 21 40 00", 7},          // jmp [eax*4+0x402110]
            {"0f b6 d3", 3},                      // movzx edx,bl
            {"0f 85 00 01 00 00", 6},             // jne +0x100
            {"f3 a5", 2},                         // rep movsd
            {"d9 1d 00 20 40 00", 6},             // fstp dword [0x402000]
            {"d9 ee", 2},                         // fldz
            {"e8 00 00 00 00", 5},                // call +0
        };
        for (const auto& [code, length] : instructions) {
            CAPTURE(code);
            CHECK(x86_instruction_length(image_with(code), code_address) == length);
        }
        // An address-size prefix, and an address past the last section.
        CHECK_THROWS_AS(x86_instruction_length(image_with("67 8b 07"), code_address), FormatError);
        CHECK_THROWS_AS(x86_instruction_length(image_with("90"), data_address + 0x1000), FormatError);
    }
    SUBCASE("reads a routine up to its return") {
        // push 0x402100; push 7; push word 0x1234; mov eax,0xc3c3c3c3; add esp,10; ret 8; push 0x402104; ret
        const auto image = image_with("68 00 21 40 00 6a 07 66 68 34 12 b8 c3 c3 c3 c3 83 c4 0a c2 08 00 68 04 21 40 00 c3");
        const auto routine = x86_read_routine(image, code_address);
        CHECK(routine.stack_release == 8);
        CHECK(routine.pushed_constants == std::vector<std::uint32_t>{0x402100});
        CHECK(x86_read_routine(image, code_address + 22).stack_release == 0);
        CHECK(x86_read_routine(image, code_address + 22).pushed_constants == std::vector<std::uint32_t>{0x402104});
        // Zeroes decode as instructions until the image ends without a return.
        CHECK_THROWS_AS(x86_read_routine(image, code_address + 28), FormatError);
    }
    SUBCASE("follows every jump of a routine to its returns") {
        // cmp ecx,5; je other; call alone; ret
        // other: cmp eax,0x100; je far; mov eax,[ecx*4+0x402000]; fsqrt; ret 8
        // far: call eax; fsin; ret 8
        // alone: ret
        const auto image = image_with("83 f9 05 74 06 e8 1f 00 00 00 c3 3d 00 01 00 00 0f 84 0c 00 00 00 "
                                      "8b 04 8d 00 20 40 00 d9 fa c2 08 00 ff d0 d9 fe c2 08 00 c3");
        const auto flow = x86_follow_routine(image, code_address);
        CHECK(!flow.complete);
        CHECK(flow.instructions == 12);
        CHECK(flow.stack_release == 8);
        CHECK(flow.call_targets == std::vector<std::uint32_t>{code_address + 0x29});
        CHECK(flow.call_sites == std::vector<std::uint32_t>{code_address + 5});
        CHECK(flow.indexed_tables == std::vector<std::uint32_t>{0x402000});
        CHECK(flow.compared_numbers == std::vector<std::uint32_t>{5, 0x100});
        CHECK(flow.sine);
        CHECK(!flow.cosine);
        CHECK(flow.square_root);

        const auto alone = x86_follow_routine(image, code_address + 0x29);
        CHECK(alone.complete);
        CHECK(alone.instructions == 1);
        CHECK(alone.stack_release == 0);
        CHECK(alone.call_targets.empty());

        // What cannot be decoded ends the path to it: here an address-size prefix after a jump, and
        // an address past the last section.
        const auto cut_short = x86_follow_routine(image_with("75 03 67 8b 07 d9 ff c3"), code_address);
        CHECK(!cut_short.complete);
        CHECK(cut_short.instructions == 3);
        CHECK(cut_short.cosine);
        CHECK(!x86_follow_routine(image, data_address + 0x1000).complete);
    }
    SUBCASE("follows a jump into a table to every entry that leads into the routine") {
        // jmp [ecx*4+table]; first: ret 4; second: fsqrt; ret 4; and the table: first, second, 0
        const auto image =
            image_with("ff 24 8d 0f 10 40 00 c2 04 00 d9 fa c2 04 00 07 10 40 00 0a 10 40 00 00 00 00 00 d9 fe c3");
        const auto flow = x86_follow_routine(image, code_address);
        CHECK(!flow.complete);
        CHECK(flow.instructions == 4);
        CHECK(flow.stack_release == 4);
        CHECK(flow.square_root);
        CHECK(!flow.sine);
        // A table at the very end of the image.
        CHECK(x86_follow_routine(image_with("ff 24 8d fc 2f 40 00"), code_address).instructions == 1);
    }
    SUBCASE("notes the call targets and the tables indexed") {
        // call +3; mov eax,[ecx*4+0x402100]; jmp [eax*4+0x402200]; mov eax,[ecx*8+0x402300];
        // mov eax,[ebx+ecx*4+0x10]; mov eax,[0x402400]; call -34; ret
        const auto image = image_with("e8 03 00 00 00 8b 04 8d 00 21 40 00 ff 24 85 00 22 40 00 8b 04 cd 00 23 40 00 "
                                      "8b 44 8b 10 a1 00 24 40 00 e8 de ff ff ff c3");
        const auto routine = x86_read_routine(image, code_address);
        CHECK(routine.call_targets == std::vector<std::uint32_t>{code_address + 8, code_address + 6});
        CHECK(routine.indexed_tables == std::vector<std::uint32_t>{0x402100, 0x402200});
        CHECK(routine.jump_tables == std::vector<std::uint32_t>{0x402200});
        CHECK(routine.loaded_globals == std::vector<std::uint32_t>{0x402400});
        // mov ecx,[0x402500]; mov ax,[0x402600]; mov [0x402700],eax; mov edx,[ecx]; ret
        const auto loads = x86_read_routine(image_with("8b 0d 00 25 40 00 66 a1 00 26 40 00 a3 00 27 40 00 8b 11 c3"), code_address);
        CHECK(loads.loaded_globals == std::vector<std::uint32_t>{0x402500});
        CHECK(loads.jump_tables.empty());
    }
    SUBCASE("notes the globals a routine loads as a dword or compares with an immediate") {
        // mov eax,[0x402400]; cmp dword [0x402500],0; jne there; cmp byte [0x402600],3; ret
        // there: mov ecx,[0x402700]; and dword [0x402800],1; mov [0x402900],eax; mov ax,[0x402a00];
        // cmp dword [0x402b00],0x100; cmp eax,[0x402c00]; ret
        const auto flow = x86_follow_routine(
            image_with("a1 00 24 40 00 83 3d 00 25 40 00 00 75 08 80 3d 00 26 40 00 03 c3 "
                       "8b 0d 00 27 40 00 83 25 00 28 40 00 01 a3 00 29 40 00 66 a1 00 2a 40 00 "
                       "81 3d 00 2b 40 00 00 01 00 00 3b 05 00 2c 40 00 c3"),
            code_address);
        CHECK(flow.complete);
        auto consulted = flow.consulted_globals;
        std::ranges::sort(consulted);
        CHECK(consulted == std::vector<std::uint32_t>{0x402400, 0x402500, 0x402600, 0x402700, 0x402b00});
    }
    SUBCASE("notes the tables of two-byte entries apart from those of four") {
        // movsx edx,word [eax*2+0x402100]; mov ax,[ecx*2+0x402200]; mov eax,[ecx*4+0x402300];
        // movsx eax,word [ebx+eax*2+0x10]; ret
        const auto flow = x86_follow_routine(
            image_with("0f bf 14 45 00 21 40 00 66 8b 04 4d 00 22 40 00 8b 04 8d 00 23 40 00 0f bf 44 43 10 c3"),
            code_address);
        CHECK(flow.complete);
        CHECK(flow.indexed_word_tables == std::vector<std::uint32_t>{0x402100, 0x402200});
        CHECK(flow.indexed_tables == std::vector<std::uint32_t>{0x402300});
    }
}

namespace {

constexpr std::uint32_t table_address = 0x403000;
constexpr std::uint32_t item_count = 40;
constexpr std::uint32_t record_size = collectors_item_record_size;

std::uint32_t test_value(std::uint32_t item) {
    return item * 1000 + 7;
}

// The item whose record the game clears and never fills in.
constexpr std::uint32_t undefined_item = 9;

// The world model of the third item. Every other item that exists uses model 1.
constexpr std::uint32_t third_item_model = 3;

// A caller followed by a routine shaped like the game's: per item, clear the record and
// store constants into it; return the last item number.
std::vector<std::byte> builder_code(std::uint32_t third_items_model = third_item_model) {
    ByteBuilder code;
    code.u8(0xE8).u32(0x0B).u8(0xC3).fill(10, 0xCC);
    for (std::uint32_t item = 1; item <= item_count; ++item) {
        const std::uint32_t record = table_address + item * record_size;
        code.u8(0xBF).u32(record).u8(0xB9).u32(record_size / 4).u8(0x31).u8(0xC0).u8(0xF3).u8(0xAB);
        if (item == 1) {
            // The address bytes of this store read as a CALL into the middle of the routine.
            code.u8(0x66).u8(0xC7).u8(0x05).u32(0x0040E800).u16(0);
        }
        if (item == undefined_item) {
            continue;
        }
        const auto store_word = [&](std::uint32_t offset, std::uint32_t value) {
            code.u8(0x66).u8(0xC7).u8(0x05).u32(record + offset).u16(static_cast<std::uint16_t>(value));
        };
        store_word(0x20, item % 5);
        store_word(0x22, item % 3);
        store_word(0x2C, item == 3 ? third_items_model : 1);
        for (std::uint32_t offset = 0x60; offset < 0x6A; offset += 2) {
            store_word(offset, item);
        }
        code.u8(0xC7).u8(0x05).u32(record + 0x3C).u32(test_value(item));
        code.u8(0xC7).u8(0x05).u32(record + 0x4A).u32(item == 2 ? 0x11 : 0x10);
    }
    code.u8(0xB8).u32(item_count).u8(0xC3);
    return code.bytes;
}

std::vector<std::byte> executable_with_code(const std::vector<std::byte>& code) {
    return build_pe(image_base, {{".text", 0x1000, 0x2000, code, true}, {".data", 0x3000, 0x10000, {}, false}});
}

constexpr std::uint32_t model_memory_address = 0x418000;
// The memory for a slot's record, large enough to include the scale at its end.
constexpr std::uint32_t body_memory_size = 0x5000;

std::vector<std::byte> game_executable(const std::vector<TestModel>& models = test_models(),
                                       const std::vector<TestBodyType>& body_types = test_body_types(),
                                       std::uint32_t third_items_model = third_item_model,
                                       const TestAttachments& attachments = {}) {
    const auto loader = build_segment_loader(0x414000, 0x415000, test_segments());
    const auto model_code = build_model_code(0x417000, model_memory_address, models, test_animations());
    const auto texture_code = build_texture_name_code(0x419000, test_texture_names());
    const auto body_code = build_body_code(0x41A000, 0x41C000, body_types, test_styles());
    const auto prop_code = build_prop_code(0x421000, 0x422000);
    const auto item_model_code = build_item_model_code(0x423000, 0x424000, test_item_models());
    const auto effect_models = build_item_model_code(0x42C000, 0x42D000, test_effect_models(), effect_model_code());
    const auto attachment_code =
        build_attachment_code(0x425000, 0x426000, 0x41A000 + body_set_up_at, 0x427000, attachments);
    constexpr std::uint32_t encounters_at = 0x2F000 + test_action_memory_size;
    constexpr std::uint32_t scene_rules_at = encounters_at + 0x1000;
    const auto scene_rules = build_scene_rules(image_base + scene_rules_at + 0x1000, test_scene_rules());
    constexpr std::uint32_t character_rules_at = scene_rules_at + 0x2000;
    const auto character_rules =
        build_character_rules(image_base + character_rules_at + 0x1000, test_character_rules());
    constexpr std::uint32_t spells_at = character_rules_at + 0x2000;
    const auto spells = build_spells(image_base + spells_at + 0x1000, test_spells());
    constexpr std::uint32_t fonts_at = spells_at + 0x2000;
    constexpr std::uint32_t icons_at = fonts_at + 0x1000;
    const auto icons = build_icon_code(image_base + icons_at, image_base + icons_at + 0x1000, test_icons());
    constexpr std::uint32_t animation_sounds_at = icons_at + 0x2000;
    return build_pe(image_base, {{".text", 0x1000, 0x2000, builder_code(third_items_model), true},
                                 {".data", 0x3000, 0x10000, {}, false},
                                 {".text2", 0x14000, 0x1000, loader.code, true},
                                 {".rdata", 0x15000, 0x1000, loader.data, false},
                                 {".text3", 0x16000, 0x1000, build_sprite_code(0x416000, test_sprite_kinds()), true},
                                 {".text4", 0x17000, 0x1000, model_code, true},
                                 {".bss", 0x18000, 0x1000, {}, false},
                                 {".text5", 0x19000, 0x1000, texture_code, true},
                                 {".text6", 0x1A000, 0x2000, body_code, true},
                                 {".bss2", 0x1C000, body_memory_size, {}, false},
                                 {".text7", 0x21000, 0x1000, prop_code, true},
                                 {".bss3", 0x22000, 0x1000, {}, false},
                                 {".text8", 0x23000, 0x1000, item_model_code, true},
                                 {".bss4", 0x24000, 0x1000, {}, false},
                                 {".text9", 0x25000, 0x1000, attachment_code, true},
                                 {".rdata2", 0x26000, 0x1000, build_attachment_data(0x426000, attachments), false},
                                 {".bss5", 0x27000, 0x1000, {}, false},
                                 {".text10", 0x28000, 0x1000, build_sky_code(0x428000, test_sky_models()), true},
                                 {".text11", 0x29000, 0x2000,
                                  build_effect_code(0x429000, 0x42B000, test_effect_textures(), test_emitter_kinds()),
                                  true},
                                 {".bss6", 0x2B000, 0x1000, {}, false},
                                 {".text12", 0x2C000, 0x1000, effect_models, true},
                                 {".bss7", 0x2D000, 0x1000, {}, false},
                                 {".text13", 0x2E000, 0x1000, build_action_code(0x42E000, 0x42F000), true},
                                 {".bss8", 0x2F000, test_action_memory_size, {}, false},
                                 {".text14", encounters_at, 0x1000,
                                  build_encounter_code(image_base + encounters_at, test_encounters()), true},
                                 {".text15", scene_rules_at, 0x1000, scene_rules.code, true},
                                 {".rdata3", scene_rules_at + 0x1000, 0x1000, scene_rules.data, false},
                                 {".text16", character_rules_at, 0x1000, character_rules.code, true},
                                 {".rdata4", character_rules_at + 0x1000, 0x1000, character_rules.data, false},
                                 {".text17", spells_at, 0x1000, spells.code, true},
                                 {".rdata5", spells_at + 0x1000, 0x1000, spells.data, false},
                                 {".text18", fonts_at, 0x1000,
                                  build_font_code(image_base + fonts_at, image_base + fonts_at + 0x800,
                                                  test_atlas_fonts(), test_bitmap_fonts()),
                                  true},
                                 {".text19", icons_at, 0x1000, icons.code, true},
                                 {".rdata6", icons_at + 0x1000, 0x1000, icons.data, false},
                                 {".text20", animation_sounds_at, 0x1000,
                                  build_animation_sound_code(image_base + animation_sounds_at,
                                                             image_base + animation_sounds_at + 0x1000),
                                  true},
                                 {".bss9", animation_sounds_at + 0x1000, 0x1000, {}, false}});
}

constexpr std::uint32_t sprite_code_address = 0x401000;

PeImage image_with_sprites(const std::vector<TestSpriteKind>& kinds, const TestSpriteCode& shape = {}) {
    return PeImage::parse(
        build_pe(image_base, {{".text", 0x1000, 0x1000, build_sprite_code(sprite_code_address, kinds, shape), true}}));
}

PeImage image_with_models(const std::vector<TestModel>& models, const TestModelCode& shape = {}) {
    const auto code = build_model_code(code_address, data_address, models, test_animations(), shape);
    return PeImage::parse(
        build_pe(image_base, {{".text", 0x1000, 0x1000, code, true}, {".bss", 0x2000, 0x1000, {}, false}}));
}

PeImage image_with_item_models(const std::vector<TestItemModel>& models, const TestItemModelCode& shape = {}) {
    const auto code = build_item_model_code(code_address, data_address, models, shape);
    return PeImage::parse(
        build_pe(image_base, {{".text", 0x1000, 0x1000, code, true}, {".bss", 0x2000, 0x1000, {}, false}}));
}

PeImage image_with_textures(const std::vector<TestTextureName>& names, const TestTextureCode& shape = {}) {
    return PeImage::parse(
        build_pe(image_base, {{".text", 0x1000, 0x1000, build_texture_name_code(code_address, names, shape), true}}));
}

PeImage image_with_bodies(const std::vector<TestBodyType>& body_types, const TestStyles& styles = test_styles(),
                          const TestBodyCode& shape = {}) {
    const auto code = build_body_code(code_address, 0x403000, body_types, styles, shape);
    return PeImage::parse(build_pe(image_base, {{".text", 0x1000, 0x2000, code, true},
                                                {".bss", 0x3000, body_memory_size, {}, false}}));
}

constexpr std::uint32_t attachment_code_address = 0x408000;
constexpr std::uint32_t attachment_data_address = 0x409000;
constexpr std::uint32_t creatures_in_image = 0x40A000;

// Includes the code for the body types, whose set-up routine is called by the routine that makes a creature's object.
PeImage image_with_attachments(const TestAttachments& attachments, const TestAttachmentCode& shape = {},
                               std::uint32_t creatures = creatures_in_image) {
    const auto body_code = build_body_code(code_address, 0x403000, test_body_types(), test_styles());
    const auto code = build_attachment_code(attachment_code_address, attachment_data_address,
                                            code_address + body_set_up_at, creatures, attachments, shape);
    return PeImage::parse(
        build_pe(image_base, {{".text", 0x1000, 0x2000, body_code, true},
                              {".bss", 0x3000, body_memory_size, {}, false},
                              {".text2", 0x8000, 0x1000, code, true},
                              {".rdata", 0x9000, 0x1000,
                               build_attachment_data(attachment_data_address, attachments, shape), false},
                              {".bss2", 0xA000, 0x1000, {}, false}}));
}

AttachmentTable attachments_as_imported(const TestAttachments& attachments, std::size_t body_type_count) {
    const auto listed = [](const std::vector<std::uint32_t>& body_types, std::size_t body_type) {
        return std::find(body_types.begin(), body_types.end(), body_type) != body_types.end();
    };
    const auto rules_of = [&](std::size_t body_type) {
        AttachmentTable::BodyTypeRules rules;
        rules.is_odd_mirrored = !listed(attachments.never_mirrored, body_type);
        if (!listed(attachments.without_shield, body_type)) {
            rules.shield =
                listed(attachments.with_other_shield, body_type) ? attachments.other_shield : attachments.shield;
        }
        rules.left_shoulder = listed(attachments.with_low_shoulders, body_type) ? attachments.low_left_shoulder
                                                                                : attachments.left_shoulder;
        rules.right_shoulder = static_cast<std::uint8_t>(rules.left_shoulder - 1);
        for (const auto& hair : attachments.hair) {
            if (hair.body_type == body_type) {
                std::copy(hair.items.begin(), hair.items.end(), rules.hair.begin());
            }
        }
        return rules;
    };
    AttachmentTable table;
    table.sockets.assign(attachments.sockets.begin(), attachments.sockets.end());
    for (std::size_t body_type = 0; body_type < body_type_count; ++body_type) {
        table.body_types.push_back(rules_of(body_type));
    }
    table.other_body_types = rules_of(body_type_count);
    for (const auto& replacement : attachments.replacements) {
        if (table.shown_model(replacement.body_type, replacement.model) == replacement.model) {
            table.replacements.push_back({replacement.body_type, replacement.model, replacement.shown_model});
        }
    }
    for (const auto& pair : attachments.pairs) {
        table.shoulder_pairs.push_back({pair.body_type, pair.model, pair.right, pair.left});
    }
    const auto player_item_models = [](const std::vector<TestPlayerItemModel>& models, const auto& shown) {
        std::vector<AttachmentTable::PlayerItemModel> imported;
        for (const auto& model : models) {
            if (std::any_of(imported.begin(), imported.end(),
                            [&](const auto& earlier) { return earlier.model == model.model; })) {
                continue;
            }
            imported.push_back({model.model, {}});
            for (std::size_t people = 0; people < AttachmentTable::peoples; ++people) {
                for (std::size_t sex = 0; sex < 2; ++sex) {
                    imported.back().shown_model[people][sex] = static_cast<std::int32_t>(shown(model.row, people, sex));
                }
            }
        }
        return imported;
    };
    table.player_helms = player_item_models(attachments.player_helms, test_player_helm);
    table.player_right_shoulders =
        player_item_models(attachments.player_shoulders, [](std::uint32_t row, std::size_t people, std::size_t sex) {
            return test_player_shoulder(false, row, people, sex);
        });
    table.player_left_shoulders =
        player_item_models(attachments.player_shoulders, [](std::uint32_t row, std::size_t people, std::size_t sex) {
            return test_player_shoulder(true, row, people, sex);
        });
    for (const auto& hair : attachments.hair) {
        if (hair.body_type != attachments.hair_by_looks || hair.body_type >= body_type_count) {
            continue;
        }
        AttachmentTable::PickedHair picked{static_cast<std::int32_t>(hair.body_type), {}};
        for (std::size_t number = 0; number < picked.hair_by_look.size(); ++number) {
            const auto look = Look::numbered(number);
            for (std::size_t helm = 0; helm < hair.items.size(); ++helm) {
                if (hair.items[helm] != 0) {
                    picked.hair_by_look[number][helm] = static_cast<std::uint16_t>(
                        hair.items[helm] + look.skin + 2U * look.hair_style + 3U * look.hair_colour);
                }
            }
        }
        table.picked_hair.push_back(picked);
    }
    return table;
}

BodyTextureTable body_textures_as_imported(const TestAttachments& attachments, std::size_t body_type_count) {
    const auto set_named = [](char letter, std::string_view folder) {
        BodyTextureTable::ArmourSet set;
        for (std::size_t kind = 1; kind <= BodyTextureTable::armour_kinds; ++kind) {
            for (std::size_t part = 0; part < BodyTextureTable::armour_parts; ++part) {
                auto substitute = test_armour_substitute(kind, part);
                substitute.front() = letter;
                set[kind - 1][part] = {letter + std::string(test_armour_parts[part]), std::string(folder), substitute};
            }
        }
        return set;
    };
    BodyTextureTable table;
    const auto number_of = [&](const BodyTextureTable::ArmourSet& set) {
        const auto found = std::find(table.armour_sets.begin(), table.armour_sets.end(), set);
        const auto number = static_cast<std::uint16_t>(found - table.armour_sets.begin());
        if (found == table.armour_sets.end()) {
            table.armour_sets.push_back(set);
        }
        return number;
    };
    table.armour_set_of_other_body_types = number_of(set_named(attachments.armour_letter, attachments.armour_folder));
    for (std::size_t body_type = 0; body_type < body_type_count; ++body_type) {
        const auto own = std::find_if(attachments.armour_body_types.begin(), attachments.armour_body_types.end(),
                                      [&](const TestArmourBodyType& listed) { return listed.body_type == body_type; });
        table.armour_set_of.push_back(number_of(own != attachments.armour_body_types.end()
                                                    ? set_named(own->letter, own->folder)
                                                    : set_named(attachments.armour_letter, attachments.armour_folder)));
    }
    table.variant_folder = "grn_texture/monster/";
    for (std::size_t i = 0; i < attachments.variants.size(); ++i) {
        BodyTextureTable::Variants variants;
        variants.body_type = static_cast<std::int32_t>(first_body_type_with_variants + i);
        for (const auto& [slot, named] : attachments.variants[i]) {
            variants.slots[slot].original = named.texture;
            std::copy(named.substitutes.begin(), named.substitutes.end(), variants.slots[slot].substitutes.begin());
        }
        table.variants.push_back(std::move(variants));
    }
    // `set` is the number of the armour set in the code. 0 is the set of the other body types.
    const auto swap_named = [&](std::size_t set, std::size_t kind, std::size_t part) {
        const char letter = set == 0 ? attachments.armour_letter : attachments.armour_body_types[set - 1].letter;
        const auto folder = set == 0 ? attachments.armour_folder : attachments.armour_body_types[set - 1].folder;
        auto substitute =
            kind == 0 && part == 0 ? std::string(attachments.bare_torso) : test_armour_substitute(kind, part);
        substitute.front() = letter;
        return odl::data::TextureSwap{letter + std::string(test_armour_parts[part]), std::string(folder),
                                      substitute};
    };
    for (const auto body_type : attachments.players) {
        if (body_type >= body_type_count) {
            continue;
        }
        const auto own = std::find_if(attachments.armour_body_types.begin(), attachments.armour_body_types.end(),
                                      [&](const TestArmourBodyType& listed) { return listed.body_type == body_type; });
        const auto sets = attachments.armour_body_types.size();
        const auto own_set = own != attachments.armour_body_types.end()
                                 ? static_cast<std::size_t>(own - attachments.armour_body_types.begin()) + 1
                                 : 0;
        const std::array<std::size_t, Look::skins> skin_set = {own_set, sets, sets - 1};
        BodyTextureTable::PlayerBody player_body;
        player_body.body_type = static_cast<std::int32_t>(body_type);
        for (std::size_t skin = 0; skin < Look::skins; ++skin) {
            for (std::size_t kind = 0; kind <= BodyTextureTable::armour_kinds; ++kind) {
                for (std::size_t part = 0; part < BodyTextureTable::armour_parts; ++part) {
                    player_body.armour[skin][kind][part] = swap_named(skin_set[skin], kind, part);
                }
            }
            for (std::size_t colour = 0; colour < Look::hair_colours; ++colour) {
                const std::string folder(test_head_folder);
                player_body.head[skin][colour] = {
                    {std::string(test_face_texture), folder, std::string(attachments.faces[skin])},
                    {std::string(test_scalp_texture), folder, std::string(attachments.scalps[colour])}};
            }
        }
        table.player_bodies.push_back(std::move(player_body));
    }
    return table;
}

PeImage image_with_code(const std::vector<std::byte>& code) {
    return PeImage::parse(executable_with_code(code));
}

PeImage image_with_props(const TestPropCode& shape = {}) {
    const auto code = build_prop_code(code_address, data_address, shape);
    return PeImage::parse(
        build_pe(image_base, {{".text", 0x1000, 0x1000, code, true}, {".bss", 0x2000, 0x1000, {}, false}}));
}


} // namespace

TEST_CASE("extract_item_table") {
    SUBCASE("finds the builder, runs it and cuts out the table") {
        const auto image = image_with_code(builder_code());
        const auto table = extract_item_table(image);
        CHECK(table.record_size == record_size);
        CHECK(table.count == item_count);
        REQUIRE(table.records.size() == item_count * record_size);

        const auto second = decode_item_record(table.record(2));
        CHECK(second.exists());
        CHECK(second.category == 2);
        CHECK(second.kind == 2);
        CHECK(second.value == test_value(2));
        CHECK(second.flags == 0x11);
        CHECK(!decode_item_record(table.record(undefined_item)).exists());
        CHECK(decode_item_record(table.record(item_count)).value == test_value(item_count));
        CHECK_THROWS_AS(table.record(0), FormatError);
        CHECK_THROWS_AS(table.record(item_count + 1), FormatError);
    }
    SUBCASE("fails when the executable has no such routine") {
        CHECK_THROWS_AS(extract_item_table(image_with_code(from_hex("C3"))), FormatError);
        auto code = builder_code();
        // Returning a different item count no longer matches the records that were cleared.
        code[code.size() - 5] = std::byte{item_count + 1};
        CHECK_THROWS_AS(extract_item_table(image_with_code(code)), FormatError);
    }
}

TEST_CASE("extract_sprite_kinds") {
    SUBCASE("finds the table through the routine that names a kind's image and reads it to its end") {
        const auto table = extract_sprite_kinds(image_with_sprites(test_sprite_kinds()));
        REQUIRE(table.kinds.size() == 3);
        CHECK(table.kinds[0] == SpriteKind{"REED_A.AL8", 900.0F, 0.5F});
        CHECK(table.kinds[1] == SpriteKind{"MOSS_64.BMP", 4.5F, 1.0F});
        CHECK(table.kinds[2] == SpriteKind{"THISTLE.AL8", 1280.0F, 0.25F});
        CHECK(table.source == odl::data::SourceId{});
    }
    SUBCASE("fails when no routine puts a kind's name into the path first") {
        CHECK_THROWS_WITH_AS(extract_sprite_kinds(image_with_code(from_hex("C3"))),
                             "sprite kinds: no routine in the executable builds the path of a sprite's texture",
                             FormatError);
        TestSpriteCode other_call_first;
        other_call_first.formats_first = false;
        CHECK_THROWS_AS(extract_sprite_kinds(image_with_sprites(test_sprite_kinds(), other_call_first)), FormatError);
    }
    SUBCASE("fails on records it does not know the layout of") {
        TestSpriteCode smaller_records;
        smaller_records.record_multiplier = 2;
        CHECK_THROWS_WITH_AS(extract_sprite_kinds(image_with_sprites(test_sprite_kinds(), smaller_records)),
                             "sprite kinds: records of a size the importer does not know", FormatError);
        const char* other_fields = "sprite kinds: the game reads the records in a way the importer does not know";
        TestSpriteCode size_elsewhere;
        size_elsewhere.reads_size = false;
        CHECK_THROWS_WITH_AS(extract_sprite_kinds(image_with_sprites(test_sprite_kinds(), size_elsewhere)),
                             other_fields, FormatError);
        TestSpriteCode sway_elsewhere;
        sway_elsewhere.reads_sway = false;
        CHECK_THROWS_WITH_AS(extract_sprite_kinds(image_with_sprites(test_sprite_kinds(), sway_elsewhere)),
                             other_fields, FormatError);
    }
    SUBCASE("fails on a record that is not a kind, and on a table without kinds") {
        const char* senseless = "sprite kinds: a record the importer cannot make sense of";
        const auto fails_with = [&](const TestSpriteKind& kind) {
            CHECK_THROWS_WITH_AS(extract_sprite_kinds(image_with_sprites({test_sprite_kinds().front(), kind})),
                                 senseless, FormatError);
        };
        fails_with({"REED_B.AL8", 0.0F, 0.5F});
        fails_with({"REED_B.AL8", 900.0F, -0.5F});
        fails_with({"REED_B.AL8", std::numeric_limits<float>::infinity(), 0.5F});
        fails_with({"REED_B", 900.0F, 0.5F});
        fails_with({"..\\REED.AL8", 900.0F, 0.5F});
        fails_with({"REED_B.AL8", 900.0F, 0.5F, "x"});
        CHECK_THROWS_WITH_AS(extract_sprite_kinds(image_with_sprites({})), "sprite kinds: the table is empty",
                             FormatError);
    }
}

PeImage image_with_actions(const TestActionCode& shape = {}) {
    return PeImage::parse(
        build_pe(image_base, {{".text", 0x1000, 0x1000, build_action_code(code_address, data_address, shape), true},
                              {".bss", 0x2000, test_action_memory_size, {}, false}}));
}

TEST_CASE("extract_actions") {
    using PlaybackMode = ActionTable::PlaybackMode;
    using Play = ActionTable::Play;

    SUBCASE("runs both routines for every action, body type and random number") {
        const auto table = extract_actions(image_with_actions(), 6);
        REQUIRE(table.actions.size() == 7);
        CHECK(table.plays(0, 4) == ActionTable::Plays{Play{PlaybackMode::Overlay, 33, 33, std::nullopt, 0.5F, 0.0F}});
        REQUIRE(table.actions[0].exceptions.size() == 1);
        CHECK(table.actions[0].exceptions[0].body_types == std::vector<std::uint16_t>{3, 5});
        CHECK(table.plays(0, 3) == ActionTable::Plays{Play{PlaybackMode::Once, 33, 33, std::nullopt, 0.25F, 0.125F}});
        CHECK(table.plays(1, 0) ==
              ActionTable::Plays{Play{PlaybackMode::OverlayLoop, 34, 34, std::nullopt, 0.75F, 0.0F}});
        CHECK(table.plays(2, 0) == ActionTable::Plays{Play{PlaybackMode::Once, 35, 36, 0, 0.5F, 0.25F}});
        CHECK(table.plays(3, 0) ==
              ActionTable::Plays{Play{PlaybackMode::Loop, std::nullopt, std::nullopt, std::nullopt, 0.5F, 0.0F}});
        CHECK(table.plays(4, 0) == ActionTable::Plays{Play{PlaybackMode::Once, 41, 41, 43, 0.5F, 0.5F},
                                                      Play{PlaybackMode::Once, 42, 42, 44, 0.5F, 0.5F}});
        CHECK(table.plays(5, 0).empty());
        CHECK(table.plays(6, 0) == ActionTable::Plays{Play{PlaybackMode::Loop, 52, 52, std::nullopt, 0.0F, 0.0F}});
        CHECK(std::all_of(table.actions.begin() + 1, table.actions.end(),
                          [](const auto& action) { return action.exceptions.empty(); }));
        CHECK(table.source == odl::data::SourceId{});
    }
    SUBCASE("leaves out the exceptions of body types past the last") {
        CHECK(extract_actions(image_with_actions(), 3).actions[0].exceptions.empty());
    }
    SUBCASE("reports code that it does not know") {
        TestActionCode silent;
        silent.over_message = "SetDAKModelPartAnimation: Failure %d";
        CHECK_THROWS_WITH_AS(extract_actions(image_with_actions(silent), 6),
                             "actions: no routine in the executable has a creature do an action", FormatError);
        TestActionCode twice;
        twice.times = 2;
        CHECK_THROWS_WITH_AS(extract_actions(image_with_actions(twice), 6),
                             "actions: an action played in a way the importer does not know", FormatError);
        TestActionCode resting_twice;
        resting_twice.resting_times = 2;
        CHECK_THROWS_WITH_AS(extract_actions(image_with_actions(resting_twice), 6),
                             "actions: an action played in a way the importer does not know", FormatError);
        TestActionCode same_number;
        same_number.first_state = 0;
        CHECK_THROWS_WITH_AS(extract_actions(image_with_actions(same_number), 6),
                             "actions: two routines in the executable have a creature do the same action", FormatError);
        TestActionCode past_last;
        past_last.resting = 256;
        CHECK_THROWS_WITH_AS(extract_actions(image_with_actions(past_last), 6),
                             "actions: an action with an animation that no body type can have", FormatError);
    }
}

PeImage image_with_animation_sounds(const TestAnimationSoundCode& shape = {}) {
    return PeImage::parse(build_pe(
        image_base,
        {{".text", 0x1000, 0x1000, build_animation_sound_code(code_address, data_address, shape), true},
         {".bss", 0x2000, 0x1000, {}, false}}));
}

TEST_CASE("extract_animation_sounds") {
    using Track = AnimationSoundTable::Track;
    SUBCASE("gives the cues of each body type, without terrain and on it") {
        const auto table = extract_animation_sounds(image_with_animation_sounds(), 156);
        REQUIRE(table.body_types.size() == 156);
        CHECK(table.track(1, 0, false) == Track{{608, 5, 1}, {612, 17, 1}});
        CHECK(table.track(1, 0, true) == Track{{370, 5, 1}, {374, 17, 1}});
        for (const bool on_terrain : {false, true}) {
            CHECK(table.track(2, 5, on_terrain) == Track{{182, 3, 0}, {183, 9, 0}});
            // Without the cue that is no sound.
            CHECK(table.track(2, 6, on_terrain) == Track{{116, 142, 0}});
        }
        CHECK(table.body_types[0] == AnimationSoundTable::BodyType{});
        CHECK(table.body_types[154] == table.body_types[2]);
        // The game has no slot for the sounds of this one.
        CHECK(table.body_types[155] == AnimationSoundTable::BodyType{});
    }
    SUBCASE("reports code that it does not know") {
        TestAnimationSoundCode silent;
        silent.message = "MODEL:%d ANIM:%d TOO LOUD";
        CHECK_THROWS_WITH_AS(extract_animation_sounds(image_with_animation_sounds(silent), 3),
                             "animation sounds: no routine in the executable fills in the sounds of animations",
                             FormatError);
        TestAnimationSoundCode out_of_order;
        out_of_order.index = 2;
        CHECK_THROWS_WITH_AS(extract_animation_sounds(image_with_animation_sounds(out_of_order), 3),
                             "animation sounds: a cue out of order", FormatError);
    }
}

PeImage image_with_sky(const std::vector<std::string_view>& files, const TestSkyCode& shape = {}) {
    return PeImage::parse(
        build_pe(image_base, {{".text", 0x1000, 0x1000, build_sky_code(code_address, files, shape), true}}));
}

// The tables that the routine keeps the loaded fonts in are in the part of the section that the file does not
// hold.
PeImage image_with_fonts(const std::vector<TestAtlasFont>& atlases, const std::vector<TestBitmapFont>& bitmaps) {
    const auto code = build_font_code(code_address, code_address + 0x800, atlases, bitmaps);
    return PeImage::parse(build_pe(image_base, {{".text", 0x1000, 0x1000, code, true}}));
}

TEST_CASE("extract_fonts") {
    SUBCASE("reads what the routine gives the loaders: the numbers of each atlas font, the slot and the palette "
            "of each bitmap font, and the colours that the routine leaves in the drawn row of a palette") {
        const auto table = extract_fonts(image_with_fonts(test_atlas_fonts(), test_bitmap_fonts()));
        CHECK(table.atlas_fonts == test_font_table().atlas_fonts);
        CHECK(table.bitmap_fonts == test_font_table().bitmap_fonts);
        CHECK(table.source == odl::data::SourceId{});
    }
    SUBCASE("finds no atlas font in a game without them") {
        const auto table = extract_fonts(image_with_fonts({}, test_bitmap_fonts()));
        CHECK(table.atlas_fonts.empty());
        CHECK(table.bitmap_fonts == test_font_table().bitmap_fonts);
    }
    SUBCASE("reports an atlas font that it does not know how to read") {
        const auto fails_with = [](const TestAtlasFont& font, const char* message) {
            auto fonts = test_atlas_fonts();
            fonts.push_back(font);
            CHECK_THROWS_WITH_AS(extract_fonts(image_with_fonts(fonts, test_bitmap_fonts())), message, FormatError);
        };
        const char* unknown_numbers = "fonts: the game gives an atlas font numbers that the importer does not know";
        fails_with({"Fonts\\DLII_Font20.FNT", -129, 4, 0, {}}, unknown_numbers);
        fails_with({"Fonts\\DLII_Font20.FNT", -2, 256, 0, {}}, unknown_numbers);
        fails_with({"Fonts\\DLII_Font20.FNT", -2, 4, 2, {}}, unknown_numbers);
        fails_with({"Fonts\\DLII_Font20.FNT", -2, 4, 0, 21},
                   "fonts: the game does not keep an atlas font under the number of its file");
        fails_with({"Fonts\\DLII_Font12.FNT", -2, 4, 0, {}}, "fonts: the game loads two atlas fonts of one number");
    }
    SUBCASE("reports bitmap fonts that are not kept by their slots") {
        const auto fails_with = [](const TestBitmapFont& font, const char* message) {
            auto fonts = test_bitmap_fonts();
            fonts.push_back(font);
            CHECK_THROWS_WITH_AS(extract_fonts(image_with_fonts({}, fonts)), message, FormatError);
        };
        const char* not_by_slot = "fonts: the game does not keep its bitmap fonts by their slots in one table";
        fails_with({"WIDE.FNT", "WIDE.P16", 9, 8, {}}, not_by_slot);
        fails_with({"WIDE.FNT", "", {}, {}, {}}, not_by_slot);
        fails_with({"WIDE.FNT", "", static_cast<std::uint32_t>(FontTable::max_bitmap_fonts), {}, {}}, not_by_slot);
        fails_with({"WIDE.FNT", "", 2, {}, {}}, "fonts: the game loads two bitmap fonts into one slot");
        // Only the slot that comes with a palette tells where the table starts.
        CHECK_THROWS_WITH_AS(extract_fonts(image_with_fonts({}, {{"DAKFNT11.FNT", "", 6, {}, {}}})), not_by_slot,
                             FormatError);
    }
    SUBCASE("reports colours that it cannot take for those of a whole font") {
        auto fonts = test_bitmap_fonts();
        // The tenth colour after this one is what the importer fills a palette with before the routine runs.
        fonts[0].first_colour = 0xF81F + 10;
        CHECK_THROWS_WITH_AS(extract_fonts(image_with_fonts({}, fonts)),
                             "fonts: the game makes only some of the colours of a bitmap font", FormatError);
    }
    SUBCASE("reports more bitmap fonts than there are slots") {
        auto fonts = test_bitmap_fonts();
        fonts.resize(FontTable::max_bitmap_fonts + 1, {"WIDE.FNT", "", 9, {}, {}});
        CHECK_THROWS_WITH_AS(extract_fonts(image_with_fonts({}, fonts)),
                             "fonts: the game loads more bitmap fonts than the importer knows", FormatError);
    }
    SUBCASE("reports an executable that loads no bitmap font") {
        const char* none = "fonts: no routine in the executable loads the bitmap fonts";
        CHECK_THROWS_WITH_AS(extract_fonts(image_with_code(from_hex("C3"))), none, FormatError);
        CHECK_THROWS_WITH_AS(extract_fonts(image_with_fonts(test_atlas_fonts(), {})), none, FormatError);
    }
}

PeImage image_with_icons(const TestIcons& icons, const TestIconCode& shape = {}) {
    const auto built = build_icon_code(code_address, data_address, icons, shape);
    const auto data_size = std::max<std::uint32_t>(0x1000, static_cast<std::uint32_t>(built.data.size()));
    return PeImage::parse(build_pe(image_base, {{".text", 0x1000, 0x1000, built.code, true},
                                                {".rdata", 0x2000, data_size, built.data, false}}));
}

TEST_CASE("extract_icons") {
    using odl::data::IconTable;
    using odl::importer::extract_icons;
    using Names = std::vector<std::string>;
    const char* unknown_way = "icons: the game loads the icons of its items in a way that the importer does not know";
    const char* too_few_names = "icons: the game loads more of the icons of its items than its table names";

    SUBCASE("reads the names that the loops build the paths of the icons from") {
        const auto table = extract_icons(image_with_icons(test_icons()));
        CHECK(table.item_icons == Names{"icon_tin_cup.bmp", "Salt&Pepper.BMP", "icon_rope_coil.bmp",
                                        "icon_tin_cup.bmp"});
        CHECK(table.class_icons == Names{"class_baker", "class_tinker", "class_nothing"});
        CHECK(table.skill_icons == Names{"skill_kneading", "skill_whistling", "skill_soldering", "skill_nothing"});
        CHECK(table.heraldry_icons == Names{"crest_oven", "crest_kettle"});
        CHECK(table.small_icons == Names{"small_unknown_clr", "small_broth_clr"});
        CHECK(table.grey_small_icons == Names{"small_unknown_clr", "small_broth_bw"});
        CHECK(table.source == odl::data::SourceId{});
    }
    SUBCASE("finds no icon in a game that builds no such path") {
        const auto table = extract_icons(image_with_code(from_hex("C3")));
        CHECK(table.item_icons.empty());
        CHECK(table.class_icons.empty());
        CHECK(table.skill_icons.empty());
        CHECK(table.heraldry_icons.empty());
        CHECK(table.small_icons.empty());
        CHECK(table.grey_small_icons.empty());
    }
    SUBCASE("reports small icons that do not come in pairs of two colours") {
        const char* no_pairs =
            "icons: the game loads the icons of its quick keys in a way that the importer does not know";
        TestIconCode shape;
        shape.grey_after = 0;
        CHECK_THROWS_WITH_AS(extract_icons(image_with_icons(test_icons(), shape)), no_pairs, FormatError);
        shape.grey_after = 8;
        CHECK_THROWS_WITH_AS(extract_icons(image_with_icons(test_icons(), shape)),
                             "icons: the game loads the icons of its quick keys from more than one table", FormatError);
        auto icons = test_icons();
        icons.small_icons.push_back("small_stew_clr");
        CHECK_THROWS_WITH_AS(extract_icons(image_with_icons(icons)), no_pairs, FormatError);
        icons = test_icons();
        icons.small_icons[3] = "../broth";
        CHECK_THROWS_WITH_AS(extract_icons(image_with_icons(icons)),
                             "icons: the game loads more of the icons of its quick keys than its table names",
                             FormatError);
    }
    SUBCASE("reports a loop that names no table of files") {
        TestIconCode no_table;
        no_table.names_table = false;
        CHECK_THROWS_WITH_AS(extract_icons(image_with_icons(test_icons(), no_table)), unknown_way, FormatError);
        CHECK_THROWS_WITH_AS(extract_icons(image_with_icons({})), unknown_way, FormatError);
    }
    SUBCASE("reports a loop that goes on after the names of files") {
        TestIconCode one_more;
        one_more.compared_with = 4 * 5;
        CHECK_THROWS_WITH_AS(extract_icons(image_with_icons(test_icons(), one_more)), too_few_names, FormatError);
        // A name that could lead out of the folder is none of a file.
        auto icons = test_icons();
        icons.items[1] = "..\\cup.bmp";
        CHECK_THROWS_WITH_AS(extract_icons(image_with_icons(icons)), too_few_names, FormatError);
        icons = test_icons();
        icons.skills[1] = "../whistling";
        CHECK_THROWS_WITH_AS(extract_icons(image_with_icons(icons)),
                             "icons: the game loads more of the icons of its skills than its table names", FormatError);
    }
    SUBCASE("reports a second table, and more names than a table of icons takes") {
        TestIconCode two_tables;
        two_tables.loads_second_table = true;
        CHECK_THROWS_WITH_AS(extract_icons(image_with_icons(test_icons(), two_tables)),
                             "icons: the game loads the icons of its items from more than one table", FormatError);
        TestIconCode endless;
        endless.compared_with = static_cast<std::uint32_t>(4 * (IconTable::max_icons + 1));
        CHECK_THROWS_WITH_AS(extract_icons(image_with_icons(test_icons(), endless)),
                             "icons: the game loads more of the icons of its items than the importer takes",
                             FormatError);
    }
}

TEST_CASE("extract_sky_models") {
    SUBCASE("finds the table through the routine that takes the sky from the clock and reads it to its end") {
        const auto table = extract_sky_models(image_with_sky(test_sky_models()));
        REQUIRE(table.skies() == 2);
        CHECK(table.file(0, 0) == "DOME_FAIR.GR2");
        CHECK(table.file(0, 3) == "DOME_GREY.GR2");
        CHECK(table.file(1, 1) == "DOME_EMBER.GR2");
        CHECK(table.file(1, 2) == "DOME_ROSE.GR2");
        CHECK(table.source == odl::data::SourceId{});
    }
    SUBCASE("ends the table at the first entry that names no file") {
        TestSkyCode without_end_marker;
        without_end_marker.after_table = 0;
        CHECK(extract_sky_models(image_with_sky(test_sky_models(), without_end_marker)).skies() == 2);
        auto files = test_sky_models();
        files.insert(files.end(), {"DOME_PITCH.GR2", "DOME_PITCH.GR2", "..\\DOME.GR2", "DOME_GREY.GR2"});
        CHECK_THROWS_WITH_AS(extract_sky_models(image_with_sky(files)),
                             "sky models: a table that does not hold a model for each weather", FormatError);
        files[10] = "DOME_PITCH.GR2";
        CHECK(extract_sky_models(image_with_sky(files)).skies() == 3);
    }
    SUBCASE("gives an empty table for a game whose code takes no sky from the clock") {
        CHECK(extract_sky_models(image_with_code(from_hex("C3"))).files.empty());
        TestSkyCode other_times;
        other_times.start_of_dusk = 1700;
        CHECK(extract_sky_models(image_with_sky(test_sky_models(), other_times)).files.empty());
        other_times = {};
        other_times.start_of_day = 500;
        CHECK(extract_sky_models(image_with_sky(test_sky_models(), other_times)).files.empty());
        other_times = {};
        other_times.start_of_night = 2100;
        CHECK(extract_sky_models(image_with_sky(test_sky_models(), other_times)).files.empty());
        CHECK(extract_sky_models(image_with_sky({})).files.empty());
    }
}

namespace {

PeImage image_with_encounters(const odl::data::EncounterTable& table, const TestEncounterCode& shape = {}) {
    return PeImage::parse(
        build_pe(image_base, {{".text", 0x1000, 0x1000, build_encounter_code(code_address, table, shape), true}}));
}

} // namespace

TEST_CASE("extract_encounters") {
    using odl::importer::extract_encounters;
    constexpr auto no_maker = "encounters: no routine in the executable makes the creatures of a random encounter";

    SUBCASE("finds the tables through the routine that takes the cells in their order") {
        CHECK(extract_encounters(image_with_encounters(test_encounters())) == test_encounters());
        TestEncounterCode from_second_cell;
        from_second_cell.reads_order_from_second_cell = true;
        CHECK(extract_encounters(image_with_encounters(test_encounters(), from_second_cell)) == test_encounters());
    }
    SUBCASE("reads as many tables as the places name") {
        auto fewer = test_encounters();
        fewer.overworld.fill(1);
        fewer.levels[2].table = 1;
        const auto table = extract_encounters(image_with_encounters(fewer));
        CHECK(table.tables.size() == 2);
        CHECK(table.tables[1] == test_encounters().tables[1]);
    }
    SUBCASE("refuses a game without such a routine, or one that goes by other tables") {
        CHECK_THROWS_WITH_AS(extract_encounters(image_with_code(from_hex("C3"))), no_maker, FormatError);
        TestEncounterCode no_water;
        no_water.reads_water_tables = false;
        CHECK_THROWS_WITH_AS(extract_encounters(image_with_encounters(test_encounters(), no_water)), no_maker,
                             FormatError);
        TestEncounterCode no_quiet_boxes;
        no_quiet_boxes.asks_for_quiet_boxes = false;
        CHECK_THROWS_WITH_AS(extract_encounters(image_with_encounters(test_encounters(), no_quiet_boxes)), no_maker,
                             FormatError);
        TestEncounterCode boxed_level;
        boxed_level.first_level_boxed = 1;
        CHECK_THROWS_WITH_AS(extract_encounters(image_with_encounters(test_encounters(), boxed_level)), no_maker,
                             FormatError);

        auto two_cells = test_encounters();
        two_cells.cell_order[4] = two_cells.cell_order[5];
        CHECK_THROWS_WITH_AS(extract_encounters(image_with_encounters(two_cells)), no_maker, FormatError);
        auto flat_box = test_encounters();
        flat_box.empty_boxes[0].max.y = flat_box.empty_boxes[0].min.y;
        CHECK_THROWS_WITH_AS(extract_encounters(image_with_encounters(flat_box)), no_maker, FormatError);
        auto unknown_segment = test_encounters();
        unknown_segment.levels[1].segment = 64;
        CHECK_THROWS_WITH_AS(extract_encounters(image_with_encounters(unknown_segment)), no_maker, FormatError);
    }
    SUBCASE("refuses tables of monsters that it cannot tell apart or make sense of") {
        constexpr auto unknown_layout = "encounters: tables of monsters laid out in a way the importer does not know";
        auto used_first_table = test_encounters();
        used_first_table.tables[0][0][0] = 5;
        CHECK_THROWS_WITH_AS(extract_encounters(image_with_encounters(used_first_table)), unknown_layout, FormatError);
        auto empty_water = test_encounters();
        empty_water.water_tables = {};
        CHECK_THROWS_WITH_AS(extract_encounters(image_with_encounters(empty_water)), unknown_layout, FormatError);
        auto negative = test_encounters();
        negative.tables[2][3][1] = 0x8000;
        CHECK_THROWS_WITH_AS(extract_encounters(image_with_encounters(negative)),
                             "encounters: a table with a monster that makes no sense", FormatError);
    }
}

PeImage image_with_tables(const TestTables& built, const TestTables& more = {}) {
    return PeImage::parse(build_pe(image_base, {{".text", 0x1000, 0x1000, built.code, true},
                                                {".rdata", 0x2000, 0x2000, built.data, false},
                                                {".text2", 0x4000, 0x1000, more.code, true},
                                                {".rdata2", 0x5000, 0x2000, more.data, false}}));
}

TEST_CASE("extract_character_rules") {
    using odl::data::CharacterRules;
    using odl::importer::extract_character_rules;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const auto rules = test_character_rules(steam);
        CHECK(extract_character_rules(image_with_tables(build_character_rules(0x402000, rules, steam))) == rules);
    }
    const auto rules = test_character_rules();
    const auto built = build_character_rules(0x402000, rules);

    SUBCASE("takes only a table that the code names") {
        const auto copy = build_character_rules(0x405000, rules);
        CHECK(extract_character_rules(image_with_tables(built, {{}, copy.data})) == rules);
        CHECK_THROWS_WITH_AS(extract_character_rules(image_with_tables(built, copy)),
                             "character rules: more than one place in the executable looks like the races",
                             FormatError);
        CHECK_THROWS_WITH_AS(extract_character_rules(image_with_tables({{}, built.data})),
                             "character rules: nothing in the executable looks like the races", FormatError);
    }
    SUBCASE("does not take the later rows of a table for another") {
        auto named_twice = built;
        constexpr std::uint32_t races_size = 25 * 6 * 4;
        constexpr std::uint32_t prices_at = 0x402000 + 4 + races_size + 4;
        constexpr std::uint32_t level_in_second_row = 12 + 8;
        ByteBuilder more;
        more.u8(0xB8).u32(prices_at + level_in_second_row);
        named_twice.code.insert(named_twice.code.end(), more.bytes.begin(), more.bytes.end());
        CHECK(extract_character_rules(image_with_tables(named_twice)) == rules);
    }
    SUBCASE("refuses a game whose tables have other rows") {
        const auto refused = [&](auto change, const std::string& table) {
            auto other = rules;
            change(other);
            CHECK_THROWS_WITH_AS(
                extract_character_rules(image_with_tables(build_character_rules(0x402000, other))),
                ("character rules: nothing in the executable looks like " + table).c_str(), FormatError);
        };
        refused([](CharacterRules& r) { r.races[3].attributes[2] = 0; }, "the races");
        refused([](CharacterRules& r) { r.races[7].resistances[5] = 101; }, "the races");
        refused([](CharacterRules& r) { r.skill_order[3] = r.skill_order[2]; }, "the list of skills");
        refused([](CharacterRules& r) { r.skills[5].price_factor = -1; }, "the prices of the skills");
        refused([](CharacterRules& r) { r.classes[4].skills[1] = 64; }, "the skills of the classes");
        refused([](CharacterRules& r) { r.classes[4].favoured_skills[0].price_factor = 1.0F; },
                "the skills that a class favours");
        refused([](CharacterRules& r) { r.classes[6].min_attributes[1] = 7; }, "what a class asks for");
        refused([](CharacterRules& r) { r.skills[4].description = r.skills[5].description; },
                "the descriptions of the skills");
        refused([](CharacterRules& r) { r.skills[4].description = 5 * 17; }, "the descriptions of the skills");
        refused([](CharacterRules& r) { r.classes[4].description += 2; }, "the descriptions of the classes");
    }
    SUBCASE("refuses a game with more prices than skills") {
        auto shorter = rules;
        shorter.skill_order.pop_back();
        CHECK_THROWS_WITH_AS(extract_character_rules(image_with_tables(build_character_rules(0x402000, shorter))),
                             "character rules: not a price for each skill", FormatError);
    }
    SUBCASE("takes the kit of a new character from the one routine that gives one by the class") {
        const auto no_kit = "character rules: no routine in the executable gives a new character a kit";
        auto without = rules;
        without.kit.clear();
        CHECK_THROWS_WITH_AS(extract_character_rules(image_with_tables(build_character_rules(0x402000, without))),
                             no_kit, FormatError);
        auto common_kit_only = rules;
        for (auto& each : common_kit_only.classes) {
            each.kit.clear();
            each.removed_items.clear();
        }
        CHECK_THROWS_WITH_AS(
            extract_character_rules(image_with_tables(build_character_rules(0x402000, common_kit_only))), no_kit,
            FormatError);

        auto other = rules;
        other.classes[2].kit.front().amount = 7;
        const auto second = build_kit_code(other, false);
        CHECK_THROWS_WITH_AS(extract_character_rules(image_with_tables(built, {second, {}})),
                             "character rules: more than one routine in the executable gives a new character a kit",
                             FormatError);
    }
}


TEST_CASE("extract_spells") {
    using odl::data::SpellTable;
    using odl::importer::extract_spells;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const auto table = test_spells(steam);
        CHECK(extract_spells(image_with_tables(build_spells(0x402000, table, steam))) == table);
    }
    const auto table = test_spells();
    const auto built = build_spells(0x402000, table);

    SUBCASE("takes only a table that the code names") {
        CHECK_THROWS_WITH_AS(extract_spells(image_with_tables({{}, built.data})),
                             "spells: nothing in the executable looks like the spells", FormatError);
        CHECK_THROWS_WITH_AS(extract_spells(image_with_tables(built, build_spells(0x405000, table))),
                             "spells: more than one place in the executable looks like the spells", FormatError);
    }
    SUBCASE("refuses a game whose tables have other rows") {
        auto other = table;
        other.spells[9].cast_time_ms = 30'000;
        CHECK_THROWS_WITH_AS(extract_spells(image_with_tables(build_spells(0x402000, other))),
                             "spells: nothing in the executable looks like the spells", FormatError);
        other = table;
        other.reagents[2].parts[1].kind = 64;
        CHECK_THROWS_WITH_AS(extract_spells(image_with_tables(build_spells(0x402000, other))),
                             "spells: nothing in the executable looks like the reagents that a spell is mixed from",
                             FormatError);
        other = table;
        other.stones[2].parts.clear();
        CHECK_THROWS_WITH_AS(extract_spells(image_with_tables(build_spells(0x402000, other))),
                             "spells: nothing in the executable looks like the stones of the rune spells", FormatError);
    }
}

TEST_CASE("extract_scene_rules") {
    using odl::data::SceneRules;
    using odl::importer::extract_scene_rules;
    const auto image_with = [](const TestSceneRulesImage& built, const TestSceneRulesImage& more = {}) {
        return PeImage::parse(build_pe(image_base, {{".text", 0x1000, 0x1000, built.code, true},
                                                    {".rdata", 0x2000, 0x1000, built.data, false},
                                                    {".text2", 0x3000, 0x1000, more.code, true},
                                                    {".rdata2", 0x4000, 0x1000, more.data, false}}));
    };
    const auto rules = test_scene_rules();
    const auto built = build_scene_rules(0x402000, rules);

    SUBCASE("finds each table by its rows") {
        CHECK(extract_scene_rules(image_with(built)) == rules);
    }
    SUBCASE("finds the Moon Bridges of Steam, whose rows have no name") {
        CHECK(extract_scene_rules(image_with(build_scene_rules(0x402000, rules, 0))) == rules);
    }
    SUBCASE("takes only a table that the code names") {
        const auto copy = build_scene_rules(0x404000, rules);
        CHECK(extract_scene_rules(image_with(built, {{}, copy.data})) == rules);
        CHECK_THROWS_WITH_AS(extract_scene_rules(image_with(built, copy)),
                             "scene rules: more than one place in the executable looks like the pools and the fires",
                             FormatError);
        CHECK_THROWS_WITH_AS(extract_scene_rules(image_with({{}, built.data})),
                             "scene rules: nothing in the executable looks like the pools and the fires", FormatError);
    }
    SUBCASE("refuses a game whose tables have other rows") {
        const auto refused = [&](const SceneRules& other, const std::string& table) {
            CHECK_THROWS_WITH_AS(extract_scene_rules(image_with(build_scene_rules(0x402000, other))),
                                 ("scene rules: nothing in the executable looks like " + table).c_str(), FormatError);
        };
        auto unknown_fire = rules;
        unknown_fire.fires[1].kind = odl::data::fire_kinds;
        refused(unknown_fire, "the pools and the fires");
        auto gap = rules;
        gap.pools[0] = {};
        refused(gap, "the pools and the fires");
        auto four_symbols = rules;
        four_symbols.trap_symbols[13] = 0b1111;
        refused(four_symbols, "the symbols of the traps");
        auto unseen = rules;
        unseen.beams[2].opacity = 0;
        refused(unseen, "the kinds of beam");
        auto moving_only = rules;
        moving_only.door_sounds[5].arrival = 0;
        refused(moving_only, "the sounds of the doors");
        auto crooked = rules;
        crooked.chess.squares[2][3].x += 1.0F;
        refused(crooked, "the places of the chessmen");
        auto leaning = rules;
        leaning.ladders[1].top.x += 1.0F;
        refused(leaning, "the ladders");
        auto two_levels = rules;
        two_levels.ladders[0].props[1].value = 200008;
        refused(two_levels, "the ladders");
        auto no_prop = rules;
        no_prop.passages[1].prop.value = 100000;
        refused(no_prop, "the passages");
        auto outside_levels = rules;
        outside_levels.passages[2].prop.value = 1600002;
        refused(outside_levels, "the passages");
        auto on_overworld = rules;
        on_overworld.passages[0].prop.value = 200061;
        refused(on_overworld, "the passages");
        auto unknown_segment = rules;
        unknown_segment.passages[1].segment = 64;
        refused(unknown_segment, "the passages");
        auto never_open = rules;
        never_open.spinners[1].open_time = 0;
        refused(never_open, "the props that spin");
        auto on_no_level = rules;
        on_no_level.spinners[0].prop.value = 4;
        refused(on_no_level, "the props that spin");
        auto unknown_kind = rules;
        unknown_kind.force_areas[0].kind = static_cast<odl::data::ForceArea::Kind>(7);
        refused(unknown_kind, "the force areas");
        auto to_no_waypoint = rules;
        to_no_waypoint.force_areas[0].waypoint = 0;
        refused(to_no_waypoint, "the force areas");
        auto far_string = rules;
        far_string.passages[1].string = 3756;
        refused(far_string, "the passages");
        auto twice = rules;
        twice.passages.push_back({99, {3}, 3512});
        refused(twice, "the passages");
        auto tenth_rune = rules;
        tenth_rune.moon_bridges[4].runes[0] = 9;
        refused(tenth_rune, "the Moon Bridges");
    }
}

PeImage image_with_effects(const std::vector<std::string_view>& textures,
                           const std::vector<odl::data::EmitterKind>& kinds, const TestEffectCode& shape = {}) {
    return PeImage::parse(build_pe(
        image_base, {{".text", 0x1000, 0x2000, build_effect_code(code_address, 0x403000, textures, kinds, shape), true},
                     {".bss", 0x3000, 0x1000, {}, false}}));
}

TEST_CASE("extract_effects") {
    using odl::data::EffectTable;
    using odl::importer::extract_effects;
    const auto check_table = [](const EffectTable& table) {
        REQUIRE(table.textures.size() == 12);
        CHECK(table.textures[0].empty());
        CHECK(table.textures[1] == "sparks/ember.al8");
        CHECK(table.textures[3].empty());
        CHECK(table.textures[4] == "sparks/smoke.al4");
        CHECK(table.textures[11] == "sparks/haze.al8");
        CHECK(table.emitters == test_emitter_kinds());
        CHECK(table.source == odl::data::SourceId{});
    };
    SUBCASE("names the textures through the routine that reports one it cannot load, and runs the set-up") {
        check_table(extract_effects(image_with_effects(test_effect_textures(), test_emitter_kinds())));
    }
    SUBCASE("finds which registers the routine takes the number and the buffer in") {
        TestEffectCode steam;
        steam.steam_registers = true;
        check_table(extract_effects(image_with_effects(test_effect_textures(), test_emitter_kinds(), steam)));
    }
    SUBCASE("needs the routine that reports a texture, and one that names enough of them") {
        TestEffectCode silent;
        silent.message = "ERROR: no such texture";
        CHECK_THROWS_WITH_AS(extract_effects(image_with_effects(test_effect_textures(), test_emitter_kinds(), silent)),
                             "effects: no routine in the executable names the file of an effect texture",
                             FormatError);
        auto few = test_effect_textures();
        few.resize(6);
        CHECK_THROWS_WITH_AS(extract_effects(image_with_effects(few, test_emitter_kinds())),
                             "effects: no routine in the executable names the file of an effect texture",
                             FormatError);
        auto odd = test_effect_textures();
        odd[2] = "sparks\\ember.bmp";
        odd[5] = "..\\ring.al8";
        const auto table = extract_effects(image_with_effects(odd, test_emitter_kinds()));
        CHECK(table.textures[2].empty());
        CHECK(table.textures[5].empty());
    }
    SUBCASE("takes for the set-up a run of stores that numbers its records and blends in a known way") {
        constexpr auto none = "effects: no routine in the executable sets up the kinds of particle emitter";
        TestEffectCode misnumbered;
        misnumbered.second_number = 2;
        CHECK_THROWS_WITH_AS(
            extract_effects(image_with_effects(test_effect_textures(), test_emitter_kinds(), misnumbered)), none,
            FormatError);
        TestEffectCode calling;
        calling.set_up_calls = true;
        CHECK_THROWS_WITH_AS(extract_effects(image_with_effects(test_effect_textures(), test_emitter_kinds(), calling)),
                             none, FormatError);
        TestEffectCode blending;
        blending.first_blend = 3;
        CHECK_THROWS_WITH_AS(
            extract_effects(image_with_effects(test_effect_textures(), test_emitter_kinds(), blending)), none,
            FormatError);
        auto one = test_emitter_kinds();
        one.resize(1);
        one[0].next.reset();
        CHECK_THROWS_WITH_AS(extract_effects(image_with_effects(test_effect_textures(), one)), none, FormatError);
    }
    SUBCASE("refuses a kind with a texture or a next kind that the game does not have") {
        constexpr auto lacking =
            "effects: a kind of emitter with a texture or a next kind that the game does not have";
        auto kinds = test_emitter_kinds();
        kinds[2].textures = {8, 12};
        CHECK_THROWS_WITH_AS(extract_effects(image_with_effects(test_effect_textures(), kinds)), lacking, FormatError);
        kinds = test_emitter_kinds();
        kinds[1].next = 3;
        CHECK_THROWS_WITH_AS(extract_effects(image_with_effects(test_effect_textures(), kinds)), lacking, FormatError);
    }
}

TEST_CASE("extract_prop_lights") {
    const auto check_lights = [](const PropLightTable& table) {
        REQUIRE(table.lights.size() == 5);
        CHECK(table.lights[0] == PropLight{{3, "", 0, 1, {0, 96, 0}, 2, 40, 0}, false, {0x30, 0x60, 0x90}, 1024});
        CHECK(table.lights[1] == PropLight{{3, "", 0, 1, {}, 0, 0, 12}, true, {0x10, 0x20, 0x30}, 320});
        CHECK(table.lights[2] == PropLight{{5, "Wick", 1, 0, {0, -24, 0}, 0, 0, 0}, true, {0xF0, 0xA0, 0x20}, 640});
        CHECK(table.lights[3] ==
              PropLight{{5, "Wick", 1, 0, {0, -24, 0}, 0, 0, 0}, true, {0xFF, 0xB4, 0x50}, 640, true});
        CHECK(table.lights[4] ==
              PropLight{{6, "Wick02", 0.5F, 0.5F, {10, 0, 0}, 0, 0, 0}, false, {0x00, 0x80, 0xFF}, 2048});
        CHECK(table.usual == LightFactors{1.25F, 0.5F, 0.75F});
        CHECK(table.model_lit_kinds == std::vector<std::uint16_t>{4, 6});
        CHECK(table.without_specular == std::vector<std::uint16_t>{2});
        CHECK(table.outdoor_model_lit_kinds == std::vector<std::uint16_t>{5, 6});
        CHECK(table.outdoors_without_highlight == std::vector<std::uint16_t>{3});
        CHECK(table.source == odl::data::SourceId{});
    };
    using Textures = std::array<std::optional<std::uint16_t>, 3>;

    SUBCASE("runs the routine for every kind and notes how the position of each light is made, and what it falls on") {
        check_lights(extract_prop_lights(image_with_props()));
    }
    SUBCASE("notes where a kind's emitter is made, unless at the prop, and the emitters that the records name") {
        const auto table = extract_prop_lights(image_with_props());
        CHECK(table.emitter_anchors == std::vector<PropAnchor>{{3, "", 0, 1, {}, 0, 0, 12},
                                                               {5, "Wick", 1, 0, {0, -24, 0}},
                                                               {6, "Wick02", 0.5F, 0.5F, {10, 0, 0}}});
        CHECK(table.emitter_setups ==
              std::vector<PropEmitterSetup>{{7, 1.0F, Textures{20}},
                                            {9, 2.5F, Textures{21, 22}},
                                            {0, 0.75F, Textures{std::nullopt, std::nullopt, 5}}});
    }
    SUBCASE("fails on an emitter with a texture that there cannot be") {
        TestPropCode shape;
        shape.emitter_texture = -2;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(shape)),
                             "prop lights: the game makes an emitter in a way the importer does not know", FormatError);
    }
    SUBCASE("takes the usual light factors as the code starts with them") {
        TestPropCode brighter;
        brighter.usual_ambient = 0.875F;
        CHECK(extract_prop_lights(image_with_props(brighter)).usual == LightFactors{1.25F, 0.5F, 0.875F});
        TestPropCode senseless;
        senseless.usual_ambient = -0.5F;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(senseless)),
                             "prop lights: light factors the importer cannot make sense of", FormatError);
    }
    SUBCASE("fails when nothing leads to a routine that lights props of some kind by numbers of their own") {
        const char* none = "prop lights: no routine in the executable lights a prop of some kind by its model";
        TestPropCode without_routine;
        without_routine.sets_factors = false;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(without_routine)), none, FormatError);
        TestPropCode without_notes;
        without_notes.notes_kinds = false;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(without_notes)), none, FormatError);
    }
    SUBCASE("fails on a kind that the routine lights in another way, and on code it cannot run") {
        TestPropCode out_of_order;
        out_of_order.factors_out_of_order = true;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(out_of_order)),
                             "prop lights: the game lights a prop of kind 6 in a way the importer does not know",
                             FormatError);
        TestPropCode darkened;
        darkened.takes_light_off = true;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(darkened)),
                             "prop lights: the game lights a prop of kind 2 in a way the importer does not know",
                             FormatError);
        TestPropCode unknown;
        unknown.unknown_factor_instruction = true;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(unknown)),
                             doctest::Contains("prop lights: the game lights a prop of kind 6 in a way the importer "
                                               "cannot follow (x86: unsupported instruction"),
                             FormatError);
    }
    SUBCASE("stands in for a C library's sine, cosine and square root") {
        TestPropCode with_library;
        with_library.library_functions = true;
        check_lights(extract_prop_lights(image_with_props(with_library)));
    }
    SUBCASE("finds the branch the routine takes where there is terrain by whichever global it tests") {
        TestPropCode compared;
        compared.compares_for_terrain = true;
        check_lights(extract_prop_lights(image_with_props(compared)));
    }
    SUBCASE("fails when the routine takes no other branch, or more than one") {
        TestPropCode indoors_alone;
        indoors_alone.lights_outdoors = false;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(indoors_alone)),
                             "prop lights: no way found by which the game lights a prop where there is terrain",
                             FormatError);
        TestPropCode three_ways;
        three_ways.lights_third_way = true;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(three_ways)),
                             "prop lights: the game lights a prop in more ways than the importer knows", FormatError);
    }
    SUBCASE("fails when no routine makes a prop and passes a light to a routine that stores it") {
        const char* none = "prop lights: no routine in the executable makes a prop and gives it a light";
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_code(from_hex("C3"))), none, FormatError);
        TestPropCode without_storing;
        without_storing.keeps_lights = false;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(without_storing)), none, FormatError);
    }
    SUBCASE("fails when the routine calls none that passes five arguments on to paint a light on walls") {
        TestPropCode without_paint;
        without_paint.paints_walls = false;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(without_paint)),
                             "prop lights: the routine that makes a prop calls none that paints a light on walls",
                             FormatError);
    }
    SUBCASE("fails when the routine passes on a light in a case that no run reaches") {
        const char* unreached = "prop lights: the game makes a light in a case the importer does not reach";
        TestPropCode behind_setting;
        behind_setting.light_behind_setting = true;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(behind_setting)), unreached, FormatError);
        TestPropCode painted_behind_setting;
        painted_behind_setting.paint_behind_setting = true;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(painted_behind_setting)), unreached, FormatError);
    }
    SUBCASE("fails on a painted light with the argument the game leaves at 0, or with a colour that is no integer") {
        const char* unknown =
            "prop lights: the game gives a prop of kind 5 a light in a way the importer does not know";
        TestPropCode with_number;
        with_number.painted_extra = 8.0F;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(with_number)), unknown, FormatError);
        TestPropCode divided_prop;
        divided_prop.painted_green = 180.5F;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(divided_prop)), unknown, FormatError);
        TestPropCode too_green;
        too_green.painted_green = 256.0F;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(too_green)), unknown, FormatError);
    }
    SUBCASE("fails on a light that is set apart from the others, and on code it cannot run") {
        TestPropCode special;
        special.special_light = true;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(special)),
                             "prop lights: the game gives a prop of kind 6 a light in a way the importer does not know",
                             FormatError);
        TestPropCode unknown;
        unknown.unknown_instruction = true;
        CHECK_THROWS_WITH_AS(extract_prop_lights(image_with_props(unknown)),
                             doctest::Contains("prop lights: the game makes a prop of kind 5 in a way the importer "
                                               "cannot follow (x86: unsupported instruction"),
                             FormatError);
    }
}

TEST_CASE("extract_models") {
    SUBCASE("runs the loader for each number and takes the scales and the light factors from the table") {
        const LightFactors plain{0.0F, 1.0F, 0.5F};
        const auto table = extract_models(image_with_models(test_models()));
        REQUIRE(table.models.size() == 6);
        CHECK(table.models[0] == Model{"", 8.0F, {}, {}, {}, plain});
        CHECK(table.models[1] == Model{"gate_post.grn", 7.5F, {}, {}, {}, plain});
        CHECK(table.models[2] == Model{"OldOak.GR2", 12.25F, {}, 1, 2, {0.6F, 0.0F, 1.9F}});
        CHECK(table.models[3] ==
              Model{"well_base.grn", 30.0F, {{100, "well_idle.grn"}, {90, "well_crank.grn"}}, {}, {}, plain});
        CHECK(table.models[4] == Model{"signboard", 2.0F, {}, {}, {}, plain});
        CHECK(table.models[5] == Model{"reed_bed.grn", 9.0F, {}, 2, {}, plain});
        CHECK(table.source == odl::data::SourceId{});
    }
    SUBCASE("ends where the loader is out of room when the table fills it") {
        TestModelCode full;
        full.room = 6;
        CHECK(extract_models(image_with_models(test_models(), full)).models.size() == 6);
    }
    SUBCASE("fails when no routine loads a model by its number") {
        const char* none = "models: no routine in the executable loads a model by its number";
        CHECK_THROWS_WITH_AS(extract_models(image_with_code(from_hex("C3"))), none, FormatError);
        CHECK_THROWS_WITH_AS(extract_models(image_with_models({{"", 8.0F}})), none, FormatError);
    }
    SUBCASE("fails when the game takes numbers up to somewhere else than the table's end") {
        const char* other_end = "models: the table ends where the game does not stop taking model numbers";
        TestModelCode longer;
        longer.refused_from = 7;
        CHECK_THROWS_WITH_AS(extract_models(image_with_models(test_models(), longer)), other_end, FormatError);
        TestModelCode shorter;
        shorter.refused_from = 5;
        CHECK_THROWS_WITH_AS(extract_models(image_with_models(test_models(), shorter)), other_end, FormatError);
    }
    SUBCASE("fails on records it does not know the layout of") {
        TestModelCode larger_records;
        larger_records.record_size = 104;
        CHECK_THROWS_WITH_AS(extract_models(image_with_models(test_models(), larger_records)),
                             "models: the names do not lie in a table the importer knows", FormatError);
        TestModelCode scale_elsewhere;
        scale_elsewhere.reads_scale = false;
        CHECK_THROWS_WITH_AS(extract_models(image_with_models(test_models(), scale_elsewhere)),
                             "models: the game reads a model's scale in a way the importer does not know",
                             FormatError);
        TestModelCode two_factors;
        two_factors.factors_read = 2;
        CHECK_THROWS_WITH_AS(extract_models(image_with_models(test_models(), two_factors)),
                             "models: the game reads a model's light factors in a way the importer does not know",
                             FormatError);
    }
    SUBCASE("fails on a record that is not a model") {
        const char* senseless = "models: a model the importer cannot make sense of";
        const auto fails_with = [&](const TestModel& model) {
            auto models = test_models();
            models[4] = model;
            CHECK_THROWS_WITH_AS(extract_models(image_with_models(models)), senseless, FormatError);
        };
        fails_with({"..\\signboard.gr2", 2.0F});
        fails_with({"sign board.gr2", 2.0F});
        fails_with({"signboard.gr2", 0.0F});
        fails_with({"signboard.gr2", std::numeric_limits<float>::infinity()});
        fails_with({"signboard.gr2", 2.0F, 0, 0, {0.0F, -1.0F, 0.5F}});
        fails_with({"signboard.gr2", 2.0F, 0, 0, {0.0F, 1.0F, std::numeric_limits<float>::quiet_NaN()}});
    }
}

TEST_CASE("extract_item_models") {
    SUBCASE("runs the loader for each number and takes the scales from the table") {
        const auto table = extract_item_models(image_with_item_models(test_item_models()));
        REQUIRE(table.models.size() == 4);
        CHECK(table.models[0] == ItemModel{"", 0.0F});
        CHECK(table.models[1] == ItemModel{"tin_cup.grn", 5.5F});
        CHECK(table.models[2] == ItemModel{"RustyKey.GR2", 6.0F});
        CHECK(table.models[3] == ItemModel{"lantern_small", 7.25F});
        CHECK(table.source == odl::data::SourceId{});
    }
    SUBCASE("ends where the loader is out of room when the table fills it") {
        TestItemModelCode full;
        full.room = 4;
        CHECK(extract_item_models(image_with_item_models(test_item_models(), full)).models.size() == 4);
    }
    SUBCASE("fails when no routine loads the model of an item by its number") {
        const char* none = "item models: no routine in the executable loads the model of an item by its number";
        CHECK_THROWS_WITH_AS(extract_item_models(image_with_code(from_hex("C3"))), none, FormatError);
        CHECK_THROWS_WITH_AS(extract_item_models(image_with_item_models({{"", 0.0F}})), none, FormatError);
        CHECK_THROWS_WITH_AS(extract_item_models(image_with_models(test_models())), none, FormatError);
        TestItemModelCode item_prop_code;
        item_prop_code.message = "DAKGRANNY_MAX_PROPMODELS EXCEEDED";
        CHECK_THROWS_WITH_AS(extract_item_models(image_with_item_models(test_item_models(), item_prop_code)), none,
                             FormatError);
    }
    SUBCASE("fails when the game takes numbers up to somewhere else than the table's end") {
        const char* other_end = "item models: the table ends where the game does not stop taking model numbers";
        TestItemModelCode longer;
        longer.refused_from = 5;
        CHECK_THROWS_WITH_AS(extract_item_models(image_with_item_models(test_item_models(), longer)), other_end,
                             FormatError);
        TestItemModelCode shorter;
        shorter.refused_from = 3;
        CHECK_THROWS_WITH_AS(extract_item_models(image_with_item_models(test_item_models(), shorter)), other_end,
                             FormatError);
    }
    SUBCASE("fails on records it does not know the layout of") {
        TestItemModelCode larger_records;
        larger_records.record_size = 88;
        CHECK_THROWS_WITH_AS(extract_item_models(image_with_item_models(test_item_models(), larger_records)),
                             "item models: the names do not lie in a table the importer knows", FormatError);
        TestItemModelCode scale_elsewhere;
        scale_elsewhere.reads_scale = false;
        CHECK_THROWS_WITH_AS(extract_item_models(image_with_item_models(test_item_models(), scale_elsewhere)),
                             "item models: the game reads a model's scale in a way the importer does not know",
                             FormatError);
    }
    SUBCASE("fails on a record that is not a model") {
        const char* senseless = "item models: a model the importer cannot make sense of";
        const auto fails_with = [&](const TestItemModel& model, std::size_t number = 2) {
            auto models = test_item_models();
            models[number] = model;
            CHECK_THROWS_WITH_AS(extract_item_models(image_with_item_models(models)), senseless, FormatError);
        };
        fails_with({"..\\key.gr2", 6.0F});
        fails_with({"rusty key.gr2", 6.0F});
        fails_with({"key.gr2", 0.0F});
        fails_with({"key.gr2", -6.0F});
        fails_with({"key.gr2", std::numeric_limits<float>::infinity()});
        fails_with({"", -1.0F}, 0);
        fails_with({"", std::numeric_limits<float>::quiet_NaN()}, 0);
    }
}

TEST_CASE("extract_effect_models") {
    SUBCASE("takes the names, the scales and the animations that the loader gives a model from other files") {
        const auto models = extract_effect_models(image_with_item_models(test_effect_models(), effect_model_code()));
        REQUIRE(models.size() == 3);
        CHECK(models[0] == Model{"dart.gr2", 8.0F, {}, {}, {}, {}});
        CHECK(models[1] == Model{"HaloBlue.GR2", 14.0F, {}, {}, {}, {}});
        CHECK(models[2] ==
              Model{"casket.grn", 6.5F, {{0, "lid_idle.gr2"}, {101, "lid_wake.gr2"}}, {}, {}, {}});
    }
    SUBCASE("fails when no routine loads the model of an effect, though one loads the models of items") {
        CHECK_THROWS_WITH_AS(extract_effect_models(image_with_item_models(test_item_models())),
                             "effect models: no routine in the executable loads the model of an effect by its number",
                             FormatError);
    }
    SUBCASE("fails on a record that is not a model") {
        for (const auto& senseless : {TestItemModel{"..\\halo.gr2", 14.0F}, TestItemModel{"halo.gr2", 0.0F}}) {
            auto models = test_effect_models();
            models[1] = senseless;
            CHECK_THROWS_WITH_AS(extract_effect_models(image_with_item_models(models, effect_model_code())),
                                 "effect models: a model the importer cannot make sense of", FormatError);
        }
    }
}

TEST_CASE("extract_bodies") {
    SUBCASE("tells the address of the routine that sets up the model of a body type") {
        CHECK(body_set_up_routine(image_with_bodies(test_body_types())) == code_address + body_set_up_at);
        CHECK_THROWS_AS(body_set_up_routine(image_with_code(from_hex("C3"))), FormatError);
    }
    using Animations = std::vector<Model::Animation>;

    SUBCASE("runs the set-up for each number up to the last that is not set up as body type 0") {
        const auto table = extract_bodies(image_with_bodies(test_body_types()));
        REQUIRE(table.body_types.size() == 7);
        const Animations guard{{0, "guard_idle.grn"}, {1, "guard_walk.grn"}, {40, "guard_hit.grn"}};
        CHECK(table.body_types[0] == BodyType{{"guard_base.grn", 7.5F, guard, {}, {}, {}}, {}, 0});
        CHECK(table.body_types[2] == BodyType{});
        CHECK(table.body_types[4].model ==
              Model{"oak_walker.GR2", 10.0F, {{0, "oak_idle.grn"}, {131, "oak_wake.grn"}}, 2, {}, {}});
        CHECK(table.source == odl::data::SourceId{});
    }
    SUBCASE("takes a name as the routine passes it on, in the order of the numbers") {
        const auto table = extract_bodies(image_with_bodies(test_body_types()));
        const Animations man{{0, "MANA_idle.grn"}, {1, "MANA_walk.grn"}, {70, "MANA_look.grn"}};
        CHECK(table.body_types[1].model == Model{"MANA_base.gr2", 7.2F, man, {}, {}, {}});
        CHECK(table.body_types[3].model == Model{"WOMA_base.gr2", 7.0F, {{0, "WOMA_idle.grn"}}, {}, {}, {}});
    }
    SUBCASE("a body type whose set-up names no model is no body type, whatever animations it gets") {
        CHECK(extract_bodies(image_with_bodies(test_body_types())).body_types[5] == BodyType{});
    }
    SUBCASE("keeps the style a body type is set up in apart from its own animations") {
        const auto table = extract_bodies(image_with_bodies(test_body_types()));
        CHECK(table.body_types[3].style == 2);
        CHECK(table.body_types[3].model.animations == Animations{{0, "WOMA_idle.grn"}});
        CHECK(table.body_types[6].style == 5);
        CHECK(table.body_types[6].model.animations == Animations{{0, "MANA_idle.grn"}, {9, "MANA_guard.grn"}});
        CHECK(!table.body_types[1].style);
    }
    SUBCASE("reads each style's animations for every body type and keeps each set once") {
        const auto table = extract_bodies(image_with_bodies(test_body_types()));
        REQUIRE(table.style_sets.size() == 2);
        CHECK(table.style_sets[0][0] == Animations{{9, "MANA_fists.grn"}, {11, "MANA_punch.grn"}});
        CHECK(table.style_sets[0][1].empty());
        CHECK(table.style_sets[0][2] == Animations{{9, "MANA_long_stance.grn"}, {10, "MANA_long_swing.grn"}});
        CHECK(table.style_sets[0][5] == Animations{{9, "MANA_staff_stance.grn"}});
        CHECK(table.style_sets[1][0] == Animations{{9, "WOMA_fists.grn"}, {11, "WOMA_punch.grn"}});
        CHECK(table.style_sets[1][5] == Animations{{9, "WOMA_staff_stance.grn"}});
        for (std::size_t number = 0; number < table.body_types.size(); ++number) {
            CHECK(table.body_types[number].style_set == (number == 3 ? 1 : 0));
        }
        CHECK(table.animations(table.body_types[6], table.body_types[6].style) ==
              Animations{{0, "MANA_idle.grn"}, {9, "MANA_staff_stance.grn"}});
    }
    SUBCASE("fails when no routine sets up a body type's model") {
        const char* none = "bodies: no routine in the executable sets up a body type's model";
        CHECK_THROWS_WITH_AS(extract_bodies(image_with_code(from_hex("C3"))), none, FormatError);
        TestBodyCode other_message;
        other_message.message = "DAKGRANNY_MAX_MODELS EXCEEDED";
        CHECK_THROWS_WITH_AS(extract_bodies(image_with_bodies(test_body_types(), test_styles(), other_message)), none,
                             FormatError);
        auto without_first = test_body_types();
        without_first[0] = {};
        CHECK_THROWS_WITH_AS(extract_bodies(image_with_bodies(without_first)), none, FormatError);
    }
    SUBCASE("fails when no routine gives and takes the animations of a style") {
        const char* none = "bodies: no routine in the executable gives a body type the animations of a style";
        TestBodyCode silent;
        silent.style_routine_complains = false;
        CHECK_THROWS_WITH_AS(extract_bodies(image_with_bodies(test_body_types(), test_styles(), silent)), none,
                             FormatError);
        TestBodyCode keeping;
        keeping.taking_away_hands_on_files = true;
        CHECK_THROWS_WITH_AS(extract_bodies(image_with_bodies(test_body_types(), test_styles(), keeping)), none,
                             FormatError);
        CHECK_THROWS_WITH_AS(extract_bodies(image_with_bodies(test_body_types(), {})), none, FormatError);
    }
    SUBCASE("fails on a body type that is not one") {
        const char* senseless = "bodies: a body type the importer cannot make sense of";
        const auto fails_with = [&](const TestBodyType& body_type) {
            auto body_types = test_body_types();
            body_types[4] = body_type;
            CHECK_THROWS_WITH_AS(extract_bodies(image_with_bodies(body_types)), senseless, FormatError);
        };
        fails_with({"..\\oak.gr2", 10.0F, {{0, "oak_idle.grn"}}});
        fails_with({"oak.gr2", 0.0F, {{0, "oak_idle.grn"}}});
        fails_with({"oak.gr2", 10.0F, {{0, "oak_idle.grn"}, {1, "oak idle.grn"}}});
        fails_with({"oak.gr2", 10.0F, {{0, "oak_idle.grn"}}, 7});
    }
}

TEST_CASE("extract_attachments") {
    const TestAttachments attachments;
    const std::size_t body_type_count = 7;

    SUBCASE("reads the sockets, what each body type has of them, the mirroring and the models shown in place") {
        const auto table = extract_attachments(image_with_attachments(attachments), body_type_count);
        const auto expected = attachments_as_imported(attachments, body_type_count);
        CHECK(table.sockets == expected.sockets);
        CHECK(table.body_types == expected.body_types);
        CHECK(table.other_body_types == expected.other_body_types);
        CHECK(table.replacements == expected.replacements);
        CHECK(table.shoulder_pairs == expected.shoulder_pairs);
        CHECK(table.picked_hair == expected.picked_hair);

        CHECK(table.rules(1) == AttachmentTable::BodyTypeRules{true, std::uint8_t{3}, 6, 5, {30, 31, 0, 30, 0, 30}});
        CHECK(table.rules(2) == AttachmentTable::BodyTypeRules{false, std::uint8_t{2}, 6, 5, {}});
        CHECK(table.rules(4) == AttachmentTable::BodyTypeRules{true, std::uint8_t{3}, 8, 7, {32, 0, 0, 33, 0, 0}});
        CHECK(table.rules(6) == AttachmentTable::BodyTypeRules{true, std::nullopt, 6, 5, {}});
        CHECK(table.other_body_types == AttachmentTable::BodyTypeRules{true, std::uint8_t{2}, 6, 5, {}});
        // The record that follows another of the same body type and model is never reached.
        CHECK(table.replacements.size() == 3);
        CHECK(table.shown_model(1, 40) == 41);
        CHECK(table.shoulder_pairs[1] == AttachmentTable::ShoulderPair{3, 20, 23, 24});
    }
    SUBCASE("reads the models that a player character shows of a helm and of shoulder pieces") {
        const auto table = extract_attachments(image_with_attachments(attachments), body_type_count);
        const auto expected = attachments_as_imported(attachments, body_type_count);
        CHECK(table.player_helms == expected.player_helms);
        CHECK(table.player_right_shoulders == expected.player_right_shoulders);
        CHECK(table.player_left_shoulders == expected.player_left_shoulders);
        // The second record of a model is never reached.
        REQUIRE(table.player_helms.size() == 2);
        CHECK(AttachmentTable::player_item_model(table.player_helms, 50, 3, true) == test_player_helm(0, 3, 1));
        CHECK(AttachmentTable::player_item_model(table.player_helms, 52, 0, false) == test_player_helm(1, 0, 0));
        CHECK(AttachmentTable::player_item_model(table.player_helms, 51, 0, false) == 51);
        CHECK(AttachmentTable::player_item_model(table.player_helms, 50, AttachmentTable::peoples, false) == 50);
        CHECK(AttachmentTable::player_item_model(table.player_right_shoulders, 20, 2, false) ==
              test_player_shoulder(false, 1, 2, 0));
        CHECK(AttachmentTable::player_item_model(table.player_left_shoulders, 60, 15, true) ==
              test_player_shoulder(true, 0, 15, 1));

        TestAttachmentCode shape;
        shape.have_players_own_models = false;
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(attachments, shape), body_type_count),
                             "attachments: no routines in the executable give the models that a player character shows",
                             FormatError);
        shape.have_players_own_models = true;
        shape.looks_up_player_left_shoulders = false;
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(attachments, shape), body_type_count),
                             "attachments: more tables of a player's models than the importer knows what to do with",
                             FormatError);
    }
    SUBCASE("reads the hair of every look of a body type whose hair goes by what a player character picks") {
        const auto table = extract_attachments(image_with_attachments(attachments), body_type_count);
        REQUIRE(table.picked_hair.size() == 1);
        CHECK(table.picked_hair[0].body_type == 5);
        CHECK(table.rules(5).hair == AttachmentTable::Hair{4, 0, 9, 0, 0, 0});
        CHECK(table.hair(5, {}) == table.rules(5).hair);
        CHECK(table.hair(5, {1, 0, 0}) == AttachmentTable::Hair{5, 0, 10, 0, 0, 0});
        CHECK(table.hair(5, {0, 1, 0}) == AttachmentTable::Hair{6, 0, 11, 0, 0, 0});
        CHECK(table.hair(5, {0, 0, 1}) == AttachmentTable::Hair{7, 0, 12, 0, 0, 0});
        CHECK(table.hair(5, {2, 6, 3}) == AttachmentTable::Hair{27, 0, 32, 0, 0, 0});
        CHECK(table.hair(1, {2, 6, 3}) == table.rules(1).hair);

        auto without_looks = attachments;
        without_looks.hair_by_looks = 2;
        CHECK(extract_attachments(image_with_attachments(without_looks), body_type_count).picked_hair.empty());
        CHECK(extract_attachments(image_with_attachments(attachments), 5).picked_hair.empty());

        auto no_item = attachments;
        no_item.hair.back().items[0] = 0xFFFF;
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(no_item), body_type_count),
                             "attachments: a look with hair that is no item", FormatError);
    }
    SUBCASE("finds a creature's body type in memory that the image does not hold") {
        const auto table =
            extract_attachments(image_with_attachments(attachments, {}, 0x70000000), body_type_count);
        CHECK(table.body_types == attachments_as_imported(attachments, body_type_count).body_types);
    }
    SUBCASE("reads as many rules as it is asked body types for") {
        CHECK(extract_attachments(image_with_attachments(attachments), 3).body_types ==
              attachments_as_imported(attachments, 3).body_types);
        CHECK_THROWS_WITH_AS(
            extract_attachments(image_with_attachments(attachments), AttachmentTable::max_body_types + 1),
            "attachments: more body types than the importer takes", FormatError);
    }
    SUBCASE("takes the table of sockets to be as long as names follow one another") {
        auto fewer = attachments;
        fewer.sockets.resize(7);
        fewer.low_left_shoulder = 4;
        CHECK(extract_attachments(image_with_attachments(fewer), body_type_count).sockets.size() == 7);

        auto without = attachments;
        without.sockets.front() = "HandBase";
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(without), body_type_count),
                             "attachments: no table in the executable names the bones that objects are attached to",
                             FormatError);
    }
    SUBCASE("fails where no routine attaches and none dresses as the game's do") {
        TestAttachmentCode shape;
        shape.message = "NOTHING TO ATTACH";
        const std::string no_dresser = "attachments: no routine in the executable dresses a creature";
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(attachments, shape), body_type_count),
                             no_dresser.c_str(), FormatError);
        shape = {};
        shape.other_attachments = 0;
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(attachments, shape), body_type_count),
                             no_dresser.c_str(), FormatError);
    }
    SUBCASE("fails where a socket that a body type is given is not of the table") {
        auto past_table = attachments;
        past_table.low_left_shoulder = 9;
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(past_table), body_type_count),
                             "attachments: no routine in the executable picks the sockets of a body type's shoulders",
                             FormatError);
        past_table = attachments;
        past_table.other_shield = 9;
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(past_table), body_type_count),
                             "attachments: no routine in the executable picks the socket of a body type's shield",
                             FormatError);
    }
    SUBCASE("fails where every body type has the same socket for its shield") {
        auto alike = attachments;
        alike.with_other_shield.clear();
        alike.without_shield.clear();
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(alike), body_type_count),
                             "attachments: no routine in the executable picks the socket of a body type's shield",
                             FormatError);
    }
    SUBCASE("fails where the maker of a creature's object marks none as mirrored") {
        TestAttachmentCode shape;
        shape.maker_marks_mirrored = false;
        CHECK_THROWS_WITH_AS(
            extract_attachments(image_with_attachments(attachments, shape), body_type_count),
            "attachments: no routine in the executable makes a creature's object as the importer knows it",
            FormatError);
    }
    SUBCASE("fails where no routine picks the hair of a creature that has picked none") {
        const char* none = "attachments: no routine in the executable picks a body type's hair";
        TestAttachmentCode shape;
        shape.dresser_picks_hair = false;
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(attachments, shape), body_type_count), none,
                             FormatError);
        // A routine that gives every body type the same hair, or gives hair to a body type the game does not have, is
        // not taken for the hair routine.
        auto bald = attachments;
        bald.hair.clear();
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(bald), body_type_count), none, FormatError);
        auto past_body_types = attachments;
        past_body_types.hair.push_back({0x7FF0, {30, 0, 0, 0, 0, 0}});
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(past_body_types), body_type_count), none,
                             FormatError);
        auto no_item = attachments;
        no_item.hair.front().items[1] = 0x10000;
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(no_item), body_type_count), none, FormatError);
    }
    SUBCASE("fails where the tables of the models shown in place are not read as the game reads them") {
        TestAttachmentCode shape;
        shape.looks_up_left_shoulders = false;
        CHECK_THROWS_WITH_AS(extract_attachments(image_with_attachments(attachments, shape), body_type_count),
                             "attachments: more tables of models than the importer knows what to do with",
                             FormatError);
        auto none = attachments;
        none.replacements.clear();
        CHECK_THROWS_WITH_AS(
            extract_attachments(image_with_attachments(none), body_type_count),
            "attachments: no routines in the executable give the model shown in place of an item's", FormatError);
    }
}

TEST_CASE("extract_body_textures") {
    using odl::data::TextureSwap;
    const TestAttachments attachments;
    const std::size_t body_type_count = 7;

    SUBCASE("reads the textures of each body type's armour and keeps each set of them once") {
        const auto table = extract_body_textures(image_with_attachments(attachments), body_type_count);
        const auto expected = body_textures_as_imported(attachments, body_type_count);
        CHECK(table.armour_sets == expected.armour_sets);
        CHECK(table.armour_set_of == expected.armour_set_of);
        CHECK(table.armour_set_of_other_body_types == expected.armour_set_of_other_body_types);

        // The armour sets of the other body types, of the elves and of the female body types.
        REQUIRE(table.armour_sets.size() == 3);
        CHECK(table.armour_set_of == std::vector<std::uint16_t>{0, 0, 0, 1, 0, 2, 1});
        CHECK(*table.armour(0, 1, BodyTextureTable::Torso) == TextureSwap{"mTorso", "armour/man/", "mK01Torso"});
        CHECK(*table.armour(3, 18, BodyTextureTable::Waist) == TextureSwap{"eWaist", "armour/elf/", "eK18Waist"});
        CHECK(*table.armour(5, 7, BodyTextureTable::Hands) == TextureSwap{"wHands", "armour/woman/", "wK07Hands"});
        CHECK(*table.armour(6, 7, BodyTextureTable::Feet) == *table.armour(3, 7, BodyTextureTable::Feet));
        CHECK(*table.armour(900, 2, BodyTextureTable::Legs) == TextureSwap{"mLegs", "armour/man/", "mK02Legs"});
    }
    SUBCASE("reads the variants of the body types that have them, from the table's start to the end the code names") {
        const auto table = extract_body_textures(image_with_attachments(attachments), body_type_count);
        const auto expected = body_textures_as_imported(attachments, body_type_count);
        CHECK(table.variant_folder == "grn_texture/monster/");
        CHECK(table.variants == expected.variants);

        REQUIRE(table.variants.size() == 2);
        CHECK(table.variants[1].body_type == 25);
        CHECK(*table.variant(25, BodyTextureTable::Head, 2) ==
              TextureSwap{"bearhead", "grn_texture/monster/", "bearheadold"});
        CHECK(*table.variant(25, BodyTextureTable::Boots, 2) ==
              TextureSwap{"bearfeet", "grn_texture/monster/", "bearfeetmud"});
        CHECK(!table.variant(25, BodyTextureTable::Boots, 1));
        CHECK(!table.variant(25, BodyTextureTable::Head, 3));
        CHECK(!table.variant(26, BodyTextureTable::Head, 1));

        auto three = attachments;
        three.variants.push_back({{7, {"owleyes", {"owleyesshut"}}}});
        const auto longer = extract_body_textures(image_with_attachments(three), body_type_count);
        REQUIRE(longer.variants.size() == 3);
        CHECK(*longer.variant(26, BodyTextureTable::Eyes, 1) ==
              TextureSwap{"owleyes", "grn_texture/monster/", "owleyesshut"});
    }
    SUBCASE("reads what the body types of a player character take by its skin and the colour of its hair") {
        const auto table = extract_body_textures(image_with_attachments(attachments), body_type_count);
        CHECK(table.player_bodies == body_textures_as_imported(attachments, body_type_count).player_bodies);

        REQUIRE(table.player_bodies.size() == 2);
        CHECK(table.player_body(0) == nullptr);
        const auto* male = table.player_body(1);
        const auto* female = table.player_body(5);
        REQUIRE(male != nullptr);
        REQUIRE(female != nullptr);
        CHECK(male->armour[0][0][BodyTextureTable::Torso] == TextureSwap{"mTorso", "armour/man/", "mK00Torso"});
        CHECK(female->armour[0][0][BodyTextureTable::Waist] == TextureSwap{"wWaist", "armour/woman/", "wK00Waist"});
        CHECK(male->armour[0][18] == table.armour_sets[0][17]);
        CHECK(male->armour[1][7][BodyTextureTable::Hands] == TextureSwap{"eHands", "armour/elf/", "eK07Hands"});
        CHECK(male->armour[2][7][BodyTextureTable::Hands] == TextureSwap{"wHands", "armour/woman/", "wK07Hands"});
        // The head routine only replaces what has changed since its last call, so each look is requested after a
        // different one.
        CHECK(male->head[0][0] ==
              std::vector<TextureSwap>{{"Face", "heads/", "FaceFair"}, {"Scalp", "heads/", "ScalpBlack"}});
        CHECK(female->head[2][3] ==
              std::vector<TextureSwap>{{"Face", "heads/", "FaceGrey"}, {"Scalp", "heads/", "ScalpRed"}});
        CHECK(extract_body_textures(image_with_attachments(attachments), 4).player_bodies.size() == 1);
    }
    SUBCASE("fails where no routine, or more than one, names the textures of a player's head") {
        const char* none = "body textures: no routine in the executable names the textures of a player's head";
        TestAttachmentCode shape;
        shape.has_player_heads = false;
        CHECK_THROWS_WITH_AS(extract_body_textures(image_with_attachments(attachments, shape), body_type_count), none,
                             FormatError);
        auto no_players = attachments;
        no_players.players.clear();
        CHECK_THROWS_WITH_AS(extract_body_textures(image_with_attachments(no_players), body_type_count), none,
                             FormatError);
        shape = {};
        shape.heads_named_twice = true;
        CHECK_THROWS_WITH_AS(extract_body_textures(image_with_attachments(attachments, shape), body_type_count),
                             "body textures: more than one routine names the textures of a player's head", FormatError);
    }
    SUBCASE("fails where a look of a player takes a texture that is no name") {
        auto no_face = attachments;
        no_face.faces[2] = "face/grey";
        CHECK_THROWS_WITH_AS(extract_body_textures(image_with_attachments(no_face), body_type_count),
                             "body textures: a head without the textures of a look", FormatError);
        auto no_torso = attachments;
        no_torso.bare_torso = "?bare/torso";
        CHECK_THROWS_WITH_AS(extract_body_textures(image_with_attachments(no_torso), body_type_count),
                             "body textures: a player without the textures of a skin", FormatError);
    }
    SUBCASE("reads as many body types as it is asked for") {
        CHECK(extract_body_textures(image_with_attachments(attachments), 4).armour_set_of ==
              std::vector<std::uint16_t>{0, 0, 0, 1});
        CHECK_THROWS_WITH_AS(
            extract_body_textures(image_with_attachments(attachments), BodyTextureTable::max_body_types + 1),
            "body textures: more body types than the importer takes", FormatError);
    }
    SUBCASE("fails where the dresser calls no routine that names the textures of armour") {
        TestAttachmentCode shape;
        shape.dresser_names_armour = false;
        CHECK_THROWS_WITH_AS(
            extract_body_textures(image_with_attachments(attachments, shape), body_type_count),
            "body textures: no routine in the executable names the textures of a kind of armour", FormatError);
        // A folder that leads out of the game's is no folder.
        auto elsewhere = attachments;
        elsewhere.armour_folder = "../armour/";
        CHECK_THROWS_WITH_AS(
            extract_body_textures(image_with_attachments(elsewhere), body_type_count),
            "body textures: no routine in the executable names the textures of a kind of armour", FormatError);
        auto one_elsewhere = attachments;
        one_elsewhere.armour_body_types[1].folder = "armour\\woman/";
        CHECK_THROWS_WITH_AS(extract_body_textures(image_with_attachments(one_elsewhere), body_type_count),
                             "body textures: a body type without textures of armour", FormatError);
    }
    SUBCASE("fails where the dresser calls two routines that name the textures of armour") {
        TestAttachmentCode shape;
        shape.armour_named_twice = true;
        CHECK_THROWS_WITH_AS(
            extract_body_textures(image_with_attachments(attachments, shape), body_type_count),
            "body textures: more than one routine names the textures of a kind of armour", FormatError);
    }
    SUBCASE("fails where the dresser does not read its variants as the game's does") {
        TestAttachmentCode shape;
        shape.variant_folder = "grn_texture/creature/";
        CHECK_THROWS_WITH_AS(
            extract_body_textures(image_with_attachments(attachments, shape), body_type_count),
            "body textures: the routine that dresses a creature names no folder of variants", FormatError);
        shape = {};
        shape.dresser_reads_variants = false;
        CHECK_THROWS_WITH_AS(
            extract_body_textures(image_with_attachments(attachments, shape), body_type_count),
            "body textures: the routine that dresses a creature reads no table of variants", FormatError);
        // The first name of the table is that of a texture.
        auto nameless = attachments;
        nameless.variants.front().clear();
        CHECK_THROWS_WITH_AS(
            extract_body_textures(image_with_attachments(nameless), body_type_count),
            "body textures: the routine that dresses a creature reads no table of variants", FormatError);
        auto no_name = attachments;
        no_name.variants.back()[3].substitutes[1] = "bear/feet";
        CHECK_THROWS_WITH_AS(extract_body_textures(image_with_attachments(no_name), body_type_count),
                             "body textures: a variant without a substitute's name", FormatError);
    }
}

TEST_CASE("extract_texture_rules") {
    using Named = TextureRules::Named;

    SUBCASE("takes the names the routine lists with what it gives each, but for those it gives nothing") {
        const auto rules = extract_texture_rules(image_with_textures(test_texture_names()));
        REQUIRE(rules.names.size() == 5);
        CHECK(rules.names[0] == Named{"FENCEWIRE", TextureTraits::AlphaTested | TextureTraits::DoubleSided});
        CHECK(rules.names[1] == Named{"OakLeaves", TextureTraits::AlphaTested});
        CHECK(rules.names[2] == Named{"BANNERSILK", TextureTraits::DoubleSided});
        CHECK(rules.names[3] == Named{"SMOKEPUFF", TextureTraits::AlphaBlended});
        CHECK(rules.names[4] == Named{"REEDTOPS", TextureTraits::AlphaTested | TextureTraits::Foliage});
        CHECK(rules.source == odl::data::SourceId{});
    }
    SUBCASE("fails when no routine reads a texture's traits from its name") {
        const char* none = "textures: no routine in the executable reads a texture's traits from its name";
        CHECK_THROWS_WITH_AS(extract_texture_rules(image_with_code(from_hex("C3"))), none, FormatError);
        TestTextureCode other_plain_format;
        other_plain_format.format_without_alpha = 1;
        CHECK_THROWS_WITH_AS(extract_texture_rules(image_with_textures(test_texture_names(), other_plain_format)), none,
                             FormatError);
    }
    SUBCASE("fails when the routine does not read names as TextureRules does") {
        TestTextureCode one_more_tag;
        one_more_tag.extra_tag = "WAVE";
        CHECK_THROWS_WITH_AS(
            extract_texture_rules(image_with_textures(test_texture_names(), one_more_tag)),
            "textures: the game looks for tags at the start of a name that are not the ones the importer knows",
            FormatError);
        TestTextureCode masks_two_sided;
        masks_two_sided.mask_tag_flags = 0x02;
        CHECK_THROWS_WITH_AS(extract_texture_rules(image_with_textures(test_texture_names(), masks_two_sided)),
                             "textures: the game reads the name 'MASK' in a way the importer does not know",
                             FormatError);
        TestTextureCode other_letter;
        other_letter.backwards = 'M';
        CHECK_THROWS_WITH_AS(extract_texture_rules(image_with_textures(test_texture_names(), other_letter)),
                             "textures: the game reads the name 'SCRGN' in a way the importer does not know",
                             FormatError);
        TestTextureCode other_alpha_format;
        other_alpha_format.format_with_alpha = 1;
        CHECK_THROWS_WITH_AS(
            extract_texture_rules(image_with_textures(test_texture_names(), other_alpha_format)),
            "textures: the game picks a texture's pixel format in a way the importer does not know", FormatError);
    }
    SUBCASE("fails on a listed name it cannot make sense of") {
        const char* senseless = "textures: a listed name the importer cannot make sense of";
        const auto fails_with = [](const TestTextureName& name, const char* message) {
            CAPTURE(name.name);
            CHECK_THROWS_WITH_AS(extract_texture_rules(image_with_textures({test_texture_names().front(), name})),
                                 message, FormatError);
        };
        fails_with({"SIGN BOARD", 0x02, 0}, senseless);
        fails_with({"SCRAP1N2_BROOK", 0x02, 0}, senseless);
        const std::string too_long(TextureRules::max_name_length + 1, 'W');
        fails_with({too_long, 0x02, 0}, senseless);
        fails_with({"GLASSPANE", 0x80, 0}, "textures: the game gives a texture a trait the importer does not know");
    }
}

TEST_CASE("import") {
    const TemporaryDirectory game;
    const TemporaryDirectory imported;
    const auto executable = game_executable();
    odl::formats::write_file(game.path / "DLords.EXE", executable);

    SUBCASE("writes tables that name the executable they came from") {
        CHECK(import_needed(game.path, imported.path));
        import_game(game.path, imported.path);
        CHECK(!import_needed(game.path, imported.path));

        const auto table = ItemTable::parse(odl::formats::read_file(imported.path / ItemTable::file_name));
        CHECK(table.source == odl::data::SourceId::of(executable));
        REQUIRE(table.count() == item_count);
        CHECK(table.item(2).value == test_value(2));
        CHECK(table.item(3).world_model == 3);
        CHECK(!table.item(undefined_item).exists());

        const auto item_models =
            ItemModelTable::parse(odl::formats::read_file(imported.path / ItemModelTable::file_name));
        CHECK(item_models.source == odl::data::SourceId::of(executable));
        REQUIRE(item_models.models.size() == 4);
        CHECK(*item_models.find(3) == ItemModel{"lantern_small", 7.25F});

        const auto segments = SegmentTable::parse(odl::formats::read_file(imported.path / SegmentTable::file_name));
        CHECK(segments.source == odl::data::SourceId::of(executable));
        REQUIRE(segments.segment(5).levels.size() == 2);
        CHECK(segments.segment(5).levels[1].name == "INTERIOR_INN23");
        CHECK(segments.segment(5).levels[1].objects == "INN_AT_NIGHT");
        CHECK(segments.segment(5).settings->water_texture == "pool00.bmp");
        CHECK(segments.segment(0).settings->terrain);
        CHECK(segments.segment(0).arrival_by(2) == odl::data::SegmentArrival{105600, 0, 121000, 295});
        CHECK(segments.segment(5).arrival == odl::data::SegmentArrival{52700, -64, 50499, 0});
        CHECK(segments.segment(5).settings_on(2).view_distance == 32768.0F);
        REQUIRE(segments.fog_colours.size() == 4);
        CHECK(segments.fog_colours[1].day == odl::data::FogColour::Rgb{48, 108, 120});
        CHECK(segments.daylight_at(7.5F) == 0.625F);

        const auto sprites = SpriteKindTable::parse(odl::formats::read_file(imported.path / SpriteKindTable::file_name));
        CHECK(sprites.source == odl::data::SourceId::of(executable));
        REQUIRE(sprites.kinds.size() == 3);
        CHECK(sprites.kind(2) == SpriteKind{"THISTLE.AL8", 1280.0F, 0.25F});

        const auto models = ModelTable::parse(odl::formats::read_file(imported.path / ModelTable::file_name));
        CHECK(models.source == odl::data::SourceId::of(executable));
        REQUIRE(models.models.size() == 6);
        CHECK(models.model(2) == Model{"OldOak.GR2", 12.25F, {}, 1, 2, {0.6F, 0.0F, 1.9F}});
        CHECK(models.model(3).animations.size() == 2);

        const auto textures = TextureRules::parse(odl::formats::read_file(imported.path / TextureRules::file_name));
        CHECK(textures.source == odl::data::SourceId::of(executable));
        REQUIRE(textures.names.size() == 5);
        CHECK(textures.traits_of("oakleaves.tga").flags == TextureTraits::AlphaTested);

        const auto bodies = BodyTable::parse(odl::formats::read_file(imported.path / BodyTable::file_name));
        CHECK(bodies.source == odl::data::SourceId::of(executable));
        REQUIRE(bodies.body_types.size() == 7);
        CHECK(bodies.body_type(4).model.leaves == 2);
        CHECK(bodies.style_sets.size() == 2);

        const auto prop_lights =
            PropLightTable::parse(odl::formats::read_file(imported.path / PropLightTable::file_name));
        CHECK(prop_lights.source == odl::data::SourceId::of(executable));
        REQUIRE(prop_lights.lights.size() == 5);
        CHECK(prop_lights.lights[2].bone == "Wick");

        const auto attachments =
            AttachmentTable::parse(odl::formats::read_file(imported.path / AttachmentTable::file_name));
        CHECK(attachments.source == odl::data::SourceId::of(executable));
        CHECK(attachments.sockets.size() == 9);
        // One rule for each entry of the body table.
        REQUIRE(attachments.body_types.size() == 7);
        CHECK(!attachments.rules(5).is_odd_mirrored);
        CHECK(attachments.shoulder_pairs.size() == 2);
        CHECK(attachments.rules(4).hair[3] == 33);

        const auto body_textures =
            BodyTextureTable::parse(odl::formats::read_file(imported.path / BodyTextureTable::file_name));
        CHECK(body_textures.source == odl::data::SourceId::of(executable));
        CHECK(body_textures.armour_sets.size() == 3);
        REQUIRE(body_textures.armour_set_of.size() == 7);
        CHECK(body_textures.armour(5, 2, BodyTextureTable::Legs)->substitute == "wK02Legs");
        CHECK(body_textures.variants.size() == 2);

        const auto actions = ActionTable::parse(odl::formats::read_file(imported.path / ActionTable::file_name));
        CHECK(actions.source == odl::data::SourceId::of(executable));
        CHECK(actions.plays(4, 0).size() == 2);

        const auto animation_sounds =
            AnimationSoundTable::parse(odl::formats::read_file(imported.path / AnimationSoundTable::file_name));
        CHECK(animation_sounds.source == odl::data::SourceId::of(executable));
        REQUIRE(animation_sounds.body_types.size() == 7);
        CHECK(animation_sounds.track(1, 0, true).size() == 2);

        const auto fonts = FontTable::parse(odl::formats::read_file(imported.path / FontTable::file_name));
        CHECK(fonts.source == odl::data::SourceId::of(executable));
        CHECK(fonts.atlas_fonts == test_font_table().atlas_fonts);
        CHECK(fonts.bitmap_fonts == test_font_table().bitmap_fonts);

        using odl::data::IconTable;
        const auto icons = IconTable::parse(odl::formats::read_file(imported.path / IconTable::file_name));
        CHECK(icons.source == odl::data::SourceId::of(executable));
        REQUIRE(icons.item_icons.size() == 4);
        CHECK(icons.item_icons[1] == "Salt&Pepper.BMP");
        CHECK(icons.skill_icons.size() == 4);
        CHECK(icons.small_icons.size() == 2);

        const auto sky_models = SkyModelTable::parse(odl::formats::read_file(imported.path / SkyModelTable::file_name));
        CHECK(sky_models.source == odl::data::SourceId::of(executable));
        REQUIRE(sky_models.skies() == 2);
        CHECK(sky_models.file(1, 2) == "DOME_ROSE.GR2");

        const auto effects =
            odl::data::EffectTable::parse(odl::formats::read_file(imported.path / odl::data::EffectTable::file_name));
        CHECK(effects.source == odl::data::SourceId::of(executable));
        CHECK(effects.textures.size() == 12);
        CHECK(effects.emitters == test_emitter_kinds());
        REQUIRE(effects.models.size() == 3);
        CHECK(effects.models[1] == Model{"HaloBlue.GR2", 14.0F, {}, {}, {}, {}});

        auto encounters = test_encounters();
        encounters.source = odl::data::SourceId::of(executable);
        CHECK(odl::data::EncounterTable::parse(
                  odl::formats::read_file(imported.path / odl::data::EncounterTable::file_name)) == encounters);

        auto scene_rules = test_scene_rules();
        scene_rules.source = odl::data::SourceId::of(executable);
        CHECK(odl::data::SceneRules::parse(
                  odl::formats::read_file(imported.path / odl::data::SceneRules::file_name)) == scene_rules);

        auto character_rules = test_character_rules();
        character_rules.source = odl::data::SourceId::of(executable);
        CHECK(odl::data::CharacterRules::parse(odl::formats::read_file(
                  imported.path / odl::data::CharacterRules::file_name)) == character_rules);

        auto spells = test_spells();
        spells.source = odl::data::SourceId::of(executable);
        CHECK(odl::data::SpellTable::parse(
                  odl::formats::read_file(imported.path / odl::data::SpellTable::file_name)) == spells);
    }
    SUBCASE("is needed again when the executable changes or the import is damaged") {
        import_game(game.path, imported.path);
        auto changed = executable;
        changed.push_back(std::byte{0});
        odl::formats::write_file(game.path / "DLords.EXE", changed);
        CHECK(import_needed(game.path, imported.path));

        import_game(game.path, imported.path);
        for (const auto name : imported_files()) {
            CAPTURE(name);
            const auto file = odl::formats::read_file(imported.path / name);
            odl::formats::write_file(imported.path / name, from_hex("00 01 02"));
            CHECK(import_needed(game.path, imported.path));
            std::filesystem::remove(imported.path / name);
            CHECK(import_needed(game.path, imported.path));
            odl::formats::write_file(imported.path / name, file);
            CHECK(!import_needed(game.path, imported.path));
        }
        const std::filesystem::directory_iterator written(imported.path);
        CHECK(std::distance(begin(written), end(written)) == std::ssize(imported_files()));
    }
    SUBCASE("fails when a body type has hair that is no item of the table") {
        TestAttachments attachments;
        attachments.hair.back().items[0] = item_count + 1;
        odl::formats::write_file(game.path / "DLords.EXE",
                                 game_executable(test_models(), test_body_types(), third_item_model,
                                                 attachments));
        CHECK_THROWS_WITH_AS(import_game(game.path, imported.path),
                             "import: a body type has hair that the game does not have", FormatError);
        // The same for the hair that a player character's looks pick.
        attachments.hair.back().items[0] = item_count;
        odl::formats::write_file(game.path / "DLords.EXE",
                                 game_executable(test_models(), test_body_types(), third_item_model,
                                                 attachments));
        CHECK_THROWS_WITH_AS(import_game(game.path, imported.path),
                             "import: a body type has hair that the game does not have", FormatError);
        CHECK(!std::filesystem::exists(imported.path / AttachmentTable::file_name));
    }
    SUBCASE("fails when an item lies in the world as a model that the table of item models lacks") {
        odl::formats::write_file(game.path / "DLords.EXE", game_executable(test_models(), test_body_types(), 4));
        CHECK_THROWS_WITH_AS(import_game(game.path, imported.path),
                             "import: an item is drawn as a model that the game does not have", FormatError);
        CHECK(!std::filesystem::exists(imported.path / ItemTable::file_name));
        CHECK(!std::filesystem::exists(imported.path / ItemModelTable::file_name));
    }
    SUBCASE("fails when a model has leaves of a sprite kind that the table of kinds lacks") {
        auto models = test_models();
        models[5].leaves = 3;
        odl::formats::write_file(game.path / "DLords.EXE", game_executable(models));
        CHECK_THROWS_WITH_AS(import_game(game.path, imported.path),
                             "import: a model has leaves of a sprite kind that the game does not have", FormatError);
        CHECK(!std::filesystem::exists(imported.path / ModelTable::file_name));

        auto body_types = test_body_types();
        body_types[4].leaves = 3;
        odl::formats::write_file(game.path / "DLords.EXE", game_executable(test_models(), body_types));
        CHECK_THROWS_WITH_AS(import_game(game.path, imported.path),
                             "import: a model has leaves of a sprite kind that the game does not have", FormatError);
        CHECK(!std::filesystem::exists(imported.path / BodyTable::file_name));
    }
    SUBCASE("fails on an executable that lacks one of the tables") {
        odl::formats::write_file(game.path / "DLords.EXE", executable_with_code(builder_code()));
        CHECK_THROWS_AS(import_game(game.path, imported.path), FormatError);
        CHECK(!std::filesystem::exists(imported.path / ItemTable::file_name));
    }
    SUBCASE("fails without a game executable") {
        const TemporaryDirectory empty;
        CHECK_THROWS_AS(find_game_executable(empty.path), FormatError);
        CHECK_THROWS_AS(import_game(empty.path, imported.path), FormatError);
    }
}
