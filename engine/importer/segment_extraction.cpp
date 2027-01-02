#include "engine/importer/segment_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"
#include "engine/importer/fog_colours.h"
#include "engine/importer/level_settings.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <array>
#include <bit>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>

namespace odl::importer {

using data::Segment;
using data::SegmentArrival;
using data::SegmentLevel;
using data::SegmentSettings;
using data::SegmentTable;
using formats::FormatError;

namespace {

constexpr std::string_view loader_message = "LOAD SEGMENT: %d START";
constexpr std::string_view terrain_message = "LOAD SEGMENT: %d TERRAIN BEGIN";
constexpr std::string_view level_file_pattern = "%s.bsp";
constexpr std::string_view object_file_pattern = "%s.BOL";
constexpr std::string_view water_file_pattern = "waterart/%s";

constexpr std::uint64_t step_limit = 1'000'000;
constexpr std::uint32_t page_size = 4096;
constexpr std::uint32_t max_message_from_entry = 0x200;

// The stack arguments of the level reader, after the name in EDX.
enum LevelArgument : std::size_t {
    X,
    Z,
    Width,
    Depth,
    OriginOffsetX,
    OriginOffsetY,
    OriginOffsetZ,
    MinX,
    MinZ,
    Deferred,
    LevelArgumentCount,
};

struct LevelCall {
    std::string name;
    std::array<std::int32_t, LevelArgumentCount> arguments{};
};

struct ObjectCall {
    std::string name;
    std::uint32_t level = 0;
};

// The stack arguments of the fog routine, after the colour rule in ECX and the opacity in EDX.
enum FogArgument : std::size_t {
    FogStart,
    FogEnd,
    DeviceFogStart,
    DeviceFogEnd,
    Fifth,
    FogArgumentCount,
};

constexpr std::uint32_t fog_stack_bytes = 4 * FogArgumentCount;
constexpr std::uint32_t full_opacity = 255;

// The entry numbers the arrival routine is run with. The last stands for every number
// that has no position of its own.
constexpr std::uint32_t entry_numbers = 256;
// The fake addresses given to the levels, so that a load from one shows which level it is.
constexpr std::uint32_t level_objects = 0x90000000;
constexpr std::uint32_t level_object_size = 0x01000000;

using Origin = std::array<float, 3>;
// Far apart and far from every position in the game, so that the three axes can be told apart.
constexpr Origin axis_markers{0x1p24F, 0x1p25F, 0x1p26F};
constexpr std::int64_t marker_reach = 1 << 23;

// The last value a run stored in each global.
using Stored = std::map<std::uint32_t, std::uint32_t>;

struct ArrivalCode {
    std::uint32_t entry = 0;
    std::uint32_t segment_variable = 0;
    std::uint32_t entry_variable = 0;
    std::optional<std::uint32_t> level_table;
};

struct ArrivalRuns {
    std::vector<Stored> by_entry;
    bool has_read_level = false;
};

struct ArrivalGlobals {
    std::array<std::uint32_t, 3> place{};
    std::uint32_t heading = 0;
};

FormatError unknown_arrival_code() {
    return FormatError("segment table: the loader does not place the player in a way the importer knows");
}

struct FogCall {
    std::uint32_t colour = 0;
    std::uint32_t opacity = 0;
    std::array<float, FogArgumentCount> arguments{};
};

struct LoaderRun {
    std::vector<LevelCall> levels;
    std::vector<ObjectCall> objects;
    bool terrain = false;
    std::vector<std::string> water_textures;
    std::vector<float> view_distances;
    std::vector<FogCall> fog;
    // Each four-byte store outside the stack, in order: the address and the number.
    std::vector<std::pair<std::uint32_t, std::uint32_t>> stores;

