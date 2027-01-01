#include "byte_builder.h"

#include "engine/formats/al_texture.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/code_file.h"
#include "engine/formats/configuration.h"
#include "engine/formats/font.h"
#include "engine/formats/npc_pak.h"
#include "engine/formats/sound_table.h"
#include "engine/formats/string_table.h"
#include "engine/formats/text.h"
#include "engine/formats/text_pak.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

using namespace odl::formats;

TEST_CASE("ByteReader reads little-endian values and rejects overruns") {
    const auto data = ByteBuilder().u32(0x11223344).u16(0xBEEF).bytes;
    ByteReader reader(data);
    CHECK(reader.read<std::uint32_t>() == 0x11223344);
    CHECK(reader.read<std::uint16_t>() == 0xBEEF);
    CHECK(reader.at_end());
    CHECK_THROWS_AS(reader.read<std::uint8_t>(), FormatError);
    CHECK_THROWS_AS(reader.slice(4, 3), FormatError);
    CHECK_THROWS_AS(reader.seek(7), FormatError);
}

TEST_CASE("number_from takes a number only when it is the whole text") {
    CHECK(number_from<std::uint32_t>("42") == 42U);
    CHECK(number_from<std::int32_t>("-7") == -7);
    CHECK(number_from<float>("-1.5e2") == -150.0F);
    CHECK(number_from<float>("384") == 384.0F);
    for (const auto* text : {"", " 4", "4 ", "4x", "x", "-", "nan", "inf", "1e99"}) {
        CAPTURE(text);
        CHECK_FALSE(number_from<std::uint32_t>(text).has_value());
        CHECK_FALSE(number_from<float>(text).has_value());
    }
    CHECK_FALSE(number_from<std::uint32_t>("-1").has_value());
    CHECK_FALSE(number_from<std::uint8_t>("256").has_value());
}

TEST_CASE("the values of a text go to its places, and a place with a width fills up a shorter value") {
    CHECK(filled("%s has %d of %c", {"Mira", "7", "x", "more"}) == "Mira has 7 of x");
    CHECK(filled("%2d, %02d:%4s", {"7", "5", "12345"}) == " 7, 05:12345");
    CHECK(filled("%.1f or %1.f of 5.", {"2.5", "3"}) == "2.5 or 3 of 5.");
    CHECK(filled("%s and %2d", {}) == " and   ");
    for (const auto* text : {"100%", "5% of 2", "%2", "%0", "%x %12d"}) {
        CHECK(filled(text, {"7"}) == text);
    }
}

TEST_CASE("case is ignored in the letters A to Z alone") {
    CHECK(lower("Inn21.BSP") == "inn21.bsp");
    CHECK(same_ignoring_case("INN", "inn"));
    CHECK_FALSE(same_ignoring_case("inn", "inn2"));
    CHECK_FALSE(same_ignoring_case("[", "{"));
    CHECK(starts_with_ignoring_case("Inn21", "INN"));
    CHECK_FALSE(starts_with_ignoring_case("In", "INN"));
}

TEST_CASE("StringTable") {
    SUBCASE("parses entries and finds them by id") {
        const auto data = ByteBuilder().u32(2).u32(1000).u32(20).u32(1005).u32(24).c_string("Axe").c_string("Bow").bytes;
        const auto table = StringTable::parse(data);
        REQUIRE(table.entries.size() == 2);
        CHECK(table.entries[0].id == 1000);
        CHECK(table.entries[1].text == "Bow");
        REQUIRE(table.find(1000) != nullptr);
        CHECK(*table.find(1000) == "Axe");
        CHECK(table.find(1001) == nullptr);
    }
    SUBCASE("rejects a count larger than the file") {
        CHECK_THROWS_AS(StringTable::parse(ByteBuilder().u32(50).u32(1).u32(12).bytes), FormatError);
    }
    SUBCASE("rejects offsets pointing into the index") {
        CHECK_THROWS_AS(StringTable::parse(ByteBuilder().u32(1).u32(7).u32(4).c_string("x").bytes), FormatError);
    }
}

