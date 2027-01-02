#include "byte_builder.h"
#include "installs.h"

#include "engine/data/item_table.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"
#include "engine/formats/saved_game.h"
#include "engine/rules/collectors_rules.h"
#include "engine/rules/steam_rules.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <span>
#include <type_traits>
#include <vector>

using namespace odl::formats;

namespace {

struct Sizes {
    std::int32_t version;
    std::size_t archive_header;
    std::size_t terrain_offsets;
    std::size_t terrain_sizes;
    std::size_t sheet;
    std::size_t statuses;
    std::size_t creature_kind;
    std::size_t creature_body;
    std::size_t script_item;
    std::int32_t level_segment;
};

constexpr Sizes collectors{150, 0x50C, 0x328, 0x330, 0x8094, 0x78, 200, 300, 0x14, 1};
constexpr Sizes steam{201, 0x554, 0x340, 0x360, 0xBABE, 0x120, 0x1E0, 0x160, 0x30, 4};

void put(std::vector<std::byte>& bytes, std::size_t at, const std::vector<std::byte>& value) {
    std::copy(value.begin(), value.end(), bytes.begin() + static_cast<std::ptrdiff_t>(at));
}

void put_i32(std::vector<std::byte>& bytes, std::size_t at, std::size_t value) {
    put(bytes, at, ByteBuilder().u32(static_cast<std::uint32_t>(value)).bytes);
}

std::vector<std::byte> segment_file(const Sizes& sizes, std::int32_t number, bool level) {
    ByteBuilder file;
    file.fill(0x6C, 0);
    std::vector<std::byte> header(0x6C);
    const auto part = [&](std::size_t entry, std::size_t count) {
        put_i32(header, entry * 4, file.bytes.size());
        put_i32(header, entry * 4 + 4, count);
    };

    part(6, level ? 2 : 0);
    if (level) {
        file.fill(12 + 0x40 + 0x43C0, 7);
        file.fill(57, 7).i32(0);
        file.fill(57, 7).i32(1).fill(0xA8, 7);
        file.i32(1).fill(0x24, 7);
        part(8, 0);
        file.i32(0);
    }
    part(12, level ? 2 : 0);
    file.fill(4 + 0x80 + 0x80, 7);
    if (level) {
        file.i32(10);
        const auto before = 33 + sizes.creature_kind + sizes.statuses + 67 + sizes.creature_body + 47;
        file.fill(before, 7).i16(-1).fill(52, 7);
        file.fill(before, 7).i16(3).fill(0x12, 7).fill(52, 7);
    }
    part(10, level ? 1 : 0);
    if (level) {
        file.i32(1).fill(0x200, 7);
        file.i32(0).fill(16, 7).i16(2).fill(2 * (sizes.script_item + 4), 7).fill(533 + 510, 7);
        file.i32(1).fill(10, 7).i32(5).fill(5, 7).fill(4 + 0x120, 7);
    }
    put_i32(header, 26 * 4, file.bytes.size());
    if (level) {
        file.i32(1).fill(4 + 0x800, 7).i32(1).i32(6).fill(6, 7).fill(8 * 0x204, 7);
    }
    part(4, 1);
    file.fill(0x14, 7);
    part(0, 2);
    file.fill(16, 7);
    part(2, 3);
    file.fill(24, 7);
    const std::array<std::size_t, 5> records{2 + 3 + 0x80, 2 + 3, 2 + 3, 2 + 3 + 2, 20};
    for (std::size_t table = 0; table < records.size(); ++table) {
        part(16 + 2 * table, table + 1);
        file.i32(static_cast<std::int32_t>(table + 1));
        file.fill((table + 1) * (4 + records[table]), 7);
    }
    part(14, 1);
    file.i32(number).fill(20 + 0x40 + 4 + 0x400 + 0x20 + 0x900, 7);
    if (level) {
        file.fill(4 + 0x800, 7);
    }
    // Waiting events: first 5, then 2.
    file.i32(5).i32(0).fill(0x100, 0);
    for (int event = 0; event < 128; ++event) {
        file.i16(event == 5 ? 2 : -1);
    }
    file.i32(5).fill(0x1C, 7).i32(1);
    file.i32(2).fill(0x1C, 7).i32(1);

    header.resize(0x6C);
    put(file.bytes, 0, header);
    return file.bytes;
}

std::vector<std::byte> archive(const Sizes& sizes) {
    ByteBuilder file;
    file.i32(sizes.version).pad_to(sizes.archive_header);
    const auto here = [&](std::size_t entry) { put_i32(file.bytes, entry, file.bytes.size()); };
    here(0x18);
    put_i32(file.bytes, 0x1C, 30);
    file.fill(30, 7);

    put_i32(file.bytes, 0x320 + 4, 1);
    here(sizes.terrain_offsets + 4);
    put_i32(file.bytes, sizes.terrain_sizes + 4, 9);
    file.fill(9, 7);

    for (const auto number : {0, 5}) {
        const auto segment = segment_file(sizes, number, number >= sizes.level_segment);
        const auto entry = static_cast<std::size_t>(number) * 4;
        put_i32(file.bytes, 0x20 + entry, 1);
        here(0x120 + entry);
        put_i32(file.bytes, 0x220 + entry, segment.size());
        file.bytes.insert(file.bytes.end(), segment.begin(), segment.end());
    }

    here(0x0C);
    file.i32(2).i32(3).i32(4);
    file.fixed_text("first.map", 0x20).fill(3, 7).fixed_text("second.map", 0x20).fill(4, 7);
    here(0x10);
    put_i32(file.bytes, 0x14, 11);
    file.fill(11, 7);
    return file.bytes;
}

std::vector<std::byte> sheet(const Sizes& sizes, bool with_mana) {
    std::vector<std::byte> bytes(sizes.sheet);
    put(bytes, 0x08, ByteBuilder().fixed_text("Second", 0x20).i16(1).i16(6).bytes);
    put(bytes, 0x2E, ByteBuilder().u8(2).u8(0xFC).bytes);
    put(bytes, 0x3D, ByteBuilder().u8(1).u8(2).u8(6).u8(3).bytes);
    ByteBuilder numbers;
    numbers.i16(3);
    for (std::int16_t attribute = 0; attribute < 6; ++attribute) {
        numbers.i16(static_cast<std::int16_t>(20 + attribute)).i16(static_cast<std::int16_t>(10 + attribute));
    }
    numbers.i16(41).i16(42);
    if (with_mana) {
        numbers.i16(51).i16(52);
    }
    put(bytes, 0x41, numbers.bytes);
    // Skill 63, the last one, ends where the heraldries begin.
    put(bytes, (with_mana ? 0x109 : 0xEF) + 63 * 8, ByteBuilder().i32(6).i32(140).bytes);
    if (with_mana) {
        put(bytes, 0xBB, ByteBuilder().i32(700).i32(8125).i32(9).i32(3).i32(4).i16(5).bytes);
        put(bytes, 0x85E + 404 * 0x30, ByteBuilder().i16(12).u16(5).i32(80).i32(3).f32(2.5F).i32(3000).i32(1500).u16(4)
                                       .i16(2).i16(7).i16(20).fill(6, 0).i16(30).i16(-4).fill(6, 0).bytes);
        put(bytes, 0x7DE, ByteBuilder().i32(2).bytes);
        put(bytes, 0x550E, ByteBuilder().i32(1).i32(404).i32(12).i32(0).i32(5).i32(60).i32(1).i32(-1).i32(237).bytes);
        put(bytes, 0x550E + 23 * 12, ByteBuilder().i32(1).i32(3).i32(99).i32(1).i32(4).i32(98).bytes);
    } else {
        put(bytes, 0xA9, ByteBuilder().i32(700).i32(8125).i32(3).i16(5).bytes);
        put(bytes, 0x7C4, ByteBuilder().i32(2).i32(11).i32(12000).i32(4).i32(5000).bytes);
        put(bytes, 0x844 + 255 * 0x14, ByteBuilder().i16(12).u16(5).i32(80).i32(3).f32(2.5F).bytes);
    }
    return bytes;
}

std::vector<std::byte> saved_game(const Sizes& sizes) {
    const bool is_steam = sizes.version != 150;
    ByteBuilder file;
    file.i32(sizes.version).pad_to(100);
    const auto here = [&](std::size_t entry) { put_i32(file.bytes, entry, file.bytes.size()); };

    here(0x0C);
    file.fixed_text("An invented game", 0x50).fixed_text("Some day", 0x40).i32(1).i32(2);
    file.fixed_text("First", 0x20).i32(0).i32(4).i32(1).i32(0).i32(0);
    file.fixed_text("Second", 0x20).i32(6).i32(5).i32(6).i32(1).i32(3);
    file.i32(2).i32(1);
    if (is_steam) {
        file.u32(0x00102030).u32(0xFF0000FF);
    } else {
        file.u16(0xF800).u16(0x001F);
    }

    here(0x1C);
    const auto packed = archive(sizes);
    put_i32(file.bytes, 0x20, packed.size());
    file.bytes.insert(file.bytes.end(), packed.begin(), packed.end());

    here(0x10);
    file.i32(5).f32(1.5F).f32(-2).f32(3).i32(2);
    file.fill(8 * 0x20, 7);
    if (!is_steam) {
        file.i16(255).i16(12).fill(6 * 4, 0xFF).i16(3).i16(60);
    }
    file.fill(3 * 0x20 + 4, 7).i32(6).fill(4 + 0x60 + 4 + 5 * 0x20 + 0x60 + 4, 7);
    file.i32(2 * 86400 + 15 * 3600).i32(7);
    for (std::int16_t character = 0; character < 160; ++character) {
        file.i16(static_cast<std::int16_t>(character == 9 ? 3 : 0));
    }
    for (std::uint32_t character = 0; character < 160; ++character) {
        file.u32(character == 9 ? 0x80000001U : 0U);
    }
    file.fill(5 * 256 + 12, 0).u8(1).fill(0x4000 - 5 * 256 - 13, 0);
    for (int timer = 0; timer < 32; ++timer) {
        file.i32(timer * 1000);
    }
    for (int flag = 0; flag < 256; ++flag) {
        file.i32(-flag);
    }
    file.fill(64 * 0x28 + 0x100 + 0x300 + 0x20 + 0x60, 7).i32(2).fill(0x40, 7);

    for (const std::size_t slot : {std::size_t{0}, std::size_t{6}}) {
        put_i32(file.bytes, 0x24 + slot * 4, 1);
        here(0x44 + slot * 4);
        const auto bytes = sheet(sizes, is_steam);
        file.bytes.insert(file.bytes.end(), bytes.begin(), bytes.end());
        file.f32(static_cast<float>(slot)).f32(0).f32(8);
        file.f32(0).f32(1280).f32(0);
        file.fill(sizes.statuses + 38 + sizes.creature_body + 47, 7);
        slot == 0 ? file.i16(-1) : file.i16(1).fill(0x12, 7);
        file.fill(24, 7);
    }
    return file.bytes;
}

std::size_t offset_at(const std::vector<std::byte>& file, std::size_t at) {
    std::uint32_t value = 0;
    std::memcpy(&value, file.data() + at, sizeof value);
    return value;
}

} // namespace

