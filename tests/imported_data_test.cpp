#include "byte_builder.h"
#include "encounter_code.h"
#include "character_rules_data.h"
#include "scene_rules_data.h"
#include "spell_data.h"

#include "engine/data/action_table.h"
#include "engine/data/animation_sound_table.h"
#include "engine/data/attachment_table.h"
#include "engine/data/body_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/data/effect_table.h"
#include "engine/data/encounter_table.h"
#include "engine/data/font_table.h"
#include "engine/data/icon_table.h"
#include "engine/data/scene_rules.h"
#include "engine/data/sky_model_table.h"
#include "engine/data/source_id.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/texture_rules.h"
#include "engine/formats/byte_reader.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl::data;
using odl::formats::FormatError;

TEST_CASE("SourceId tells files apart by size and FNV-1a hash") {
    CHECK(SourceId::of({}).size == 0);
    CHECK(SourceId::of({}).hash == 0xCBF29CE484222325ULL);
    const auto one = ByteBuilder().text("a").bytes;
    CHECK(SourceId::of(one).size == 1);
    CHECK(SourceId::of(one).hash == 0xAF63DC4C8601EC8CULL);
    CHECK(SourceId::of(one) != SourceId::of(ByteBuilder().text("b").bytes));
}

namespace {

constexpr std::size_t header_size = 32;
constexpr std::size_t record_size = 176;

// Every field differs from its default and from its neighbours.
ItemRecord item_with_every_field_set() {
    ItemRecord item;
    item.category = ItemRecord::Weapon;
    item.kind = 2;
    item.flags = 0x04010240;
    item.attack_flags = ItemRecord::Axe;
    item.value = 4000;
    item.weight = 1.5F;
    item.quantity = 100;
    item.charges_per_use = 25;
    item.recharge_seconds = 180.0F;
    item.durability = 80;
    item.identify_level = 3;
    item.stance = 5;
    item.small_icon = 9;
    item.icon = 300;
    item.worn_icon = 301;
    item.world_model = 190;
    item.body_variant = 7;
    item.sound_class = 6;
    item.blade_shape = 4;
    item.pickup_text = 1020;
    item.pickup_trigger = 0x8002;
    item.skill = 10;
    item.required_skill_level = 11;
    item.required_strength = 24;
    item.level = 12;
    item.invoke = 2;
    item.use_effect = ItemRecord::OtherSpell;
    item.use_parameter = 27;
    item.use_time_ms = 70000;
    item.cooldown_ms = 1'800'000;
    item.mana_cost = 45;
    item.reach = 1536;
    item.medium_range = 8192;
    item.range = 16384;
    item.damage = {2, 6, 3};
    item.hit_effects = {{{7, 20, 3}, {8, 21, 4}, {9, 22, 5}, {10, 23, 6}}};
    item.strike_effect = 58;
    item.charge_type = 13;
    item.ammunition_kind = 1;
    item.projectile_item = 86;
    item.accuracy = 14;
    item.effective_against = 0x0044;
    item.armour = -3;
    item.armour_bonus = 15;
    item.strike_bonus = 16;
    item.parry_bonus = -4;
    item.damage_bonus_percent = 17;
    item.attack_delay = -50;
    item.influence_bonus = 18;
    item.critical_bonus = 19;
    item.power_bonus = -1;
    item.resistances = {31, 32, 33, 34, 35, 36};
    item.regeneration_seconds = 2.0F;
    item.quality = ItemRecord::rolled_quality;
    item.min_rolled_quality = 37;
    return item;
}

} // namespace