    bool has_any_setting() const {
        return terrain || !water_textures.empty() || !view_distances.empty() || !fog.empty();
    }
};

std::uint32_t only_text(const PeImage& image, std::string_view text) {
    const auto found = find_text(image, text);
    if (found.size() != 1) {
        throw FormatError("segment table: the executable does not hold the text \"" + std::string(text) + "\" once");
    }
    return found.front();
}

std::string name_at(const X86Machine& machine, std::uint32_t address) {
    const auto name = machine.text(address, SegmentTable::max_name_length);
    if (!name || !SegmentTable::valid_name(*name)) {
        throw FormatError("segment table: the loader names a file in a way the importer does not know");
    }
    return *name;
}

float float_at(const X86Machine& machine, std::uint32_t address) {
    return std::bit_cast<float>(machine.read_u32(address));
}

class SegmentLoader {
public:
    SegmentLoader(const PeImage& image, std::uint32_t entry, std::uint32_t message_push)
        : image_(image),
          entry_(entry),
          message_(only_text(image, loader_message)),
          terrain_message_(only_text(image, terrain_message)),
          level_pattern_(only_text(image, level_file_pattern)),
          object_pattern_(only_text(image, object_file_pattern)),
          water_pattern_(only_text(image, water_file_pattern)),
          segment_variable_(find_segment_variable(message_push)) {}

    LoaderRun run(std::uint32_t segment) {
        X86Machine machine(image_);
        // The terrain segments store the player's position through an uninitialized pointer, so page 0 is mapped.
        machine.map(0, page_size);
        machine.write_u32(segment_variable_, segment);

        LoaderRun result;
        bool announced = false;
        std::vector<std::pair<std::uint32_t, float>> one_number_calls;
        Stored stored;
        machine.watch_stores([&stored, &result](std::uint32_t address, std::uint32_t value) {
            stored[address] = value;
            result.stores.push_back({address, value});
        });
        machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
            const auto& routine = routine_at(target);
            const auto stack = m.reg(X86Machine::ESP);
            last_call_ = std::max(last_call_, m.instruction());
            if (m.read_u32(stack) == message_) {
                announced = m.read_u32(stack + 4) == segment;
            }
            if (m.read_u32(stack) == terrain_message_) {
                result.terrain = true;
            }
            if (routine.kind == Routine::LevelReader) {
                LevelCall call;
                call.name = name_at(m, m.reg(X86Machine::EDX));
                for (std::size_t i = 0; i < call.arguments.size(); ++i) {
                    call.arguments[i] = static_cast<std::int32_t>(m.read_u32(stack + 4 * static_cast<std::uint32_t>(i)));
                }
                result.levels.push_back(std::move(call));
            } else if (routine.kind == Routine::ObjectReader) {
                result.objects.push_back({name_at(m, m.reg(X86Machine::ECX)), m.reg(X86Machine::EDX)});
            } else if (routine.kind == Routine::WaterTexture) {
                const auto table = routine.code.indexed_tables.front();
                result.water_textures.push_back(water_texture(m, table, m.reg(X86Machine::ECX)));
            } else if (routine.code.stack_release == fog_stack_bytes) {
                FogCall call{m.reg(X86Machine::ECX), m.reg(X86Machine::EDX), {}};
                for (std::size_t i = 0; i < call.arguments.size(); ++i) {
                    call.arguments[i] = float_at(m, stack + 4 * static_cast<std::uint32_t>(i));
                }
                result.fog.push_back(call);
                narrow_colour_variables(stored, call.colour);
                fog_routine_ = target;
            } else if (routine.code.stack_release == 4) {
                one_number_calls.push_back({target, float_at(m, stack)});
            }
            m.set_reg(X86Machine::ESP, stack + routine.code.stack_release);
            // The loader takes -1 both for a container that was allocated and for a segment without saved
            // objects, in which case it goes on to read the object files.
            m.set_reg(X86Machine::EAX, 0xFFFFFFFF);
            return true;
        });
        machine.call(entry_, step_limit);
        if (!announced) {
            throw FormatError("segment table: the loader did not announce the segment it was given");
        }
        for (const auto& [target, number] : one_number_calls) {
            const bool sets_view_distance =
                std::any_of(one_number_calls.begin(), one_number_calls.end(), [&](const auto& other) {
                    return other.first != target && calls_indirectly(target, other.first);
                });
            if (sets_view_distance) {
                result.view_distances.push_back(number);
                view_distance_routine_ = target;
            }
        }
        return result;
    }

