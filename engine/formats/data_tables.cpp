#include "engine/formats/data_tables.h"

#include "engine/formats/byte_reader.h"

#include <algorithm>

namespace odl::formats {

namespace {

ByteReader reader_for(std::span<const std::byte> record, std::size_t size, const char* table) {
    if (record.size() != size) {
        throw FormatError(std::string(table) + ": record has the wrong size");
    }
    return ByteReader(record);
}

Dice checked(const Dice& dice, const char* error) {
    if (std::max({dice.count, dice.sides, dice.base}) > Dice::max_value) {
        throw FormatError(error);
    }
    return dice;
}

} // namespace

RecordTable RecordTable::parse(std::span<const std::byte> data, std::size_t record_size) {
    if (record_size < 4) {
        throw FormatError("record table: record size too small");
    }
    ByteReader reader(data);
    const auto count = reader.read<std::uint32_t>();
    if (data.size() % record_size != 0 || data.size() / record_size != std::size_t{count} + 1) {
        throw FormatError("record table: file size does not match the record count");
    }

    RecordTable table;
    table.data_.assign(data.begin(), data.end());
    table.record_size_ = record_size;
    table.count_ = count;
    return table;
}

std::span<const std::byte> RecordTable::record(std::size_t number) const {
    if (number < 1 || number > count_) {
        throw FormatError("record table: no such record");
    }
    return std::span(data_).subspan(number * record_size_, record_size_);
}

NpcRecord NpcRecord::parse(std::span<const std::byte> record) {
    auto reader = reader_for(record, size, "npc table");
    NpcRecord npc;
    npc.name = c_string(reader.read_bytes(24));
    npc.gold = reader.read<std::uint32_t>();
    npc.stock_treasures[0] = reader.read<std::uint16_t>();
    npc.stock_capacity = reader.read<std::int16_t>();
    reader.read<std::uint16_t>();
    npc.stock_treasures[1] = reader.read<std::uint16_t>();
    return npc;
}

TreasureListRecord TreasureListRecord::parse(std::span<const std::byte> record) {
    auto reader = reader_for(record, size, "treasure list");
    TreasureListRecord list;
    list.name = c_string(reader.read_bytes(20));
    for (auto& slot : list.slots) {
        slot = reader.read<std::uint16_t>();
    }
    return list;
}

std::vector<std::uint16_t> TreasureListRecord::stock() const {
    return {slots.begin(), std::find(slots.begin(), slots.end(), 0)};
}

std::vector<TreasureListRecord::Range> TreasureListRecord::ranges() const {
    std::vector<Range> ranges;
    for (std::size_t i = 0; i < slot_count; i += 2) {
        if (slots[i] != 0) {
            ranges.push_back({slots[i], std::max(slots[i], slots[i + 1])});
        }
    }
    return ranges;
}

TreasureRecord TreasureRecord::parse(std::span<const std::byte> record) {
    auto reader = reader_for(record, size, "treasure table");
    TreasureRecord treasure;
    for (auto& entry : treasure.entries) {
        entry.kind = reader.read<std::uint16_t>();
        entry.chance = reader.read<std::uint16_t>();
        for (auto& list : entry.lists) {
            list = reader.read<std::uint32_t>();
        }
        if (entry.kind != Empty && entry.kind != List) {
            entry.roll = checked({entry.lists[0], entry.lists[1], entry.lists[2]},
                                 "treasure table: an entry that cannot be rolled");
        }
        for (auto& weight : entry.list_weights) {
            weight = reader.read<std::uint16_t>();
        }
    }
    return treasure;
}

MonsterRecord MonsterRecord::parse(std::span<const std::byte> record) {
    auto reader = reader_for(record, size, "monster table");
    const auto dice = [&reader](const char* error) {
        Dice roll;
        roll.count = reader.read<std::uint32_t>();
        roll.sides = reader.read<std::uint32_t>();
        roll.base = reader.read<std::uint32_t>();
        return checked(roll, error);
    };

    MonsterRecord monster;
    monster.name = c_string(reader.read_bytes(22));
    monster.type = reader.read<std::uint16_t>();
    monster.npc = reader.read<std::uint16_t>();
    monster.gender = reader.read<std::uint16_t>();
    monster.race = reader.read<std::uint16_t>();

    reader.seek(0x24);
    monster.weight = reader.read<std::int16_t>();
    monster.height = reader.read<std::int16_t>();
    monster.speed = reader.read<std::uint32_t>();

    for (auto& attribute : monster.attributes) {
        attribute = reader.read<std::uint16_t>();
    }

    reader.seek(0x4C);
    for (auto& resistance : monster.resistances) {
        resistance = reader.read<std::uint16_t>();
    }

    reader.seek(0x6C);
    monster.hit_points = dice("monster table: hit points that cannot be rolled");

    reader.seek(0x7A);
    monster.attack = reader.read<std::int16_t>();
    for (auto& defence : monster.defences) {
        defence = reader.read<std::int16_t>();
    }

    reader.seek(0x82);
    monster.blood = reader.read<std::uint16_t>();

    reader.seek(0x8A);
    monster.flying_height = reader.read<std::int16_t>();

    reader.seek(0x90);
    for (auto& entry : monster.near_spells) {
        entry.spell = reader.read<std::uint16_t>();
    }
    monster.near_spells[0].range = reader.read<std::uint32_t>();
    monster.radius = reader.read<std::int32_t>();
    monster.experience = reader.read<std::uint32_t>();
    monster.quest = reader.read<std::uint16_t>();
    for (auto& treasure : monster.treasures) {
        treasure = reader.read<std::int16_t>();
    }

    reader.seek(0xB0);
    monster.body_type = reader.read<std::int16_t>();

    reader.seek(0xBC);
    for (int i = 0; i < 16; ++i) {
        Gear gear;
        gear.placement = reader.read<std::uint8_t>();
        gear.chance = reader.read<std::uint8_t>();
        gear.item = reader.read<std::uint16_t>();
        if (gear.placement != 0 || gear.item != 0) {
            monster.gear.push_back(gear);
        }
    }

    for (auto& magic : monster.magic) {
        magic = reader.read<std::uint16_t>();
    }
    for (int i = 0; i < 16; ++i) {
        if (const auto spell = reader.read<std::uint8_t>(); spell != 0) {
            monster.spells.push_back(spell);
        }
    }

    monster.chances.strike = reader.read<std::int8_t>();
    monster.chances.cast = reader.read<std::int8_t>();
    monster.chances.leap = reader.read<std::int8_t>();
    for (auto& entry : monster.near_spells) {
        entry.chance = reader.read<std::int8_t>();
    }
    monster.chances.steal = reader.read<std::int8_t>();
    monster.chances.raise_shield = reader.read<std::int8_t>();
    monster.chances.step_aside = reader.read<std::int8_t>();
    monster.chances.step_back = reader.read<std::int8_t>();
    monster.chances.fly = reader.read<std::int8_t>();

    reader.seek(0x128);
    monster.delay = reader.read<std::uint32_t>();
    monster.near_spells[1].range = reader.read<std::uint32_t>();
    monster.flags = reader.read<std::uint32_t>();

    reader.seek(0x13C);
    monster.group = dice("monster table: a group that cannot be rolled");
    monster.companion_chance = reader.read<std::int16_t>();
    for (auto& companion : monster.companions) {
        companion = reader.read<std::int16_t>();
    }
    monster.sound_set = reader.read<std::int16_t>();
    return monster;
}

MonsterSoundRecord MonsterSoundRecord::parse(std::span<const std::byte> record) {
    auto reader = reader_for(record, size, "monster sound table");
    MonsterSoundRecord sounds;
    reader.read<std::uint32_t>();
    sounds.name = c_string(reader.read_bytes(20));
    for (auto& group : sounds.groups) {
        const auto count = reader.read<std::uint8_t>();
        group.parameter = reader.read<std::uint8_t>();
        reader.read<std::uint16_t>();
        if (count > 3) {
            throw FormatError("monster sound table: more than three sounds in a group");
        }
        for (int i = 0; i < 3; ++i) {
            if (const auto sound = reader.read<std::uint16_t>(); i < count) {
                group.sounds.push_back(sound);
            }
        }
    }
    return sounds;
}

PropRecord PropRecord::parse(std::span<const std::byte> record) {
    auto reader = reader_for(record, size, "prop table");
    PropRecord prop;
    prop.name = c_string(reader.read_bytes(22));
    prop.model = reader.read<std::int16_t>();
    prop.second_model = reader.read<std::int16_t>();
    reader.seek(0x20);
    prop.flags = reader.read<std::uint32_t>();
    prop.radius = reader.read<float>();
    prop.height = reader.read<float>();
    reader.seek(0x32);
    prop.breaking = reader.read<std::int16_t>();
    prop.sound = reader.read<std::int16_t>();
    reader.seek(0x38);
    prop.sound_range = reader.read<std::int32_t>();
    prop.emitter = reader.read<std::int16_t>();
    return prop;
}

} // namespace odl::formats