TEST_CASE("a saved game of either release is read to its last byte") {
    for (const auto& sizes : {collectors, steam}) {
        CAPTURE(sizes.version);
        const bool is_steam = sizes.version != 150;
        const auto game = SavedGame::parse(saved_game(sizes));
        CHECK(game.release == (is_steam ? SavedGame::Release::Steam : SavedGame::Release::Collectors));
        CHECK(game.title == "An invented game");
        CHECK(game.date == "Some day");
        CHECK(game.network_game);
        REQUIRE(game.listed.size() == 2);
        CHECK(game.listed[1].name == "Second");
        CHECK(game.listed[1].slot == 6);
        CHECK(game.listed[1].level == 5);
        CHECK(game.listed[1].condition == 3);

        CHECK(game.screenshot.width == 2);
        CHECK(game.screenshot.height == 1);
        const auto expected = is_steam ? ByteBuilder().hex("10 20 30 FF 00 00 FF FF").bytes
                                       : ByteBuilder().hex("FF 00 00 FF 00 00 FF FF").bytes;
        CHECK(game.screenshot.rgba == expected);

        REQUIRE(game.visited.size() == 2);
        CHECK(game.visited[0].number == 0);
        CHECK(game.visited[0].objects == 0);
        CHECK(game.visited[0].triggers == 1);
        const auto& level = game.visited[1];
        CHECK(level.number == 5);
        CHECK(level.objects == 2);
        CHECK(level.creatures == 2);
        CHECK(level.scripts == 1);
        CHECK(level.doors == 1);
        CHECK(level.used_switches == 2);
        CHECK(level.used_traps == 3);
        CHECK(level.areas == 2);
        CHECK(level.specials == 3);
        CHECK(level.switches == 4);
        CHECK(level.traps == 5);
        CHECK(level.queued_events == 2);
        REQUIRE(game.fog_maps.size() == 2);
        CHECK(game.fog_maps[1].name == "second.map");
        CHECK(game.fog_maps[1].size == 4);

        CHECK(game.segment == 5);
        CHECK(game.position == Vec3{1.5F, -2, 3});
        CHECK(game.quick_keys[0].place == (is_steam ? -1 : 255));
        CHECK(game.quick_keys[0].item == (is_steam ? 0 : 12));
        CHECK(game.quick_keys[1].place == -1);
        CHECK(game.quick_keys[7].place == (is_steam ? -1 : 3));
        CHECK(game.quick_keys[7].item == (is_steam ? 0 : 60));
        CHECK(game.played == 6);
        CHECK(game.clock == 2 * 86400 + 15 * 3600);
        CHECK(game.flags.size() == SavedGame::segments * SavedGame::flags_per_segment);
        CHECK(game.flags[5 * SavedGame::flags_per_segment + 12] == std::byte{1});
        CHECK(game.character_conditions[9] == 3);
        CHECK(game.character_bits[9] == 0x80000001U);
        CHECK(game.timers_ms[31] == 31000);
        CHECK(game.global_flags[255] == -255);
        CHECK(game.fountains == 2);

        REQUIRE(game.members.size() == 2);
        const auto& member = game.members[1];
        CHECK(member.slot == 6);
        CHECK(member.name == "Second");
        CHECK(member.gender == 1);
        CHECK(member.race == 6);
        CHECK(member.classes == std::array<std::int8_t, 5>{2, -4, 0, 0, 0});
        CHECK(member.hand == 1);
        CHECK(member.skin == 2);
        CHECK(member.hair_style == 6);
        CHECK(member.hair_colour == 3);
        CHECK(member.condition == 3);
        CHECK(member.attributes[4].in_use == 24);
        CHECK(member.attributes[4].without_gear == 14);
        CHECK(member.hit_points == 41);
        CHECK(member.max_hit_points == 42);
        CHECK(member.mana == (is_steam ? 51 : 0));
        CHECK(member.max_mana == (is_steam ? 52 : 0));
        CHECK(member.gold == 700);
        CHECK(member.experience == 8125);
        CHECK(member.banked_experience == (is_steam ? 9 : 0));
        CHECK(member.skill_points == 3);
        CHECK(member.skills[62].level == 0);
        CHECK(member.skills[63].level == 6);
        CHECK(member.skills[63].skill_experience == 140);
        CHECK(member.repair_fatigue.points == (is_steam ? 0 : 11));
        CHECK(member.repair_fatigue.clock_ms == (is_steam ? 0 : 12000));
        CHECK(member.identify_fatigue.points == (is_steam ? 0 : 4));
        CHECK(member.identify_fatigue.clock_ms == (is_steam ? 0 : 5000));
        CHECK(member.attribute_points == (is_steam ? 4 : 0));
        CHECK(member.relic_awards == 2);
        CHECK(member.level == 5);
        CHECK(member.position == Vec3{6, 0, 8});
        CHECK(member.heading == 1280.0F);
        REQUIRE(member.items.size() == 1);
        CHECK(member.items[0].place == (is_steam ? 404 : 255));
        CHECK(member.items[0].number == 12);
        CHECK(member.items[0].flags == (SavedGame::Item::worn | SavedGame::Item::identified));
        CHECK(member.items[0].condition == 80);
        CHECK(member.items[0].count == 3);
        CHECK(member.items[0].clock == 2.5F);
        CHECK(member.items[0].cooldown_ms == (is_steam ? 1500 : 0));
        CHECK(member.items[0].quality == (is_steam ? 4 : 0));
        CHECK(member.items[0].grade == (is_steam ? 2 : 0));
        CHECK(member.items[0].bonuses[0].kind == (is_steam ? 7 : 0));
        CHECK(member.items[0].bonuses[0].amount == (is_steam ? 30 : 0));
        CHECK(member.items[0].bonuses[1].kind == (is_steam ? 20 : 0));
        CHECK(member.items[0].bonuses[1].amount == (is_steam ? -4 : 0));
        CHECK(member.items[0].bonuses[4].kind == 0);
        std::array<std::int32_t, 24> quick_slots{};
        if (is_steam) {
            quick_slots[0] = 12;
            quick_slots[2] = 237;
            quick_slots[23] = 99;
        }
        CHECK(member.quick_slots == quick_slots);
    }
}

