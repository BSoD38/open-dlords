#pragma once

#include "byte_builder.h"

#include "engine/data/scene_rules.h"

#include <cstddef>
#include <cstdint>
#include <vector>

inline odl::data::SceneRules test_scene_rules() {
    using namespace odl::data;
    SceneRules rules;
    rules.pools = {{PoolHeals, 0, 4000, {}}, {PoolPoisons, 9, 1500, {2, 8, 3}}};
    rules.fires = {{FireBurns, 0, 700, {1, 5, 0}}, {FireHeals, 0, 100, {4, 2, 1}}, {FireKills, 0, 300, {0, 0, 40}}};
    for (std::size_t effect = 1; effect < rules.trap_symbols.size(); ++effect) {
        rules.trap_symbols[effect] = effect % 2 == 0 ? 0b1'1001'0101 : 0b0'0111'0110;
    }
    rules.beams = {{12.0F, {250, 20, 0}, 90}, {3.0F, {0, 0, 255}, 255}, {40.0F, {1, 2, 3}, 1}};
    rules.door_sounds = {{0, 0}, {11, 12}, {13, 14}, {11, 15}, {16, 16}, {1023, 1}, {0, 0}, {17, 0}};
    for (std::size_t man = 0; man < ChessPuzzle::men; ++man) {
        const float x = 900.0F - 64.0F * static_cast<float>(man);
        rules.chess.men_start[man] = {x, 8.0F, -700.0F};
        for (std::size_t square = 0; square < ChessPuzzle::squares_per_man; ++square) {
            rules.chess.squares[man][square] = {x, 24.0F, -400.0F + 48.0F * static_cast<float>(square)};
        }
    }
    for (std::size_t player = 0; player < rules.chess.party_start.size(); ++player) {
        rules.chess.party_start[player] = {500.0F + static_cast<float>(player), 8.0F, 33.0F};
    }
    rules.ladders = {{36, {{100007}, {100008}}, {640.0F, -900.0F, 32.0F}, {640.0F, 1200.0F, 32.0F}, {900.0F, 1200.0F, 32.0F}},
                     {0, {{55}}, {70000.0F, 0.0F, 80000.0F}, {70000.0F, 5000.0F, 80000.0F}, {70000.0F, 5000.0F, 81000.0F}}};
    rules.passages = {{0, {61}, 3504}, {33, {100009}, 3500}, {33, {1500002}, 3511}};
    rules.other_strings_of_passages = {3502, 3501, 3503, 3505, 3510, 3506};
    rules.spinners = {{7, {200004}, 12, 30, 41, 6, 4000, 2000, 1500, 512.0F, {3, 0, 5}},
                      {7, {200009}, 0, 31, 0, 0, 100, 0, 200, 64.0F, {1, 2, 3}}};
    using Kind = ForceArea::Kind;
    rules.force_areas = {
        {9, 2, Kind::Carry, {-100.0F, 0.0F, -100.0F}, {100.0F, 800.0F, 100.0F}, 301, 0, 4000.0F},
        {9, 2, Kind::Throw, {200.0F, 0.0F, -100.0F}, {300.0F, 500.0F, 100.0F}, 302, 77, 6000.0F},
        {9, 3, Kind::Downdraft, {0.0F, -50.0F, 0.0F}, {10.0F, 50.0F, 10.0F}},
        {9, 3, Kind::Whirl, {-3000.0F, 0.0F, -3000.0F}, {3000.0F, 900.0F, 3000.0F}, 0, 0, 300.0F, 2500.0F},
        {0, -1, Kind::Pull, {60000.0F, -9000.0F, 70000.0F}, {64000.0F, 9000.0F, 75000.0F}, 0, 0, 900.0F, 0.0F,
         {62000.0F, -4000.0F, 69000.0F}},
        {12, 1, Kind::Repel, {-500.0F, -700.0F, 0.0F}, {500.0F, -100.0F, 900.0F}, 0, 0, 7000.0F, 5000.0F,
         {1.5F, -20.0F, 300.0F}}};
    rules.moon_bridges = {{5, 2, 30, {200010}, {1, 2, 3}, 0, {2048.0F, 512.0F, 4096.0F}},
                          {0, -1, 30, {70}, {4, 0, 8}, 0, {102400.0F, 0.0F, 51200.0F}},
                          {0, -1, 0, {71}, {2, 4, 1}, 0, {204800.0F, 0.0F, 61440.0F}},
                          {0, -1, 30, {72}, {8, 7, 6}, 0, {307200.0F, 0.0F, 71680.0F}},
                          {0, -1, 30, {73}, {3, 1, 5}, 0, {409600.0F, 0.0F, 81920.0F}},
                          {0, -1, 30, {74}, {6, 5, 7}, 450, {512000.0F, 0.0F, 92160.0F}}};
    return rules;
}

// The tables in the game's layout, and the code that references them.
struct TestSceneRulesImage {
    std::vector<std::byte> code;
    std::vector<std::byte> data;
};