TEST_CASE("TextPak") {
    SUBCASE("parses entries by offset and size") {
        const auto data = ByteBuilder().u32(2).u32(10).u32(28).u32(3).u32(20).u32(31).u32(6).c_string("Hi").c_string("%T%@b").bytes;
        const auto pak = TextPak::parse(data);
        REQUIRE(pak.entries.size() == 2);
        CHECK(pak.entries[0].id == 10);
        CHECK(pak.entries[0].text == "Hi");
        CHECK(pak.entries[1].text == "%T%@b");
    }
    SUBCASE("rejects an entry running past the end") {
        CHECK_THROWS_AS(TextPak::parse(ByteBuilder().u32(1).u32(10).u32(16).u32(9).c_string("Hi").bytes), FormatError);
    }
}

TEST_CASE("NpcPak") {
    SUBCASE("derives the slot count from the first offset and keeps empty slots") {
        const auto data = ByteBuilder().u32(24).u32(2).u32(0).u32(0).u32(26).u32(3).text("ab").text("cde").bytes;
        const auto pak = NpcPak::parse(data);
        REQUIRE(pak.slots.size() == 3);
        CHECK(pak.slots[0].size() == 2);
        CHECK(pak.slots[1].empty());
        CHECK(pak.slots[2].size() == 3);
        CHECK(pak.slots[2][0] == std::byte{'c'});
    }
    SUBCASE("rejects a table size that is not a whole number of entries") {
        CHECK_THROWS_AS(NpcPak::parse(ByteBuilder().u32(10).u32(0).fill(8, 0).bytes), FormatError);
    }
    SUBCASE("maps script numbers onto the three slot blocks") {
        NpcPak pak;
        pak.slots.resize(10);
        pak.slots[0] = ByteBuilder().u32(1).u32(9).fill(1, 3).c_string("Volgar").bytes;
        pak.slots[2] = ByteBuilder().text("code").bytes;
        pak.slots[5] = ByteBuilder().u32(2).u32(12).u32(15).c_string("Hi").c_string("Bye").bytes;
        pak.slots[8] = ByteBuilder().u32(1).u32(8).c_string("$$$").bytes;

        CHECK(pak.script_capacity() == 1);
        CHECK(pak.bytecode(1).size() == 4);
        CHECK(pak.messages(1) == std::vector<std::string>{"Hi", "Bye"});
        CHECK(pak.keywords(1) == std::vector<std::string>{"$$$"});
        CHECK(pak.global_keywords() == std::vector<std::string>{"Volgar"});
    }
    SUBCASE("rejects a string list whose count exceeds the slot") {
        NpcPak pak;
        pak.slots.resize(10);
        pak.slots[5] = ByteBuilder().u32(9).u32(8).bytes;
        CHECK_THROWS_AS(pak.messages(1), FormatError);
    }
}

TEST_CASE("CodeFile") {
    SUBCASE("parses lines with their bytecode offsets") {
        const auto data = ByteBuilder().u32(0).u32(6).c_string("\tif x").u32(11).u32(6).c_string("endif").bytes;
        const auto file = CodeFile::parse(data);
        REQUIRE(file.lines.size() == 2);
        CHECK(file.lines[0].text == "\tif x");
        CHECK(file.lines[1].bytecode_offset == 11);
        CHECK(file.lines[1].text == "endif");
    }
    SUBCASE("rejects a truncated line") {
        CHECK_THROWS_AS(CodeFile::parse(ByteBuilder().u32(0).u32(9).c_string("abc").bytes), FormatError);
    }
}