    // Searches the routines that the loader has called so far.
    ArrivalCode arrival_code() const {
        std::optional<ArrivalCode> found;
        for (const auto& [target, routine] : routines_) {
            if (routine.kind != Routine::Arrival) {
                continue;
            }
            std::vector<std::uint32_t> globals;
            for (const auto global : routine.code.loaded_globals) {
                const bool in_level_table =
                    level_table_ && global - *level_table_ <= 4 * static_cast<std::uint32_t>(SegmentTable::max_levels);
                const bool other = global != segment_variable_ && !in_level_table;
                if (other && std::find(globals.begin(), globals.end(), global) == globals.end()) {
                    globals.push_back(global);
                }
            }
            if (found || globals.size() != 1) {
                throw unknown_arrival_code();
            }
            found = ArrivalCode{target, segment_variable_, globals.front(), level_table_};
        }
        if (!found) {
            throw unknown_arrival_code();
        }
        return *found;
    }

    // Searches the routines that the loader has called so far. Call it after the loader has set the fog.
    FogColourCode fog_colour_code() const {
        const auto unknown = FormatError("segment table: the loader does not colour the fog in a way the importer knows");
        if (!colour_variables_ || colour_variables_->size() != 1) {
            throw unknown;
        }
        const auto rule_variable = colour_variables_->front();
        std::optional<FogColourCode> found;
        for (const auto& [target, routine] : routines_) {
            const auto& loaded = routine.code.loaded_globals;
            const bool uses_rule = routine.code.stack_release == 0 &&
                                   std::find(loaded.begin(), loaded.end(), rule_variable) != loaded.end();
            if (!uses_rule) {
                continue;
            }
            if (found) {
                throw unknown;
            }
            found = FogColourCode{target, rule_variable};
        }
        if (!found) {
            throw unknown;
        }
        return *found;
    }

    // What the runs so far tell about the code that the frame routine shares with the loader.
    FrameCode frame_code() {
        FrameCode code;
        code.segment_variable = segment_variable_;
        code.loader_start = entry_;
        code.loader_end = last_call_;
        code.colour = fog_colour_code();
        const auto called_with = [this](std::uint32_t routine, std::uint32_t argument_bytes) {
            std::vector<std::uint32_t> found;
            for (const auto target : calls_of(routine)) {
                try {
                    if (image_.section_at(target) != nullptr &&
                        x86_read_routine(image_, target).stack_release == argument_bytes) {
                        found.push_back(target);
                    }
                } catch (const FormatError&) {
                    // A routine that the decoder cannot read is not a match.
                }
            }
            return found;
        };
        if (view_distance_routine_) {
            code.view_distance_routines = called_with(*view_distance_routine_, 4);
            code.view_distance_routines.push_back(*view_distance_routine_);
        }
        if (fog_routine_) {
            code.fog_routine = *fog_routine_;
            code.fog_number_routines = called_with(*fog_routine_, fog_stack_bytes);
        }
        return code;
    }

private:
    struct Routine {
        enum Kind { Other, LevelReader, ObjectReader, WaterTexture, Arrival };
        Kind kind = Other;
        X86Routine code;
    };

    // The loader stores the number of the colour rule in a global of the game before it
    // passes the same number to the fog routine. `stored` is what the loader has stored so
    // far, and `colour` what it passes.
    void narrow_colour_variables(const Stored& stored, std::uint32_t colour) {
        if (!colour_variables_) {
            colour_variables_.emplace();
            for (const auto& [global, value] : stored) {
                if (value == colour) {
                    colour_variables_->push_back(global);
                }
            }
            return;
        }
        std::erase_if(*colour_variables_, [&](std::uint32_t global) {
            const auto last = stored.find(global);
            return last == stored.end() || last->second != colour;
        });
    }

