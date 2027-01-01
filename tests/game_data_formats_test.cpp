#include "game_data.h"
#include "installs.h"
#include "temporary_directory.h"

#include "engine/assets/install.h"
#include "engine/data/character_rules.h"
#include "engine/data/encounter_table.h"
#include "engine/data/font_table.h"
#include "engine/data/icon_table.h"
#include "engine/data/item_table.h"
#include "engine/data/segment_table.h"
#include "engine/data/settings.h"
#include "engine/data/spell_table.h"
#include "engine/formats/al_texture.h"
#include "engine/formats/code_file.h"
#include "engine/formats/configuration.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/font.h"
#include "engine/formats/image.h"
#include "engine/formats/io.h"
#include "engine/formats/npc_pak.h"
#include "engine/formats/npc_script.h"
#include "engine/formats/rgb565.h"
#include "engine/formats/string_table.h"
#include "engine/formats/text_pak.h"
#include "engine/importer/import.h"
#include "engine/importer/settings_import.h"
#include "engine/rules/combat.h"
#include "engine/rules/growth.h"
#include "engine/rules/item_description.h"
#include "engine/rules/making.h"
#include "engine/rules/spell_description.h"
#include "engine/ui/art.h"
#include "engine/ui/custom/breath_meter.h"
#include "engine/ui/fallback_font.h"
#include "engine/ui/item_frame.h"
#include "engine/ui/player_frame.h"
#include "engine/ui/pointer_file.h"
#include "engine/ui/status_bar.h"
#include "engine/ui/steam_action_bar.h"
#include "engine/ui/steam_bag.h"
#include "engine/ui/text.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace odl::formats;

namespace {

template <typename Check>
void for_each_game_file(const std::string& pattern, std::size_t minimum_per_install, Check check) {
    for (const auto& root : install_dirs()) {
        const auto files = files_matching(root, pattern);
        CHECK_MESSAGE(files.size() >= minimum_per_install, root.string() << " has too few files matching " << pattern);
        for (const auto& path : files) {
            CAPTURE(path.string());
            const auto data = read_file(path);
            check(data);
        }
    }
}

} // namespace

TEST_CASE("game data: string tables parse and have ascending ids") {
    for_each_game_file(R"(([a-z]?d6string|[a-z]?[imp]name)\.dat)", 4, [](const auto& data) {
        const auto table = StringTable::parse(data);
        CHECK(!table.entries.empty());
        CHECK(std::is_sorted(table.entries.begin(), table.entries.end(),
                             [](const auto& a, const auto& b) { return a.id < b.id; }));
    });
}

TEST_CASE("game data: text paks parse") {
    for_each_game_file(R"([a-z]?textpak\.000|[a-z]?questtext\.pak)", 1, [](const auto& data) {
        CHECK(!TextPak::parse(data).entries.empty());
    });
}

TEST_CASE("game data: npc paks parse and their slots cover the file") {
    for_each_game_file(R"(.*npcdata\.pak)", 1, [](const auto& data) {
        const auto pak = NpcPak::parse(data);
        std::size_t total = pak.slots.size() * 8;
        for (const auto& slot : pak.slots) {
            total += slot.size();
        }
        CHECK(total == data.size());
    });
}

RELEASE_TEST_CASE("game data: each code file fits inside the bytecode of the script with its number") {
    for (const auto& root : install_dirs<Release>()) {
        if (!fs::exists(root / "NPCDATA.PAK") || !fs::is_directory(root / "npccode")) {
            continue;
        }
        const auto pak_data = read_file(root / "NPCDATA.PAK");
        const auto pak = NpcPak::parse(pak_data);
        for (const auto& path : files_matching(root / "npccode", R"(CODEFILE\.\d+)")) {
            CAPTURE(path.string());
            const auto script = static_cast<std::size_t>(std::stoul(path.extension().string().substr(1)));
            REQUIRE(script <= pak.script_capacity());
            const auto code_data = read_file(path);
            const auto listing = CodeFile::parse(code_data);
            REQUIRE(!listing.lines.empty());
            CHECK(listing.lines.back().bytecode_offset < pak.bytecode(script).size());
            CHECK_NOTHROW(pak.messages(script));
            CHECK_NOTHROW(pak.keywords(script));
        }
    }
}

TEST_CASE("game data: every script disassembles with valid jump targets and string indices") {
    for_each_game_file(R"(.*npcdata\.pak)", 1, [](const auto& data) {
        const auto pak = NpcPak::parse(data);
        for (std::size_t script = 1; script <= pak.script_capacity(); ++script) {
            if (pak.bytecode(script).empty()) {
                continue;
            }
            CAPTURE(script);
            const auto instructions = disassemble_npc_script(pak.bytecode(script));
            REQUIRE(!instructions.empty());
            CHECK(instructions.back().opcode == npc_opcode_end);

            std::set<std::uint32_t> starts;
            for (const auto& instruction : instructions) {
                starts.insert(instruction.offset);
            }
            const auto message_count = pak.messages(script).size();
            const auto keyword_count = pak.keywords(script).size();
            bool operands_valid = true;
            for (const auto& instruction : instructions) {
                for (const auto& operand : instruction.operands) {
                    const auto value = static_cast<std::size_t>(operand.value);
                    operands_valid &= operand.kind != NpcOperand::Kind::Target || starts.contains(operand.value);
                    operands_valid &= operand.kind != NpcOperand::Kind::Message || value < message_count;
                    operands_valid &= operand.kind != NpcOperand::Kind::Keyword || value < keyword_count;
                }
            }
            CHECK(operands_valid);
        }
    });
}

RELEASE_TEST_CASE("game data: every listing line starts on an instruction boundary") {
    for (const auto& root : install_dirs<Release>()) {
        for (const auto& [pak_name, listing_dir] : {std::pair{"NPCDATA.PAK", "npccode"},
                                                     std::pair{"DLCEV15_NPCDATA.PAK", "DLCEV15_npccode"}}) {
            if (!fs::exists(root / pak_name) || !fs::is_directory(root / listing_dir)) {
                continue;
            }
            const auto pak_data = read_file(root / pak_name);
            const auto pak = NpcPak::parse(pak_data);
            for (const auto& path : files_matching(root / listing_dir, R"(CODEFILE\.\d+)")) {
                CAPTURE(path.string());
                const auto script = static_cast<std::size_t>(std::stoul(path.extension().string().substr(1)));
                const auto bytecode = pak.bytecode(script);
                std::set<std::uint32_t> starts;
                for (const auto& instruction : disassemble_npc_script(bytecode)) {
                    starts.insert(instruction.offset);
                }
                const auto listing_data = read_file(path);
                bool aligned = true;
                for (const auto& line : CodeFile::parse(listing_data).lines) {
                    aligned &= starts.contains(line.bytecode_offset);
                }
                CHECK(aligned);
            }
        }
    }
}

TEST_CASE("game data: code files parse with ascending bytecode offsets") {
    for_each_game_file(R"(CODEFILE\.\d+)", 100, [](const auto& data) {
        const auto file = CodeFile::parse(data);
        CHECK(std::is_sorted(file.lines.begin(), file.lines.end(),
                             [](const auto& a, const auto& b) { return a.bytecode_offset < b.bytecode_offset; }));
    });
}

TEST_CASE("game data: al textures parse") {
    for_each_game_file(R"(.*\.al[48])", 100, [](const auto& data) {
        const auto texture = AlTexture::parse(data);
        CHECK(!texture.frames.empty());
    });
}