TEST_CASE("AlTexture") {
    SUBCASE("parses 32-bit frames") {
        const auto data = ByteBuilder().text(" 8LA").u32(2).u32(2).u32(1).u32(24).u32(32).fill(8, 0x11).fill(8, 0x22).bytes;
        const auto texture = AlTexture::parse(data);
        CHECK(texture.format == AlTexture::PixelFormat::Bgra8888);
        CHECK(texture.width == 2);
        CHECK(texture.height == 1);
        REQUIRE(texture.frames.size() == 2);
        CHECK(texture.frames[1][0] == std::byte{0x22});
        CHECK(texture.frame_as_bgra8888(0) == texture.frames[0]);
    }
    SUBCASE("gives a frame as an RGBA image") {
        const auto data = ByteBuilder().text(" 8LA").u32(1).u32(2).u32(1).u32(20).u32(0x80112233).u32(0x00445566).bytes;
        const auto image = AlTexture::parse(data).frame_as_image(0);
        CHECK(image.width == 2);
        CHECK(image.height == 1);
        CHECK(image.has_alpha);
        const std::vector<std::byte> expected{std::byte{0x11}, std::byte{0x22}, std::byte{0x33}, std::byte{0x80},
                                              std::byte{0x44}, std::byte{0x55}, std::byte{0x66}, std::byte{0x00}};
        CHECK(image.rgba == expected);
    }
    SUBCASE("expands 16-bit ARGB4444 pixels to BGRA") {
        const auto data = ByteBuilder().text(" 4LA").u32(1).u32(1).u32(1).u32(20).u16(0xF720).bytes;
        const auto bgra = AlTexture::parse(data).frame_as_bgra8888(0);
        REQUIRE(bgra.size() == 4);
        CHECK(bgra[0] == std::byte{0x00});
        CHECK(bgra[1] == std::byte{0x22});
        CHECK(bgra[2] == std::byte{0x77});
        CHECK(bgra[3] == std::byte{0xFF});
    }
    SUBCASE("rejects a bad magic and truncated frames") {
        CHECK_THROWS_AS(AlTexture::parse(ByteBuilder().text("ABCD").u32(0).u32(1).u32(1).bytes), FormatError);
        CHECK_THROWS_AS(AlTexture::parse(ByteBuilder().text(" 8LA").u32(1).u32(2).u32(2).u32(20).fill(8, 0).bytes),
                        FormatError);
    }
}

namespace {

// Two glyphs in cells of 2 by 2: the first one pixel wide, the second two.
ByteBuilder bitmap_font(std::uint16_t kind) {
    return ByteBuilder().u16(2).u16(2).u16(kind).u16(2).i16(-1).u16(0).u16(6)
        .u16(1).u8(7).u8(0xFF).fill(2, 0xEE)
        .u16(2).u8(0).u8(1).u8(2).u8(3);
}

std::vector<std::byte> pixel_of(const Image& image, std::size_t x, std::size_t y) {
    const auto first = image.rgba.begin() + static_cast<std::ptrdiff_t>((y * image.width + x) * 4);
    return {first, first + 4};
}

std::vector<std::byte> rgba(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t alpha) {
    return {std::byte{red}, std::byte{green}, std::byte{blue}, std::byte{alpha}};
}

} // namespace