    static std::string water_texture(const X86Machine& machine, std::uint32_t table, std::uint32_t number) {
        const auto entry = table + std::uint64_t{4} * number;
        if (entry > std::numeric_limits<std::uint32_t>::max()) {
            throw FormatError("segment table: the loader picks a water texture that cannot exist");
        }
        const auto name = machine.pointed_text(static_cast<std::uint32_t>(entry), SegmentTable::max_name_length);
        if (!name || !SegmentTable::valid_texture_name(*name)) {
            throw FormatError("segment table: the loader names a water texture in a way the importer does not know");
        }
        return *name;
    }

    // The loader logs its segment number first, so that number is the last global it
    // loads into EAX before pushing the message.
    std::uint32_t find_segment_variable(std::uint32_t message_push) const {
        std::optional<std::uint32_t> variable;
        std::uint32_t address = entry_;
        while (address < message_push) {
            if (image_.byte_at(address) == 0xA1) {
                variable = image_.number_at(address + 1);
            }
            address += static_cast<std::uint32_t>(x86_instruction_length(image_, address));
        }
        if (address != message_push || !variable || image_.section_at(*variable) == nullptr) {
            throw FormatError("segment table: not the entry of the segment loader");
        }
        return *variable;
    }

    // The view distance is part of the projection, so the routine that sets it also has the zoom set again,
    // through one more routine. The loader calls the zoom routine too.
    bool calls_indirectly(std::uint32_t from, std::uint32_t to) {
        const auto& between = calls_of(from);
        return std::any_of(between.begin(), between.end(), [&](std::uint32_t routine) {
            const auto& calls = calls_of(routine);
            return std::find(calls.begin(), calls.end(), to) != calls.end();
        });
    }

    const std::vector<std::uint32_t>& calls_of(std::uint32_t routine) {
        auto found = calls_.find(routine);
        if (found == calls_.end()) {
            std::vector<std::uint32_t> targets;
            if (image_.section_at(routine) != nullptr) {
                try {
                    targets = x86_read_routine(image_, routine).call_targets;
                } catch (const FormatError&) {
                    // A routine the decoder cannot read is not one of the two looked for.
                }
            }
            found = calls_.emplace(routine, std::move(targets)).first;
        }
        return found->second;
    }

    const Routine& routine_at(std::uint32_t target) {
        auto found = routines_.find(target);
        if (found == routines_.end()) {
            if (image_.section_at(target) == nullptr) {
                throw FormatError("segment table: the loader calls outside the image");
            }
            const auto code = x86_read_routine(image_, target);
            const auto pushes = [&code](std::uint32_t value) {
                return std::find(code.pushed_constants.begin(), code.pushed_constants.end(), value) !=
                       code.pushed_constants.end();
            };
            const bool loads_segment = std::find(code.loaded_globals.begin(), code.loaded_globals.end(),
                                                 segment_variable_) != code.loaded_globals.end();
            // Each of the first three builds a file name from its own pattern.
            Routine routine{Routine::Other, code};
            if (pushes(level_pattern_)) {
                routine.kind = Routine::LevelReader;
                // The level reader stores each level in a table indexed by its number.
                if (code.indexed_tables.size() == 1) {
                    level_table_ = code.indexed_tables.front();
                }
            } else if (pushes(object_pattern_)) {
                routine.kind = Routine::ObjectReader;
            } else if (pushes(water_pattern_)) {
                if (code.indexed_tables.size() != 1) {
                    throw FormatError("segment table: the water textures are not named the way the importer knows");
                }
                routine.kind = Routine::WaterTexture;
            } else if (code.stack_release == 0 && loads_segment && !code.jump_tables.empty()) {
                // No other routine that the loader calls without arguments loads the segment
                // number and jumps through a table.
                routine.kind = Routine::Arrival;
            }
            found = routines_.emplace(target, std::move(routine)).first;
        }
        return found->second;
    }