TEST_CASE("game data: both installs have the art of the status bar of the Collector's Edition") {
    using odl::ui::StatusBar;
    using odl::ui::Transparency;
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const odl::assets::Install install(root, [](const std::string&) {});
        const auto art = [&](const std::string& file, Transparency transparency) {
            return odl::ui::read_art(install.read(file), transparency);
        };
        const auto background = art(StatusBar::background_file, Transparency::GreenKey);
        CHECK(background.has_alpha);
        // Long enough for a full bar, and low enough to lie on the background where the game puts it.
        const auto check_frame = [&](const std::string& file, std::uint32_t y) {
            const auto image = art(file, Transparency::Opaque);
            CHECK(image.width >= 126);
            CHECK(image.height + y <= background.height);
            CHECK(image.width + 47 <= background.width);
        };
        for (std::size_t frame = 0; frame < StatusBar::hit_point_frames; ++frame) {
            check_frame(StatusBar::hit_point_frame_file(frame), 26);
        }
        for (std::size_t frame = 0; frame < StatusBar::experience_frames; ++frame) {
            check_frame(StatusBar::experience_frame_file(frame), 39);
        }
        const auto drop = art(StatusBar::poison_file, Transparency::GreenKey);
        CHECK(drop.width + 157 <= background.width);
        CHECK(drop.height + 30 <= background.height);
        // The name is in a font whose glyphs have colours of their own, and are low enough for the plate of the
        // name, which is above the bar of the hit points.
        using odl::data::FontTable;
        const auto fonts = FontTable::parse(read_file(imported_from(root) / FontTable::file_name));
        const auto* name_font = fonts.bitmap_font(StatusBar::name_font_slot);
        REQUIRE(name_font != nullptr);
        CHECK(name_font->file == "DAKFNT12.FNT");
        CHECK(!name_font->palette.empty());
        const auto font = odl::formats::BitmapFont::parse(install.read(name_font->file));
        CHECK(font.kind == odl::formats::BitmapFont::Kind::Indexed);
        CHECK(6 + font.height <= 26);
        // A player of any race and sex has a portrait, which lies on the background too.
        for (std::size_t race = 0; race < odl::data::CharacterRules::race_count; ++race) {
            for (const bool is_female : {false, true}) {
                const auto portrait =
                    art(StatusBar::portrait_file(odl::data::player_body_type(race, is_female)), Transparency::GreenKey);
                CHECK(portrait.width + 6 <= background.width);
                CHECK(portrait.height + 6 <= background.height);
            }
        }
    }
}

TEST_CASE("game data: both installs have the art of the custom breath meter") {
    using odl::ui::custom::BreathMeter;
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const odl::assets::Install install(root, [](const std::string&) {});
        const auto plate = odl::ui::read_art(install.read(BreathMeter::plate_file), odl::ui::Transparency::GreenKey);
        CHECK(plate.width == 220);
        REQUIRE(plate.height == 21);
        // The hollow of the plate, where the bubbles are, is black.
        const auto* hollow = &plate.rgba[(10 * plate.width + 110) * 4];
        CHECK(std::to_integer<int>(hollow[0]) + std::to_integer<int>(hollow[1]) + std::to_integer<int>(hollow[2]) < 30);
        CHECK(std::to_integer<int>(hollow[3]) == 255);
        const auto bubble =
            BreathMeter::bubble_of(AlTexture::parse(install.read(BreathMeter::bubble_file)).frame_as_image(0));
        CHECK(bubble.width == bubble.height);
        // A ring: nothing in a corner.
        CHECK(std::to_integer<int>(bubble.rgba[3]) == 0);
        CHECK(std::ranges::find(bubble.rgba, std::byte{255}) != bubble.rgba.end());
    }
}

TEST_CASE("game data: both installs have the two pointers of the mouse, cut out of their bitmaps") {
    using odl::ui::PointerFile;
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const odl::assets::Install install(root, [](const std::string&) {});
        const auto read = [&](const char* name) {
            return PointerFile::read(name, [&](std::string_view path) { return install.read(path); });
        };
        const auto arrow = read(PointerFile::arrow_file);
        CHECK(arrow.images.size() == 40);
        CHECK(arrow.at_rest == 30);
        CHECK(arrow.seconds_per_image == 0.1F);
        const auto hourglass = read(PointerFile::hourglass_file);
        CHECK(hourglass.images.size() == 20);
        CHECK(hourglass.at_rest == 20);
        // Nothing in the lower right corner.
        for (const auto* pointer : {&arrow, &hourglass}) {
            for (const auto& image : pointer->images) {
                CHECK(image.width == 32);
                CHECK(image.height == 32);
                CHECK(image.rgba.back() == std::byte{0});
            }
        }
    }
}

TEST_CASE("game data: the Steam install has the textures of its player frame") {
    using odl::ui::PlayerFrame;
    for (const auto& root : install_dirs()) {
        if (!is_steam_edition(root)) {
            continue;
        }
        const odl::assets::Install install(root, [](const std::string&) {});
        const auto texture = odl::ui::read_art(install.read(PlayerFrame::texture_file), odl::ui::Transparency::Alpha);
        CHECK(texture.width == 512);
        REQUIRE(texture.height == 512);
        const auto at = [&](std::size_t x, std::size_t y) { return &texture.rgba[(y * texture.width + x) * 4]; };
        // The bar of the hit points is red and the bar of the mana blue.
        CHECK(std::to_integer<int>(at(400, 46)[0]) > 150);
        CHECK(std::to_integer<int>(at(400, 46)[3]) == 255);
        CHECK(std::to_integer<int>(at(400, 60)[2]) > 150);
        // The frame shows nothing where the portrait goes.
        CHECK(std::to_integer<int>(at(53, 68)[3]) == 0);

        const auto icons = odl::ui::read_art(install.read(PlayerFrame::class_icons_file), odl::ui::Transparency::Alpha);
        CHECK(icons.width == 1024);
        REQUIRE(icons.height == 768);
        // The middle of the icon of each of the 42 classes is opaque.
        for (std::size_t number = 0; number < 42; ++number) {
            CAPTURE(number);
            const std::size_t x = 612 + 54 * (number % 7) + 26;
            const std::size_t y = 320 + 54 * (number / 7) + 26;
            CHECK(std::to_integer<int>(icons.rgba[(y * icons.width + x) * 4 + 3]) == 255);
        }
    }
}

RELEASE_TEST_CASE("game data: every item has a description of texts that the game has") {
    using odl::data::ItemTable;
    using odl::data::SpellTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        const auto spells = SpellTable::parse(read_file(imported / SpellTable::file_name));
        const auto names_in = [&](const std::string& file) {
            odl::rules::ItemDescriptions::Names names;
            for (const auto& entry : StringTable::parse(read_file(game_file(root, file))).entries) {
                names[entry.id] = utf8_of(entry.text);
            }
            return names;
        };
        const auto strings = names_in(R"(d6string\.dat)");
        const auto item_names = names_in(R"(iname\.dat)");
        const odl::rules::ItemDescriptions descriptions(is_steam_edition(root), items, spells, strings, item_names);
        const odl::rules::SpellDescriptions of_spells(items, spells, strings, descriptions);

        std::vector<odl::data::Character::Carried> samples{{}, {.amount = 7, .condition = 1, .spent = 2}};
        for (std::int16_t quality = 1; quality <= 5; ++quality) {
            for (std::int16_t kind = 1; kind <= 20; ++kind) {
                const auto grade = static_cast<std::int16_t>(1 + kind % 10);
                samples.push_back({.make = odl::data::ItemMake{quality, grade, {{kind, 3}, {1, 2}}}});
            }
        }
        std::size_t described = 0;
        for (std::size_t number = 1; number <= items.count(); ++number) {
            // The natural attacks of creatures have neither.
            if (items.item(number).world_model == 0 || !item_names.contains(static_cast<std::uint32_t>(number))) {
                continue;
            }
            ++described;
            CAPTURE(number);
            if (is_steam_edition(root)) {
                const odl::data::Character::Carried carried{.item = static_cast<std::int32_t>(number)};
                for (const auto& line : of_spells.lines({}, carried, odl::rules::SpellDescriptions::On::SpellBook)) {
                    CAPTURE(line.text);
                    REQUIRE(line.text.find('#') == std::string::npos);
                    // Nothing is missing between two words.
                    REQUIRE(line.text.find("  ") == std::string::npos);
                }
            }
            for (auto carried : samples) {
                carried.item = static_cast<std::int32_t>(number);
                for (const bool identified : {false, true}) {
                    carried.identified = identified;
                    const auto lines = descriptions.lines({}, carried);
                    REQUIRE(!lines.empty());
                    REQUIRE(lines.size() < 30);
                    for (const auto& line : lines) {
                        CAPTURE(line.text);
                        REQUIRE(!line.text.empty());
                        REQUIRE(line.text.find('#') == std::string::npos);
                        REQUIRE(line.text.find("%d") == std::string::npos);
                        REQUIRE(line.text.find("%s") == std::string::npos);
                    }
                }
            }
        }
        CHECK(described > 800);
    }
}