TEST_CASE("BitmapFont") {
    SUBCASE("reads the header and each glyph's rows at the glyph's own width") {
        const auto font = BitmapFont::parse(bitmap_font(1).bytes);
        CHECK(font.cell_width == 2);
        CHECK(font.height == 2);
        CHECK(font.kind == BitmapFont::Kind::Indexed);
        CHECK(font.spacing == -1);
        REQUIRE(font.glyphs.size() == 2);
        CHECK(font.glyphs[0].width == 1);
        CHECK(font.glyphs[0].pixels == std::vector<std::uint8_t>{7, 0xFF});
        CHECK(font.glyphs[1].width == 2);
        CHECK(font.glyphs[1].pixels == std::vector<std::uint8_t>{0, 1, 2, 3});
    }
    SUBCASE("draws a sheet in the last row of the palette") {
        auto colours = ByteBuilder().fill((FontPalette::row_count - 1) * FontPalette::colours_per_row * 2, 0);
        colours.fill(7 * 2, 0).u16(0xF800).fill((FontPalette::colours_per_row - 8) * 2, 0);
        const auto palette = FontPalette::parse(colours.bytes);
        CHECK(palette.row(FontPalette::drawn_row)[7] == 0xF800);

        const auto sheet = BitmapFont::parse(bitmap_font(1).bytes).sheet(palette);
        CHECK(sheet.width == BitmapFont::sheet_columns * 2);
        CHECK(sheet.height == 2);
        CHECK(sheet.has_alpha);
        CHECK(pixel_of(sheet, 0, 0) == rgba(255, 0, 0, 255));
        CHECK(pixel_of(sheet, 0, 1) == rgba(0, 0, 0, 255));
        CHECK(pixel_of(sheet, 1, 0) == rgba(0, 0, 0, 0));
        CHECK(pixel_of(sheet, 2, 0) == rgba(0, 0, 0, 0));
        CHECK(pixel_of(sheet, 3, 1) == rgba(0, 0, 0, 255));
    }
    SUBCASE("draws a pixel of the mask kind white") {
        const auto palette = FontPalette::parse(ByteBuilder().fill(0x4000, 0).bytes);
        const auto sheet = BitmapFont::parse(bitmap_font(0).bytes).sheet(palette);
        CHECK(pixel_of(sheet, 0, 0) == rgba(255, 255, 255, 255));
        CHECK(pixel_of(sheet, 0, 1) == rgba(0, 0, 0, 255));
    }
    SUBCASE("leaves the outline out of a sheet that is asked for without it") {
        const auto palette = FontPalette::parse(ByteBuilder().fill(0x4000, 0).bytes);
        const auto sheet = BitmapFont::parse(bitmap_font(0).bytes).sheet(palette, false);
        CHECK(pixel_of(sheet, 0, 0) == rgba(255, 255, 255, 255));
        CHECK(pixel_of(sheet, 0, 1) == rgba(0, 0, 0, 0));
    }
    SUBCASE("rejects what does not fit") {
        CHECK_THROWS_AS(BitmapFont::parse(bitmap_font(2).bytes), FormatError);
        auto cut = bitmap_font(1).bytes;
        cut.pop_back();
        CHECK_THROWS_AS(BitmapFont::parse(cut), FormatError);
        const auto wrong_record = ByteBuilder().u16(2).u16(2).u16(1).u16(1).i16(0).u16(0).u16(7).fill(7, 0).bytes;
        CHECK_THROWS_AS(BitmapFont::parse(wrong_record), FormatError);
        const auto wide_glyph = ByteBuilder().u16(2).u16(2).u16(1).u16(1).i16(0).u16(0).u16(6).u16(3).fill(4, 0).bytes;
        CHECK_THROWS_AS(BitmapFont::parse(wide_glyph), FormatError);
    }
}

TEST_CASE("FontPalette") {
    SUBCASE("rejects a short file") {
        CHECK_THROWS_AS(FontPalette::parse(ByteBuilder().fill(0x3FFF, 0).bytes), FormatError);
        CHECK_THROWS_AS(FontPalette::shades_of(ByteBuilder().fill(767, 0).bytes), FormatError);
    }
    SUBCASE("shades the 256 colours of DEEP6.PAL from a thirty-second to full") {
        const auto palette = FontPalette::shades_of(ByteBuilder().fill(3, 0).u8(255).u8(128).u8(8).fill(762, 0).bytes);
        REQUIRE(palette.colours.size() == FontPalette::row_count * FontPalette::colours_per_row);
        CHECK(palette.row(31)[1] == 0xFC01);
        CHECK(palette.row(15)[1] == 0x7A00);
        CHECK(palette.row(0)[1] == 0x0020);
        CHECK(palette.row(31)[0] == 0);
    }
    SUBCASE("takes colours for a part of the drawn row and keeps every other colour") {
        auto palette = FontPalette::parse(ByteBuilder().fill(0x4000, 0).bytes);
        const std::vector<std::uint16_t> made{0xFFFF, 0x8410};
        palette.replace_drawn(1, made);
        const auto drawn = palette.row(FontPalette::drawn_row);
        CHECK(std::vector(drawn.begin(), drawn.begin() + 4) == std::vector<std::uint16_t>{0, 0xFFFF, 0x8410, 0});
        CHECK(palette.row(FontPalette::drawn_row - 1)[1] == 0);
        palette.replace_drawn(254, made);
        CHECK(palette.row(FontPalette::drawn_row)[255] == 0x8410);
        CHECK(std::ranges::count(palette.colours, 0) == 0x2000 - 4);
        CHECK_THROWS_AS(palette.replace_drawn(255, made), FormatError);
        CHECK_THROWS_AS(palette.replace_drawn(257, {}), FormatError);
    }
}