    const PeImage& image_;
    std::uint32_t entry_;
    std::uint32_t message_;
    std::uint32_t terrain_message_;
    std::uint32_t level_pattern_;
    std::uint32_t object_pattern_;
    std::uint32_t water_pattern_;
    std::uint32_t segment_variable_;
    std::optional<std::uint32_t> level_table_;
    // The candidate globals for the colour rule, filled once the loader has set a fog.
    std::optional<std::vector<std::uint32_t>> colour_variables_;
    std::optional<std::uint32_t> fog_routine_;
    std::optional<std::uint32_t> view_distance_routine_;
    // The call site of the last call the loader has made so far.
    std::uint32_t last_call_ = 0;
    std::unordered_map<std::uint32_t, Routine> routines_;
    std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> calls_;
};

std::optional<SegmentSettings> settings_from(const LoaderRun& run, std::uint32_t number) {
    if (!run.has_any_setting()) {
        return std::nullopt;
    }
    const auto unknown = FormatError("segment table: segment " + std::to_string(number) +
                                     " is set up in a way the importer does not know");
    if (run.fog.size() != 1 || run.view_distances.size() != 1 || run.water_textures.size() > 1) {
        throw unknown;
    }
    const auto& fog = run.fog.front();
    if (fog.colour >= FogColours::rule_numbers - 1 || fog.opacity != full_opacity || fog.arguments[Fifth] != 1.0F) {
        throw unknown;
    }
    SegmentSettings settings;
    settings.terrain = run.terrain;
    if (!run.water_textures.empty()) {
        settings.water_texture = run.water_textures.front();
    }
    settings.view_distance = run.view_distances.front();
    settings.fog_colour = static_cast<std::uint8_t>(fog.colour);
    settings.fog_start = fog.arguments[FogStart];
    settings.fog_end = fog.arguments[FogEnd];
    settings.device_fog_start = fog.arguments[DeviceFogStart];
    settings.device_fog_end = fog.arguments[DeviceFogEnd];
    if (!SegmentTable::valid_settings(settings) || (settings.terrain && !run.levels.empty())) {
        throw unknown;
    }
    return settings;
}

Segment segment_from(const LoaderRun& run, std::uint32_t number) {
    if (run.levels.size() > SegmentTable::max_levels) {
        throw FormatError("segment table: too many levels in a segment");
    }
    Segment segment;
    segment.settings = settings_from(run, number);
    if (!segment.settings && !run.levels.empty()) {
        throw FormatError("segment table: segment " + std::to_string(number) + " has levels and no settings");
    }
    for (const auto& call : run.levels) {
        const auto& a = call.arguments;
        if (a[OriginOffsetX] != 0 || a[OriginOffsetY] != 0 || a[OriginOffsetZ] != 0 || a[Deferred] != 0) {
            throw FormatError("segment table: " + call.name + " is placed in a way the importer does not know");
        }
        if (a[Width] <= 0 || a[Depth] <= 0) {
            throw FormatError("segment table: " + call.name + " has no footprint");
        }
        SegmentLevel level;
        level.name = call.name;
        level.x = a[X];
        level.z = a[Z];
        level.min_x = a[MinX];
        level.min_z = a[MinZ];
        level.width = a[Width];
        level.depth = a[Depth];
        segment.levels.push_back(std::move(level));
    }
    for (const auto& call : run.objects) {
        if (call.level < 1 || call.level > segment.levels.size() || !segment.levels[call.level - 1].objects.empty()) {
            throw FormatError("segment table: " + call.name + " holds the objects of no level or of a level that has some");
        }
        segment.levels[call.level - 1].objects = call.name;
    }
    for (const auto& level : segment.levels) {
        if (level.objects.empty()) {
            throw FormatError("segment table: " + level.name + " has no object file");
        }
    }
    return segment;
}