TEST_CASE("a saved game of version 200 has no quick slots and no experience in the bank") {
    auto sizes = steam;
    sizes.version = 200;
    const auto game = SavedGame::parse(saved_game(sizes));
    REQUIRE(game.members.size() == 2);
    const auto& member = game.members[1];
    CHECK(member.experience == 8125);
    CHECK(member.banked_experience == 0);
    CHECK(member.quick_slots == std::array<std::int32_t, 24>{});
}

TEST_CASE("a saved game that is cut short, too long or at odds with itself is refused") {
    for (const auto& sizes : {collectors, steam}) {
        CAPTURE(sizes.version);
        const auto file = saved_game(sizes);
        for (std::size_t size = 0; size < file.size(); size += 1999) {
            CAPTURE(size);
            CHECK_THROWS_AS(SavedGame::parse(std::span(file).first(size)), FormatError);
        }
        const auto changed = [&](std::size_t at, std::size_t value) {
            auto copy = file;
            put_i32(copy, at, value);
            return copy;
        };
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_AS(SavedGame::parse(longer), FormatError);
        CHECK_THROWS_AS(SavedGame::parse(changed(0, 199)), FormatError);
        for (const std::size_t offset : {0x0C, 0x10, 0x1C, 0x44}) {
            CAPTURE(offset);
            CHECK_THROWS_AS(SavedGame::parse(changed(offset, offset_at(file, offset) + 1)), FormatError);
        }

        const auto archive_at = offset_at(file, 0x1C);
        CHECK_THROWS_AS(SavedGame::parse(changed(archive_at, sizes.version == 150 ? 201 : 150)), FormatError);
        const auto segment_at = archive_at + offset_at(file, archive_at + 0x120);
        const auto settings_at = segment_at + offset_at(file, segment_at + 14 * 4);
        CHECK_THROWS_AS(SavedGame::parse(changed(settings_at, 1)), FormatError);

        // The second event's next event is the first, which makes a loop.
        const auto next_events = settings_at + 4 + 20 + 0x40 + 4 + 0x400 + 0x20 + 0x900 + 8 + 0x100;
        auto ring = file;
        put(ring, next_events + 2 * 2, ByteBuilder().i16(5).bytes);
        CHECK_THROWS_AS(SavedGame::parse(ring), FormatError);
        put(ring, next_events + 5 * 2, ByteBuilder().i16(128).bytes);
        CHECK_THROWS_AS(SavedGame::parse(ring), FormatError);
    }
}