TEST_CASE("AtlasFont") {
    const auto file = [](std::uint32_t character, std::uint32_t x, std::uint32_t width) {
        return ByteBuilder().u32(2).u32(1).u32(1).u32(0).u32(0)
            .u32(character).u32(x).u32(0).u32(width).u32(1).i32(-3)
            .u32(0x80112233).u32(0x00445566).bytes;
    };
    SUBCASE("reads the glyphs and the atlas, B G R A in the file") {
        const auto font = AtlasFont::parse(file('A', 1, 1));
        REQUIRE(font.glyphs.size() == 1);
        CHECK(font.glyphs[0].character == 'A');
        CHECK(font.glyphs[0].x == 1);
        CHECK(font.glyphs[0].y == 0);
        CHECK(font.glyphs[0].width == 1);
        CHECK(font.glyphs[0].height == 1);
        CHECK(font.glyphs[0].ascent == -3);
        CHECK(font.atlas.width == 2);
        CHECK(font.atlas.height == 1);
        CHECK(font.atlas.has_alpha);
        CHECK(pixel_of(font.atlas, 0, 0) == rgba(0x11, 0x22, 0x33, 0x80));
        CHECK(pixel_of(font.atlas, 1, 0) == rgba(0x44, 0x55, 0x66, 0x00));
    }
    SUBCASE("rejects a glyph outside the atlas, a character above 255 and a cut atlas") {
        CHECK_THROWS_AS(AtlasFont::parse(file('A', 1, 2)), FormatError);
        CHECK_THROWS_AS(AtlasFont::parse(file(256, 0, 1)), FormatError);
        auto cut = file('A', 0, 1);
        cut.pop_back();
        CHECK_THROWS_AS(AtlasFont::parse(cut), FormatError);
    }
}

namespace {

ByteBuilder options_file(std::initializer_list<std::uint32_t> values) {
    ByteBuilder file;
    for (const auto value : values) {
        file.u32(value);
    }
    return file;
}

} // namespace

TEST_CASE("SoundTable") {
    const auto parse = [](std::string_view text) { return SoundTable::parse(ByteBuilder().text(text).bytes); };
    const auto table = parse("****\r\n4  * THE MOST\r\n\t\r\n* 1,\"old.wav\",11025,\r\n"
                             "0,\"\",11025,\t* NOTHING\r\n2,\"Big Horn.wav\",22050,R,\t* R\r\n"
                             "-1,\"\"\t* END\r\n3,\"after.wav\",11025,\r\n");
    REQUIRE(table.entries.size() == 4);
    CHECK(table.entries[2].file == "Big Horn.wav");
    CHECK(table.entries[2].rate == 22050);
    for (const std::size_t silent : {0U, 1U, 3U}) {
        CHECK(table.entries[silent].file.empty());
    }
    CHECK(parse("").entries.empty());

    for (const char* broken : {"horn", "-4", "70000", "4\n4,\"a.wav\",11025,", "4\n-2,\"a.wav\",11025,", "4\n1,a.wav,11025,",
                               "4\n1,\"a.wav\",", "4\n1,\"a.wav\",0,", "4\n1,\"a.wav\",fast,"}) {
        CAPTURE(broken);
        CHECK_THROWS_AS(parse(broken), FormatError);
    }
}