TEST_CASE("game data: both installs have the art and the fonts of the frame of a description") {
    using odl::data::FontTable;
    using odl::ui::ItemFrame;
    using odl::ui::SteamItemFrame;
    using odl::ui::Transparency;
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const odl::assets::Install install(root, [](const std::string&) {});
        const auto fonts = FontTable::parse(read_file(imported_from(root) / FontTable::file_name));
        for (const char* file : ItemFrame::files) {
            CAPTURE(file);
            CHECK(odl::ui::read_art(install.read(file), Transparency::GreenKey).width >= 16);
        }
        CHECK(fonts.bitmap_font(ItemFrame::text_font_slot) != nullptr);
        CHECK(fonts.bitmap_font(ItemFrame::cost_font_slot) != nullptr);
        if (is_steam_edition(root)) {
            const auto texture = odl::ui::read_art(install.read(SteamItemFrame::texture_file), Transparency::Alpha);
            CHECK(texture.width == 256);
            CHECK(texture.height == 256);
            for (const auto number : SteamItemFrame::font_numbers) {
                CAPTURE(number);
                CHECK(fonts.atlas_font(number) != nullptr);
            }
        }
    }
}

TEST_CASE("game data: the bitmaps of the interface read as art, each with its kind of transparency") {
    using odl::ui::read_art;
    using odl::ui::Transparency;
    // How many pixels show nothing, and how many are opaque.
    const auto count = [](const Image& image) {
        std::pair<std::size_t, std::size_t> clear_and_opaque;
        for (std::size_t at = 3; at < image.rgba.size(); at += 4) {
            clear_and_opaque.first += image.rgba[at] == std::byte{0} ? 1 : 0;
            clear_and_opaque.second += image.rgba[at] == std::byte{255} ? 1 : 0;
        }
        return clear_and_opaque;
    };
    const auto art = [](const std::filesystem::path& root, const std::string& name, Transparency transparency) {
        return read_art(read_file(game_file(root, name)), transparency);
    };
    // The Steam version has the pages of the Collector's Edition too.
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const auto page = art(root, R"(talkpage_v3\.bmp)", Transparency::GreenKey);
        CHECK(page.width == 345);
        CHECK(page.height == 285);
        const auto [clear, opaque] = count(page);
        CHECK(clear > 0);
        CHECK(clear + opaque == std::size_t{page.width} * page.height);
        CHECK(!art(root, R"(charpagebg\.bmp)", Transparency::GreenKey).has_alpha);
    }
    for (const auto& root : install_dirs<SteamEdition>()) {
        const auto icons = count(art(root, R"(icons_dl2012_master_v0_page_1\.bmp)", Transparency::GreenKey));
        CHECK(icons.first > 0);
        CHECK(icons.second > 0);
        const auto bar = art(root, R"(actionbar_dl2012_gui_v07_rm\.bmp)", Transparency::Alpha);
        const auto [clear, opaque] = count(bar);
        CHECK(clear > 0);
        CHECK(opaque > 0);
        // Its edges are soft.
        CHECK(clear + opaque < std::size_t{bar.width} * bar.height);
    }
}

TEST_CASE("game data: fonts and their palettes parse, and no file holds more than its reader takes") {
    for_each_game_file(R"((dakfnt\d\d|d6fnt49)\.fnt)", 22, [](const auto& data) {
        const auto font = BitmapFont::parse(data);
        CHECK(data.size() == 14 + font.glyphs.size() * (2 + std::size_t{font.cell_width} * font.height));
        CHECK((font.glyphs.size() == 128 || font.glyphs.size() == 256));
    });
    for_each_game_file(R"(.*\.p16)", 23, [](const auto& data) {
        CHECK(data.size() == FontPalette::row_count * FontPalette::colours_per_row * 2);
        const auto palette = FontPalette::parse(data);
        const auto row = [&](std::size_t index) {
            const auto colours = palette.row(index);
            return std::vector(colours.begin(), colours.end());
        };
        CHECK(row(0) != row(FontPalette::drawn_row));
    });
    for_each_game_file(R"(deep6\.pal)", 1, [](const auto& data) {
        const auto palette = FontPalette::shades_of(data);
        CHECK(palette.row(FontPalette::drawn_row)[15] == 0xFFFF);
    });
    for (const auto& root : install_dirs<SteamEdition>()) {
        const auto files = files_matching(root, R"(dlii_font\d\d\.fnt)");
        CHECK(files.size() == 53);
        for (const auto& path : files) {
            CAPTURE(path.string());
            const auto data = read_file(path);
            const auto font = AtlasFont::parse(data);
            CHECK(data.size() == 20 + font.glyphs.size() * 24 + font.atlas.rgba.size());
            std::set<std::uint8_t> characters;
            for (const auto& glyph : font.glyphs) {
                characters.insert(glyph.character);
            }
            CHECK(characters.size() == font.glyphs.size());
            CHECK(!characters.contains(' '));
        }
    }
}

TEST_CASE("game data: a line of text has a sprite on the glyph of each of its letters, in both kinds of font") {
    namespace ui = odl::ui;
    const std::string_view words = "Dungeon Lords";
    const std::size_t letters = words.size() - 1;
    // "Zoe" with an acute accent on its last letter, in UTF-8.
    const std::string_view name = "Zo\xC3\xA9";
    const auto line = [](const ui::Font& font, std::string_view text) {
        std::vector<ui::Sprite> sprites;
        ui::add_text(sprites, font, text, 0.0F, 0.0F);
        return sprites;
    };
    // How many of the sprites have a texel that shows something.
    const auto with_ink = [](const std::vector<ui::Sprite>& sprites, const Image& texture) {
        std::size_t count = 0;
        for (const auto& sprite : sprites) {
            const auto left = static_cast<std::size_t>(sprite.source.x);
            const auto top = static_cast<std::size_t>(sprite.source.y);
            const auto right = left + static_cast<std::size_t>(sprite.source.width);
            const auto bottom = top + static_cast<std::size_t>(sprite.source.height);
            REQUIRE(right <= texture.width);
            REQUIRE(bottom <= texture.height);
            bool ink = false;
            for (std::size_t y = top; y < bottom; ++y) {
                for (std::size_t x = left; x < right; ++x) {
                    ink = ink || texture.rgba[(y * texture.width + x) * 4 + 3] != std::byte{0};
                }
            }
            count += ink ? 1 : 0;
        }
        return count;
    };
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const auto font = BitmapFont::parse(read_file(game_file(root, R"(dakfnt08\.fnt)")));
        const auto sheet = font.sheet(FontPalette::parse(read_file(game_file(root, R"(dakfnt08\.p16)"))), false);
        const auto sprites = line(ui::font_of(font, 0), words);
        // The space of a bitmap font is a glyph with a width and no ink.
        CHECK(sprites.size() == words.size());
        CHECK(with_ink(sprites, sheet) == letters);
        CHECK(ui::width_of(ui::font_of(font, 0), words) > 100.0F);
        // The font of the name on the status bar has the letter with the accent.
        const auto name_font = BitmapFont::parse(read_file(game_file(root, R"(dakfnt12\.fnt)")));
        const auto name_sheet =
            name_font.sheet(FontPalette::parse(read_file(game_file(root, R"(dakfnt12\.p16)"))), false);
        const auto letters_of_name = line(ui::font_of(name_font, 0), name);
        CHECK(letters_of_name.size() == 3);
        CHECK(with_ink(letters_of_name, name_sheet) == 3);
    }
    for (const auto& root : install_dirs<SteamEdition>()) {
        CAPTURE(root.string());
        const auto font = AtlasFont::parse(read_file(game_file(root, R"(dlii_font37\.fnt)")));
        const auto sprites = line(ui::font_of(font, 0, -2, 5, false), words);
        CHECK(sprites.size() == letters);
        CHECK(with_ink(sprites, font.atlas) == letters);
        // So has the font of the name on the player frame.
        const auto name_font = AtlasFont::parse(read_file(game_file(root, R"(dlii_font31\.fnt)")));
        const auto letters_of_name = line(ui::font_of(name_font, 0, -2, 5, false), name);
        CHECK(letters_of_name.size() == 3);
        CHECK(with_ink(letters_of_name, name_font.atlas) == 3);
    }
}