RELEASE_TEST_CASE("game data: the saved games hold numbers that the rules come to, and items of the table") {
    for (const auto& root : install_dirs<Release>()) {
        const auto folder = odl::formats::find_file_ignoring_case(root, "save");
        if (!folder) {
            continue;
        }
        constexpr bool is_steam = std::is_same_v<Release, SteamEdition>;
        const auto items = odl::data::ItemTable::parse(read_file(imported_from(root) / "items.odl"));
        for (const auto& entry : std::filesystem::directory_iterator(*folder)) {
            if (entry.path().extension() != (is_steam ? ".svg" : ".sav")) {
                continue;
            }
            const auto game = SavedGame::parse(read_file(entry.path()));
            CHECK(game.release == (is_steam ? SavedGame::Release::Steam : SavedGame::Release::Collectors));
            REQUIRE(game.members.size() == game.listed.size());
            CHECK(std::ranges::count(game.members, game.played, &SavedGame::Member::slot) == 1);
            for (const auto& key : game.quick_keys) {
                CHECK(key.place >= -1);
                CHECK(key.place < 256);
            }
            for (const auto& listed : game.listed) {
                const auto member = std::ranges::find(game.members, listed.slot, &SavedGame::Member::slot);
                REQUIRE(member != game.members.end());
                CHECK((member->name == listed.name));
                CHECK(member->level == listed.level);
                CHECK(member->race == listed.race);
                CHECK(member->gender == listed.gender);
                CHECK(member->condition == listed.condition);

                const auto vitality = member->attributes[4].in_use;
                if constexpr (is_steam) {
                    namespace rules = odl::rules::steam;
                    const auto class_at = [&](std::size_t place) {
                        return static_cast<std::uint8_t>(std::max<int>(member->classes[place], 0));
                    };
                    const rules::Classes classes{.first = class_at(0), .second = class_at(1)};
                    CHECK(rules::level_of(member->experience) == member->level);
                    CHECK(rules::max_hit_points(classes, member->level, vitality) == member->max_hit_points);
                    CHECK(rules::max_mana(classes, member->level, member->attributes[1].in_use) == member->max_mana);
                } else {
                    CHECK(odl::rules::collectors::max_hit_points(vitality) == member->max_hit_points);
                }
                for (const auto item : member->quick_slots) {
                    CHECK(item >= 0);
                    CHECK(static_cast<std::size_t>(item) <= items.count());
                }
                for (const auto& item : member->items) {
                    CAPTURE(item.place);
                    CAPTURE(item.number);
                    REQUIRE(item.number > 0);
                    const auto number = static_cast<std::size_t>(item.number);
                    REQUIRE(number <= items.count());
                    const auto& kind = items.item(number);
                    CHECK(kind.exists());
                    constexpr std::uint16_t rolled_when_made = 6;
                    CHECK((!is_steam || item.quality == kind.quality ||
                           (kind.quality == rolled_when_made && item.quality <= rolled_when_made)));
                }
            }
        }
    }
}