TEST_CASE("GameOptions") {
    SUBCASE("the 84 bytes of the Collector's Edition") {
        const auto options = GameOptions::parse(
            options_file({2, 0, 1, 0, 80, 60, 1, 0, 1, 30, 5, 40, 0, 99, 70, 90, 10, 20, 30, 45, 55}).bytes);
        CHECK(options.monster_difficulty == 2);
        CHECK(options.random_encounters == 0);
        CHECK(options.target_cone);
        CHECK(!options.compass);
        CHECK(options.mouse_x_sensitivity == 80);
        CHECK(options.mouse_y_sensitivity == 60);
        CHECK(options.mouse_x_inverted);
        CHECK(!options.mouse_y_inverted);
        CHECK(options.mouse_y_locked);
        CHECK(options.camera_smoothing == 30);
        CHECK(options.width == 1280);
        CHECK(options.height == 1024);
        CHECK(options.gamma == 40);
        CHECK(!options.shadows);
        CHECK(options.view_distance == 70);
        CHECK(options.tree_and_grass_detail == 90);
        CHECK(options.master_volume == 10);
        CHECK(options.music_volume == 20);
        CHECK(options.speech_volume == 30);
        CHECK(options.sound_volume == 45);
        CHECK(options.ambient_volume == 55);
        // Options that only the Steam release stores keep their defaults.
        CHECK(options.toon_shader == GameOptions().toon_shader);
        CHECK(options.shield_block == GameOptions().shield_block);
    }
    SUBCASE("a screen that the Collector's Edition does not have is its 800 by 600") {
        for (const std::uint32_t screen : {0U, 8U, 0xFFFFFFFFU}) {
            const auto options = GameOptions::parse(
                options_file({1, 1, 0, 1, 50, 25, 0, 0, 0, 50, screen, 25, 1, 0, 50, 100, 100, 75, 100, 100, 100}).bytes);
            CHECK(options.width == 800);
            CHECK(options.height == 600);
        }
    }
    SUBCASE("the 100 bytes of the Steam release") {
        const auto options = GameOptions::parse(options_file({3,  2,  0,  1,  10, 20, 0,  1,  0,  35, 1920, 1080, 144,
                                                              1,  0,  45, 1,  1,  65, 85, 11, 22, 33,   44,   66})
                                                    .bytes);
        CHECK(options.monster_difficulty == 3);
        CHECK(options.random_encounters == 2);
        CHECK(!options.target_cone);
        CHECK(options.toon_shader);
        CHECK(options.compass == GameOptions().compass);
        CHECK(options.mouse_x_sensitivity == 10);
        CHECK(options.mouse_y_sensitivity == 20);
        CHECK(!options.mouse_x_inverted);
        CHECK(options.mouse_y_inverted);
        CHECK(!options.mouse_y_locked);
        CHECK(options.camera_smoothing == 35);
        CHECK(options.width == 1920);
        CHECK(options.height == 1080);
        CHECK(options.refresh_rate == 144);
        CHECK(options.point_and_click);
        CHECK(!options.shield_block);
        CHECK(options.gamma == 45);
        CHECK(options.shadows);
        CHECK(options.auto_swap_weapon);
        CHECK(options.view_distance == 65);
        CHECK(options.tree_and_grass_detail == 85);
        CHECK(options.master_volume == 11);
        CHECK(options.music_volume == 22);
        CHECK(options.speech_volume == 33);
        CHECK(options.sound_volume == 44);
        CHECK(options.ambient_volume == 66);
    }
    SUBCASE("a file of another size is neither") {
        CHECK_THROWS_AS(GameOptions::parse(ByteBuilder().fill(88, 0).bytes), FormatError);
        CHECK_THROWS_AS(GameOptions::parse({}), FormatError);
    }
}