// The loader's globals for random encounters: the flag for a segment without them, and the first of their
// four numbers.
struct EncounterGlobals {
    std::uint32_t off = 0;
    std::uint32_t numbers = 0;

    auto operator<=>(const EncounterGlobals&) const = default;
};

// The loader stores them one after another, in every run: a flag, then four numbers at
// adjacent addresses, each a time in milliseconds or a distance.
EncounterGlobals find_encounter_globals(const std::vector<LoaderRun>& runs) {
    constexpr std::size_t numbers = 4;
    constexpr std::uint32_t min_value = 1000;
    constexpr std::uint32_t max_value = 1'000'000;
    std::set<EncounterGlobals> found;
    for (const auto& run : runs) {
        const auto& stores = run.stores;
        for (std::size_t first = 0; first + numbers < stores.size(); ++first) {
            bool fits = stores[first].second <= 1;
            for (std::size_t i = 1; fits && i <= numbers; ++i) {
                const auto& [address, value] = stores[first + i];
                fits = address == stores[first + 1].first + 4 * (i - 1) && value >= min_value && value <= max_value;
            }
            if (fits) {
                found.insert({stores[first].first, stores[first + 1].first});
            }
        }
    }
    if (found.size() != 1) {
        throw FormatError("segment table: the loader does not set the random encounters in a way the importer knows");
    }
    return *found.begin();
}

data::SegmentEncounters encounters_from(const LoaderRun& run, const EncounterGlobals& globals) {
    data::SegmentEncounters encounters;
    std::array<std::int32_t*, 4> numbers{&encounters.wait, &encounters.distance, &encounters.wait_after_fight,
                                         &encounters.rest};
    for (const auto& [address, value] : run.stores) {
        if (address == globals.off) {
            encounters.on = value == 0;
        }
        const auto index = (address - globals.numbers) / 4;
        if (address >= globals.numbers && index < numbers.size() && (address - globals.numbers) % 4 == 0) {
            *numbers[index] = static_cast<std::int32_t>(value);
        }
    }
    return encounters;
}

std::uint32_t level_object(std::uint32_t level) {
    return level_objects + level * level_object_size;
}

// The routine adds the origin of a level to the position it holds for a segment. No level is mapped at
// first, so the faulting load of an origin shows which level and offset it reads. The routine is then run
// again with that origin mapped.
ArrivalRuns run_arrival(const PeImage& image, const ArrivalCode& code, std::uint32_t segment,
                        std::span<const Origin> origins) {
    std::map<std::uint32_t, std::uint32_t> origin_address_by_level;
    for (;;) {
        X86Machine machine(image);
        machine.write_u32(code.segment_variable, segment);
        for (std::uint32_t level = 1; code.level_table && level <= SegmentTable::max_levels; ++level) {
            machine.write_u32(*code.level_table + 4 * level, level_object(level));
        }
        for (const auto& [level, address] : origin_address_by_level) {
            machine.map(address, sizeof(Origin));
            for (std::uint32_t axis = 0; axis < 3; ++axis) {
                machine.write_u32(address + 4 * axis, std::bit_cast<std::uint32_t>(origins[level - 1][axis]));
            }
        }

        ArrivalRuns runs;
        runs.by_entry.resize(entry_numbers);
        runs.has_read_level = !origin_address_by_level.empty();
        Stored* stored = nullptr;
        machine.watch_stores([&stored](std::uint32_t address, std::uint32_t value) { (*stored)[address] = value; });
        try {
            for (std::uint32_t entry = 0; entry < entry_numbers; ++entry) {
                stored = &runs.by_entry[entry];
                machine.write_u32(code.entry_variable, entry);
                machine.call(code.entry, step_limit);
            }
            return runs;
        } catch (const X86MissingMemory& missing) {
            const auto level = (missing.address - level_objects) / level_object_size;
            const bool is_in_level = missing.address >= level_object(1) && level <= origins.size();
            if (!is_in_level || origin_address_by_level.contains(level)) {
                throw;
            }
            origin_address_by_level[level] = missing.address;
        }
    }
}

