#pragma once

#include "byte_builder.h"

#include "engine/data/body_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/formats/data_tables.h"

#include <cstdint>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

struct MonsterOf {
    std::int16_t body_type = 0;
    std::uint32_t flags = 0;
    std::int32_t radius = 0;
    std::int16_t height = 0;
    std::vector<odl::formats::MonsterRecord::Gear> gear = {};
};

// A table of monsters numbered from 1.
inline odl::formats::RecordTable monsters_of(const std::vector<MonsterOf>& monsters) {
    using odl::formats::MonsterRecord;
    ByteBuilder table;
    table.u32(static_cast<std::uint32_t>(monsters.size())).pad_to(MonsterRecord::size);
    for (const auto& monster : monsters) {
        ByteBuilder record;
        record.fixed_text("monster", 22).pad_to(0x26).i16(monster.height).pad_to(0x98).i32(monster.radius);
        record.pad_to(0xB0).i16(monster.body_type).pad_to(0xBC);
        for (const auto& piece : monster.gear) {
            record.u8(piece.placement).u8(piece.chance).u16(piece.item);
        }
        record.pad_to(0x130).u32(monster.flags);
        table.append(record.pad_to(MonsterRecord::size));
    }
    return odl::formats::RecordTable::parse(table.bytes, MonsterRecord::size);
}

// Body types numbered from 0, each of a file named after its number and drawn at the scale given.
inline odl::data::BodyTable bodies_of(std::initializer_list<float> scales) {
    odl::data::BodyTable table;
    for (const float scale : scales) {
        odl::data::BodyType body_type;
        body_type.model.file = "body" + std::to_string(table.body_types.size()) + ".gr2";
        body_type.model.scale = scale;
        table.body_types.push_back(body_type);
    }
    return table;
}

// Items numbered from 1, each lying in the world as the model of the number given.
inline odl::data::ItemTable items_of(std::initializer_list<std::uint16_t> world_models) {
    odl::data::ItemTable table;
    for (const auto model : world_models) {
        odl::data::ItemRecord item;
        item.world_model = model;
        table.items.push_back(item);
    }
    return table;
}

// Models of items numbered from 0.
inline odl::data::ItemModelTable item_models_of(std::initializer_list<std::pair<const char*, float>> models) {
    odl::data::ItemModelTable table;
    for (const auto& [file, scale] : models) {
        table.models.push_back({file, scale});
    }
    return table;
}