TEST_CASE("ItemTable file") {
    ItemTable table;
    table.source = {1234, 0x1122334455667788ULL};
    table.items = {item_with_every_field_set(), ItemRecord{}};
    const auto file = table.serialize();

    SUBCASE("survives a round trip and numbers items from 1") {
        CHECK(file.size() == header_size + 2 * record_size);
        const auto loaded = ItemTable::parse(file);
        CHECK(loaded.source == table.source);
        REQUIRE(loaded.count() == 2);
        CHECK(loaded.item(1) == item_with_every_field_set());
        CHECK(loaded.item(1).has(ItemRecord::TwoHanded));
        CHECK(loaded.item(1).has(ItemRecord::Axe));
        CHECK(!loaded.item(1).has(ItemRecord::Stackable));
        CHECK(loaded.item(2) == ItemRecord{});
        CHECK_THROWS_AS(loaded.item(0), FormatError);
        CHECK_THROWS_AS(loaded.item(3), FormatError);
    }
    SUBCASE("an item without a world model is a number the game leaves undefined") {
        CHECK(table.item(1).exists());
        CHECK(!table.item(2).exists());
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(ItemTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(ItemTable::parse(wrong_version), FormatError);
        auto wrong_record_size = file;
        wrong_record_size[24] = std::byte{88};
        CHECK_THROWS_AS(ItemTable::parse(wrong_record_size), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(ItemTable::parse(truncated), FormatError);
        CHECK_THROWS_AS(ItemTable::parse(std::span(file).first(10)), FormatError);
    }
}

TEST_CASE("AnimationSoundTable file") {
    AnimationSoundTable table;
    table.source = {4321, 0x8877665544332211ULL};
    table.body_types.resize(3);
    table.body_types[1].without_terrain[0] = {{608, 5, 1}, {612, 17, 2}};
    table.body_types[1].on_terrain[11] = {{394, 300, 0}};
    const auto file = table.serialize();

    SUBCASE("survives a round trip") {
        const auto loaded = AnimationSoundTable::parse(file);
        CHECK(loaded.source == table.source);
        CHECK(loaded.body_types == table.body_types);
    }
    SUBCASE("gives the cues of a track, and none for what it lacks") {
        CHECK(table.track(1, 0, false).size() == 2);
        CHECK(table.track(1, 0, true).empty());
        CHECK(table.track(1, 11, true).size() == 1);
        CHECK(table.track(3, 0, false).empty());
        CHECK(table.track(1, 12, false).empty());
    }
    SUBCASE("rejects wrong sizes and tracks that make no sense") {
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(AnimationSoundTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(AnimationSoundTable::parse(longer), "animation sounds: more data than the tracks take",
                             FormatError);
        const std::vector<AnimationSoundTable::Track> wrong_tracks{
            AnimationSoundTable::Track(9, {608, 5, 1}), {{0, 5, 1}}, {{608, 5, 3}}};
        for (const auto& wrong : wrong_tracks) {
            table.body_types[2].on_terrain[3] = wrong;
            CHECK_THROWS_WITH_AS(table.serialize(), "animation sounds: a track that makes no sense", FormatError);
        }
    }
}

TEST_CASE("ActionTable file") {
    using PlaybackMode = ActionTable::PlaybackMode;
    ActionTable table;
    table.source = {4321, 0x8877665544332211ULL};
    table.actions.resize(3);
    table.actions[0].plays = {{PlaybackMode::Loop, std::nullopt, std::nullopt, std::nullopt, 0.5F, 0.0F}};
    table.actions[2].plays = {{PlaybackMode::Once, 41, 42, 43, 0.5F, 0.25F},
                              {PlaybackMode::Once, 44, 44, std::nullopt, 0.5F, 0.0F}};
    table.actions[2].exceptions = {{{3, 300}, {{PlaybackMode::Overlay, 45, 45, std::nullopt, 0.125F, 0.0F}}},
                                   {{4}, {{PlaybackMode::OverlayLoop, 46, 46, std::nullopt, 0.125F, 0.0F}}}};
    const auto file = table.serialize();

    SUBCASE("survives a round trip") {
        const auto loaded = ActionTable::parse(file);
        CHECK(loaded.source == table.source);
        CHECK(loaded.actions == table.actions);
    }
    SUBCASE("gives what a body type plays for an action") {
        CHECK(table.plays(2, 0) == table.actions[2].plays);
        CHECK(table.plays(2, 300) == table.actions[2].exceptions[0].plays);
        CHECK(table.plays(2, 4) == table.actions[2].exceptions[1].plays);
        CHECK(table.plays(1, 0).empty());
        CHECK(table.plays(3, 0).empty());
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(ActionTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(ActionTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(ActionTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(ActionTable::parse(longer), "actions: more data than the actions take", FormatError);
        auto endless = file;
        endless[26] = std::byte{1};
        CHECK_THROWS_WITH_AS(ActionTable::parse(endless), "actions: too many actions", FormatError);
        // The animation number of the first action, which follows its play count and its `PlaybackMode`.
        auto past_last = file;
        past_last[24 + 4 + 2] = std::byte{0};
        CHECK_THROWS_WITH_AS(ActionTable::parse(past_last), "actions: an animation's number that is too large",
                             FormatError);
    }
    SUBCASE("refuses an action that makes no sense") {
        const auto refused = [](const ActionTable& wrong) {
            CHECK_THROWS_WITH_AS(wrong.serialize(), "actions: an action that makes no sense", FormatError);
        };
        for (const float ease : {-1.0F, 61.0F, std::numeric_limits<float>::quiet_NaN()}) {
            CAPTURE(ease);
            auto wrong = table;
            wrong.actions[0].plays[0].ease = ease;
            refused(wrong);
            wrong = table;
            wrong.actions[2].exceptions[1].plays[0].next_ease = ease;
            refused(wrong);
        }
        auto unknown_mode = table;
        unknown_mode.actions[0].plays[0].mode = static_cast<PlaybackMode>(4);
        refused(unknown_mode);
        auto unknown_body_type = table;
        unknown_body_type.actions[2].exceptions[0].body_types.clear();
        refused(unknown_body_type);
        auto without_plays = table;
        without_plays.actions[2].exceptions[0].plays.clear();
        refused(without_plays);
        auto unknown_action = table;
        unknown_action.actions[2].plays.clear();
        refused(unknown_action);
        auto too_many = table;
        too_many.actions.resize(ActionTable::max_actions + 1);
        CHECK_THROWS_WITH_AS(too_many.serialize(), "actions: too many actions", FormatError);
    }
}

TEST_CASE("FontTable file") {
    FontTable table;
    table.source = {4321, 0x8877665544332211ULL};
    table.atlas_fonts = {{5, "Fonts/DLII_Font05.FNT", -7, 4, true}, {40, "fonts/dlii_font40.fnt", -128, 255, false}};
    table.bitmap_fonts = {{0, "TALL.FNT", "tall.p16", std::vector<std::uint16_t>(FontTable::made_colours, 0x8410)},
                          {4, "SMALL.FNT", "", {}}};
    table.bitmap_fonts[0].colours.back() = 0xFFFF;
    const auto file = table.serialize();

    SUBCASE("survives a round trip and gives the font of a number") {
        const std::size_t bitmap_fonts = (1 + 1 + 8 + 1 + 8 + 1 + 2 * 64) + (1 + 1 + 9 + 1 + 1);
        CHECK(file.size() == 24 + 4 + 2 * (1 + 1 + 21 + 3) + 4 + bitmap_fonts);
        const auto loaded = FontTable::parse(file);
        CHECK(loaded.source == table.source);
        CHECK(loaded.atlas_fonts == table.atlas_fonts);
        CHECK(loaded.bitmap_fonts == table.bitmap_fonts);
        REQUIRE(loaded.bitmap_font(4) != nullptr);
        CHECK(loaded.bitmap_font(4)->file == "SMALL.FNT");
        CHECK(loaded.bitmap_font(1) == nullptr);
        REQUIRE(loaded.atlas_font(40) != nullptr);
        CHECK(loaded.atlas_font(40)->spacing == -128);
        CHECK(loaded.atlas_font(6) == nullptr);
        CHECK(loaded.atlas_font(300) == nullptr);
    }
    SUBCASE("can be without atlas fonts, as that of the Collector's Edition") {
        table.atlas_fonts.clear();
        const auto loaded = FontTable::parse(table.serialize());
        CHECK(loaded.atlas_fonts.empty());
        CHECK(loaded.bitmap_fonts == table.bitmap_fonts);
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(FontTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(FontTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(FontTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(FontTable::parse(longer), "fonts: more data than the fonts take", FormatError);
        auto endless = file;
        endless[25] = std::byte{1};
        CHECK_THROWS_WITH_AS(FontTable::parse(endless), "fonts: too many atlas fonts", FormatError);
        auto endless_bitmaps = file;
        endless_bitmaps[24 + 4 + 2 * 26 + 1] = std::byte{1};
        CHECK_THROWS_WITH_AS(FontTable::parse(endless_bitmaps), "fonts: too many bitmap fonts", FormatError);
        auto half_filtered = file;
        half_filtered[24 + 4 + 2 * 26 - 1] = std::byte{2};
        CHECK_THROWS_WITH_AS(FontTable::parse(half_filtered), "fonts: an atlas font that is neither filtered nor not",
                             FormatError);
    }
    SUBCASE("holds the fonts in the order of their numbers, each with a file of the game's folder") {
        auto swapped = table;
        std::swap(swapped.atlas_fonts[0], swapped.atlas_fonts[1]);
        const char* out_of_order = "fonts: the atlas fonts are not in the order of their numbers";
        CHECK_THROWS_WITH_AS(swapped.serialize(), out_of_order, FormatError);
        auto twice = table;
        twice.atlas_fonts[1].number = 5;
        CHECK_THROWS_WITH_AS(twice.serialize(), out_of_order, FormatError);
        auto past_last = table;
        past_last.atlas_fonts[1].number = FontTable::max_atlas_fonts;
        CHECK_THROWS_WITH_AS(past_last.serialize(), out_of_order, FormatError);
        const char* senseless = "fonts: a file name that makes no sense";
        for (const char* name : {"", "../Fonts/A.FNT", "Fonts//A.FNT", "Fonts\\A.FNT", "/Fonts/A.FNT", "Fonts/"}) {
            CAPTURE(name);
            auto atlas_table = table;
            atlas_table.atlas_fonts[0].file = name;
            CHECK_THROWS_WITH_AS(atlas_table.serialize(), senseless, FormatError);
        }
        auto bitmap_table = table;
        bitmap_table.bitmap_fonts[0].file = "";
        CHECK_THROWS_WITH_AS(bitmap_table.serialize(), senseless, FormatError);
        bitmap_table = table;
        bitmap_table.bitmap_fonts[1].file = "Fonts/SMALL.FNT";
        CHECK_THROWS_WITH_AS(bitmap_table.serialize(), senseless, FormatError);
        bitmap_table = table;
        bitmap_table.bitmap_fonts[0].palette = "../tall.p16";
        CHECK_THROWS_WITH_AS(bitmap_table.serialize(), senseless, FormatError);
        const char* not_by_slot = "fonts: the bitmap fonts are not in the order of their slots";
        auto same_slot = table;
        same_slot.bitmap_fonts[1].slot = 0;
        CHECK_THROWS_WITH_AS(same_slot.serialize(), not_by_slot, FormatError);
        auto past_slots = table;
        past_slots.bitmap_fonts[1].slot = FontTable::max_bitmap_fonts;
        CHECK_THROWS_WITH_AS(past_slots.serialize(), not_by_slot, FormatError);
    }
    SUBCASE("holds all the colours that the program makes for a bitmap font, or none") {
        auto short_of_one = table;
        short_of_one.bitmap_fonts[0].colours.pop_back();
        CHECK_THROWS_WITH_AS(short_of_one.serialize(), "fonts: a bitmap font with a wrong number of colours",
                             FormatError);
    }
}

TEST_CASE("IconTable file") {
    IconTable table;
    table.source = {8642, 0x0F1E2D3C4B5A6978ULL};
    table.item_icons = {"icon_tin_cup.bmp", "Salt&Pepper.BMP", "icon_tin_cup.bmp"};
    table.class_icons = {"class_baker"};
    table.skill_icons = {"skill_kneading", "skill_whistling"};
    table.heraldry_icons = {"crest_oven"};
    table.small_icons = {"small_broth_clr"};
    table.grey_small_icons = {"small_broth_bw"};
    const auto file = table.serialize();

    SUBCASE("survives a round trip, with the file of each icon under its number") {
        CHECK(file.size() == 24 + 4 + (1 + 16) + (1 + 15) + (1 + 16) + 4 + (1 + 11) + 4 + (1 + 14) + (1 + 15) + 4 +
                                 (1 + 10) + 4 + (1 + 15) + 4 + (1 + 14));
        const auto loaded = IconTable::parse(file);
        CHECK(loaded.source == table.source);
        CHECK(loaded.item_icons == table.item_icons);
        CHECK(loaded.class_icons == table.class_icons);
        CHECK(loaded.skill_icons == table.skill_icons);
        CHECK(loaded.heraldry_icons == table.heraldry_icons);
        CHECK(loaded.small_icons == table.small_icons);
        CHECK(loaded.grey_small_icons == table.grey_small_icons);
    }
    SUBCASE("can be without icons, as that of the Steam version") {
        const IconTable empty;
        CHECK(IconTable::parse(empty.serialize()).item_icons.empty());
    }
    SUBCASE("gives the path of the icon of a class, a skill or a heraldry, in colour and in grey") {
        CHECK(IconTable::bitmap_of(IconTable::skill_icon_folder, "skill_kneading") ==
              "interface/skills/skill_kneading.bmp");
        CHECK(IconTable::bitmap_of(IconTable::class_icon_folder, "class_baker", true) ==
              "interface/ClassIcons/class_baker_bw.bmp");
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(IconTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(IconTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(IconTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(IconTable::parse(longer), "icons: more data than the icons take", FormatError);
        auto endless = file;
        endless[26] = std::byte{1};
        CHECK_THROWS_WITH_AS(IconTable::parse(endless), "icons: too many icons", FormatError);
        auto too_many = table;
        too_many.item_icons.resize(IconTable::max_icons + 1, "icon_tin_cup.bmp");
        CHECK_THROWS_WITH_AS(too_many.serialize(), "icons: too many icons", FormatError);
        auto without_grey = file;
        without_grey.resize(file.size() - (1 + 14));
        without_grey[without_grey.size() - 4] = std::byte{0};
        CHECK_THROWS_WITH_AS(IconTable::parse(without_grey), "icons: a small icon that is not there in both colours",
                             FormatError);
    }
    SUBCASE("holds only names of files that stay in the folder of the icons") {
        const std::string too_long(IconTable::max_file_length + 1, 'a');
        for (const char* name : {"", "../icon.bmp", "icons/icon.bmp", "icons\\icon.bmp", ".icon.bmp", "icon..bmp",
                                 "icon bmp", too_long.c_str()}) {
            CAPTURE(name);
            auto senseless = table;
            senseless.item_icons[1] = name;
            CHECK_THROWS_WITH_AS(senseless.serialize(), "icons: a file name that makes no sense", FormatError);
            senseless = table;
            senseless.heraldry_icons[0] = name;
            CHECK_THROWS_WITH_AS(senseless.serialize(), "icons: a file name that makes no sense", FormatError);
        }
        auto written = file;
        written[24 + 4 + 1] = std::byte{'/'};
        CHECK_THROWS_WITH_AS(IconTable::parse(written), "icons: a file name that makes no sense", FormatError);
    }
}

TEST_CASE("SkyModelTable file") {
    SkyModelTable table;
    table.source = {4321, 0x8877665544332211ULL};
    table.files = {"DOME_FAIR.GR2", "DOME_WISPS.GR2", "DOME_HEAPS.GR2", "DOME_GREY.GR2",
                   "dome_ember.gr2", "dome_ember.gr2", "dome_rose.gr2", "DOME_GREY.GR2"};
    const auto file = table.serialize();

    SUBCASE("survives a round trip and gives a model for each weather under each sky") {
        CHECK(file.size() == 24 + 4 + 8 + 13 + 14 + 14 + 13 + 14 + 14 + 13 + 13);
        const auto loaded = SkyModelTable::parse(file);
        CHECK(loaded.source == table.source);
        CHECK(loaded.files == table.files);
        CHECK(loaded.skies() == 2);
        CHECK(loaded.file(0, 1) == "DOME_WISPS.GR2");
        CHECK(loaded.file(1, 2) == "dome_rose.gr2");
        CHECK_THROWS_WITH_AS(loaded.file(2, 0), "sky models: no such sky or weather", FormatError);
        CHECK_THROWS_WITH_AS(loaded.file(1, 4), "sky models: no such sky or weather", FormatError);
    }
    SUBCASE("can be empty, as that of a game without a sky of models") {
        const auto loaded = SkyModelTable::parse(SkyModelTable{}.serialize());
        CHECK(loaded.files.empty());
        CHECK(loaded.skies() == 0);
        CHECK_THROWS_AS(loaded.file(0, 0), FormatError);
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(SkyModelTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(SkyModelTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(SkyModelTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(SkyModelTable::parse(longer), "sky models: more data than the names take", FormatError);
        auto endless = file;
        endless[26] = std::byte{1};
        CHECK_THROWS_WITH_AS(SkyModelTable::parse(endless), "sky models: too many skies", FormatError);
    }
    SUBCASE("holds a file's name for each weather of every sky") {
        table.files.pop_back();
        CHECK_THROWS_WITH_AS(table.serialize(), "sky models: not a model for each weather under a number of skies",
                             FormatError);
        table.files.push_back("DOME_GREY.GR2");
        for (const char* name : {"", "../DOME.GR2", "DOME FAIR.GR2", ".GR2"}) {
            CAPTURE(name);
            table.files[5] = name;
            CHECK_THROWS_WITH_AS(table.serialize(), "sky models: a file name that makes no sense", FormatError);
        }
        table.files.assign((SkyModelTable::max_skies + 1) * SkyModelTable::weathers, "DOME_GREY.GR2");
        CHECK_THROWS_WITH_AS(table.serialize(), "sky models: not a model for each weather under a number of skies",
                             FormatError);
    }
}

TEST_CASE("SpriteKindTable file") {
    SpriteKindTable table;
    table.source = {4321, 0x8877665544332211ULL};
    table.kinds = {{"REED_A.AL8", 900.0F, 0.5F}, {"moss_64.bmp", 4.5F, 0.0F}};
    const auto file = table.serialize();

    SUBCASE("survives a round trip and numbers kinds from 0") {
        CHECK(file.size() == 24 + 4 + (1 + 10 + 8) + (1 + 11 + 8));
        const auto loaded = SpriteKindTable::parse(file);
        CHECK(loaded.source == table.source);
        REQUIRE(loaded.kinds.size() == 2);
        CHECK(loaded.kind(0) == SpriteKind{"REED_A.AL8", 900.0F, 0.5F});
        CHECK(loaded.kind(1) == SpriteKind{"moss_64.bmp", 4.5F, 0.0F});
        CHECK_THROWS_WITH_AS(loaded.kind(2), "sprite kinds: no such kind", FormatError);
        CHECK(SpriteKindTable::parse(SpriteKindTable{}.serialize()).kinds.empty());
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(SpriteKindTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(SpriteKindTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(SpriteKindTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(SpriteKindTable::parse(longer), "sprite kinds: more data than the kinds take", FormatError);
        auto endless = file;
        endless[26] = std::byte{1};
        CHECK_THROWS_WITH_AS(SpriteKindTable::parse(endless), "sprite kinds: too many kinds", FormatError);
    }
    SUBCASE("holds only kinds that name an image and have a size") {
        const auto refused = [&table](const SpriteKind& kind) {
            CAPTURE(kind.file);
            CHECK(!SpriteKindTable::valid_kind(kind));
            table.kinds.back() = kind;
            CHECK_THROWS_WITH_AS(table.serialize(), "sprite kinds: a kind that makes no sense", FormatError);
        };
        refused({"", 900.0F, 0.5F});
        refused({"REED", 900.0F, 0.5F});
        refused({".AL8", 900.0F, 0.5F});
        refused({"REED.", 900.0F, 0.5F});
        refused({"REED.A.AL8", 900.0F, 0.5F});
        refused({"../REED.AL8", 900.0F, 0.5F});
        refused({"RE ED.AL8", 900.0F, 0.5F});
        refused({std::string(76, 'R') + ".AL8", 900.0F, 0.5F});
        refused({"REED.AL8", 0.0F, 0.5F});
        refused({"REED.AL8", -1.0F, 0.5F});
        refused({"REED.AL8", std::numeric_limits<float>::quiet_NaN(), 0.5F});
        refused({"REED.AL8", 900.0F, -0.1F});
        refused({"REED.AL8", 900.0F, std::numeric_limits<float>::infinity()});
        CHECK(SpriteKindTable::valid_kind({std::string(75, 'R') + ".AL8", 900.0F, 0.5F}));

        auto senseless = file;
        senseless[29] = std::byte{'/'};
        CHECK_THROWS_WITH_AS(SpriteKindTable::parse(senseless), "sprite kinds: a kind that makes no sense", FormatError);
    }
    SUBCASE("refuses more kinds than a file may hold") {
        table.kinds.assign(SpriteKindTable::max_kinds + 1, {"REED.AL8", 900.0F, 0.5F});
        CHECK_THROWS_WITH_AS(table.serialize(), "sprite kinds: too many kinds", FormatError);
    }
}


TEST_CASE("PropLightTable file") {
    PropLightTable table;
    table.source = {4321, 0x8877665544332211ULL};
    table.lights = {{{3, "", 0, 1, {0, 96, 0}, 2, 40, 0}, false, {0x30, 0x60, 0x90}, 1024},
                    {{3, "", 0, 1, {}, 0, 0, 12}, true, {0x10, 0x20, 0x30}, 320, true},
                    {{7, "Wick", 1, 0, {0, -24, 0}, 0, 0, 0}, true, {0xF0, 0xA0, 0x20}, 640}};
    table.usual = {1.25F, 0.5F, 0.75F};
    table.model_lit_kinds = {4, 6, 300};
    table.without_specular = {2, 7};
    table.outdoor_model_lit_kinds = {5, 6};
    table.outdoors_without_highlight = {3, 4, 9, 300};
    table.emitter_anchors = {{3, "", 0, 1, {}, 0, 0, 12}, {7, "Wick", 1, 0, {0, -24, 0}}};
    table.emitter_setups = {{7, 1.0F, {{20}}}, {9, 2.5F, {{21, 22}}}};
    const auto file = table.serialize();
    const std::size_t lights_end = 24 + 4 + 44 + 44 + (44 + 4);

    SUBCASE("survives a round trip") {
        const std::size_t kinds_end = lights_end + 12 + (4 + 3 * 2) + (4 + 2 * 2) + (4 + 2 * 2) + (4 + 4 * 2);
        CHECK(file.size() == kinds_end + (4 + 35 + (35 + 4)) + (4 + 2 * 12));
        // The version that has the emitters.
        CHECK(file[4] == std::byte{5});
        const auto loaded = PropLightTable::parse(file);
        CHECK(loaded.emitter_anchors == table.emitter_anchors);
        CHECK(loaded.emitter_setups == table.emitter_setups);
        CHECK(loaded.source == table.source);
        CHECK(loaded.lights == table.lights);
        CHECK(loaded.usual == table.usual);
        CHECK(loaded.model_lit_kinds == table.model_lit_kinds);
        CHECK(loaded.without_specular == table.without_specular);
        CHECK(loaded.outdoor_model_lit_kinds == table.outdoor_model_lit_kinds);
        CHECK(loaded.outdoors_without_highlight == table.outdoors_without_highlight);
        const auto empty = PropLightTable::parse(PropLightTable{}.serialize());
        CHECK(empty.lights.empty());
        CHECK(empty.model_lit_kinds.empty());
        CHECK(empty.without_specular.empty());
        CHECK(empty.outdoor_model_lit_kinds.empty());
        CHECK(empty.outdoors_without_highlight.empty());
    }
    SUBCASE("gives a prop the usual light factors, its model's, or the usual ones without the specular highlight") {
        Model bush;
        bush.light = {0.6F, 0.0F, 1.9F};
        CHECK(table.factors_of(5, bush) == LightFactors{1.25F, 0.5F, 0.75F});
        CHECK(table.factors_of(4, bush) == bush.light);
        CHECK(table.factors_of(300, bush) == bush.light);
        CHECK(table.factors_of(2, bush) == LightFactors{1.25F, 0.0F, 0.75F});
        CHECK(table.factors_of(7, bush) == LightFactors{1.25F, 0.0F, 0.75F});
        CHECK(table.factors_of(301, bush) == table.usual);
    }
    SUBCASE("gives the lights of a kind, those of its emitter only to a prop that has one") {
        CHECK(table.of(3, false) == std::vector<PropLight>{table.lights[0]});
        CHECK(table.of(3, true) == std::vector<PropLight>{table.lights[0], table.lights[1]});
        CHECK(table.of(7, false).empty());
        CHECK(table.of(7, true) == std::vector<PropLight>{table.lights[2]});
        CHECK(table.of(4, true).empty());
    }
    SUBCASE("gives where a kind's emitter is, at the prop where it says nothing, and the emitter of a number") {
        CHECK(table.emitter_anchor(7) == table.emitter_anchors[1]);
        CHECK(table.emitter_anchor(4) == PropAnchor{4, "", 0, 1, {}});
        CHECK(table.emitter_setup(1) == table.emitter_setups[0]);
        CHECK(table.emitter_setup(2) == table.emitter_setups[1]);
        CHECK(!table.emitter_setup(0));
        CHECK(!table.emitter_setup(3));
        CHECK(!table.emitter_setup(-1));
    }
    SUBCASE("holds emitters that make sense, one place for a kind in the order of the kinds") {
        const char* no_places = "prop lights: the places of the emitters make no sense";
        auto changed = table;
        changed.emitter_anchors[1].kind = 3;
        CHECK_THROWS_WITH_AS(changed.serialize(), no_places, FormatError);
        changed = table;
        changed.emitter_anchors[0].bone = "Wi ck";
        CHECK_THROWS_WITH_AS(changed.serialize(), no_places, FormatError);
        changed = table;
        changed.emitter_setups[1].scale = 0.0F;
        CHECK_THROWS_WITH_AS(changed.serialize(), "prop lights: an emitter that makes no sense", FormatError);
        for (const float too_large : {PropLightTable::max_emitter_scale * 1.5F, std::numeric_limits<float>::infinity(),
                                      std::numeric_limits<float>::quiet_NaN()}) {
            changed.emitter_setups[1].scale = too_large;
            CHECK_THROWS_WITH_AS(changed.serialize(), "prop lights: an emitter that makes no sense", FormatError);
        }
        changed.emitter_setups[1].scale = PropLightTable::max_emitter_scale;
        CHECK_NOTHROW(changed.serialize());
        changed = table;
        changed.emitter_setups.resize(PropLightTable::max_emitter_setups + 1);
        CHECK_THROWS_WITH_AS(changed.serialize(), "prop lights: an emitter that makes no sense", FormatError);
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(PropLightTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(PropLightTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(PropLightTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(PropLightTable::parse(longer),
                             "prop lights: more data than the lights, the kinds and the emitters take", FormatError);
        auto endless = file;
        endless[26] = std::byte{1};
        CHECK_THROWS_WITH_AS(PropLightTable::parse(endless), "prop lights: too many lights", FormatError);
    }
    SUBCASE("holds only lights that make sense") {
        const char* senseless = "prop lights: a light that makes no sense";
        const auto refused = [&](const PropLight& light) {
            CHECK(!PropLightTable::valid_light(light));
            table.lights.back() = light;
            CHECK_THROWS_WITH_AS(table.serialize(), senseless, FormatError);
        };
        const PropLight sound = table.lights.back();
        const auto with = [&sound](auto change) {
            auto light = sound;
            change(light);
            return light;
        };
        refused(with([](PropLight& light) { light.bone = "Wi ck"; }));
        refused(with([](PropLight& light) { light.bone = std::string(32, 'W'); }));
        refused(with([](PropLight& light) { light.bone.clear(); }));
        refused(with([](PropLight& light) { light.prop_share = std::numeric_limits<float>::quiet_NaN(); }));
        refused(with([](PropLight& light) { light.offset.z = std::numeric_limits<float>::infinity(); }));
        refused(with([](PropLight& light) { light.aside = -std::numeric_limits<float>::infinity(); }));
        refused(with([](PropLight& light) { light.range = -1.0F; }));
        CHECK(PropLightTable::valid_light(with([](PropLight& light) { light.bone = std::string(31, 'W'); })));
        CHECK(PropLightTable::valid_light(with([](PropLight& light) { light.range = 0.0F; })));

        auto invalid_flag = file;
        invalid_flag[28 + 35] = std::byte{2};
        CHECK_THROWS_WITH_AS(PropLightTable::parse(invalid_flag), senseless, FormatError);
        auto neither_on_walls_nor_on_things = file;
        neither_on_walls_nor_on_things[28 + 43] = std::byte{2};
        CHECK_THROWS_WITH_AS(PropLightTable::parse(neither_on_walls_nor_on_things), senseless, FormatError);
    }
    SUBCASE("holds its lights in the order of their kinds, and no more than a file may hold") {
        const char* out_of_order = "prop lights: the lights are not in the order of their kinds";
        table.lights.front().kind = 8;
        CHECK_THROWS_WITH_AS(table.serialize(), out_of_order, FormatError);
        auto swapped = file;
        swapped[28] = std::byte{9};
        CHECK_THROWS_WITH_AS(PropLightTable::parse(swapped), out_of_order, FormatError);

        table.lights.assign(PropLightTable::max_lights + 1, PropLight{});
        CHECK_THROWS_WITH_AS(table.serialize(), "prop lights: too many lights", FormatError);
    }
    SUBCASE("holds light factors that make sense, and each list of kinds in rising order without a kind of the other") {
        const char* senseless = "prop lights: light factors that make no sense";
        const auto refused = [&](const LightFactors& factors) {
            CHECK(!PropLightTable::valid_factors(factors));
            auto changed = table;
            changed.usual = factors;
            CHECK_THROWS_WITH_AS(changed.serialize(), senseless, FormatError);
        };
        refused({-0.5F, 0.5F, 0.75F});
        refused({1.25F, std::numeric_limits<float>::quiet_NaN(), 0.75F});
        refused({1.25F, 0.5F, std::numeric_limits<float>::infinity()});
        CHECK(PropLightTable::valid_factors({}));
        auto negative = file;
        negative[lights_end + 3] = std::byte{0xBF};
        CHECK_THROWS_WITH_AS(PropLightTable::parse(negative), senseless, FormatError);

        const char* out_of_order = "prop lights: the kinds are not in ascending order";
        auto falling = table;
        falling.model_lit_kinds = {6, 4};
        CHECK_THROWS_WITH_AS(falling.serialize(), out_of_order, FormatError);
        auto twice = table;
        twice.without_specular = {2, 2};
        CHECK_THROWS_WITH_AS(twice.serialize(), out_of_order, FormatError);
        auto falling_outdoors = table;
        falling_outdoors.outdoor_model_lit_kinds = {6, 5};
        CHECK_THROWS_WITH_AS(falling_outdoors.serialize(), out_of_order, FormatError);
        auto twice_outdoors = table;
        twice_outdoors.outdoors_without_highlight = {3, 3};
        CHECK_THROWS_WITH_AS(twice_outdoors.serialize(), out_of_order, FormatError);
        auto swapped = file;
        swapped[lights_end + 12 + 4] = std::byte{9};
        CHECK_THROWS_WITH_AS(PropLightTable::parse(swapped), out_of_order, FormatError);

        const char* two_ways = "prop lights: a kind that is lit in two ways";
        auto in_both = table;
        in_both.without_specular = {2, 6};
        CHECK_THROWS_WITH_AS(in_both.serialize(), two_ways, FormatError);
        auto in_both_outdoors = table;
        in_both_outdoors.outdoors_without_highlight = {3, 5};
        CHECK_THROWS_WITH_AS(in_both_outdoors.serialize(), two_ways, FormatError);
        // A kind may be lit one way where there is no terrain and another where there is.
        auto one_way_each = table;
        one_way_each.outdoors_without_highlight = {4, 6};
        one_way_each.outdoor_model_lit_kinds = {2, 7};
        const auto kept = PropLightTable::parse(one_way_each.serialize());
        CHECK(kept.outdoor_model_lit_kinds == std::vector<std::uint16_t>{2, 7});
        CHECK(kept.outdoors_without_highlight == std::vector<std::uint16_t>{4, 6});
        auto also_listed = file;
        also_listed[lights_end + 12 + 10 + 4] = std::byte{4};
        CHECK_THROWS_WITH_AS(PropLightTable::parse(also_listed), two_ways, FormatError);

        auto endless = file;
        endless[lights_end + 12 + 2] = std::byte{1};
        CHECK_THROWS_WITH_AS(PropLightTable::parse(endless), "prop lights: too many kinds", FormatError);
        auto too_many = table;
        too_many.without_specular.clear();
        too_many.model_lit_kinds.resize(PropLightTable::max_kinds + 1);
        std::iota(too_many.model_lit_kinds.begin(), too_many.model_lit_kinds.end(), std::uint16_t{0});
        CHECK_THROWS_WITH_AS(too_many.serialize(), "prop lights: too many kinds", FormatError);
    }
}

TEST_CASE("ModelTable file") {
    ModelTable table;
    table.source = {4321, 0x8877665544332211ULL};
    const Model well{"well_base.grn", 30.0F, {{100, "well_idle.grn"}, {90, "well_crank.grn"}}, {}, {}, {0, 1, 0.5F}};
    table.models = {{"", 8.0F, {}, {}, {}, {}},
                    {"OldOak.GR2", 12.25F, {}, 1, 2, {0.6F, 0.0F, 1.9F}},
                    well,
                    {"signboard", 2.0F, {}, 3, {}, {1.33F, 0.1F, 0.5F}}};
    const auto file = table.serialize();

    SUBCASE("survives a round trip and numbers models from 0") {
        CHECK(file.size() == 24 + 4 + (7 + 12) + (21 + 12) + (51 + 12) + (18 + 12));
        const auto loaded = ModelTable::parse(file);
        CHECK(loaded.source == table.source);
        REQUIRE(loaded.models.size() == 4);
        CHECK(loaded.model(0) == table.models[0]);
        CHECK(loaded.model(1) == table.models[1]);
        CHECK(loaded.model(2) == well);
        CHECK(loaded.model(3) == table.models[3]);
        CHECK_THROWS_WITH_AS(loaded.model(4), "model table: no such model", FormatError);
        CHECK(ModelTable::parse(ModelTable{}.serialize()).models.empty());
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(ModelTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(ModelTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(ModelTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(ModelTable::parse(longer), "model table: more data than the models take", FormatError);
        auto endless = file;
        endless[26] = std::byte{1};
        CHECK_THROWS_WITH_AS(ModelTable::parse(endless), "model table: too many models", FormatError);
        auto other_kind = file;
        other_kind[28 + 1 + 4] = std::byte{4};
        CHECK_THROWS_WITH_AS(ModelTable::parse(other_kind), "model table: a model of a kind the reader does not know",
                             FormatError);
        auto senseless = file;
        senseless[28 + 19 + 2] = std::byte{'/'};
        CHECK_THROWS_WITH_AS(ModelTable::parse(senseless), "model table: a model that makes no sense", FormatError);
    }
    SUBCASE("holds only models whose files stay in their folder and whose parts fit together") {
        const auto refused = [&table](const Model& model) {
            CAPTURE(model.file);
            CHECK(!ModelTable::valid_model(model));
            table.models.back() = model;
            CHECK_THROWS_WITH_AS(table.serialize(), "model table: a model that makes no sense", FormatError);
        };
        refused({"../oak.gr2", 2.0F, {}, {}, {}, {}});
        refused({"trees/oak.gr2", 2.0F, {}, {}, {}, {}});
        refused({"trees\\oak.gr2", 2.0F, {}, {}, {}, {}});
        refused({".gr2", 2.0F, {}, {}, {}, {}});
        refused({"old oak.gr2", 2.0F, {}, {}, {}, {}});
        refused({std::string(76, 'o') + ".gr2", 2.0F, {}, {}, {}, {}});
        refused({"oak.gr2", 0.0F, {}, {}, {}, {}});
        refused({"oak.gr2", -2.0F, {}, {}, {}, {}});
        refused({"oak.gr2", std::numeric_limits<float>::quiet_NaN(), {}, {}, {}, {}});
        refused({"oak.gr2", 2.0F, {}, {}, 2, {}});
        refused({"oak.gr2", 2.0F, {{100, "sway/oak.gr2"}}, {}, {}, {}});
        refused({"oak.gr2", 2.0F, {{100, ""}}, {}, {}, {}});
        refused({"oak.gr2", 2.0F, std::vector<Model::Animation>(256, {100, "sway.gr2"}), {}, {}, {}});
        refused({"", 2.0F, {{100, "sway.gr2"}}, {}, {}, {}});
        refused({"", 2.0F, {}, 1, {}, {}});
        refused({"oak.gr2", 2.0F, {}, {}, {}, {-0.5F, 0.0F, 0.5F}});
        refused({"oak.gr2", 2.0F, {}, {}, {}, {0.6F, std::numeric_limits<float>::infinity(), 0.5F}});
        refused({"oak.gr2", 2.0F, {}, {}, {}, {0.6F, 0.0F, std::numeric_limits<float>::quiet_NaN()}});
        CHECK(ModelTable::valid_model({std::string(75, 'o') + ".gr2", 2.0F, {}, {}, {}, {}}));
        const std::vector<Model::Animation> max_animations(255, {100, "sway.gr2"});
        CHECK(ModelTable::valid_model({"oak.gr2", 2.0F, max_animations, 0, 0, {}}));
    }
    SUBCASE("refuses more models than a file may hold") {
        table.models.assign(ModelTable::max_models + 1, {"oak.gr2", 2.0F, {}, {}, {}, {}});
        CHECK_THROWS_WITH_AS(table.serialize(), "model table: too many models", FormatError);
    }
    SUBCASE("gives the name the game opens a file by") {
        CHECK(ModelTable::opened_file("treeT2PineA.grn") == "treeT2PineA.gr2");
        CHECK(ModelTable::opened_file("TreePot.GR2") == "TreePot.GR2");
        CHECK(ModelTable::opened_file("chest.gr2") == "chest.gr2");
        CHECK(ModelTable::opened_file("keyhookA") == "keyhook2");
        CHECK(ModelTable::opened_file("gr2") == "gr2");
        CHECK(ModelTable::opened_file("").empty());
    }
}

TEST_CASE("ItemModelTable file") {
    ItemModelTable table;
    table.source = {4321, 0x8877665544332211ULL};
    table.models = {{"", 0.0F}, {"tin_cup.grn", 5.5F}, {"", 0.0F}, {"RustyKey.GR2", 6.0F}};
    const auto file = table.serialize();

    SUBCASE("survives a round trip and numbers models from 0") {
        CHECK(file.size() == 24 + 4 + (1 + 4) + (1 + 11 + 4) + (1 + 4) + (1 + 12 + 4));
        const auto loaded = ItemModelTable::parse(file);
        CHECK(loaded.source == table.source);
        CHECK(loaded.models == table.models);
        CHECK(ItemModelTable::parse(ItemModelTable{}.serialize()).models.empty());
    }
    SUBCASE("finds a model by the number an item names, and none for 0 or a number without one") {
        REQUIRE(table.find(1) != nullptr);
        CHECK(*table.find(1) == ItemModel{"tin_cup.grn", 5.5F});
        CHECK(table.find(3)->scale == 6.0F);
        CHECK(table.find(0) == nullptr);
        CHECK(table.find(2) == nullptr);
        CHECK(table.find(4) == nullptr);
        CHECK(ItemModelTable{}.find(0) == nullptr);

        table.models[0] = {"nothing.gr2", 1.0F};
        CHECK(table.find(0) == nullptr);
        CHECK(table.find(1) != nullptr);
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(ItemModelTable::parse(wrong_magic), FormatError);
        CHECK_THROWS_AS(ItemModelTable::parse(ModelTable{}.serialize()), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(ItemModelTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(ItemModelTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(ItemModelTable::parse(longer), "item model table: more data than the models take",
                             FormatError);
        auto endless = file;
        endless[26] = std::byte{1};
        CHECK_THROWS_WITH_AS(ItemModelTable::parse(endless), "item model table: too many models", FormatError);
    }
    SUBCASE("holds only models whose files stay in their folder and that have a size") {
        const auto refused = [&table](const ItemModel& model) {
            CAPTURE(model.file);
            CHECK(!ItemModelTable::valid_model(model));
            table.models.back() = model;
            CHECK_THROWS_WITH_AS(table.serialize(), "item model table: a model that makes no sense", FormatError);
        };
        refused({"../key.gr2", 6.0F});
        refused({"rusty key.gr2", 6.0F});
        refused({"key.gr2", 0.0F});
        refused({"key.gr2", -6.0F});
        refused({"key.gr2", std::numeric_limits<float>::infinity()});
        refused({"key.gr2", std::numeric_limits<float>::quiet_NaN()});
        refused({"", -1.0F});
        refused({"", std::numeric_limits<float>::quiet_NaN()});
        CHECK(ItemModelTable::valid_model({"", 0.0F}));
        CHECK(ItemModelTable::valid_model({"", 3.0F}));
        CHECK(ItemModelTable::valid_model({"key", 0.25F}));
    }
    SUBCASE("refuses more models than a file may hold") {
        table.models.assign(ItemModelTable::max_models + 1, {"key.gr2", 6.0F});
        CHECK_THROWS_WITH_AS(table.serialize(), "item model table: too many models", FormatError);
        table.models.pop_back();
        CHECK(ItemModelTable::parse(table.serialize()).models.size() == ItemModelTable::max_models);
    }
}

TEST_CASE("AttachmentTable file") {
    AttachmentTable table;
    table.source = {977, 0x1020304050607080ULL};
    table.sockets = {"HandRBase", "HandLBase", "Bip01 Spine2", "CrownTop"};
    table.body_types = {{true, std::uint8_t{2}, 3, 1, {317, 318, 0, 317, 0, 65535}}, {false, std::nullopt, 1, 0, {}}};
    table.other_body_types = {true, std::uint8_t{3}, 2, 1, {}};
    table.replacements = {{1, 40, 41}, {3, -1, 43}, {1, 40, 99}};
    table.shoulder_pairs = {{0, 20, 21, 22}, {0, 20, 77, 78}};
    AttachmentTable::PickedHair picked{0, {}};
    const odl::data::Look curly_red{1, 6, 3};
    picked.hair_by_look[curly_red.number()] = {900, 901, 0, 900, 0, 900};
    table.picked_hair = {picked};
    AttachmentTable::PlayerItemModel helm{50, {}};
    helm.shown_model[0] = {51, 52};
    helm.shown_model[AttachmentTable::peoples - 1] = {53, 54};
    table.player_helms = {helm, {60, {}}};
    table.player_right_shoulders = {{20, {{{21, 23}}}}};
    table.player_left_shoulders = {{20, {{{22, 24}}}}};
    const auto file = table.serialize();

    SUBCASE("survives a round trip") {
        CHECK(file.size() == 24 + 4 + (1 + 9) + (1 + 9) + (1 + 12) + (1 + 8) + 16 + 4 + 2 * 16 + 4 + 3 * 12 + 4 +
                                 2 * 16 + 4 + (4 + odl::data::Look::count * 6 * 2) + 3 * 4 +
                                 4 * (4 + AttachmentTable::peoples * 2 * 4));
        const auto loaded = AttachmentTable::parse(file);
        CHECK(loaded.picked_hair == table.picked_hair);
        CHECK(loaded.body_types[0].hair == std::array<std::uint16_t, 6>{317, 318, 0, 317, 0, 65535});
        CHECK(loaded.source == table.source);
        CHECK(loaded.sockets == table.sockets);
        CHECK(loaded.body_types == table.body_types);
        CHECK(loaded.other_body_types == table.other_body_types);
        CHECK(loaded.replacements == table.replacements);
        CHECK(loaded.shoulder_pairs == table.shoulder_pairs);
        CHECK(loaded.player_helms == table.player_helms);
        CHECK(loaded.player_right_shoulders == table.player_right_shoulders);
        CHECK(loaded.player_left_shoulders == table.player_left_shoulders);
    }
    SUBCASE("has for a player character the model of its people and its sex, and the item's own without one") {
        CHECK(AttachmentTable::player_item_model(table.player_helms, 50, 0, false) == 51);
        CHECK(AttachmentTable::player_item_model(table.player_helms, 50, 0, true) == 52);
        CHECK(AttachmentTable::player_item_model(table.player_helms, 50, AttachmentTable::peoples - 1, true) == 54);
        CHECK(AttachmentTable::player_item_model(table.player_helms, 50, AttachmentTable::peoples, true) == 50);
        CHECK(AttachmentTable::player_item_model(table.player_helms, 70, 0, false) == 70);
        CHECK(AttachmentTable::player_item_model(table.player_left_shoulders, 20, 0, true) == 24);
    }
    SUBCASE("has for a body type past its list what the code has for any other") {
        CHECK(table.rules(1) == table.body_types[1]);
        CHECK(table.rules(2) == table.other_body_types);
        CHECK(table.rules(-1) == table.other_body_types);
    }
    SUBCASE("gives the hair of a look, and of a body type that goes by no look the hair of its rules") {
        CHECK(table.hair(0, curly_red) == AttachmentTable::Hair{900, 901, 0, 900, 0, 900});
        CHECK(table.hair(0, {}) == AttachmentTable::Hair{});
        CHECK(table.hair(1, curly_red) == table.body_types[1].hair);
        CHECK(table.hair(7, curly_red) == table.other_body_types.hair);
        // A look that the game does not offer.
        CHECK(table.hair(0, {3, 0, 0}) == table.body_types[0].hair);
        CHECK(table.hair(0, {0, 7, 0}) == table.body_types[0].hair);
        CHECK(table.hair(0, {0, 0, 4}) == table.body_types[0].hair);
        for (std::size_t number = 0; number < odl::data::Look::count; ++number) {
            CHECK(odl::data::Look::numbered(number).number() == number);
            CHECK(odl::data::Look::numbered(number).valid());
        }
    }
    SUBCASE("gives the model shown in place of an item's, the first that fits, or the item's own") {
        CHECK(table.shown_model(1, 40) == 41);
        CHECK(table.shown_model(3, -1) == 43);
        CHECK(table.shown_model(3, 40) == 40);
        CHECK(table.shown_model(2, 40) == 40);
        REQUIRE(table.shoulder_pair(0, 20) != nullptr);
        CHECK(*table.shoulder_pair(0, 20) == AttachmentTable::ShoulderPair{0, 20, 21, 22});
        CHECK(table.shoulder_pair(1, 20) == nullptr);
        CHECK(table.shoulder_pair(0, 21) == nullptr);
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(AttachmentTable::parse(wrong_magic), FormatError);
        CHECK_THROWS_AS(AttachmentTable::parse(ItemModelTable{}.serialize()), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(AttachmentTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(AttachmentTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(AttachmentTable::parse(longer), "attachment table: more data than the table takes",
                             FormatError);
        auto endless = file;
        endless[26] = std::byte{1};
        CHECK_THROWS_WITH_AS(AttachmentTable::parse(endless), "attachment table: more than the table takes",
                             FormatError);
    }
    SUBCASE("rejects a body type that is neither mirrored nor not, and one with a socket it does not have") {
        const std::size_t other_body_types = 24 + 4 + (1 + 9) + (1 + 9) + (1 + 12) + (1 + 8);
        auto neither = file;
        neither[other_body_types] = std::byte{2};
        CHECK_THROWS_WITH_AS(AttachmentTable::parse(neither),
                             "attachment table: a body type that is neither mirrored nor not", FormatError);
        for (const std::size_t field : {1U, 2U, 3U}) {
            auto past_sockets = file;
            past_sockets[other_body_types + field] = std::byte{4};
            CHECK_THROWS_WITH_AS(AttachmentTable::parse(past_sockets),
                                 "attachment table: a body type with a socket that the table does not have",
                                 FormatError);
        }
        auto without_shield = file;
        without_shield[other_body_types + 1] = std::byte{0xFF};
        CHECK(!AttachmentTable::parse(without_shield).other_body_types.shield);
    }
    SUBCASE("holds only what makes sense") {
        const std::string unfit = "attachment table: a body type with a socket that the table does not have";
        auto changed = table;
        changed.body_types[0].shield = 4;
        CHECK_THROWS_WITH_AS(changed.serialize(), unfit.c_str(), FormatError);
        changed = table;
        changed.body_types[1].left_shoulder = 4;
        CHECK_THROWS_WITH_AS(changed.serialize(), unfit.c_str(), FormatError);
        changed = table;
        changed.other_body_types.right_shoulder = 200;
        CHECK_THROWS_WITH_AS(changed.serialize(), unfit.c_str(), FormatError);

        changed = table;
        changed.sockets.clear();
        CHECK_THROWS_WITH_AS(changed.serialize(), "attachment table: no sockets", FormatError);
        for (const auto& name : {std::string(), std::string("Hand\tBase"), std::string(64, 'B')}) {
            changed = table;
            changed.sockets[1] = name;
            CHECK(!AttachmentTable::valid_socket(name));
            CHECK_THROWS_WITH_AS(changed.serialize(), "attachment table: a socket without a bone's name",
                                 FormatError);
        }
        CHECK(AttachmentTable::valid_socket(std::string(63, 'B')));
        CHECK(AttachmentTable::valid_socket("Bip01 R Hand"));
    }
    SUBCASE("refuses more than a file may hold") {
        const std::string too_many = "attachment table: more than the table takes";
        auto changed = table;
        changed.sockets.assign(AttachmentTable::max_sockets + 1, "Base");
        CHECK_THROWS_WITH_AS(changed.serialize(), too_many.c_str(), FormatError);
        changed.sockets.pop_back();
        changed.body_types.assign(AttachmentTable::max_body_types, table.body_types[1]);
        changed.replacements.assign(AttachmentTable::max_replacements, {1, 2, 3});
        changed.shoulder_pairs.assign(AttachmentTable::max_replacements, {1, 2, 3, 4});
        const auto loaded = AttachmentTable::parse(changed.serialize());
        CHECK(loaded.sockets.size() == AttachmentTable::max_sockets);
        CHECK(loaded.body_types.size() == AttachmentTable::max_body_types);
        changed.body_types.push_back(table.body_types[1]);
        CHECK_THROWS_WITH_AS(changed.serialize(), too_many.c_str(), FormatError);
        changed.body_types.pop_back();
        changed.replacements.push_back({1, 2, 3});
        CHECK_THROWS_WITH_AS(changed.serialize(), too_many.c_str(), FormatError);
        changed.replacements.pop_back();
        changed.shoulder_pairs.push_back({1, 2, 3, 4});
        CHECK_THROWS_WITH_AS(changed.serialize(), too_many.c_str(), FormatError);
        changed.shoulder_pairs.pop_back();
        changed.picked_hair.assign(AttachmentTable::max_body_types + 1, {});
        CHECK_THROWS_WITH_AS(changed.serialize(), too_many.c_str(), FormatError);
        changed.picked_hair.clear();
        changed.player_left_shoulders.assign(AttachmentTable::max_replacements + 1, {});
        CHECK_THROWS_WITH_AS(changed.serialize(), too_many.c_str(), FormatError);
    }
}

BodyTextureTable::ArmourSet armour_set(const std::string& letter, const std::string& folder) {
    constexpr std::array<const char*, BodyTextureTable::armour_parts> parts = {"Torso", "Legs", "Hands", "Feet",
                                                                               "Waist"};
    BodyTextureTable::ArmourSet set;
    for (std::size_t kind = 0; kind < set.size(); ++kind) {
        for (std::size_t part = 0; part < parts.size(); ++part) {
            set[kind][part] = {letter + parts[part], folder, letter + std::to_string(kind + 1) + parts[part]};
        }
    }
    return set;
}

TEST_CASE("BodyTextureTable file") {
    using odl::data::TextureSwap;
    BodyTextureTable table;
    table.source = {4242, 0x8070605040302010ULL};
    table.armour_sets = {armour_set("m", "armour/man/"), armour_set("e", "armour/elf/")};
    table.armour_sets[1][3][BodyTextureTable::Waist] = {};
    table.armour_set_of = {0, 1, 0};
    table.armour_set_of_other_body_types = 1;
    table.variant_folder = "textures/monster/";
    BodyTextureTable::Variants bear;
    bear.body_type = 25;
    bear.slots[BodyTextureTable::Head] = {"bearhead", {"bearheadscar", "", "bearheadold"}};
    bear.slots[BodyTextureTable::Eyes] = {"beareyes", {"", "", "", "", "", "", "", "beareyesshut"}};
    table.variants = {bear};
    BodyTextureTable::PlayerBody man;
    man.body_type = 2;
    for (std::size_t skin = 0; skin < man.armour.size(); ++skin) {
        const auto skin_set = armour_set("m" + std::to_string(skin), "armour/man/");
        man.armour[skin][0] = skin_set[0];
        std::copy(skin_set.begin(), skin_set.end(), man.armour[skin].begin() + 1);
    }
    man.head[1][3] = {{"mFace", "armour/man/", "mDarkFace"}, {"mHead", "armour/man/", "mDarkHeadRed"}};
    table.player_bodies = {man};
    const auto file = table.serialize();

    SUBCASE("survives a round trip") {
        const auto loaded = BodyTextureTable::parse(file);
        CHECK(loaded.source == table.source);
        CHECK(loaded.armour_sets == table.armour_sets);
        CHECK(loaded.armour_set_of == table.armour_set_of);
        CHECK(loaded.armour_set_of_other_body_types == 1);
        CHECK(loaded.variant_folder == table.variant_folder);
        CHECK(loaded.variants == table.variants);
        CHECK(loaded.player_bodies == table.player_bodies);
        CHECK(BodyTextureTable::parse(BodyTextureTable{}.serialize()).armour_sets.empty());
    }
    SUBCASE("gives the texture of a kind of armour on a part of a body") {
        CHECK(*table.armour(0, 1, BodyTextureTable::Torso) == TextureSwap{"mTorso", "armour/man/", "m1Torso"});
        CHECK(*table.armour(1, 18, BodyTextureTable::Feet) == TextureSwap{"eFeet", "armour/elf/", "e18Feet"});
        CHECK(*table.armour(2, 4, BodyTextureTable::Waist) == TextureSwap{"mWaist", "armour/man/", "m4Waist"});
        // A body type past the end of the table, or a negative one, uses the textures of the other body types.
        CHECK(*table.armour(3, 2, BodyTextureTable::Legs) == TextureSwap{"eLegs", "armour/elf/", "e2Legs"});
        CHECK(*table.armour(-1, 2, BodyTextureTable::Legs) == TextureSwap{"eLegs", "armour/elf/", "e2Legs"});
        CHECK(table.armour(1, 4, BodyTextureTable::Waist) == nullptr);
        CHECK(table.armour(0, 0, BodyTextureTable::Torso) == nullptr);
        CHECK(table.armour(0, 19, BodyTextureTable::Torso) == nullptr);
        CHECK(table.armour(0, 1, static_cast<BodyTextureTable::ArmourPart>(5)) == nullptr);
        CHECK(BodyTextureTable{}.armour(0, 1, BodyTextureTable::Torso) == nullptr);
    }
    SUBCASE("gives the textures of a body type that a player character has") {
        REQUIRE(table.player_body(2) != nullptr);
        CHECK(table.player_body(2)->armour[2][18][BodyTextureTable::Feet] ==
              TextureSwap{"m2Feet", "armour/man/", "m218Feet"});
        CHECK(table.player_body(2)->head[1][3].back().substitute == "mDarkHeadRed");
        CHECK(table.player_body(2)->head[0][0].empty());
        CHECK(table.player_body(1) == nullptr);
        CHECK(table.player_body(-1) == nullptr);
    }
    SUBCASE("gives the texture of a variant of a body type that has them") {
        CHECK(*table.variant(25, BodyTextureTable::Head, 1) ==
              TextureSwap{"bearhead", "textures/monster/", "bearheadscar"});
        CHECK(*table.variant(25, BodyTextureTable::Head, 3) ==
              TextureSwap{"bearhead", "textures/monster/", "bearheadold"});
        CHECK(*table.variant(25, BodyTextureTable::Eyes, 8) ==
              TextureSwap{"beareyes", "textures/monster/", "beareyesshut"});
        CHECK(!table.variant(25, BodyTextureTable::Head, 2));
        CHECK(!table.variant(25, BodyTextureTable::Head, 0));
        CHECK(!table.variant(25, BodyTextureTable::Head, 9));
        CHECK(!table.variant(25, BodyTextureTable::Chest, 1));
        CHECK(!table.variant(25, static_cast<BodyTextureTable::VariantSlot>(8), 1));
        CHECK(!table.variant(24, BodyTextureTable::Head, 1));
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'A'};
        CHECK_THROWS_AS(BodyTextureTable::parse(wrong_magic), FormatError);
        CHECK_THROWS_AS(BodyTextureTable::parse(AttachmentTable{}.serialize()), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(BodyTextureTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(BodyTextureTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(BodyTextureTable::parse(longer), "body texture table: more data than the table takes",
                             FormatError);
        auto endless = file;
        endless[26] = std::byte{1};
        CHECK_THROWS_WITH_AS(BodyTextureTable::parse(endless), "body texture table: more than the table takes",
                             FormatError);
    }
    SUBCASE("holds only what makes sense") {
        const auto refused = [&](const char* why, const auto& change) {
            auto changed = table;
            change(changed);
            CHECK_THROWS_WITH_AS(changed.serialize(), why, FormatError);
        };
        const char* no_armour = "body texture table: a body type with armour that the table does not have";
        refused(no_armour, [](BodyTextureTable& changed) { changed.armour_set_of[1] = 2; });
        refused(no_armour, [](BodyTextureTable& changed) { changed.armour_set_of_other_body_types = 2; });
        refused(no_armour, [](BodyTextureTable& changed) { changed.armour_sets.clear(); });
        const char* unnamed = "body texture table: a texture of armour without the names it takes";
        refused(unnamed, [](BodyTextureTable& changed) { changed.armour_sets[0][0][0].original.clear(); });
        refused(unnamed, [](BodyTextureTable& changed) { changed.armour_sets[0][17][4].folder.clear(); });
        refused(unnamed, [](BodyTextureTable& changed) { changed.armour_sets[1][5][2].folder = "../elf/"; });
        refused(unnamed, [](BodyTextureTable& changed) { changed.armour_sets[1][5][2].folder = "armour/elf"; });
        refused(unnamed, [](BodyTextureTable& changed) { changed.armour_sets[1][5][2].substitute = "elf/hands"; });
        refused(unnamed, [](BodyTextureTable& changed) { changed.armour_sets[1][5][2].original = "e\\Hands"; });
        refused("body texture table: variants without a folder",
                [](BodyTextureTable& changed) { changed.variant_folder.clear(); });
        const char* no_variant = "body texture table: a variant without the names it takes";
        refused(no_variant, [](BodyTextureTable& changed) { changed.variants[0].slots[0].original.clear(); });
        refused(no_variant, [](BodyTextureTable& changed) { changed.variants[0].slots[7].substitutes[7] = ".."; });
        refused("body texture table: more than the table takes", [](BodyTextureTable& changed) {
            changed.armour_set_of.assign(BodyTextureTable::max_body_types + 1, 0);
        });
        refused("body texture table: more than the table takes", [](BodyTextureTable& changed) {
            changed.player_bodies.assign(BodyTextureTable::max_body_types + 1, {});
        });
        const char* no_skin = "body texture table: a texture of a player without the names it takes";
        refused(no_skin,
                [](BodyTextureTable& changed) { changed.player_bodies[0].armour[2][0][1].original = "m/Legs"; });
        refused(no_skin, [](BodyTextureTable& changed) { changed.player_bodies[0].armour[1][18][4].folder.clear(); });
        const char* no_head = "body texture table: a texture of a head without the names it takes";
        refused(no_head, [](BodyTextureTable& changed) { changed.player_bodies[0].head[1][3][0].substitute.clear(); });
        refused(no_head, [](BodyTextureTable& changed) { changed.player_bodies[0].head[1][3][1].folder = "/"; });
        refused(no_head, [](BodyTextureTable& changed) {
            changed.player_bodies[0].head[0][0].assign(BodyTextureTable::max_head_swaps + 1,
                                                       {"mFace", "armour/man/", "mPaleFace"});
        });

        auto without_variants = table;
        without_variants.variants.clear();
        without_variants.variant_folder.clear();
        CHECK(BodyTextureTable::parse(without_variants.serialize()).variants.empty());
    }
    SUBCASE("takes for a name what is one file's, and for a folder what stays in the game's") {
        CHECK(BodyTextureTable::valid_name("PCHM_B&G_TORSO"));
        CHECK(BodyTextureTable::valid_name(""));
        CHECK(BodyTextureTable::valid_name(std::string(BodyTextureTable::max_name, 'n')));
        CHECK(!BodyTextureTable::valid_name(std::string(BodyTextureTable::max_name + 1, 'n')));
        CHECK(!BodyTextureTable::valid_name("."));
        CHECK(!BodyTextureTable::valid_name(".."));
        CHECK(!BodyTextureTable::valid_name("a/b"));
        CHECK(!BodyTextureTable::valid_name("c:head"));
        CHECK(!BodyTextureTable::valid_name("head\n"));
        CHECK(BodyTextureTable::valid_folder("grn_texture/monster/"));
        CHECK(BodyTextureTable::valid_folder("textures/"));
        CHECK(!BodyTextureTable::valid_folder(""));
        CHECK(!BodyTextureTable::valid_folder("textures"));
        CHECK(!BodyTextureTable::valid_folder("/textures/"));
        CHECK(!BodyTextureTable::valid_folder("textures//monster/"));
        CHECK(!BodyTextureTable::valid_folder("textures/../"));
        CHECK(!BodyTextureTable::valid_folder("c:/textures/"));
    }
}

TEST_CASE("BodyTable file") {
    using Animations = std::vector<Model::Animation>;
    BodyTable table;
    table.source = {4321, 0x8877665544332211ULL};
    BodyTable::StyleSet male;
    male[1] = {{9, "man_guard.grn"}, {10, "man_cut.grn"}};
    male[6] = {{9, "man_fists.grn"}};
    BodyTable::StyleSet female;
    female[1] = {{9, "woman_guard.grn"}};
    table.style_sets = {male, female};
    const BodyType wolf{{"wolf_base.grn", 7.6F, {{0, "wolf_idle.grn"}, {15, "wolf_bite.grn"}}, {}, {}, {}}, {}, 0};
    const BodyType guard{
        {"guard.GR2", 7.2F, {{0, "man_idle.grn"}, {9, "man_wait.grn"}, {40, "man_hit.grn"}}, {}, {}, {}}, 1, 0};
    const BodyType witch{{"witch.GR2", 7.0F, {{0, "woman_idle.grn"}}, {}, {}, {}}, {}, 1};
    const BodyType walker{{"oak_walker.GR2", 10.0F, {}, 2, {}, {}}, {}, 0};
    table.body_types = {wolf, BodyType{}, guard, witch, walker};
    const auto file = table.serialize();

    SUBCASE("survives a round trip and numbers body types from 0") {
        CHECK(file.size() == 24 + 4 + 50 + 24 + 4 + 52 + 9 + 59 + 34 + 25);
        const auto loaded = BodyTable::parse(file);
        CHECK(loaded.source == table.source);
        CHECK(loaded.body_types == table.body_types);
        CHECK(loaded.style_sets == table.style_sets);
        CHECK(loaded.body_type(1) == BodyType{});
        CHECK(loaded.body_type(4) == walker);
    }
    SUBCASE("a number past the end has body type 0") {
        CHECK(table.body_type(5) == wolf);
        CHECK(table.body_type(4000) == wolf);
        CHECK_THROWS_WITH_AS(BodyTable{}.body_type(0), "body table: no body types", FormatError);
    }
    SUBCASE("puts the animations of a style over a body type's own") {
        CHECK(table.animations(guard, {}) == guard.model.animations);
        CHECK(table.animations(guard, 1) ==
              Animations{{0, "man_idle.grn"}, {9, "man_guard.grn"}, {10, "man_cut.grn"}, {40, "man_hit.grn"}});
        CHECK(table.animations(guard, 0) == guard.model.animations);
        CHECK(table.animations(witch, 1) == Animations{{0, "woman_idle.grn"}, {9, "woman_guard.grn"}});
        CHECK(table.animations(walker, 6) == Animations{{9, "man_fists.grn"}});
        CHECK_THROWS_WITH_AS(table.animations(guard, 7), "body table: no such style", FormatError);
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(BodyTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(BodyTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(BodyTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(BodyTable::parse(longer), "body table: more data than the body types take", FormatError);
        auto endless_sets = file;
        endless_sets[26] = std::byte{1};
        CHECK_THROWS_WITH_AS(BodyTable::parse(endless_sets), "body table: too many sets of styles", FormatError);
        auto endless = file;
        endless[24 + 4 + 50 + 24 + 2] = std::byte{1};
        CHECK_THROWS_WITH_AS(BodyTable::parse(endless), "body table: too many body types", FormatError);
        auto other_style = file;
        other_style[file.size() - 2] = std::byte{7};
        CHECK_THROWS_WITH_AS(BodyTable::parse(other_style), "body table: a body type or a style that makes no sense",
                             FormatError);
    }
    SUBCASE("holds only body types and styles whose parts fit together") {
        const char* senseless = "body table: a body type or a style that makes no sense";
        const auto refused = [&](const BodyType& body_type) {
            auto changed = table;
            changed.body_types.back() = body_type;
            CHECK_THROWS_WITH_AS(changed.serialize(), senseless, FormatError);
        };
        refused({{"../oak.gr2", 10.0F, {}, {}, {}, {}}, {}, 0});
        refused({{"oak.gr2", 10.0F, {{1, "walk.grn"}, {0, "idle.grn"}}, {}, {}, {}}, {}, 0});
        refused({{"oak.gr2", 10.0F, {{1, "walk.grn"}, {1, "idle.grn"}}, {}, {}, {}}, {}, 0});
        refused({{"oak.gr2", 10.0F, {}, {}, {}, {}}, 7, 0});
        // A body table has no room for light factors.
        refused({{"oak.gr2", 10.0F, {}, {}, {}, {0.6F, 0.0F, 1.9F}}, {}, 0});
        refused({{"oak.gr2", 10.0F, {}, {}, {}, {}}, {}, 2});
        auto unordered = table;
        unordered.style_sets[0][1] = {{10, "man_cut.grn"}, {9, "man_guard.grn"}};
        CHECK_THROWS_WITH_AS(unordered.serialize(), senseless, FormatError);
        auto elsewhere = table;
        elsewhere.style_sets[1][3] = {{9, "women/guard.grn"}};
        CHECK_THROWS_WITH_AS(elsewhere.serialize(), senseless, FormatError);
    }
    SUBCASE("refuses a table without body types and more than a file may hold") {
        CHECK_THROWS_WITH_AS(BodyTable{}.serialize(), "body table: no body types", FormatError);
        auto crowded = table;
        crowded.body_types.assign(BodyTable::max_body_types + 1, wolf);
        CHECK_THROWS_WITH_AS(crowded.serialize(), "body table: too many body types", FormatError);
        auto many_sets = table;
        many_sets.style_sets.assign(BodyTable::max_style_sets + 1, male);
        CHECK_THROWS_WITH_AS(many_sets.serialize(), "body table: too many sets of styles", FormatError);
    }
}

TEST_CASE("TextureRules reads a texture's traits from its name") {
    constexpr std::uint8_t masked = TextureTraits::AlphaTested;
    constexpr std::uint8_t blended = TextureTraits::AlphaBlended;
    constexpr std::uint8_t double_sided = TextureTraits::DoubleSided;
    constexpr std::uint8_t unlit = TextureTraits::Unlit;
    constexpr std::uint8_t sorted = TextureTraits::Sorted;
    TextureRules rules;
    rules.names = {{"FenceWire", masked | double_sided}, {"SMOKEPUFF", blended},
                   {"REEDTOPS", masked | TextureTraits::Foliage}};

    SUBCASE("a name without a tag that is not listed is plain") {
        CHECK(rules.traits_of("stonewall.tga") == TextureTraits{});
        CHECK(rules.traits_of("") == TextureTraits{});
        CHECK(!TextureTraits{}.keeps_alpha());
    }
    SUBCASE("a tag at the start of a name gives it its traits, whatever the letter case") {
        const std::pair<std::string_view, std::uint8_t> tags[] = {
            {"ALPH", blended},
            {"ALPD", blended | double_sided},
            {"SORT", blended | sorted},
            {"SORD", blended | sorted | double_sided},
            {"GLOW", blended | unlit},
            {"GSRT", blended | sorted | unlit},
            {"LITE", unlit},
            {"MASK", masked},
            {"MASD", masked | double_sided},
        };
        for (const auto& [tag, flags] : tags) {
            CAPTURE(tag);
            std::string lower(tag);
            for (auto& c : lower) {
                c = static_cast<char>(c - 'A' + 'a');
            }
            CHECK(rules.traits_of(std::string(tag) + "_veil.tga") == TextureTraits{flags, 0, 0});
            CHECK(rules.traits_of(lower + "veil.TGA") == TextureTraits{flags, 0, 0});
            CHECK(rules.traits_of(tag) == TextureTraits{flags, 0, 0});
            CHECK(rules.traits_of(tag.substr(0, 3)) == TextureTraits{});
            CHECK(rules.traits_of("x" + std::string(tag) + ".tga") == TextureTraits{});
        }
        CHECK(TextureRules::tags().size() == 10);
    }
    SUBCASE("only alpha-tested and alpha-blended textures keep their alpha") {
        CHECK(rules.traits_of("MASK_grate.tga").keeps_alpha());
        CHECK(rules.traits_of("ALPH_veil.tga").keeps_alpha());
        CHECK(!rules.traits_of("LITE_lamp.tga").keeps_alpha());
        CHECK(rules.traits_of("GLOW_lamp.tga").has(TextureTraits::Unlit));
        CHECK(!rules.traits_of("GLOW_lamp.tga").has(TextureTraits::AlphaTested));
    }
    SUBCASE("a name that starts with SCR holds a surface and two scroll amounts") {
        CHECK(rules.traits_of("SCRAP1N2_brook.tga") == TextureTraits{blended, 1, -2});
        CHECK(rules.traits_of("scrgn3p0_lava.tga") == TextureTraits{blended | unlit, -3, 0});
        CHECK(rules.traits_of("SCRLP0P9_sky.psd") == TextureTraits{0, 0, 9});
        CHECK(rules.traits_of("scran7n4.tga") == TextureTraits{blended, -7, -4});
    }
    SUBCASE("any letter but N scrolls forwards and any character counts as a digit") {
        CHECK(rules.traits_of("SCRAX4x5.tga") == TextureTraits{blended, 4, 5});
        CHECK(rules.traits_of("SCRAPAPB.tga") == TextureTraits{blended, 'A' - '0', 'B' - '0'});
        CHECK(rules.traits_of("SCRAN\xE9P1.tga") == TextureTraits{blended, 0x17 + '0', 1});
    }
    SUBCASE("a scrolling name that ends early is read as if zeros followed it") {
        CHECK(rules.traits_of("SCR") == TextureTraits{0, -'0', -'0'});
        CHECK(rules.traits_of("SCRGN") == TextureTraits{blended | unlit, '0', -'0'});
        CHECK(rules.traits_of("scrap5") == TextureTraits{blended, 5, -'0'});
    }
    SUBCASE("a listed name counts without its extension and whatever the letter case") {
        CHECK(rules.traits_of("fencewire.TGA") == TextureTraits{masked | double_sided, 0, 0});
        CHECK(rules.traits_of("FENCEWIRE") == TextureTraits{masked | double_sided, 0, 0});
        CHECK(rules.traits_of("SmokePuff.bmp") == TextureTraits{blended, 0, 0});
        CHECK(rules.traits_of("reedtops.tif").has(TextureTraits::Foliage));
        CHECK(rules.traits_of("fencewire2.tga") == TextureTraits{});
        CHECK(rules.traits_of("fencewir.tga") == TextureTraits{});
        CHECK(rules.traits_of("fencewire.old.tga") == TextureTraits{});
        CHECK(rules.traits_of("fencewire.") == TextureTraits{masked | double_sided, 0, 0});
    }
    SUBCASE("a tag that settles the surface keeps a name from being looked up") {
        rules.names = {{"MASKEDGATE", double_sided}, {"ALPHABET", masked}};
        CHECK(rules.traits_of("maskedgate.tga") == TextureTraits{masked, 0, 0});
        CHECK(rules.traits_of("alphabet.tga") == TextureTraits{blended, 0, 0});
    }
    SUBCASE("a name that starts with LITE or SCR is still looked up, and alpha blending wins over the alpha test") {
        rules.names = {{"LITEFUNGUS", masked}, {"SCRAP1P0_MIST", masked | double_sided}, {"SCRLP1P0_MIST", masked}};
        CHECK(rules.traits_of("litefungus.tga") == TextureTraits{unlit | masked, 0, 0});
        CHECK(rules.traits_of("scrap1p0_mist.tga") == TextureTraits{blended | double_sided, 1, 0});
        CHECK(rules.traits_of("scrlp1p0_mist.tga") == TextureTraits{masked, 1, 0});
    }
}

TEST_CASE("TextureRules file") {
    TextureRules rules;
    rules.source = {4321, 0x8877665544332211ULL};
    rules.names = {{"FenceWire", TextureTraits::AlphaTested | TextureTraits::DoubleSided},
                   {"SMOKEPUFF", TextureTraits::AlphaBlended},
                   {"1REED.TOPS", TextureTraits::AlphaTested | TextureTraits::Foliage}};
    const auto file = rules.serialize();

    SUBCASE("survives a round trip") {
        CHECK(file.size() == 24 + 4 + 11 + 11 + 12);
        const auto loaded = TextureRules::parse(file);
        CHECK(loaded.source == rules.source);
        CHECK(loaded.names == rules.names);
        CHECK(TextureRules::parse(TextureRules{}.serialize()).names.empty());
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(TextureRules::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(TextureRules::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(TextureRules::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(TextureRules::parse(longer), "texture rules: more data than the names take", FormatError);
        auto endless = file;
        endless[26] = std::byte{1};
        CHECK_THROWS_WITH_AS(TextureRules::parse(endless), "texture rules: too many names", FormatError);
        auto senseless = file;
        senseless[28 + 1 + 2] = std::byte{' '};
        CHECK_THROWS_WITH_AS(TextureRules::parse(senseless), "texture rules: a name that makes no sense", FormatError);
        auto other_trait = file;
        other_trait[28 + 10] = std::byte{TextureTraits::Unlit};
        CHECK_THROWS_WITH_AS(TextureRules::parse(other_trait), "texture rules: a name that makes no sense",
                             FormatError);
    }
    SUBCASE("holds only names the game could list") {
        const auto refused = [&rules](const TextureRules::Named& named) {
            CAPTURE(named.name);
            CHECK(!TextureRules::valid_name(named));
            rules.names.back() = named;
            CHECK_THROWS_WITH_AS(rules.serialize(), "texture rules: a name that makes no sense", FormatError);
        };
        refused({"", TextureTraits::AlphaTested});
        refused({"SIGN BOARD", TextureTraits::AlphaTested});
        refused({"SIGN\tBOARD", TextureTraits::AlphaTested});
        refused({"SIGN\xE9", TextureTraits::AlphaTested});
        refused({std::string(63, 'W'), TextureTraits::AlphaTested});
        refused({"SIGNBOARD", 0});
        refused({"SIGNBOARD", TextureTraits::Unlit});
        refused({"SIGNBOARD", TextureTraits::AlphaTested | TextureTraits::Sorted});
        refused({"SIGNBOARD", 0x40});
        refused({"SIGNBOARD", TextureTraits::AlphaTested | TextureTraits::AlphaBlended});
        CHECK(TextureRules::valid_name({std::string(62, 'W'), TextureTraits::DoubleSided}));
        CHECK(TextureRules::valid_name({"SIGNBOARD", TextureTraits::AlphaBlended | TextureTraits::DoubleSided |
                                        TextureTraits::Foliage}));
    }
    SUBCASE("refuses a name listed twice, whatever the letter case") {
        rules.names.push_back({"fencewire", TextureTraits::AlphaBlended});
        CHECK_THROWS_WITH_AS(rules.serialize(), "texture rules: a name listed twice", FormatError);
        auto twice = file;
        const std::string_view second = "FENCEWIRE";
        std::transform(second.begin(), second.end(), twice.begin() + 28 + 11 + 1, [](char c) { return std::byte(c); });
        CHECK_THROWS_WITH_AS(TextureRules::parse(twice), "texture rules: a name listed twice", FormatError);
    }
    SUBCASE("refuses more names than a file may hold") {
        rules.names.clear();
        for (std::size_t i = 0; i <= TextureRules::max_names; ++i) {
            rules.names.push_back({"WALL" + std::to_string(i), TextureTraits::AlphaTested});
        }
        CHECK_THROWS_WITH_AS(rules.serialize(), "texture rules: too many names", FormatError);
    }
}

TEST_CASE("EffectTable file") {
    EffectTable table;
    table.source = {9876, 0x1122334455667788ULL};
    table.textures = {"", "sparks/ember.al8", "sparks/smoke.al4"};
    const EmitterKind sparks{.flags = 0x100004,
                             .max_particles = 64,
                             .direction = {0.0F, 1.0F, 0.0F},
                             .spread = 64,
                             .jitter = 128,
                             .seconds = 30.0F,
                             .gravity = 32.0F,
                             .interval = 0.01F,
                             .phase_seconds = {0.0F, 0.05F, 0.25F},
                             .speed = 1204,
                             .speed_range = 256,
                             .size = 28,
                             .size_range = -8,
                             .next = 1,
                             .textures = {1},
                             .blend = EmitterKind::Blend::Additive};
    const EmitterKind smoke{.flags = 0x8010,
                            .max_particles = 32,
                            .direction = {0.0F, -1.0F, 0.5F},
                            .spread = 0,
                            .jitter = 64,
                            .seconds = 0.25F,
                            .gravity = -5.0F,
                            .interval = 0.05F,
                            .phase_seconds = {0.25F, 0.05F, 1.25F},
                            .speed = 256,
                            .speed_range = 128,
                            .size = 380,
                            .size_range = 48,
                            .next = std::nullopt,
                            .textures = {2, 1},
                            .blend = EmitterKind::Blend::Multiply};
    table.emitters = {sparks, smoke};
    table.models = {{"dart.gr2", 8.0F, {}, {}, {}, {}},
                    {"casket.grn", 6.5F, {{0, "lid_idle.gr2"}, {101, "lid_wake.gr2"}}, {}, {}, {}}};
    const auto file = table.serialize();
    constexpr std::size_t first_emitter = 24 + 12 + 35;

    SUBCASE("survives a round trip") {
        CHECK(file.size() == first_emitter + (72 + 2) + (72 + 4) + (9 + 6) + (11 + 6 + 2 * 14));
        const auto loaded = EffectTable::parse(file);
        CHECK(loaded.source == table.source);
        CHECK(loaded.textures == table.textures);
        CHECK(loaded.emitters == table.emitters);
        CHECK(loaded.models == table.models);
        const auto empty = EffectTable::parse(EffectTable{}.serialize());
        CHECK(empty.textures.empty());
        CHECK(empty.emitters.empty());
        CHECK(empty.models.empty());
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(EffectTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(EffectTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(EffectTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(EffectTable::parse(longer), "effects: more data than the table takes", FormatError);
        for (const std::size_t count : {24, 28, 32}) {
            CAPTURE(count);
            auto endless = file;
            endless[count + 3] = std::byte{1};
            CHECK_THROWS_WITH_AS(EffectTable::parse(endless),
                                 "effects: too many textures, kinds of emitter or models", FormatError);
        }
        auto blended_otherwise = file;
        blended_otherwise[first_emitter + 70] = std::byte{3};
        CHECK_THROWS_WITH_AS(EffectTable::parse(blended_otherwise),
                             "effects: a kind of emitter that blends in a way the engine does not know", FormatError);
        auto too_many_textures = file;
        too_many_textures[first_emitter + 71] = std::byte{4};
        CHECK_THROWS_WITH_AS(EffectTable::parse(too_many_textures),
                             "effects: a kind of emitter with too many textures", FormatError);
    }
    SUBCASE("holds a texture by the path of an AL8 or AL4 file in a folder") {
        CHECK(EffectTable::valid_texture("sparks/ember.al8"));
        CHECK(EffectTable::valid_texture("sparks_2/Ember-1.al4"));
        for (const auto* path : {"ember.al8", "sparks/ember.bmp", "sparks/.al8", "/ember.al8", "sparks/more/ember.al8",
                                 "../ember.al8", "sparks\\ember.al8", "sparks/em ber.al8", ""}) {
            CAPTURE(path);
            CHECK(!EffectTable::valid_texture(path));
            table.textures[1] = path;
            if (table.textures[1].empty()) {
                CHECK_NOTHROW(table.serialize());
            } else {
                CHECK_THROWS_WITH_AS(table.serialize(), "effects: a texture whose path makes no sense", FormatError);
            }
        }
        const auto path_of_length = [](std::size_t length) {
            return "sparks/" + std::string(length - 11, 'e') + ".al8";
        };
        table.textures[1] = path_of_length(EffectTable::max_path);
        CHECK(EffectTable::parse(table.serialize()).textures == table.textures);
        CHECK(!EffectTable::valid_texture(path_of_length(EffectTable::max_path + 1)));
    }
    SUBCASE("holds kinds whose numbers can be computed with") {
        const auto with = [&](auto EmitterKind::* player, auto value) {
            auto changed = table;
            changed.emitters[1].*player = value;
            return changed;
        };
        const auto refused = [](const EffectTable& changed) {
            CHECK_THROWS_WITH_AS(changed.serialize(), "effects: a kind of emitter with a number past the limits",
                                 FormatError);
        };
        for (const float interval : {1e30F, 61.0F, 1e-8F, 1e-30F, 0.0F, -1.0F}) {
            CAPTURE(interval);
            refused(with(&EmitterKind::interval, interval));
        }
        refused(with(&EmitterKind::max_particles, 0xFFFFFFFFU));
        refused(with(&EmitterKind::max_particles, EmitterKind::max_particle_limit + 1));
        for (const auto member : {&EmitterKind::spread, &EmitterKind::jitter, &EmitterKind::speed,
                                  &EmitterKind::speed_range, &EmitterKind::size, &EmitterKind::size_range}) {
            for (const auto number : {1 << 30, std::numeric_limits<std::int32_t>::min(), EmitterKind::max_number + 1,
                                      -EmitterKind::max_number - 1}) {
                CAPTURE(number);
                refused(with(member, number));
            }
            CHECK_NOTHROW(with(member, EmitterKind::max_number).serialize());
        }
        CHECK_NOTHROW(with(&EmitterKind::max_particles, EmitterKind::max_particle_limit).serialize());
        CHECK_NOTHROW(with(&EmitterKind::interval, EmitterKind::min_interval).serialize());
        auto endless = file;
        std::fill_n(endless.begin() + first_emitter + 4, 4, std::byte{0xFF});
        CHECK_THROWS_WITH_AS(EffectTable::parse(endless), "effects: a kind of emitter with a number past the limits",
                             FormatError);
    }
    SUBCASE("holds models whose files and scales make sense") {
        table.models[1].file = "..\\casket.grn";
        CHECK_THROWS_WITH_AS(table.serialize(), "effects: a model that makes no sense", FormatError);
        table.models[1].file = "casket.grn";
        table.models[1].scale = 0.0F;
        CHECK_THROWS_WITH_AS(table.serialize(), "effects: a model that makes no sense", FormatError);
    }
    SUBCASE("holds kinds whose textures and next kinds it has, with finite numbers") {
        constexpr auto lacking = "effects: a kind of emitter with a texture or a next kind that the table lacks";
        table.emitters[1].textures = {2, 3};
        CHECK_THROWS_WITH_AS(table.serialize(), lacking, FormatError);
        table.emitters[1].textures = {2, 1, 1, 1};
        CHECK_THROWS_WITH_AS(table.serialize(), lacking, FormatError);
        table.emitters[1].textures = {};
        table.emitters[1].next = 2;
        CHECK_THROWS_WITH_AS(table.serialize(), lacking, FormatError);
        table.emitters[1].next = 0;
        CHECK_NOTHROW(table.serialize());
        table.emitters[0].gravity = std::numeric_limits<float>::infinity();
        CHECK_THROWS_WITH_AS(table.serialize(), "effects: a kind of emitter with a number that is not finite",
                             FormatError);
    }
}

TEST_CASE("SceneRules file") {
    using odl::data::SceneRules;
    auto rules = test_scene_rules();
    rules.source = {8642, 0x1020304050607080ULL};
    const auto file = rules.serialize();
    constexpr std::size_t start = 24;
    constexpr std::size_t hazard = 18;

    SUBCASE("survives a round trip") {
        constexpr std::size_t ladders = 2 + (2 + 2 * 4 + 3 * 12) + (2 + 4 + 3 * 12);
        constexpr std::size_t passages = 2 + 3 * 7 + 6 * 2;
        constexpr std::size_t spinners = 2 + 2 * 30;
        constexpr std::size_t force_areas = 2 + 6 * 52;
        constexpr std::size_t moon_bridges = 1 + 6 * 25;
        CHECK(file.size() == start + (2 + 2 * hazard) + (2 + 3 * hazard) + 14 * 2 + (2 + 3 * 8) + (2 + 8 * 4) + 28 * 12 +
                                 ladders + passages + spinners + force_areas + moon_bridges);
        CHECK(SceneRules::parse(file) == rules);
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(SceneRules::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(SceneRules::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(SceneRules::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(SceneRules::parse(longer), "scene rules: more data than the tables take", FormatError);
        auto endless = file;
        endless[start + 1] = std::byte{0xFF};
        CHECK_THROWS_WITH_AS(SceneRules::parse(endless), "scene rules: a table with too many rows", FormatError);
    }
    SUBCASE("holds only tables that make sense") {
        const auto refused = [&](auto change, const char* why) {
            auto senseless = rules;
            change(senseless);
            CHECK_THROWS_WITH_AS(senseless.serialize(), why, FormatError);
        };
        auto unknown_pool = file;
        unknown_pool[start + 2] = std::byte{odl::data::pool_kinds};
        CHECK_THROWS_WITH_AS(SceneRules::parse(unknown_pool), "scene rules: a pool or a fire that makes no sense",
                             FormatError);
        refused([](SceneRules& r) { r.fires[0].interval = 0; }, "scene rules: a pool or a fire that makes no sense");
        refused([](SceneRules& r) { r.fires[0].damage.sides = 0x8000; },
                "scene rules: a pool or a fire that makes no sense");
        refused([](SceneRules& r) { r.trap_symbols[0] = 0b11111; }, "scene rules: a trap without five symbols");
        refused([](SceneRules& r) { r.trap_symbols[3] = 0b10'0000'1111; }, "scene rules: a trap without five symbols");
        refused([](SceneRules& r) { r.beams[1].half_width = 0; }, "scene rules: a beam without a width");
        refused([](SceneRules& r) { r.door_sounds.clear(); }, "scene rules: sounds of doors that make no sense");
        refused([](SceneRules& r) { r.door_sounds[2].moving = 1024; },
                "scene rules: sounds of doors that make no sense");
        refused([](SceneRules& r) { r.chess.squares[3][3].y = std::numeric_limits<float>::infinity(); },
                "scene rules: a place of the chessmen that makes no sense");
        refused([](SceneRules& r) { r.pools.resize(257, r.pools[0]); }, "scene rules: a table with too many rows");
        refused([](SceneRules& r) { r.ladders[0].props.clear(); }, "scene rules: a ladder that makes no sense");
        refused([](SceneRules& r) { r.ladders[1].top.y = 0.0F; }, "scene rules: a ladder that makes no sense");
        refused([](SceneRules& r) { r.passages[0].segment = 1; }, "scene rules: a passage that makes no sense");
        refused([](SceneRules& r) { r.passages[1].prop.value = 200000; },
                "scene rules: a passage that makes no sense");
        refused([](SceneRules& r) { r.passages[2].string = 0; }, "scene rules: a passage that makes no sense");
        refused([](SceneRules& r) { r.other_strings_of_passages[5] = 0; },
                "scene rules: a passage that makes no sense");
        refused([](SceneRules& r) { r.passages.resize(257, r.passages[0]); },
                "scene rules: a table with too many rows");
        refused([](SceneRules& r) { r.moon_bridges[1].runes[2] = 9; },
                "scene rules: a Moon Bridge that makes no sense");
        refused([](SceneRules& r) { r.moon_bridges.resize(9, r.moon_bridges[1]); },
                "scene rules: a Moon Bridge that makes no sense");
    }
}

TEST_CASE("CharacterRules file") {
    using odl::data::CharacterRules;
    auto rules = test_character_rules();
    rules.source = {97531, 0x0F1E2D3C4B5A6978ULL};
    const auto file = rules.serialize();

    SUBCASE("survives a round trip") {
        CHECK(CharacterRules::parse(file) == rules);
        const auto steam = test_character_rules(true);
        CHECK(CharacterRules::parse(steam.serialize()) == steam);
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(CharacterRules::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(CharacterRules::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(CharacterRules::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(CharacterRules::parse(longer), "character rules: more data than the tables take",
                             FormatError);
    }
    SUBCASE("holds only tables that make sense") {
        const auto refused = [&](auto change, const char* why) {
            auto senseless = rules;
            change(senseless);
            CHECK_THROWS_WITH_AS(senseless.serialize(), why, FormatError);
        };
        refused([](CharacterRules& r) { r.classes.resize(65); }, "character rules: too many skills or classes");
        refused([](CharacterRules& r) { r.skills[2].price_factor = 0; }, "character rules: a skill that makes no sense");
        refused([](CharacterRules& r) { r.skills[2].required_skill = 18; },
                "character rules: a skill that makes no sense");
        refused([](CharacterRules& r) { r.skills[2] = {1.0F, 3, 1}; },
                "character rules: skills that build on each other in a ring");
        refused([](CharacterRules& r) { r.skill_order[0] = 1; },
                "character rules: a list of skills that does not name each once");
        refused([](CharacterRules& r) { r.classes[2].skills.push_back(18); },
                "character rules: a class with a skill that makes no sense");
        refused([](CharacterRules& r) { r.skills[2].description = -2; },
                "character rules: a skill that makes no sense");
        refused([](CharacterRules& r) { r.classes[2].description = -2; },
                "character rules: a class with a description that makes no sense");
    }
}

TEST_CASE("SpellTable file") {
    using odl::data::Spell;
    using odl::data::SpellTable;
    auto table = test_spells();
    table.source = {1234, 0x1122334455667788ULL};
    const auto file = table.serialize();

    SUBCASE("survives a round trip and finds a spell by its number") {
        CHECK(SpellTable::parse(file) == table);
        const auto steam = test_spells(true);
        CHECK(SpellTable::parse(steam.serialize()) == steam);
        REQUIRE(table.find(60) != nullptr);
        CHECK(*table.find(60) == table.spells[0]);
        CHECK(table.find(200) == nullptr);
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(SpellTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(SpellTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(SpellTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(SpellTable::parse(longer), "spells: more data than the tables take", FormatError);
    }
    SUBCASE("holds only tables that make sense") {
        const auto refused = [&](auto change, const char* why) {
            auto senseless = table;
            change(senseless);
            CHECK_THROWS_WITH_AS(senseless.serialize(), why, FormatError);
        };
        refused([](SpellTable& t) { t.stones.resize(257, t.stones[0]); }, "spells: a table with too many rows");
        refused([](SpellTable& t) { t.spells[3].purpose = static_cast<Spell::Purpose>(1); },
                "spells: a spell that makes no sense");
        refused([](SpellTable& t) { t.spells[3].number = t.spells[4].number; }, "spells: two spells of one number");
        refused([](SpellTable& t) { t.reagents[0].spell = 200; }, "spells: what a spell is made of makes no sense");
        refused([](SpellTable& t) { t.stones[0].parts.clear(); }, "spells: what a spell is made of makes no sense");
    }
}

TEST_CASE("EncounterTable file") {
    auto table = test_encounters();
    table.source = {8642, 0x1020304050607080ULL};
    const auto file = table.serialize();

    SUBCASE("survives a round trip") {
        CHECK(file.size() == 24 + 25 + (4 + 2 * 26) + (4 + 26) + 256 + 8 + 4 * 3 + 3 * 36 + 72);
        CHECK(EncounterTable::parse(file) == table);
        EncounterTable bare;
        bare.cell_order = table.cell_order;
        CHECK(EncounterTable::parse(bare.serialize()) == bare);
    }
    SUBCASE("rejects other files, other versions and wrong sizes") {
        auto wrong_magic = file;
        wrong_magic[3] = std::byte{'X'};
        CHECK_THROWS_AS(EncounterTable::parse(wrong_magic), FormatError);
        auto wrong_version = file;
        wrong_version[4] = std::byte{99};
        CHECK_THROWS_AS(EncounterTable::parse(wrong_version), FormatError);
        auto truncated = file;
        truncated.pop_back();
        CHECK_THROWS_AS(EncounterTable::parse(truncated), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_WITH_AS(EncounterTable::parse(longer), "encounters: more data than the tables take", FormatError);
        auto endless = file;
        endless[24 + 25 + 2] = std::byte{1};
        CHECK_THROWS_WITH_AS(EncounterTable::parse(endless), "encounters: too many boxes, levels or tables",
                             FormatError);
    }
    SUBCASE("holds each cell once, boxes with sides, and places that the game and the table have") {
        const auto refused = [](const EncounterTable& senseless, const char* why) {
            CHECK_THROWS_WITH_AS(senseless.serialize(), why, FormatError);
        };
        auto twice = table;
        twice.cell_order[0] = twice.cell_order[1];
        refused(twice, "encounters: the cells are not taken once each");
        auto past_cells = file;
        past_cells[24] = std::byte{25};
        CHECK_THROWS_WITH_AS(EncounterTable::parse(past_cells), "encounters: the cells are not taken once each",
                             FormatError);

        constexpr auto invalid_box = "encounters: a box that makes no sense";
        auto inside_out = table;
        inside_out.quiet_boxes[1].min.z = 0.0F;
        refused(inside_out, invalid_box);
        auto endless_box = table;
        endless_box.empty_boxes[0].max.x = std::numeric_limits<float>::infinity();
        refused(endless_box, invalid_box);
        auto unknown_segment = table;
        unknown_segment.empty_boxes[0].segment = 64;
        refused(unknown_segment, invalid_box);
        auto unknown_level = table;
        unknown_level.quiet_boxes[1].level = 16;
        refused(unknown_level, invalid_box);

        constexpr auto missing_table = "encounters: a place with a table that is not there";
        auto missing_block = table;
        missing_block.overworld[100] = 3;
        refused(missing_block, missing_table);
        auto missing_level = table;
        missing_level.levels[3].table = 3;
        refused(missing_level, missing_table);
        auto level_nowhere = table;
        level_nowhere.levels[0].segment = 64;
        refused(level_nowhere, missing_table);
    }
}

TEST_CASE("EncounterTable gives a place its table") {
    auto table = test_encounters();
    constexpr float block = EncounterTable::block_size;

    SUBCASE("on the overworld by the block, from the highest z down") {
        CHECK(table.table_at(0, std::nullopt, 0.0F, 0.0F) == 1);
        CHECK(table.table_at(0, std::nullopt, 5.0F, 15.0F * block + 5.0F) == 2);
        CHECK(table.table_at(0, std::nullopt, 1.5F * block, 14.5F * block) == 0);
        CHECK(table.table_at(0, std::nullopt, 15.5F * block, 100.0F) == 2);
        // A level of the overworld's segment uses the table of the block it stands on.
        CHECK(table.table_at(0, 4, 1.5F * block, 14.5F * block) == 0);
        // Past the blocks the overworld is a segment like the others.
        table.overworld.fill(2);
        CHECK(table.table_at(0, std::nullopt, 16.0F * block, 0.0F) == 1);
        CHECK(table.table_at(0, std::nullopt, 0.0F, 16.0F * block) == 1);
    }
    SUBCASE("elsewhere by the last entry of the segment that is for the level or for every level") {
        CHECK(table.table_at(7, std::nullopt, 0.0F, 0.0F) == 0);
        CHECK(table.table_at(7, 1, 0.0F, 0.0F) == 0);
        CHECK(table.table_at(7, 2, 0.0F, 0.0F) == 2);
        CHECK(table.table_at(7, 3, 0.0F, 0.0F) == 1);
        CHECK(table.table_at(9, 1, 0.0F, 0.0F) == 0);
        table.levels.push_back({7, std::nullopt, 2});
        CHECK(table.table_at(7, 3, 0.0F, 0.0F) == 2);
        CHECK(table.table_at(7, std::nullopt, 0.0F, 0.0F) == 2);
    }
    SUBCASE("by what an event has given the entries of the segment since") {
        using Given = std::vector<odl::data::GivenEncounterTable>;
        // The entry of level 2 alone gets table 5, and the entry of level 3 stays the last that fits level 3.
        CHECK(table.table_at(7, 2, 0.0F, 0.0F, Given{{2, 5}}) == 5);
        CHECK(table.table_at(7, 3, 0.0F, 0.0F, Given{{2, 5}}) == 1);
        CHECK(table.table_at(7, 3, 0.0F, 0.0F, Given{{std::nullopt, 4}}) == 4);
        CHECK(table.table_at(7, 3, 0.0F, 0.0F, Given{{std::nullopt, 4}, {3, 6}}) == 6);
        CHECK(table.table_at(7, 1, 0.0F, 0.0F, Given{{std::nullopt, 4}, {3, 6}}) == 4);
        // A segment without an entry has nothing to give a table to.
        CHECK(table.table_at(11, 1, 0.0F, 0.0F, Given{{std::nullopt, 4}}) == 0);
    }
    SUBCASE("takes the common monster of a row six times in ten and the rare one once") {
        CHECK(EncounterTable::column_for(0) == 0);
        CHECK(EncounterTable::column_for(59) == 0);
        CHECK(EncounterTable::column_for(60) == 1);
        CHECK(EncounterTable::column_for(89) == 1);
        CHECK(EncounterTable::column_for(90) == 2);
        CHECK(EncounterTable::column_for(99) == 2);
    }
    SUBCASE("has a table of the water for two segments and one for the others") {
        CHECK(EncounterTable::water_table_of(44) == 0);
        CHECK(EncounterTable::water_table_of(49) == 1);
        CHECK(EncounterTable::water_table_of(0) == 2);
        CHECK(EncounterTable::water_table_of(45) == 2);
    }
    SUBCASE("keeps a box to its level, with its low sides inside and its high sides outside") {
        constexpr float cell = 1024.0F;
        CHECK(any_box_holds(table.quiet_boxes, 0, std::nullopt, {10.0F * cell, -4.0F * cell, 20.0F * cell}));
        CHECK(any_box_holds(table.quiet_boxes, 0, std::nullopt, {12.4F * cell, 3.9F * cell, 25.9F * cell}));
        CHECK(!any_box_holds(table.quiet_boxes, 0, std::nullopt, {12.5F * cell, 0.0F, 21.0F * cell}));
        CHECK(!any_box_holds(table.quiet_boxes, 0, std::nullopt, {11.0F * cell, 4.0F * cell, 21.0F * cell}));
        CHECK(!any_box_holds(table.quiet_boxes, 0, std::nullopt, {11.0F * cell, 0.0F, 19.9F * cell}));
        CHECK(any_box_holds(table.quiet_boxes, 7, 2, {0.0F, 100.0F, -2000.0F}));
        CHECK(!any_box_holds(table.quiet_boxes, 7, 1, {0.0F, 100.0F, -2000.0F}));
        CHECK(!any_box_holds(table.quiet_boxes, 7, std::nullopt, {0.0F, 100.0F, -2000.0F}));
        CHECK(!any_box_holds(table.empty_boxes, 7, 2, {0.0F, 100.0F, -2000.0F}));
        CHECK(!any_box_holds({}, 0, std::nullopt, {}));
    }
}