// Each row of the Moon Bridges has a name of `bridge_name_size` bytes: 32 in the Collector's Edition, none in Steam.
inline TestSceneRulesImage build_scene_rules(std::uint32_t data_address, const odl::data::SceneRules& rules,
                                             std::size_t bridge_name_size = 32) {
    ByteBuilder data;
    ByteBuilder code;
    const auto start_table = [&] {
        // MOV EAX, address
        code.u8(0xB8).u32(data_address + static_cast<std::uint32_t>(data.bytes.size()));
    };
    const auto end_table = [&] { data.fill(4, 0xEE); };
    const auto hazards = [&](const std::vector<odl::data::Hazard>& rows) {
        constexpr std::size_t row_size = 20;
        for (const auto& row : rows) {
            data.u32(row.damage.count).u32(row.damage.sides).u32(row.damage.base);
            data.u16(row.kind).u16(row.level).u32(row.interval);
        }
        data.fill((32 - rows.size()) * row_size, 0);
    };
    const auto place = [&](const odl::formats::Vec3& position) {
        data.f32(position.x).f32(position.y).f32(position.z);
    };

    end_table();
    start_table();
    hazards(rules.pools);
    hazards(rules.fires);
    end_table();

    start_table();
    for (const auto set : rules.trap_symbols) {
        data.u16(set);
    }
    end_table();

    start_table();
    for (const auto& beam : rules.beams) {
        data.f32(beam.half_width);
        for (const auto channel : beam.colour) {
            data.f32(channel);
        }
        data.u32(beam.opacity);
    }
    data.u32(0xFFFFFFFF);
    end_table();

    start_table();
    for (const auto& sounds : rules.door_sounds) {
        data.u16(sounds.moving).u16(0).u16(sounds.arrival);
    }
    data.fill(12, 0);
    end_table();

    start_table();
    for (const auto& position : rules.chess.men_start) {
        place(position);
    }
    for (const auto& position : rules.chess.party_start) {
        place(position);
    }
    for (const auto& row : rules.chess.squares) {
        for (const auto& position : row) {
            place(position);
        }
    }
    end_table();

    start_table();
    for (const auto& ladder : rules.ladders) {
        data.u32(ladder.segment).u32(ladder.segment != 0 ? ladder.props.front().level() : 0xFFFFFFFF);
        for (const auto prop : ladder.props) {
            data.u32(prop.value);
        }
        data.fill((4 - ladder.props.size()) * 4, 0);
        place(ladder.bottom);
        place(ladder.top);
        place(ladder.top_exit);
    }
    data.u32(0xFFFFFFFF);
    end_table();

    start_table();
    for (const auto& passage : rules.passages) {
        // The game names an object of the first level without the number of the level.
        const auto prop = passage.prop.level() == 1 ? passage.prop.record() : passage.prop.value;
        data.u32(passage.segment).u32(prop).u32(passage.string - 3500U);
    }
    for (std::size_t i = 0; i < rules.other_strings_of_passages.size(); ++i) {
        data.u32(99).u32(static_cast<std::uint32_t>(i + 1)).u32(rules.other_strings_of_passages[i] - 3500U);
    }
    data.u32(0xFFFFFFFF);
    end_table();

    start_table();
    for (const auto& spinner : rules.spinners) {
        data.u32(spinner.segment).u32(spinner.prop.value).u32(spinner.flag).u32(spinner.effect).u32(spinner.sound);
        data.u32(spinner.spell).u32(spinner.spin_time).u32(spinner.extra_spin_time).u32(spinner.open_time);
        data.f32(spinner.top_speed);
        for (const auto socket : spinner.sockets) {
            data.u32(socket);
        }
    }
    data.u32(0xFFFFFFFF);
    end_table();

    start_table();
    for (const auto& area : rules.force_areas) {
        using Kind = odl::data::ForceArea::Kind;
        const bool repels = area.kind == Kind::Repel;
        data.u32(area.segment).u32(static_cast<std::uint32_t>(std::int32_t{area.level}));
        data.u32(static_cast<std::uint32_t>(area.kind));
        place(area.min);
        place(area.max);
        data.u32(repels ? static_cast<std::uint32_t>(area.radius) : area.waypoint).u32(area.sound);
        data.u32(repels ? static_cast<std::uint32_t>(area.speed) : 0U).u32(repels ? 4U : 0U);
        switch (area.kind) {
        case Kind::Whirl: data.f32(area.radius).f32(area.speed).f32(0.0F).f32(0.0F); break;
        case Kind::Pull: data.f32(area.point.x).f32(area.point.z).f32(-area.point.y).f32(area.speed); break;
        case Kind::Repel:
            place(area.point);
            data.f32(0.0F);
            break;
        default: data.f32(area.speed).f32(0.0F).f32(0.0F).f32(0.0F); break;
        }
    }
    data.u32(0xFFFFFFFF);
    end_table();

    start_table();
    for (const auto& bridge : rules.moon_bridges) {
        data.u32(bridge.segment).u32(static_cast<std::uint32_t>(std::int32_t{bridge.level}));
        data.u32(bridge.blocking_flag).u32(bridge.prop.value);
        data.fill(bridge_name_size, 'x');
        for (const auto rune : bridge.runes) {
            data.u16(rune);
        }
        data.u16(bridge.teaching_item);
        data.f32(bridge.arrival.x / 1024.0F).f32(bridge.arrival.y / 1024.0F).f32(bridge.arrival.z / 1024.0F);
    }
    end_table();
    code.u8(0xC3);
    return {code.bytes, data.bytes};
}