TEST_CASE("game data: a name with a letter that the font of its part lacks is drawn whole in the fallback font") {
    namespace ui = odl::ui;
    constexpr std::uint32_t own = 3;
    constexpr std::uint32_t other = 4;
    // The capital and the small L with a stroke, U+0141 and U+0142.
    const std::string_view capital = "\xC5\x81";
    const std::string_view small = "\xC5\x82";
    const auto checked = [&](const ui::Font& font, const Image& fallback) {
        REQUIRE(fallback.width > 0);
        const auto line = [&](std::string_view text) {
            std::vector<ui::Sprite> sprites;
            ui::add_text(sprites, font, text, 0.0F, 0.0F);
            return sprites;
        };
        // "Zoe" with an acute accent on the e, which the font has.
        const auto with_its_own = line("Zo\xC3\xA9");
        CHECK(with_its_own.size() == 3);
        CHECK(std::ranges::all_of(with_its_own, [&](const auto& sprite) { return sprite.texture == own; }));
        // "Anais" with two dots on the i, "Lukasz" with a stroke through the L, and a name in Cyrillic letters.
        for (const std::string_view name : {"Ana\xC3\xAFs", "\xC5\x81ukasz", "\xD0\x92\xD0\xB5\xD1\x80\xD0\xB0"}) {
            CAPTURE(name);
            const auto sprites = line(name);
            CHECK(sprites.size() == (name.size() == 8 ? 4 : name.size() - 1));
            for (const auto& sprite : sprites) {
                CHECK(sprite.texture == other);
                bool ink = false;
                for (auto y = static_cast<std::size_t>(sprite.source.y);
                     y < static_cast<std::size_t>(sprite.source.y + sprite.source.height); ++y) {
                    for (auto x = static_cast<std::size_t>(sprite.source.x);
                         x < static_cast<std::size_t>(sprite.source.x + sprite.source.width); ++x) {
                        ink = ink || fallback.rgba[(y * fallback.width + x) * 4 + 3] != std::byte{0};
                    }
                }
                CHECK(ink);
            }
            // As long as a name in the font's own letters, within a third.
            const float in_its_own = ui::width_of(font, std::string(sprites.size(), 'n'));
            CHECK(ui::width_of(font, name) > in_its_own * 2.0F / 3.0F);
            CHECK(ui::width_of(font, name) < in_its_own * 4.0F / 3.0F);
        }
        // The font has the sharp s where the y with two dots would be.
        CHECK(!font.lacking[0xDF]);
        CHECK(font.lacking[0xFF]);
        const auto height_of = [&](std::string_view letter) { return line(letter).at(0).source.height; };
        return height_of(small) < height_of(capital);
    };
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const auto font = BitmapFont::parse(read_file(game_file(root, R"(dakfnt12\.fnt)")));
        const auto palette = FontPalette::parse(read_file(game_file(root, R"(dakfnt12\.p16)")));
        auto made = ui::font_of(font, own);
        const auto fallback = ui::add_fallback(made, font, palette, other);
        const bool has_small_capitals = checked(made, fallback);
        CHECK(!has_small_capitals);
        // The letters are of a light colour with a dark edge, as the font's own, and each pixel shows or does not.
        std::size_t dark = 0;
        std::size_t light = 0;
        std::size_t shown_in_part = 0;
        for (std::size_t at = 0; at < fallback.rgba.size(); at += 4) {
            const int alpha = std::to_integer<int>(fallback.rgba[at + 3]);
            const int green = std::to_integer<int>(fallback.rgba[at + 1]);
            shown_in_part += alpha != 0 && alpha != 255 ? 1 : 0;
            dark += alpha == 255 && green < 32 ? 1 : 0;
            light += alpha == 255 && green > 150 ? 1 : 0;
        }
        CHECK(dark > 1000);
        CHECK(light > 1000);
        CHECK(shown_in_part == 0);
    }
    for (const auto& root : install_dirs<SteamEdition>()) {
        CAPTURE(root.string());
        const auto font = AtlasFont::parse(read_file(game_file(root, R"(dlii_font31\.fnt)")));
        auto made = ui::font_of(font, own, -2, 5, false);
        const bool has_small_capitals = checked(made, ui::add_fallback(made, font, other));
        CHECK(has_small_capitals);
    }
}

RELEASE_TEST_CASE("game data: the import has the slot, the palette and the colours of each bitmap font, and what "
                  "Steam's program gives each of its atlas fonts") {
    using odl::data::FontTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto table = FontTable::parse(read_file(imported_from(root) / FontTable::file_name));
        CHECK(table.bitmap_fonts.size() == 15);
        CHECK(table.bitmap_font(2) == nullptr);
        CHECK(table.bitmap_font(9) == nullptr);
        REQUIRE(table.bitmap_font(3) != nullptr);
        CHECK(*table.bitmap_font(3) == FontTable::BitmapFont{3, "DAKFNT01.FNT", "DAKFNT01.P16", {}});
        // The one font that the game draws in colours of the program: a ramp from a pale blue down to black.
        std::vector<std::uint16_t> ramp;
        for (int left = 64; left > 0; --left) {
            ramp.push_back(static_cast<std::uint16_t>((224 * left / 64 >> 3) << 11 | (252 * left / 64 >> 2) << 5 |
                                                      255 * left / 64 >> 3));
        }
        REQUIRE(table.bitmap_font(12) != nullptr);
        CHECK(*table.bitmap_font(12) == FontTable::BitmapFont{12, "DAKFNT11.FNT", "DAKFNT11.P16", ramp});
        CHECK(std::ranges::count_if(table.bitmap_fonts, [](const auto& font) { return !font.colours.empty(); }) == 1);
        // Drawn with those colours in its palette, the font has no pixel of another colour.
        auto recoloured = FontPalette::parse(read_file(game_file(root, R"(dakfnt11\.p16)")));
        recoloured.replace_drawn(FontTable::first_made_colour, table.bitmap_font(12)->colours);
        const auto sheet = BitmapFont::parse(read_file(game_file(root, R"(dakfnt11\.fnt)"))).sheet(recoloured, false);
        std::set<std::array<std::uint8_t, 3>> made;
        for (const auto colour : ramp) {
            made.insert(rgb565_to_rgb888(colour));
        }
        std::size_t inked = 0;
        std::size_t in_a_made_colour = 0;
        for (std::size_t at = 0; at < sheet.rgba.size(); at += 4) {
            const auto channel = [&](std::size_t index) {
                return std::to_integer<std::uint8_t>(sheet.rgba[at + index]);
            };
            if (channel(3) != 0) {
                ++inked;
                in_a_made_colour += made.contains({channel(0), channel(1), channel(2)}) ? 1 : 0;
            }
        }
        CHECK(inked > 0);
        CHECK(in_a_made_colour == inked);
        std::size_t shaded = 0;
        for (const auto& font : table.bitmap_fonts) {
            CAPTURE(font.file);
            const auto file = odl::formats::find_file_ignoring_case(root, font.file);
            REQUIRE(file);
            CHECK(!BitmapFont::parse(read_file(*file)).glyphs.empty());
            shaded += font.palette.empty() ? 1 : 0;
            if (!font.palette.empty()) {
                const auto palette = odl::formats::find_file_ignoring_case(root, font.palette);
                REQUIRE(palette);
                CHECK(FontPalette::parse(read_file(*palette)).colours.size() == 32 * 256);
            }
        }
        // DAKFNT16 and the one font of the mask kind.
        CHECK(shaded == 2);
        if (!is_steam_edition(root)) {
            CHECK(table.atlas_fonts.empty());
            continue;
        }
        CHECK(table.atlas_fonts.size() == 46);
        for (const std::size_t unused : {0U, 4U, 10U, 14U}) {
            CHECK(table.atlas_font(unused) == nullptr);
        }
        REQUIRE(table.atlas_font(37) != nullptr);
        CHECK(*table.atlas_font(37) == FontTable::AtlasFont{37, "Fonts/DLII_Font37.FNT", -2, 5, false});
        const auto folder = odl::formats::find_file_ignoring_case(root, "Fonts");
        REQUIRE(folder);
        for (const auto& font : table.atlas_fonts) {
            CAPTURE(font.file);
            CHECK(font.spacing >= -15);
            CHECK(font.spacing <= -1);
            CHECK(font.space_width >= 2);
            CHECK(font.space_width <= 12);
            // The file is one of the install, and a line in the font has a width with these numbers.
            const auto file = odl::formats::find_file_ignoring_case(*folder, font.file.substr(font.file.find('/') + 1));
            REQUIRE(file);
            const auto laid_out =
                odl::ui::font_of(AtlasFont::parse(read_file(*file)), 0, font.spacing, font.space_width, font.filtered);
            CHECK(odl::ui::width_of(laid_out, "Dungeon Lords") > 20.0F);
        }
    }
}

