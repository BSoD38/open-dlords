#include "engine/assets/frequent_models.h"

#include "engine/formats/data_tables.h"
#include "engine/formats/io.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/terrain.h"
#include "engine/formats/terrain_files.h"
#include "engine/formats/text.h"

#include <algorithm>
#include <concepts>
#include <cstdint>
#include <exception>
#include <map>
#include <string>
#include <utility>

namespace odl::assets {

namespace {

class Tally {
public:
    explicit Tally(const Tables& tables) : tables_(tables) {}

    void add_prop(std::int32_t kind, FrequentModels& part) const {
        if (!tables_.prop_kinds || kind <= 0 || static_cast<std::size_t>(kind) > tables_.prop_kinds->count()) {
            return;
        }
        const auto prop = formats::PropRecord::parse(tables_.prop_kinds->record(static_cast<std::size_t>(kind)));
        for (const auto model : {prop.model, prop.second_model}) {
            if (model > 0 && static_cast<std::size_t>(model) < tables_.models.models.size()) {
                part.props.insert(static_cast<std::size_t>(model));
            }
        }
    }

    void add_monster(std::int32_t kind, FrequentModels& part) const {
        if (!tables_.monsters || kind <= 0 || static_cast<std::size_t>(kind) > tables_.monsters->count()) {
            return;
        }
        const auto body_type =
            formats::MonsterRecord::parse(tables_.monsters->record(static_cast<std::size_t>(kind))).body_type;
        if (body_type >= 0 && static_cast<std::size_t>(body_type) < tables_.bodies.body_types.size()) {
            part.body_types.insert(static_cast<std::size_t>(body_type));
        }
    }

    void count(const FrequentModels& part) {
        for (const auto model : part.props) {
            ++props_[model];
        }
        for (const auto body_type : part.body_types) {
            ++body_types_[body_type];
        }
    }

    FrequentModels select_by_parts(std::size_t parts) const {
        FrequentModels frequent;
        for (const auto& [model, count] : props_) {
            if (count >= parts) {
                frequent.props.insert(model);
            }
        }
        for (const auto& [body_type, count] : body_types_) {
            if (count >= parts) {
                frequent.body_types.insert(body_type);
            }
        }
        return frequent;
    }

private:
    const Tables& tables_;
    std::map<std::size_t, std::size_t> props_;
    std::map<std::size_t, std::size_t> body_types_;
};

template <std::invocable Read>
void if_readable(Read read) {
    try {
        read();
    } catch (const std::exception&) {
        // Reported when the game loads that part of the world.
    }
}

void count_levels(const Install& install, const Tables& tables, Tally& tally) {
    std::set<std::string> files;
    for (const auto& segment : tables.segments.segments) {
        for (const auto& level : segment.levels) {
            files.insert(formats::lower(level.objects));
        }
    }
    for (const auto& name : files) {
        const auto file = install.find(name + ".bol");
        if (!file) {
            continue;
        }
        if_readable([&] {
            FrequentModels part;
            for (const auto& object : formats::LevelObjects::parse(formats::read_file(*file)).objects) {
                if (object.kind == formats::LevelObjects::Kind::Prop) {
                    tally.add_prop(object.number, part);
                } else if (object.kind == formats::LevelObjects::Kind::Monster) {
                    tally.add_monster(object.number, part);
                }
            }
            tally.count(part);
        });
    }
}

void count_overworld(const Install& install, Tally& tally) {
    using formats::Terrain;
    using formats::TerrainPlacement;
    const auto folder = formats::TerrainFiles::find(install.directory());
    if (!folder) {
        return;
    }
    const formats::TerrainFiles files(*folder);
    std::map<std::size_t, FrequentModels> blocks;
    for (const auto& placement : files.placements()) {
        const auto cell = [](float along) {
            return static_cast<std::size_t>(std::max(along, 0.0F) / Terrain::block_size);
        };
        auto& block = blocks[cell(placement.position.z) * Terrain::blocks_per_side + cell(placement.position.x)];
        if (placement.kind == TerrainPlacement::Kind::Prop) {
            tally.add_prop(placement.number, block);
        } else if (placement.kind == TerrainPlacement::Kind::Monster) {
            tally.add_monster(placement.number, block);
        }
    }
    for (std::size_t block = 0; block < Terrain::block_count; ++block) {
        if_readable([&] {
            for (const auto& object : files.objects(block)) {
                if (object.kind == formats::TerrainObject::Kind::Prop) {
                    tally.add_prop(object.number, blocks[block]);
                }
            }
        });
    }
    for (const auto& [number, block] : blocks) {
        tally.count(block);
    }
}

} // namespace

FrequentModels frequent_models(const Install& install, const Tables& tables, std::size_t min_parts) {
    Tally tally(tables);
    count_levels(install, tables, tally);
    if_readable([&] { count_overworld(install, tally); });
    return tally.select_by_parts(min_parts);
}

} // namespace odl::assets