TEST_CASE("KeyScript") {
    SUBCASE("binds a command to a key, by any of the key's names") {
        const auto script = KeyScript::parse(ByteBuilder()
                                                 .text("#\r\n# A comment\r\n\r\n"
                                                       "bind w \"+forward\"\r\n"
                                                       "bind K_UP\t\t\"+forward\"   # and the rest of a line\r\n"
                                                       "bind K_F9 say  hello there\n"
                                                       "bind W jump")
                                                 .bytes);
        REQUIRE(script.bindings.size() == 3);
        CHECK(script.bindings[0] == KeyScript::Binding{0x11, "w", "jump"});
        CHECK(script.bindings[1] == KeyScript::Binding{0xc8, "K_UP", "+forward"});
        CHECK(script.bindings[2] == KeyScript::Binding{0x43, "K_F9", "say hello there"});
        CHECK(script.executes.empty());
        CHECK(script.others.empty());
    }
    SUBCASE("unbinds one key or all of them") {
        const auto script = KeyScript::parse(
            ByteBuilder().text("bind a x\nbind b y\nbind c z\nunbind B\nunbind K_F1\nunbind\n").bytes);
        REQUIRE(script.bindings.size() == 2);
        CHECK(script.bindings[0].key_name == "a");
        CHECK(script.bindings[1].key_name == "c");
        CHECK(KeyScript::parse(ByteBuilder().text("bind a x\nunbindall\nbind b y\n").bytes).bindings.size() == 1);
    }
    SUBCASE("leaves out a line that the game would do nothing with") {
        const auto script = KeyScript::parse(
            ByteBuilder().text("bind\nbind a\nbind K_NOKEY jump\nbind k_up jump\nBIND a jump\n").bytes);
        CHECK(script.bindings.empty());
        REQUIRE(script.others.size() == 1);
        CHECK(script.others[0] == std::vector<std::string>{"BIND", "a", "jump"});
    }
    SUBCASE("names the files it runs with .kbd, and keeps its other lines") {
        const auto script = KeyScript::parse(
            ByteBuilder().text("exec cheats.kbd\nexec mine\nexec keys/other.txt\nexec\nmouse_X_axis \"LOOK\"\n").bytes);
        CHECK(script.executes == std::vector<std::string>{"cheats.kbd", "mine.kbd", "keys/other.kbd"});
        REQUIRE(script.others.size() == 1);
        CHECK(script.others[0] == std::vector<std::string>{"mouse_X_axis", "LOOK"});
    }
    SUBCASE("knows the keys by the game's names") {
        CHECK(key_code("a") == 0x1e);
        CHECK(key_code("Z") == 0x2c);
        CHECK(key_code("1") == 0x02);
        CHECK(key_code("!") == 0x02);
        CHECK(key_code("0") == 0x0b);
        CHECK(key_code("+") == 0x0d);
        CHECK(key_code("?") == 0x35);
        CHECK(key_code("K_SLASH") == 0x35);
        CHECK(key_code("K_RALT") == 0xb8);
        CHECK(key_code("MOUSE1") == first_mouse_button_code);
        for (const auto* name : {"", "k_up", "K_", "aa", ".", "K_F13"}) {
            CAPTURE(name);
            CHECK(!key_code(name));
        }
    }
}

TEST_CASE("the game's texts become UTF-8") {
    using odl::formats::utf8_of;
    CHECK(utf8_of("plain") == "plain");
    CHECK(utf8_of("Gr\xFCn caf\xE9") == "Gr\xC3\xBCn caf\xC3\xA9");
    CHECK(utf8_of("it\x92s \x85 \x80") == "it\xE2\x80\x99s \xE2\x80\xA6 \xE2\x82\xAC");
    CHECK(utf8_of("\x81") == "\xC2\x81");
}

TEST_CASE("a text in UTF-8 is read a character at a time, and a byte that starts no character gives U+FFFD") {
    const auto points_of = [](std::string_view text) {
        std::u32string points;
        while (!text.empty()) {
            points += odl::formats::take_code_point(text);
        }
        return points;
    };
    // The first and the last code point of each number of bytes.
    const std::string_view ends = "\x01\x7F\xC2\x80\xDF\xBF\xE0\xA0\x80\xEF\xBF\xBF\xF0\x90\x80\x80\xF4\x8F\xBF\xBF";
    CHECK(points_of("Zo\xC3\xA9") == std::u32string{U'Z', U'o', 0xE9});
    CHECK(points_of(ends) == std::u32string{0x01, 0x7F, 0x80, 0x7FF, 0x800, 0xFFFF, 0x10000, 0x10FFFF});
    SUBCASE("a code point is written back as the same bytes") {
        std::string written;
        for (const char32_t point : points_of(ends)) {
            odl::formats::append_utf8(written, point);
        }
        CHECK(written == ends);
    }
    SUBCASE("the bytes after one that starts no character are read as they are") {
        constexpr char32_t none = 0xFFFD;
        // A following byte with nothing to follow, and a character that the text or another character cuts short.
        CHECK(points_of("\xA9" "a") == std::u32string{none, U'a'});
        CHECK(points_of("a\xC3") == std::u32string{U'a', none});
        CHECK(points_of("\xE2\x82" "a") == std::u32string{none, none, U'a'});
        // A code point in more bytes than it takes, half of a surrogate pair, and one past the last code point.
        CHECK(points_of("\xC1\xA9") == std::u32string{none, none});
        CHECK(points_of("\xED\xA0\x80") == std::u32string{none, none, none});
        CHECK(points_of("\xF4\x90\x80\x80") == std::u32string{none, none, none, none});
        CHECK(points_of("\xFF") == std::u32string{none});
    }
}