TEST_CASE("game data: Steam counts items in white, and has a red font for the key of a quick slot") {
    for (const auto& root : install_dirs<SteamEdition>()) {
        CAPTURE(root.string());
        // How much green all texels of the font have for their red.
        const auto green = [&](std::size_t number) {
            const auto file = "dlii_font" + std::to_string(number) + R"(\.fnt)";
            const auto texels = AtlasFont::parse(read_file(game_file(root, file))).atlas.rgba;
            double red = 0;
            double green_of_all = 0;
            for (std::size_t i = 0; i < texels.size(); i += 4) {
                red += std::to_integer<int>(texels[i]);
                green_of_all += std::to_integer<int>(texels[i + 1]);
            }
            return green_of_all / red;
        };
        CHECK(green(odl::ui::SteamBags::count_font_number) > 0.95);
        CHECK(green(odl::ui::SteamActionBar::font_number) > 0.95);
        CHECK(green(odl::ui::SteamActionBar::red_font_number) < 0.5);
    }
}

TEST_CASE("game data: the import has the bitmap of each icon of the Collector's Edition, and none of Steam's, which "
          "draws its icons from atlases") {
    using odl::data::IconTable;
    using odl::data::ItemTable;
    for (const auto& root : install_dirs<SteamEdition>()) {
        const auto table = IconTable::parse(read_file(imported_from(root) / IconTable::file_name));
        CHECK(table.item_icons.empty());
        CHECK(table.class_icons.empty());
        CHECK(table.skill_icons.empty());
        CHECK(table.heraldry_icons.empty());
        CHECK(table.small_icons.empty());
    }
    for (const auto& root : install_dirs<CollectorsEdition>()) {
        const auto table = IconTable::parse(read_file(imported_from(root) / IconTable::file_name));
        CHECK(table.item_icons.size() == 671);
        const odl::assets::Install install(root, [](const std::string&) {});
        std::set<std::pair<std::uint32_t, std::uint32_t>> sizes;
        for (const auto& icon : table.item_icons) {
            CAPTURE(icon);
            const auto art = odl::ui::read_art(install.read(std::string(IconTable::item_icon_folder) + '/' + icon),
                                               odl::ui::Transparency::GreenKey);
            sizes.emplace(art.width, art.height);
        }
        CHECK(sizes == std::set<std::pair<std::uint32_t, std::uint32_t>>{{33, 33}, {66, 33}, {66, 66}});
        const auto items = ItemTable::parse(read_file(imported_from(root) / ItemTable::file_name));
        for (std::size_t number = 1; number <= items.count(); ++number) {
            CAPTURE(number);
            CHECK(items.item(number).icon < table.item_icons.size());
            CHECK(items.item(number).worn_icon < table.item_icons.size());
            CHECK(items.item(number).small_icon < table.small_icons.size());
        }

        const auto size_of = [&](std::string_view folder, const std::string& name, bool grey) {
            const auto art = odl::ui::read_art(install.read(IconTable::bitmap_of(folder, name, grey)),
                                               odl::ui::Transparency::GreenKey);
            return std::pair(art.width, art.height);
        };
        const auto check = [&](std::string_view folder, const std::vector<std::string>& names, std::uint32_t width,
                               std::uint32_t height, bool grey_too) {
            for (std::size_t i = 0; i < names.size(); ++i) {
                CAPTURE(names[i]);
                CHECK(size_of(folder, names[i], false) == std::pair(width, height));
                if (grey_too && i + 1 < names.size()) {
                    CHECK(size_of(folder, names[i], true) == std::pair(width, height));
                }
            }
        };
        const auto rules =
            odl::data::CharacterRules::parse(read_file(imported_from(root) / odl::data::CharacterRules::file_name));
        CHECK(table.class_icons.size() == rules.classes.size());
        CHECK(table.skill_icons.size() == rules.skills.size() + 1);
        CHECK(table.heraldry_icons.size() == 40);
        check(IconTable::class_icon_folder, table.class_icons, 41, 39, true);
        check(IconTable::skill_icon_folder, table.skill_icons, 35, 35, true);
        check(IconTable::heraldry_icon_folder, table.heraldry_icons, 25, 36, false);
        CHECK(table.small_icons.size() == 154);
        check(IconTable::small_icon_folder, table.small_icons, 25, 25, false);
        check(IconTable::small_icon_folder, table.grey_small_icons, 25, 25, false);
    }
}