std::vector<Origin> origins_of(const Segment& segment) {
    std::vector<Origin> origins;
    for (const auto& level : segment.levels) {
        origins.push_back({static_cast<float>(level.x) * SegmentLevel::cell_size, 0.0F,
                           static_cast<float>(level.z) * SegmentLevel::cell_size});
    }
    return origins;
}

std::optional<SegmentArrival> arrival_from(const Stored& stored, const ArrivalGlobals& globals) {
    const std::array<std::uint32_t, 4> all{globals.place[0], globals.place[1], globals.place[2], globals.heading};
    const auto set =
        std::count_if(all.begin(), all.end(), [&](std::uint32_t global) { return stored.contains(global); });
    if (set == 0) {
        return std::nullopt;
    }
    if (set != 4) {
        throw FormatError("it sets a part of the position and the heading only");
    }
    if (stored.at(globals.heading) >= SegmentArrival::heading_units_per_turn) {
        throw FormatError("it sets a heading of more than a full turn");
    }
    return SegmentArrival{static_cast<std::int32_t>(stored.at(globals.place[0])),
                          static_cast<std::int32_t>(stored.at(globals.place[1])),
                          static_cast<std::int32_t>(stored.at(globals.place[2])),
                          static_cast<std::uint16_t>(stored.at(globals.heading))};
}

// The three globals that move with the origin of a level are the player's position, in the order of the origin's axes.
// The heading is the other global that is ever set to anything.
ArrivalGlobals find_arrival_globals(const Stored& marked_globals, const std::vector<ArrivalRuns>& runs) {
    ArrivalGlobals globals;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        std::vector<std::uint32_t> moved;
        for (const auto& [global, value] : marked_globals) {
            const auto distance =
                std::int64_t{static_cast<std::int32_t>(value)} - static_cast<std::int64_t>(axis_markers[axis]);
            if (distance > -marker_reach && distance < marker_reach) {
                moved.push_back(global);
            }
        }
        if (moved.size() != 1) {
            throw unknown_arrival_code();
        }
        globals.place[axis] = moved.front();
    }
    const auto holds = [](const auto& list, std::uint32_t global) {
        return std::find(list.begin(), list.end(), global) != list.end();
    };
    std::vector<std::uint32_t> others;
    for (const auto& segment_runs : runs) {
        for (const auto& stored : segment_runs.by_entry) {
            for (const auto& [global, value] : stored) {
                if (value != 0 && !holds(globals.place, global) && !holds(others, global)) {
                    others.push_back(global);
                }
            }
        }
    }
    if (others.size() != 1) {
        throw unknown_arrival_code();
    }
    globals.heading = others.front();
    return globals;
}

void add_arrivals(const PeImage& image, const ArrivalCode& code, SegmentTable& table) {
    const auto unknown = [](std::size_t number, const FormatError& cause) {
        return FormatError("segment table: segment " + std::to_string(number) +
                           " places the player in a way the importer does not know (" + cause.what() + ")");
    };
    // A segment without terrain or levels has no place to arrive at.
    const auto has_arrival_place = [](const Segment& segment) {
        return segment.settings && (segment.settings->terrain || !segment.levels.empty());
    };

    std::vector<ArrivalRuns> runs(table.segments.size());
    std::optional<Stored> marked_globals;
    for (std::size_t number = 0; number < table.segments.size(); ++number) {
        const auto& segment = table.segments[number];
        if (!has_arrival_place(segment)) {
            continue;
        }
        try {
            const auto origins = origins_of(segment);
            runs[number] = run_arrival(image, code, static_cast<std::uint32_t>(number), origins);
            if (runs[number].has_read_level && !marked_globals) {
                const std::vector<Origin> markers(origins.size(), axis_markers);
                marked_globals = run_arrival(image, code, static_cast<std::uint32_t>(number), markers).by_entry.front();
            }
        } catch (const FormatError& error) {
            throw unknown(number, error);
        }
    }
    if (!marked_globals) {
        throw unknown_arrival_code();
    }

    const auto globals = find_arrival_globals(*marked_globals, runs);
    for (std::size_t number = 0; number < table.segments.size(); ++number) {
        auto& segment = table.segments[number];
        if (!has_arrival_place(segment)) {
            continue;
        }
        try {
            const auto& by_entry = runs[number].by_entry;
            segment.arrival = arrival_from(by_entry.back(), globals);
            for (std::size_t entry = 0; entry + 1 < by_entry.size(); ++entry) {
                const auto arrival = arrival_from(by_entry[entry], globals);
                if (arrival == segment.arrival) {
                    continue;
                }
                if (!arrival) {
                    throw FormatError("it sets no position for one entry number, yet one for a number no entry has");
                }
                segment.entries.push_back({static_cast<std::uint8_t>(entry), *arrival});
            }
        } catch (const FormatError& error) {
            throw unknown(number, error);
        }
    }
}