RELEASE_TEST_CASE("game data: data tables parse and their references stay inside the tables they point to") {
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto npcs = load_table(root, R"(d6npc\.dat)", NpcRecord::size);
        const auto lists = load_table(root, R"(d6trlist\.dat)", TreasureListRecord::size);
        const auto treasures = load_table(root, R"(d6treas\.dat)", TreasureRecord::size);
        const auto monsters = load_table(root, R"(d6mons\.dat)", MonsterRecord::size);
        const auto sounds = load_table(root, R"(d6monsnd\.dat)", MonsterSoundRecord::size);
        const auto props = load_table(root, R"(d6prop\.dat)", PropRecord::size);

        for (std::size_t i = 1; i <= npcs.count(); ++i) {
            for (const auto treasure : NpcRecord::parse(npcs.record(i)).stock_treasures) {
                CHECK(treasure <= treasures.count());
            }
        }
        for (std::size_t i = 1; i <= lists.count(); ++i) {
            CHECK_NOTHROW(TreasureListRecord::parse(lists.record(i)));
        }
        bool treasure_references_valid = true;
        for (std::size_t i = 1; i <= treasures.count(); ++i) {
            for (const auto& entry : TreasureRecord::parse(treasures.record(i)).entries) {
                treasure_references_valid &= entry.kind <= TreasureRecord::List;
                if (entry.kind == TreasureRecord::List) {
                    for (const auto list : entry.lists) {
                        treasure_references_valid &= list <= lists.count();
                    }
                }
            }
        }
        CHECK(treasure_references_valid);
        bool monster_references_valid = true;
        bool monster_values_valid = true;
        for (std::size_t i = 1; i <= monsters.count(); ++i) {
            const auto monster = MonsterRecord::parse(monsters.record(i));
            for (const auto treasure : monster.treasures) {
                monster_references_valid &= treasure >= 0 && static_cast<std::size_t>(treasure) <= treasures.count();
            }
            monster_references_valid &= monster.npc <= npcs.count();
            monster_references_valid &= monster.sound_set >= 0 && static_cast<std::size_t>(monster.sound_set) <= sounds.count();
            for (const auto companion : monster.companions) {
                monster_references_valid &= companion >= 0 && static_cast<std::size_t>(companion) <= monsters.count();
            }
            monster_references_valid &= monster.companions[0] != 0 ||
                                        (monster.companion_chance == 0 && monster.companions[1] == 0);
            monster_values_valid &= monster.type < 16 && std::ranges::max(monster.resistances) <= 100;
            monster_values_valid &= monster.companion_chance >= 0 && monster.companion_chance <= 100;
            const auto& chances = monster.chances;
            for (const auto chance : {chances.strike, chances.cast, chances.leap, chances.steal, chances.raise_shield,
                                      chances.step_aside, chances.step_back, chances.fly, monster.near_spells[0].chance,
                                      monster.near_spells[1].chance}) {
                monster_values_valid &= chance >= 0 && chance <= 100;
            }
        }
        CHECK(monster_references_valid);
        CHECK(monster_values_valid);
        std::size_t breaking = 0;
        for (std::size_t i = 1; i <= props.count(); ++i) {
            const auto prop = PropRecord::parse(props.record(i));
            CHECK((prop.breaking != 0) == ((prop.flags & PropRecord::Breakable) != 0));
            CHECK((prop.sound > 0 || prop.sound_range == 0));
            breaking += prop.breaking == 1;
        }
        CHECK(breaking == 4);
        for (std::size_t i = 1; i <= sounds.count(); ++i) {
            CHECK_NOTHROW(MonsterSoundRecord::parse(sounds.record(i)));
        }
    }
}

RELEASE_TEST_CASE("game data: the options and the keys of the game read, and make the settings of its import") {
    using odl::data::Settings;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        // The game writes this file when it first runs.
        if (const auto file = find_file_ignoring_case(root, steam ? "config.dat" : "gameopt.dat")) {
            const auto options = GameOptions::parse(read_file(*file));
            CHECK(options.monster_difficulty <= (steam ? 3U : 2U));
            CHECK(options.random_encounters <= 2);
            for (const auto slider :
                 {options.mouse_x_sensitivity, options.mouse_y_sensitivity, options.camera_smoothing, options.gamma,
                  options.view_distance, options.tree_and_grass_detail, options.master_volume, options.music_volume,
                  options.speech_volume, options.sound_volume, options.ambient_volume}) {
                CHECK(slider <= 100);
            }
            CHECK(options.width >= 640);
            CHECK(options.height >= 480);
        }

        const auto keys = KeyScript::parse(read_file(game_file(root, R"(default\.kbd)")));
        CHECK(keys.executes.empty());
        CHECK(keys.bindings.size() >= 20);
        Settings unbound;
        for (auto& [action, its_keys] : unbound.keys) {
            its_keys.clear();
        }
        auto taken = unbound;
        odl::importer::take_keys(taken, keys, steam);
        for (const auto* action : {"forward", "back", "left", "right", "jump", "use", "menu", "quest_log", "inventory",
                                   "character"}) {
            CAPTURE(action);
            CHECK(!taken.keys[action].empty());
        }
        for (const auto& binding : keys.bindings) {
            CAPTURE(binding.key_name);
            CHECK(odl::importer::sdl_key_name(binding.key).has_value());
        }

        // The game's start-up never runs `autoexec.kbd`, which would have run `cheats.kbd`.
        const auto autoexec = KeyScript::parse(read_file(game_file(root, R"(autoexec\.kbd)")));
        CHECK(autoexec.bindings.empty());
        CHECK(autoexec.executes == std::vector<std::string>{"cheats.kbd"});
        const auto cheats = KeyScript::parse(read_file(game_file(root, R"(cheats\.kbd)")));
        CHECK(cheats.bindings.size() == 4);
        taken = unbound;
        odl::importer::take_keys(taken, cheats, steam);
        CHECK(taken == unbound);

        const TemporaryDirectory folder;
        CHECK(odl::importer::settings_in(folder.path / "settings.json", root, steam) ==
              odl::importer::import_settings(root, steam));
    }
}

RELEASE_TEST_CASE("game data: the imported item table covers every item the data refers to") {
    using odl::data::ItemRecord;
    using odl::data::ItemTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const TemporaryDirectory imported;
        CHECK(odl::importer::import_needed(root, imported.path));
        odl::importer::import_game(root, imported.path);
        CHECK(!odl::importer::import_needed(root, imported.path));
        const auto items = ItemTable::parse(read_file(imported.path / ItemTable::file_name));

        const auto names = StringTable::parse(read_file(game_file(root, R"(iname\.dat)")));
        REQUIRE(!names.entries.empty());
        CHECK(names.entries.size() == items.count());
        CHECK(names.entries.back().id == items.count());

        const bool steam = is_steam_edition(root);
        std::size_t existing = 0;
        std::size_t bows = 0;
        std::size_t spells_with_mana_cost = 0;
        std::size_t bites = 0;
        std::size_t claws = 0;
        std::size_t axes = 0;
        std::map<int, int> weapons_showing;
        bool numbers_in_range = true;
        bool bows_fire_ammunition = true;
        bool gold_amounts_ordered = true;
        bool flags_fit_categories = true;
        bool steam_fields_fit_version = true;
        bool ranges_ordered = true;
        for (std::size_t number = 1; number <= items.count(); ++number) {
            const auto& item = items.item(number);
            if (!item.exists()) {
                continue;
            }
            ++existing;
            numbers_in_range &= item.category <= ItemRecord::ClassAbility && item.skill < 64 &&
                                item.charge_type < 13 && item.ammunition_kind < 6 && item.identify_level <= 20 &&
                                item.use_effect <= ItemRecord::RestoreMana && item.accuracy <= 8 &&
                                item.recharge_seconds >= 0 && item.regeneration_seconds >= 0;
            if (item.category == ItemRecord::Weapon && (item.flags & ItemRecord::HasStrikeEffect) != 0) {
                ++weapons_showing[odl::rules::hit_effect_of(item, {}).value_or(0)];
            }
            for (const auto& hit : item.hit_effects) {
                numbers_in_range &= hit.effect < 16 && hit.chance <= 100;
            }
            for (const auto resistance : item.resistances) {
                numbers_in_range &= resistance <= 100;
            }
            if (item.category == ItemRecord::Weapon && item.kind == 2) {
                ++bows;
                bows_fire_ammunition &= item.ammunition_kind == 1 && item.projectile_item >= 1 &&
                                        item.projectile_item <= items.count() &&
                                        items.item(item.projectile_item).category == ItemRecord::Ammunition;
            }
            if (item.medium_range != 0) {
                ranges_ordered &= item.category == ItemRecord::Weapon && item.kind == 1 &&
                                  item.reach <= item.medium_range && item.medium_range <= item.range;
            }
            if (item.category == ItemRecord::Gold) {
                gold_amounts_ordered &= item.value >= 1 && item.value <= item.quantity;
            }
            if (item.has(ItemRecord::TwoHanded) || item.has(ItemRecord::MagicWeaponUsableInMelee) ||
                item.has(ItemRecord::OffHand) || item.accuracy != 0) {
                flags_fit_categories &= item.category == ItemRecord::Weapon || item.category == ItemRecord::Ammunition;
            }
            if (item.attack_flags != 0) {
                flags_fit_categories &= item.category == ItemRecord::Weapon;
                bites += item.attack_flags == ItemRecord::Bite;
                claws += item.attack_flags == ItemRecord::Claw;
                axes += item.attack_flags == ItemRecord::Axe;
            }
            if (item.has(ItemRecord::ReflectsProjectiles)) {
                flags_fit_categories &= item.category == ItemRecord::Shield;
            }
            if (item.has(ItemRecord::FemaleOnly) || item.has(ItemRecord::WornInPlaceOfHair)) {
                flags_fit_categories &= item.category == ItemRecord::Armour;
            }
            if (item.mana_cost != 0) {
                ++spells_with_mana_cost;
            }
            if (steam) {
                steam_fields_fit_version &= item.quality <= ItemRecord::rolled_quality && item.min_rolled_quality <= 5;
            } else {
                steam_fields_fit_version &= item.weight == 0 && item.cooldown_ms == 0 && item.quality == 0;
            }
        }
        // Every strike effect of a weapon is one that its attacks show.
        CHECK(weapons_showing == std::map<int, int>{{68, 11}, {114, 8}, {118, 3}, {122, 16}, {125, 10}});
        CHECK(existing == (steam ? 946 : 938));
        CHECK(bites == 26);
        CHECK(claws == 17);
        CHECK(axes == 16);
        CHECK(bows > 10);
        CHECK(numbers_in_range);
        CHECK(bows_fire_ammunition);
        CHECK(gold_amounts_ordered);
        CHECK(flags_fit_categories);
        CHECK(steam_fields_fit_version);
        CHECK(ranges_ordered);
        CHECK((spells_with_mana_cost > 50) == steam);

        bool references_valid = true;
        const auto lists = load_table(root, R"(d6trlist\.dat)", TreasureListRecord::size);
        for (std::size_t i = 1; i <= lists.count(); ++i) {
            for (const auto slot : TreasureListRecord::parse(lists.record(i)).slots) {
                references_valid &= slot <= items.count();
            }
        }
        const auto treasures = load_table(root, R"(d6treas\.dat)", TreasureRecord::size);
        for (std::size_t i = 1; i <= treasures.count(); ++i) {
            for (const auto& entry : TreasureRecord::parse(treasures.record(i)).entries) {
                if (entry.kind == TreasureRecord::Gold || entry.kind == TreasureRecord::Item) {
                    references_valid &= entry.roll.base >= 1 && entry.roll.base <= items.count();
                }
            }
        }
        const auto monsters = load_table(root, R"(d6mons\.dat)", MonsterRecord::size);
        for (std::size_t i = 1; i <= monsters.count(); ++i) {
            for (const auto& gear : MonsterRecord::parse(monsters.record(i)).gear) {
                references_valid &= gear.item >= 1 && gear.item <= items.count();
            }
        }
        CHECK(references_valid);
    }
}

RELEASE_TEST_CASE("game data: the imported skills and spells are the ones that items and monsters name") {
    using odl::data::CharacterRules;
    using odl::data::ItemRecord;
    using odl::data::ItemTable;
    using odl::data::SpellRecipe;
    using odl::data::SpellTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto imported = imported_from(root);
        const auto rules = CharacterRules::parse(read_file(imported / CharacterRules::file_name));
        const auto spells = SpellTable::parse(read_file(imported / SpellTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        CHECK(rules.skills.size() == (steam ? 57 : 45));
        CHECK(rules.classes.size() == (steam ? 43 : 35));
        CHECK(spells.spells.size() == (steam ? 145 : 141));
        CHECK(spells.reagents.size() == (steam ? 27 : 36));
        CHECK(spells.stones.size() == (steam ? 0 : 24));

        const auto asks = std::count_if(rules.classes.begin(), rules.classes.end(),
                                        [](const auto& each) { return !each.min_skills.empty(); });
        CHECK(asks == (steam ? 0 : 30));

        // Each skill and class of the Collector's Edition has a description, whose first line has text.
        const auto strings = StringTable::parse(read_file(game_file(root, R"(d6string\.dat)")));
        const auto described = [&](std::int32_t first, std::int16_t description) {
            const auto* line = strings.find(static_cast<std::uint32_t>(first + description));
            return description >= 0 && line != nullptr && !line->empty();
        };
        for (std::size_t number = 0; number < rules.skills.size(); ++number) {
            CAPTURE(number);
            CHECK(described(CharacterRules::skill_descriptions, rules.skills[number].description) ==
                  (!steam && number > 0));
        }
        for (const auto& each : rules.classes) {
            CHECK(described(CharacterRules::class_descriptions, each.description) == !steam);
        }

        // The kit of a new character: every item of it exists in the game, and each of the four classes that a player
        // starts as adds a melee weapon to the common kit, which has none.
        const auto weapons_of = [&](const std::vector<odl::data::KitItem>& kit) {
            return std::count_if(kit.begin(), kit.end(), [&](const odl::data::KitItem& given) {
                REQUIRE(given.item >= 1);
                REQUIRE(given.item <= items.count());
                const auto& item = items.item(given.item);
                return item.category == ItemRecord::Weapon && item.kind == 0;
            });
        };
        CHECK(rules.kit.size() == 6);
        CHECK(weapons_of(rules.kit) == 0);
        for (std::size_t number = 0; number < rules.classes.size(); ++number) {
            CAPTURE(number);
            const bool starts = number >= 1 && number <= 4;
            CHECK(rules.classes[number].kit.empty() == !starts);
            CHECK((weapons_of(rules.classes[number].kit) >= 1) == starts);
            CHECK(rules.classes[number].takes_off.size() == (number == 1 ? 1 : 0));
        }

        for (std::size_t number = 1; number <= items.count(); ++number) {
            CAPTURE(number);
            const auto& item = items.item(number);
            CHECK(item.skill < rules.skills.size());
            if (item.use_effect == ItemRecord::AttackSpell || item.use_effect == ItemRecord::EnchantHeldWeapon ||
                item.use_effect == ItemRecord::OtherSpell) {
                CHECK(spells.find(item.use_parameter) != nullptr);
            }
        }
        const auto are_made_by = [&](const std::vector<SpellRecipe>& recipes, ItemRecord::Category category) {
            return std::all_of(recipes.begin(), recipes.end(), [&](const SpellRecipe& recipe) {
                const auto& item = items.item(recipe.item);
                return item.category == category && item.use_parameter == recipe.spell;
            });
        };
        CHECK(are_made_by(spells.reagents, ItemRecord::NetherSpell));
        CHECK(are_made_by(spells.stones, ItemRecord::RuneSpell));

        const auto monsters = load_table(root, R"(d6mons\.dat)", MonsterRecord::size);
        for (std::size_t number = 1; number <= monsters.count(); ++number) {
            CAPTURE(number);
            for (const auto spell : MonsterRecord::parse(monsters.record(number)).spells) {
                CHECK(spells.find(spell) != nullptr);
            }
        }
    }
}

TEST_CASE("game data: the imported encounters name monsters and levels of the game") {
    using odl::data::EncounterTable;
    using odl::data::SegmentTable;
    std::vector<EncounterTable> tables;
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = EncounterTable::parse(read_file(imported / EncounterTable::file_name));
        const auto segments = SegmentTable::parse(read_file(imported / SegmentTable::file_name));
        const auto monsters = load_table(root, R"(d6mons\.dat)", MonsterRecord::size);

        // A spiral from the middle of the square outwards.
        CHECK(table.cell_order.front() == 12);
        for (std::size_t i = 1; i < table.cell_order.size(); ++i) {
            const int from = table.cell_order[i - 1];
            const int to = table.cell_order[i];
            CHECK(std::abs(from % 5 - to % 5) + std::abs(from / 5 - to / 5) == 1);
        }

        const auto has_place = [&](std::uint8_t segment, std::optional<std::uint8_t> level) {
            return !level || *level <= segments.segment(segment).levels.size();
        };
        REQUIRE(table.quiet_boxes.size() == 4);
        REQUIRE(table.empty_boxes.size() == 2);
        for (const auto* boxes : {&table.quiet_boxes, &table.empty_boxes}) {
            for (const auto& box : *boxes) {
                CHECK(has_place(box.segment, box.level));
                CHECK(segments.segment(box.segment).settings.has_value());
            }
        }
        CHECK(table.empty_boxes[1].segment == 45);
        CHECK(table.empty_boxes[1].level == 1);

        REQUIRE(table.tables.size() == 46);
        CHECK(table.levels.size() == 64);
        std::set<std::uint8_t> named(table.overworld.begin(), table.overworld.end());
        std::set<std::uint8_t> with_a_table;
        std::multiset<std::uint8_t> without_the_level;
        for (const auto& level : table.levels) {
            named.insert(level.table);
            if (level.table != 0) {
                with_a_table.insert(level.segment);
            }
            if (!has_place(level.segment, level.level)) {
                without_the_level.insert(level.segment);
            }
        }
        // The list names levels that the loader never reads.
        CHECK(without_the_level == std::multiset<std::uint8_t>{32, 33, 39, 39});
        // Four segments have encounters on but get no table from the loader: nothing spawns there.
        std::set<std::uint8_t> on_without_a_table;
        for (std::size_t number = 0; number < SegmentTable::segment_count; ++number) {
            if (segments.segment(number).encounters.on && !with_a_table.contains(static_cast<std::uint8_t>(number))) {
                on_without_a_table.insert(static_cast<std::uint8_t>(number));
            }
        }
        CHECK(on_without_a_table == std::set<std::uint8_t>{1, 2, 3, 34});
        // Only an event assigns table 13 to a place.
        CHECK(named.size() == 45);
        CHECK(!named.contains(13));

        const auto is_a_monster = [&](std::uint16_t number) {
            return number < monsters.count() && !MonsterRecord::parse(monsters.record(number)).name.empty();
        };
        for (const auto number : named) {
            CAPTURE(int{number});
            // Three tables have nothing in them, for the places without creatures. Table 12 has no
            // common monster: six rolls in ten make nothing there.
            const bool empty = number == 0 || number == 2 || number == 3;
            for (const auto& row : table.tables[number]) {
                for (std::size_t column = 0; column < row.size(); ++column) {
                    const bool none = empty || (number == 12 && column == 0);
                    CHECK((row[column] == 0) == none);
                    CHECK((none || is_a_monster(row[column])));
                }
            }
        }
        for (const auto& water : table.water_tables) {
            for (const auto& row : water) {
                CHECK(std::all_of(row.begin(), row.end(), is_a_monster));
            }
        }
        // Outside its blocks, the overworld uses the table of its own entry.
        CHECK(table.table_at(0, std::nullopt, 17.0F * EncounterTable::block_size, 0.0F) == 1);
        tables.push_back(table);
    }
    if (tables.size() == 2) {
        // The Steam release has other monsters in five tables and nothing else changed.
        std::vector<std::size_t> changed;
        for (std::size_t number = 0; number < tables[0].tables.size(); ++number) {
            if (tables[0].tables[number] != tables[1].tables[number]) {
                changed.push_back(number);
            }
        }
        CHECK(changed == std::vector<std::size_t>{14, 15, 16, 17, 20});
        tables[1].tables = tables[0].tables;
        tables[1].source = tables[0].source;
        CHECK(tables[0] == tables[1]);
    }
}