// The table is cut after the last rule that a segment uses, or whose fog colour differs from that of a
// number without a rule.
void add_fog_colours(FogColours colours, SegmentTable& table) {
    std::size_t rules = 0;
    const auto count_rule = [&rules](const std::optional<SegmentSettings>& settings) {
        if (settings) {
            rules = std::max(rules, std::size_t{settings->fog_colour} + 1);
        }
    };
    for (const auto& segment : table.segments) {
        count_rule(segment.settings);
        for (const auto& level : segment.levels) {
            count_rule(level.settings);
        }
    }
    for (std::size_t rule = 0; rule < colours.by_rule.size(); ++rule) {
        if (colours.by_rule[rule] != colours.by_rule.back()) {
            rules = std::max(rules, rule + 1);
        }
    }
    colours.by_rule.resize(rules);
    table.fog_colours = std::move(colours.by_rule);
    table.daylight = colours.daylight;
}

// A routine that runs to its end and announces the segment it was given is the loader. If what it does
// after that does not make a table, the importer needs to be extended.
std::optional<SegmentTable> table_from(const PeImage& image, std::uint32_t entry, std::uint32_t message_push) {
    std::optional<SegmentLoader> loader;
    LoaderRun first;
    try {
        loader.emplace(image, entry, message_push);
        first = loader->run(0);
    } catch (const FormatError&) {
        return std::nullopt;
    }

    std::vector<LoaderRun> runs{std::move(first)};
    for (std::uint32_t number = 1; number < SegmentTable::segment_count; ++number) {
        runs.push_back(loader->run(number));
    }
    const auto encounter_globals = find_encounter_globals(runs);
    SegmentTable table;
    for (std::uint32_t number = 0; number < SegmentTable::segment_count; ++number) {
        auto& segment = table.segments.emplace_back(segment_from(runs[number], number));
        if (segment.settings) {
            segment.encounters = encounters_from(runs[number], encounter_globals);
        }
    }
    const bool any_level = std::any_of(table.segments.begin(), table.segments.end(),
                                       [](const Segment& segment) { return !segment.levels.empty(); });
    if (!any_level) {
        throw FormatError("segment table: the loader reads no level");
    }
    add_arrivals(image, loader->arrival_code(), table);
    const auto frame_code = loader->frame_code();
    add_level_settings(image, frame_code, table);
    add_fog_colours(extract_fog_colours(image, frame_code.colour), table);
    return table;
}

} // namespace

SegmentTable extract_segment_table(const PeImage& image) {
    for (const auto& mention : find_mentions(image, find_text(image, loader_message), max_message_from_entry)) {
        // The address follows the first byte of the PUSH.
        if (auto table = table_from(image, mention.entry, mention.address - 1)) {
            return std::move(*table);
        }
    }
    throw FormatError("segment table: no routine in the executable loads the segments");
}

} // namespace odl::importer