RELEASE_TEST_CASE("game data: a new Fighter grows by the rule of its release: by points that its gear asks for, or by "
                  "levels") {
    using odl::data::Attribute;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto imported = imported_from(root);
        const auto rules = odl::data::CharacterRules::parse(read_file(imported / odl::data::CharacterRules::file_name));
        const auto items = odl::data::ItemTable::parse(read_file(imported / odl::data::ItemTable::file_name));
        const odl::rules::Growth growth(steam, rules);
        const odl::rules::CombatRules combat_rules(steam);
        std::minstd_rand random;
        auto fighter = odl::rules::new_character(rules, items, steam, {"", 0, false, 1}, random);
        if (steam) {
            // A human has an Honor of 10, which adds nothing to what it earns.
            const int rolled = fighter.attribute_points;
            growth.earn(fighter, 1000);
            CHECK(growth.level_up(fighter) == 1);
            CHECK(fighter.level == 2);
            CHECK(fighter.points == 3);
            CHECK(fighter.attribute_points == rolled + 3);
            CHECK(fighter.hit_points == combat_rules.max_hit_points(fighter));
            // Sword is a skill of the Fighter, which starts at 1. Polearm is a Knight's. Athletics is open to all, and a
            // point starts it.
            constexpr std::size_t sword = 2;
            constexpr std::size_t polearm = 6;
            constexpr std::size_t athletics = 32;
            CHECK(fighter.skills.at(sword) == 1);
            CHECK(growth.raise_skill(fighter, sword));
            CHECK(fighter.skills.at(sword) == 2);
            CHECK(fighter.points == 2);
            CHECK(!growth.price_of_skill(fighter, sword));
            CHECK(!growth.price_of_skill(fighter, polearm));
            CHECK(!fighter.skills.contains(athletics));
            CHECK(growth.raise_skill(fighter, athletics));
            CHECK(fighter.skills.at(athletics) == 1);
            CHECK(fighter.points == 1);
            CHECK(growth.raise(fighter, Attribute::Vitality));
            CHECK(combat_rules.max_hit_points(fighter) == fighter.hit_points + 2);
            continue;
        }
        // The kit asks for more skill than a new character has, which costs strike and parry until the skills are
        // bought.
        constexpr std::size_t light_weapons = 2;
        constexpr std::size_t heavy_weapons = 4;
        constexpr std::size_t light_armor = 12;
        constexpr std::size_t light_shield = 15;
        const auto unskilled = combat_rules.player_fighter(fighter, items);
        CHECK(fighter.points == 10000);
        CHECK(growth.price(fighter, Attribute::Strength) == 1414);
        for (const auto skill : {light_weapons, light_armor, light_armor, light_shield}) {
            CAPTURE(skill);
            CHECK(growth.raise_skill(fighter, skill));
        }
        CHECK(fighter.skills.at(light_armor) == 2);
        CHECK(fighter.points < 10000);
        CHECK(fighter.points > 0);
        const auto skilled = combat_rules.player_fighter(fighter, items);
        CHECK(skilled.parry == unskilled.parry + 6);
        CHECK(skilled.strike == unskilled.strike + 12);
        // Only the classes that list Heavy Weapons can start it.
        CHECK(!growth.price_of_skill(fighter, heavy_weapons));
        growth.earn(fighter, 2000);
        CHECK(fighter.level == 1);
        const int before_the_level = fighter.points;
        CHECK(growth.level_up(fighter) == 1);
        CHECK(fighter.points == before_the_level + 2500);
    }
}

RELEASE_TEST_CASE("game data: the image files of the texture cache read as images") {
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto cache = find_file_ignoring_case(root, "CacheTex");
        REQUIRE(cache);
        std::size_t with_alpha = 0;
        std::size_t without = 0;
        for (const auto& entry : fs::directory_iterator(*cache)) {
            auto extension = entry.path().extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (!entry.is_regular_file() || (extension != ".bmp" && extension != ".tga")) {
                continue;
            }
            CAPTURE(entry.path().string());
            const auto image = read_image(read_file(entry.path()));
            CHECK(image.width <= 1024);
            CHECK(image.height <= 1024);
            REQUIRE(image.rgba.size() == std::size_t{image.width} * image.height * 4);
            // The images with alpha are the TGA files.
            CHECK(image.has_alpha == (extension == ".tga"));
            (image.has_alpha ? with_alpha : without) += 1;
            if (!image.has_alpha) {
                bool opaque = true;
                for (std::size_t i = 3; i < image.rgba.size(); i += 4) {
                    opaque = opaque && image.rgba[i] == std::byte{255};
                }
                CHECK(opaque);
            }
        }
        CHECK(with_alpha == 71);
        CHECK(without == 390);
    }
}
