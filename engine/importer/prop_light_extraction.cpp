#include "engine/importer/prop_light_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iterator>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>

namespace odl::importer {

using data::PropLight;
using data::PropLightTable;
using formats::FormatError;
using formats::Vec3;

namespace {

// What the routine that makes a prop says when it cannot load the record of the prop's kind.
constexpr std::string_view failure_message = "DEEP6: Error Loading PROP RECNO# %d";
constexpr std::uint32_t farthest_message_from_entry = 0x100;
constexpr std::uint64_t step_limit = 200'000;
constexpr std::uint32_t max_kinds = 4096;

// The routine takes a slot and a kind in registers, and on the stack the prop's position, its
// three angles and whether to set it on the ground.
constexpr std::uint32_t maker_stack_bytes = 12;
// The routine that keeps a light takes a position and a colour in registers, and on the stack the
// range and two numbers more, the second of them 0 for a light like any other.
constexpr std::uint32_t light_stack_bytes = 12;
// The routine that paints a light on the walls takes a position in a register, and on the
// stack the light's range, a number that is 0, and the red, green and blue of the light, each
// up to 255.
constexpr std::uint32_t paint_stack_bytes = 20;
// The routine that paints measures in level units, the one that keeps a light in world units.
constexpr float world_units_per_level_unit = 16.0F;
// The routine that finds a bone takes a model and a name in registers, and on the stack where to
// store the bone's position and its orientation.
constexpr std::uint32_t bone_stack_bytes = 8;
// The routine that makes an emitter takes the emitter's kind and a position in registers, and on
// the stack a direction, three textures, a scale and whether the emitter emits.
constexpr std::uint32_t emitter_stack_bytes = 24;

// The offsets in a record of D6PROP.DAT of the fields the routine reads.
constexpr std::uint32_t flags_offset = 0x20;
constexpr std::uint32_t radius_offset = 0x24;
constexpr std::uint32_t height_offset = 0x28;
constexpr std::uint32_t emitter_offset = 0x3C;
constexpr std::uint32_t has_its_own_size = 0x02;

// A routine that is skipped returns 0, and what is run reads and writes there as it would
// whatever it had asked for.
constexpr std::uint32_t nothing_size = 0x10000;
constexpr std::uint32_t scratch = 0x10000000;
constexpr std::uint32_t scratch_size = 0x1000;
constexpr std::uint32_t record = scratch;
constexpr std::uint32_t place_argument = scratch + 0x100;
constexpr std::uint32_t angles_argument = scratch + 0x110;

// A routine no longer than this whose every path can be followed, and that calls only such
// routines, computes something and is run.
constexpr std::size_t longest_run_routine = 256;
constexpr int deepest_run_calls = 2;
// As much as can be followed of a routine of the C library that passes a number to an x87
// instruction or to another routine for it.
constexpr std::size_t longest_library_routine = 32;

// An object marks in one field that it is a prop, and holds its slot in the low word of
// that field.
constexpr std::uint32_t is_a_prop = 0x08000000;
constexpr std::uint32_t slot = 5;
constexpr std::uint32_t thing = scratch;
constexpr std::uint32_t thing_fields = scratch_size / 4;
// The largest offset from a routine's entry of a reference to the table of kinds.
constexpr std::uint32_t farthest_kind_from_entry = 0x1000;

constexpr float quarter_turn = 256.0F;
// How far a probe moves what it moves.
constexpr float step = 1024.0F;
// The rounding error of the game's arithmetic shows below this.
constexpr float finest = 1.0F / 4096.0F;

struct NotAsExpected {};

struct Probe {
    Vec3 place;
    float angle = 0;
    float radius = 0;
    float height = 0;
    Vec3 bone;
    // The number that the record names an emitter by, 0 for none.
    std::uint16_t emitter = 0;
};

// A light, or the emitter, as one run of the routine made it.
struct Made {
    Vec3 place;
    std::uint32_t colour = 0;
    float range = 0;
    // The bone asked for before it, if one was.
    std::string bone;
    bool on_walls = false;
    // Of the emitter. Its scale is not above 0 past the end of the game's table of them.
    std::optional<data::PropEmitterSetup> emitter = std::nullopt;
};

// The emitter by the arguments of a call of the routine that makes one.
data::PropEmitterSetup emitter_by(const X86Machine& machine, std::uint32_t stack) {
    data::PropEmitterSetup setup;
    setup.scale = std::bit_cast<float>(machine.read_u32(stack + 16));
    if (!(setup.scale > 0.0F)) {
        return setup;
    }
    const auto kind = machine.reg(X86Machine::ECX);
    if (kind > 0xFFFF) {
        throw NotAsExpected{};
    }
    setup.kind = static_cast<std::uint16_t>(kind);
    for (std::uint32_t place = 0; place < setup.textures.size(); ++place) {
        const auto texture = static_cast<std::int32_t>(machine.read_u32(stack + 4 + place * 4));
        if (texture < -1 || texture >= 0xFFFF) {
            throw NotAsExpected{};
        }
        if (texture >= 0) {
            setup.textures[place] = static_cast<std::uint16_t>(texture);
        }
    }
    return setup;
}

std::uint32_t bits(float number) {
    return std::bit_cast<std::uint32_t>(number);
}

bool in_the_image(std::uint32_t address) {
    return address >= nothing_size && (address < scratch || address >= scratch + scratch_size);
}

bool skip(X86Machine& machine, std::uint32_t stack_bytes) {
    machine.set_reg(X86Machine::EAX, 0);
    machine.set_reg(X86Machine::ESP, machine.reg(X86Machine::ESP) + stack_bytes);
    return true;
}

Vec3 read_place(const X86Machine& machine, std::uint32_t address) {
    return {std::bit_cast<float>(machine.read_u32(address)), std::bit_cast<float>(machine.read_u32(address + 4)),
            std::bit_cast<float>(machine.read_u32(address + 8))};
}

void write_place(X86Machine& machine, std::uint32_t address, const Vec3& place) {
    machine.write_u32(address, bits(place.x));
    machine.write_u32(address + 4, bits(place.y));
    machine.write_u32(address + 8, bits(place.z));
}

std::optional<std::string> bone_name_at(const X86Machine& machine, std::uint32_t address) {
    std::string name;
    try {
        for (;; ++address) {
            const auto c = static_cast<char>(machine.read(address, 1).front());
            if (c == '\0') {
                break;
            }
            if (c <= ' ' || c > '~' || name.size() == PropLightTable::max_bone_length) {
                return std::nullopt;
            }
            name.push_back(c);
        }
    } catch (const FormatError&) {
        return std::nullopt;
    }
    return name.empty() ? std::nullopt : std::optional(name);
}

// The callees that a run of the game's code reaches, classified by how a CALL of each
// is handled.
class Callees {
public:
    explicit Callees(const PeImage& image) : image_(image) {}

    enum class Part { Skipped, Run, Sine, Cosine, SquareRoot };

    const X86Flow& flow_of(std::uint32_t target) {
        auto found = flows_.find(target);
        if (found == flows_.end()) {
            found = flows_.emplace(target, x86_follow_routine(image_, target)).first;
        }
        return found->second;
    }

    // Whether the routine, or one it calls, holds an FSQRT instruction.
    bool takes_a_root(std::uint32_t target, int depth = deepest_run_calls) {
        const auto& flow = flow_of(target);
        if (flow.square_root || depth == 0) {
            return flow.square_root;
        }
        const auto targets = flow.call_targets;
        return std::any_of(targets.begin(), targets.end(),
                           [&](std::uint32_t callee) { return takes_a_root(callee, depth - 1); });
    }

    Part part_of(std::uint32_t target) {
        auto found = parts_.find(target);
        if (found == parts_.end()) {
            const auto part = works_something_out(target, deepest_run_calls) ? Part::Run : function_of(target);
            found = parts_.emplace(target, part).first;
        }
        return found->second;
    }

    // Runs what computes something, emulates the C library, and skips the rest.
    bool on_plain_call(X86Machine& machine, std::uint32_t target) {
        const auto part = part_of(target);
        if (part == Part::Run) {
            return false;
        }
        if (part == Part::Skipped || machine.float_depth() == 0) {
            return skip(machine, flow_of(target).stack_release);
        }
        const double number = machine.float_pop();
        machine.float_push(part == Part::Sine     ? std::sin(number)
                           : part == Part::Cosine ? std::cos(number)
                                                  : std::sqrt(number));
        return true;
    }

private:
    // The C library's routine for a function of ST(0), identified by the x87 instruction for it,
    // which the routine or one it calls holds.
    Part function_of(std::uint32_t target) {
        const auto& flow = flow_of(target);
        if (flow.stack_release != 0 || flow.instructions > longest_library_routine) {
            return Part::Skipped;
        }
        bool sine = flow.sine;
        bool cosine = flow.cosine;
        bool square_root = flow.square_root;
        for (const auto callee : flow.call_targets) {
            const auto& inner = flow_of(callee);
            sine = sine || inner.sine;
            cosine = cosine || inner.cosine;
            square_root = square_root || inner.square_root;
        }
        if (sine && !cosine && !square_root) {
            return Part::Sine;
        }
        if (cosine && !sine && !square_root) {
            return Part::Cosine;
        }
        return square_root && !sine && !cosine ? Part::SquareRoot : Part::Skipped;
    }

    bool works_something_out(std::uint32_t target, int depth) {
        const auto& flow = flow_of(target);
        if (!flow.whole || flow.instructions > longest_run_routine) {
            return false;
        }
        const auto targets = flow.call_targets;
        return std::all_of(targets.begin(), targets.end(), [&](std::uint32_t callee) {
            return (depth > 0 && works_something_out(callee, depth - 1)) || function_of(callee) != Part::Skipped;
        });
    }

    const PeImage& image_;
    std::unordered_map<std::uint32_t, X86Flow> flows_;
    std::unordered_map<std::uint32_t, Part> parts_;
};

class PropMaker {
public:
    explicit PropMaker(const PeImage& image) : image_(image) {}

    // Whether `entry` is the routine: one that indexes a table of records by the kind and gives
    // some kind a light.
    bool take(std::uint32_t entry) {
        const auto flow = x86_follow_routine(image_, entry);
        std::map<std::uint32_t, std::size_t> picks;
        for (const auto table : flow.indexed_tables) {
            ++picks[table];
        }
        if (flow.stack_release != maker_stack_bytes || picks.empty()) {
            return false;
        }
        entry_ = entry;
        records_ = std::max_element(picks.begin(), picks.end(), [](const auto& a, const auto& b) {
                       return a.second < b.second;
                   })->first;
        kinds_ = 0;
        for (const auto number : flow.compared_numbers) {
            if (number < max_kinds) {
                kinds_ = std::max(kinds_, number + 1);
            }
        }
        light_routine_.reset();
        for (const auto target : flow.call_targets) {
            if (keeps_a_light(target)) {
                light_routine_ = target;
                break;
            }
        }
        if (!light_routine_) {
            return false;
        }
        paint_routine_.reset();
        for (const auto target : flow.call_targets) {
            if (target != *light_routine_ && paints_on_walls(target)) {
                paint_routine_ = target;
                break;
            }
        }
        light_sites_.clear();
        sites_reached_.clear();
        for (std::size_t i = 0; i < flow.call_targets.size(); ++i) {
            if (flow.call_targets[i] == *light_routine_ || flow.call_targets[i] == paint_routine_) {
                light_sites_.insert(flow.call_sites[i]);
            }
        }
        try {
            Probe with_emitter;
            with_emitter.emitter = 1;
            for (std::uint32_t kind = 0; kind < kinds_; ++kind) {
                if (!run(kind, Probe{}).empty() || !run(kind, with_emitter).empty()) {
                    return true;
                }
            }
        } catch (const FormatError&) {
        } catch (const NotAsExpected&) {
        }
        return false;
    }

    PropLightTable table() {
        if (!paint_routine_) {
            throw FormatError("prop lights: the routine that makes a prop calls none that paints a light on walls");
        }
        PropLightTable table;
        std::optional<std::uint32_t> kind_with_an_emitter;
        for (std::uint32_t kind = 0; kind < kinds_; ++kind) {
            try {
                const auto always = anchors_of(kind, false).lights;
                const auto [with_emitter, emitter] = anchors_of(kind, true);
                if (emitter) {
                    kind_with_an_emitter = kind_with_an_emitter.value_or(kind);
                    if (*emitter != table.emitter_anchor(emitter->kind)) {
                        table.emitter_anchors.push_back(*emitter);
                    }
                }
                const bool starts_alike = with_emitter.size() >= always.size() &&
                                          std::equal(always.begin(), always.end(), with_emitter.begin());
                if (!starts_alike) {
                    throw NotAsExpected{};
                }
                table.lights.insert(table.lights.end(), always.begin(), always.end());
                for (auto light = with_emitter.begin() + static_cast<std::ptrdiff_t>(always.size());
                     light != with_emitter.end(); ++light) {
                    table.lights.push_back(*light);
                    table.lights.back().with_emitter = true;
                }
            } catch (const FormatError& error) {
                throw FormatError("prop lights: the game makes a prop of kind " + std::to_string(kind) +
                                  " in a way the importer cannot follow (" + error.what() + ")");
            } catch (const NotAsExpected&) {
                throw FormatError("prop lights: the game gives a prop of kind " + std::to_string(kind) +
                                  " a light in a way the importer does not know");
            }
        }
        if (kind_with_an_emitter) {
            try {
                table.emitter_setups = emitter_setups(*kind_with_an_emitter);
            } catch (const NotAsExpected&) {
                throw FormatError("prop lights: the game makes an emitter in a way the importer does not know");
            }
        }
        if (sites_reached_ != light_sites_) {
            throw FormatError("prop lights: the game makes a light in a case the importer does not reach");
        }
        if (table.lights.size() > PropLightTable::max_lights ||
            !std::all_of(table.lights.begin(), table.lights.end(), PropLightTable::valid_light)) {
            throw FormatError("prop lights: a light the importer cannot make sense of");
        }
        return table;
    }

    std::uint32_t kinds() const { return kinds_; }

    // The addresses at which the routine stores the kind of the prop it makes in the first slot,
    // whichever the kind.
    std::set<std::uint32_t> notes_of_the_kind() {
        const auto noted = [&](std::uint32_t kind) {
            std::set<std::uint32_t> places;
            run(kind, Probe{}, &places);
            return places;
        };
        if (kinds_ < 2) {
            return {};
        }
        const auto of_one = noted(kinds_ - 1);
        const auto of_another = noted(kinds_ - 2);
        std::set<std::uint32_t> of_both;
        std::set_intersection(of_one.begin(), of_one.end(), of_another.begin(), of_another.end(),
                              std::inserter(of_both, of_both.end()));
        return of_both;
    }

private:
    using Part = Callees::Part;

    const X86Flow& flow_of(std::uint32_t target) { return callees_.flow_of(target); }
    Part part_of(std::uint32_t target) { return callees_.part_of(target); }
    bool on_plain_call(X86Machine& machine, std::uint32_t target) { return callees_.on_plain_call(machine, target); }

    // Whether the routine at `target` converts the three bytes of a colour to floats and stores
    // them with the position and the range it is passed.
    bool keeps_a_light(std::uint32_t target) {
        if (flow_of(target).stack_release != light_stack_bytes) {
            return false;
        }
        constexpr Vec3 place{1234.5F, -77.25F, 9001.0F};
        constexpr float range = 4321.5F;
        constexpr std::uint32_t colour = 0xC86432;
        std::vector<std::uint32_t> stored;
        try {
            X86Machine machine(image_);
            machine.map(0, nothing_size);
            machine.map(scratch, scratch_size);
            write_place(machine, scratch, place);
            machine.watch_stores([&](std::uint32_t, std::uint32_t value) { stored.push_back(value); });
            machine.replace_calls([&](X86Machine& m, std::uint32_t inner) { return on_plain_call(m, inner); });
            machine.set_reg(X86Machine::ECX, scratch);
            machine.set_reg(X86Machine::EDX, colour);
            const auto stack = machine.reg(X86Machine::ESP) - light_stack_bytes;
            machine.set_reg(X86Machine::ESP, stack);
            machine.write_u32(stack, bits(range));
            machine.write_u32(stack + 4, 0);
            machine.write_u32(stack + 8, 0);
            machine.call(target, step_limit);
        } catch (const FormatError&) {
            return false;
        }
        const auto kept = {bits(place.x), bits(place.y), bits(place.z), bits(range),
                           bits(200.0F),  bits(100.0F),  bits(50.0F)};
        return std::all_of(kept.begin(), kept.end(), [&](std::uint32_t value) {
            return std::find(stored.begin(), stored.end(), value) != stored.end();
        });
    }

    // Whether the routine at `target` passes the five numbers it is given on, as an array, to a
    // routine it calls.
    bool paints_on_walls(std::uint32_t target) {
        if (flow_of(target).stack_release != paint_stack_bytes) {
            return false;
        }
        constexpr std::array given{224.5F, 0.75F, 201.25F, 101.5F, 51.125F};
        bool handed_on = false;
        try {
            X86Machine machine(image_);
            machine.map(0, nothing_size);
            machine.map(scratch, scratch_size);
            write_place(machine, scratch, {1234.5F, -77.25F, 9001.0F});
            machine.replace_calls([&](X86Machine& m, std::uint32_t inner) {
                const auto numbers = m.reg(X86Machine::ECX);
                try {
                    bool same = true;
                    for (std::size_t i = 0; i < given.size(); ++i) {
                        same = same && m.read_u32(numbers + static_cast<std::uint32_t>(i) * 4) == bits(given[i]);
                    }
                    handed_on = handed_on || same;
                } catch (const FormatError&) {
                }
                return skip(m, flow_of(inner).stack_release);
            });
            machine.set_reg(X86Machine::ECX, scratch);
            const auto stack = machine.reg(X86Machine::ESP) - paint_stack_bytes;
            machine.set_reg(X86Machine::ESP, stack);
            for (std::size_t i = 0; i < given.size(); ++i) {
                machine.write_u32(stack + static_cast<std::uint32_t>(i) * 4, bits(given[i]));
            }
            machine.call(target, step_limit);
        } catch (const FormatError&) {
            return false;
        }
        return handed_on;
    }

    // The colour that three floats of red, green and blue make, each an integer up to 255.
    static std::uint32_t colour_of(const X86Machine& machine, std::uint32_t address) {
        std::uint32_t colour = 0;
        for (std::uint32_t channel = 0; channel < 3; ++channel) {
            const auto number = std::bit_cast<float>(machine.read_u32(address + channel * 4));
            if (!(number >= 0.0F && number <= 255.0F) || number != std::floor(number)) {
                throw NotAsExpected{};
            }
            colour = colour << 8 | static_cast<std::uint32_t>(number);
        }
        return colour;
    }

    std::vector<Made> run(std::uint32_t kind, const Probe& probe, std::set<std::uint32_t>* notes = nullptr) {
        X86Machine machine(image_);
        const auto stack_top = machine.reg(X86Machine::ESP);
        machine.map(0, nothing_size);
        machine.map(scratch, scratch_size);
        if (notes != nullptr) {
            machine.watch_stores([=](std::uint32_t address, std::uint32_t value) {
                if (value == kind && in_the_image(address)) {
                    notes->insert(address);
                }
            });
        }
        machine.write_u32(records_ + kind * 4, record);
        machine.write_u32(record + flags_offset, has_its_own_size);
        machine.write_u32(record + radius_offset, bits(probe.radius));
        machine.write_u32(record + height_offset, bits(probe.height));
        machine.write_u32(record + emitter_offset, probe.emitter);
        write_place(machine, place_argument, probe.place);
        write_place(machine, angles_argument, {0.0F, probe.angle, 0.0F});

        std::vector<Made> made;
        std::string bone;
        machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
            const auto stack = m.reg(X86Machine::ESP);
            const auto on_the_stack = [&](std::uint32_t address) { return address >= stack && address < stack_top; };
            if (target == *light_routine_) {
                if (m.read_u32(stack + 8) != 0) {
                    throw NotAsExpected{};
                }
                sites_reached_.insert(m.instruction());
                made.push_back({read_place(m, m.reg(X86Machine::ECX)), m.reg(X86Machine::EDX),
                                std::bit_cast<float>(m.read_u32(stack)), bone});
                return skip(m, light_stack_bytes);
            }
            if (target == paint_routine_) {
                if (m.read_u32(stack + 4) != 0) {
                    throw NotAsExpected{};
                }
                sites_reached_.insert(m.instruction());
                made.push_back({read_place(m, m.reg(X86Machine::ECX)), colour_of(m, stack + 8),
                                std::bit_cast<float>(m.read_u32(stack)) * world_units_per_level_unit, bone, true});
                return skip(m, paint_stack_bytes);
            }
            if (probe.emitter != 0 && part_of(target) == Part::Skipped &&
                flow_of(target).stack_release == emitter_stack_bytes && on_the_stack(m.reg(X86Machine::EDX)) &&
                on_the_stack(m.read_u32(stack)) && m.read_u32(stack + 20) == 1) {
                made.push_back({read_place(m, m.reg(X86Machine::EDX)), 0, 0.0F, bone, false, emitter_by(m, stack)});
                return skip(m, emitter_stack_bytes);
            }
            if (part_of(target) == Part::Skipped && flow_of(target).stack_release == bone_stack_bytes &&
                on_the_stack(m.read_u32(stack)) && on_the_stack(m.read_u32(stack + 4))) {
                if (const auto name = bone_name_at(m, m.reg(X86Machine::EDX))) {
                    if (!bone.empty() && bone != *name) {
                        throw NotAsExpected{};
                    }
                    bone = *name;
                    write_place(m, m.read_u32(stack), probe.bone);
                    skip(m, bone_stack_bytes);
                    m.set_reg(X86Machine::EAX, 1);
                    return true;
                }
            }
            return on_plain_call(m, target);
        });
        machine.set_reg(X86Machine::ECX, 0);
        machine.set_reg(X86Machine::EDX, kind);
        const auto stack = stack_top - maker_stack_bytes;
        machine.set_reg(X86Machine::ESP, stack);
        machine.write_u32(stack, place_argument);
        machine.write_u32(stack + 4, angles_argument);
        machine.write_u32(stack + 8, 0);
        machine.call(entry_, step_limit);
        return made;
    }

    struct Anchors {
        std::vector<PropLight> lights;
        std::optional<data::PropAnchor> emitter;
    };

    // The lights of a kind and where its emitter is, each with how its position follows the
    // routine's arguments: found by changing one argument at a time.
    Anchors anchors_of(std::uint32_t kind, bool emitter) {
        Probe still;
        still.emitter = emitter ? 1 : 0;
        const auto at_rest = run(kind, still);
        if (at_rest.empty()) {
            return {};
        }
        const auto changed = [&](auto change) {
            Probe probe = still;
            change(probe);
            const auto made = run(kind, probe);
            if (made.size() != at_rest.size()) {
                throw NotAsExpected{};
            }
            for (std::size_t i = 0; i < made.size(); ++i) {
                if (made[i].colour != at_rest[i].colour || made[i].range != at_rest[i].range ||
                    made[i].bone != at_rest[i].bone || made[i].on_walls != at_rest[i].on_walls ||
                    made[i].emitter != at_rest[i].emitter) {
                    throw NotAsExpected{};
                }
            }
            return made;
        };
        const std::array along{Vec3{step, 0, 0}, Vec3{0, step, 0}, Vec3{0, 0, step}};
        std::array<std::vector<Made>, 3> prop_moved;
        std::array<std::vector<Made>, 3> bone_moved;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            prop_moved[axis] = changed([&](Probe& probe) { probe.place = along[axis]; });
            bone_moved[axis] = changed([&](Probe& probe) { probe.bone = along[axis]; });
        }
        const auto taller = changed([](Probe& probe) { probe.height = step; });
        const auto wider = changed([](Probe& probe) { probe.radius = step; });
        const auto quarter = changed([](Probe& probe) { probe.angle = quarter_turn; });
        const auto half = changed([](Probe& probe) { probe.angle = 2 * quarter_turn; });

        Anchors anchors;
        for (std::size_t i = 0; i < at_rest.size(); ++i) {
            const Vec3 rest = at_rest[i].place;
            const auto per_step = [&](const Made& made) {
                return Vec3{(made.place.x - rest.x) / step, (made.place.y - rest.y) / step,
                            (made.place.z - rest.z) / step};
            };
            // The same share of a position along each axis, and no cross terms.
            const auto share = [&](const std::array<std::vector<Made>, 3>& moved) {
                const std::array rows{per_step(moved[0][i]), per_step(moved[1][i]), per_step(moved[2][i])};
                const float taken = rows[0].x;
                const bool even = near(rows[0], {taken, 0, 0}) && near(rows[1], {0, taken, 0}) &&
                                  near(rows[2], {0, 0, taken});
                if (!even) {
                    throw NotAsExpected{};
                }
                return rounded(taken);
            };
            PropLight light;
            light.kind = static_cast<std::uint16_t>(kind);
            light.of_prop = share(prop_moved);
            light.of_bone = share(bone_moved);
            if (light.of_bone != 0.0F) {
                if (at_rest[i].bone.empty()) {
                    throw NotAsExpected{};
                }
                light.bone = at_rest[i].bone;
            }
            const Vec3 by_height = per_step(taller[i]);
            if (!near(by_height, {0, by_height.y, 0}) || !near(per_step(wider[i]), {})) {
                throw NotAsExpected{};
            }
            light.rise_by_height = rounded(by_height.y);

            // A 90-degree rotation takes what is ahead to the side and what is aside to the back.
            const Vec3 turned = quarter[i].place;
            const float aside = ((rest.x - turned.x) + (rest.z - turned.z)) / 2.0F;
            const float ahead = ((rest.z - turned.z) - (rest.x - turned.x)) / 2.0F;
            const Vec3 expected_half{rest.x - 2.0F * aside, rest.y, rest.z - 2.0F * ahead};
            if (turned.y != rest.y || !near(scaled(half[i].place, 1.0F / step), scaled(expected_half, 1.0F / step))) {
                throw NotAsExpected{};
            }
            light.aside = rounded(aside);
            light.ahead = rounded(ahead);
            light.offset = {rounded(rest.x - aside), rounded(rest.y), rounded(rest.z - ahead)};
            if (at_rest[i].emitter) {
                if (anchors.emitter) {
                    throw NotAsExpected{};
                }
                anchors.emitter = static_cast<const data::PropAnchor&>(light);
                continue;
            }
            light.colour = {static_cast<std::uint8_t>(at_rest[i].colour >> 16),
                            static_cast<std::uint8_t>(at_rest[i].colour >> 8),
                            static_cast<std::uint8_t>(at_rest[i].colour)};
            if (at_rest[i].colour > 0xFFFFFF) {
                throw NotAsExpected{};
            }
            light.range = at_rest[i].range;
            light.on_walls = at_rest[i].on_walls;
            anchors.lights.push_back(light);
        }
        return anchors;
    }

    // The emitters that the records name by the numbers from 1, as the routine makes them for a
    // prop of `kind`.
    std::vector<data::PropEmitterSetup> emitter_setups(std::uint32_t kind) {
        std::vector<data::PropEmitterSetup> setups;
        Probe probe;
        for (probe.emitter = 1; probe.emitter <= PropLightTable::max_emitter_setups; ++probe.emitter) {
            const auto made = run(kind, probe);
            if (made.empty() || !made.back().emitter || !(made.back().emitter->scale > 0.0F)) {
                break;
            }
            setups.push_back(*made.back().emitter);
        }
        return setups;
    }

    static Vec3 scaled(const Vec3& vector, float factor) {
        return {vector.x * factor, vector.y * factor, vector.z * factor};
    }

    static bool near(const Vec3& a, const Vec3& b) {
        constexpr float slack = 1.0e-3F;
        return std::abs(a.x - b.x) <= slack && std::abs(a.y - b.y) <= slack && std::abs(a.z - b.z) <= slack;
    }

    static float rounded(float number) {
        // Adding 0 turns a negative zero positive.
        return std::round(number / finest) * finest + 0.0F;
    }

    const PeImage& image_;
    std::uint32_t entry_ = 0;
    std::uint32_t records_ = 0;
    std::uint32_t kinds_ = 0;
    std::optional<std::uint32_t> light_routine_;
    std::optional<std::uint32_t> paint_routine_;
    // The call sites of the routine that pass a light on, and those of them that a run reached.
    std::set<std::uint32_t> light_sites_;
    std::set<std::uint32_t> sites_reached_;
    Callees callees_{image_};
};

// The routine that sets, before the game draws a prop, the prop's light factors.
class FactorSetter {
public:
    FactorSetter(const PeImage& image, std::uint32_t kinds) : image_(image), kinds_(kinds) {}

    // Whether `entry` is the routine: one that reads the kind of a prop from `kinds_by_slot` and,
    // for some kind, copies three consecutive fields of the prop to three consecutive addresses.
    bool take(std::uint32_t entry, std::uint32_t kinds_by_slot) {
        try {
            const auto& flow = flow_of(entry);
            const auto& tables = flow.indexed_tables;
            if (flow.stack_release != 0 || std::find(tables.begin(), tables.end(), kinds_by_slot) == tables.end()) {
                return false;
            }
            entry_ = entry;
            kinds_by_slot_ = kinds_by_slot;
            for (std::uint32_t kind = 0; kind < kinds_; ++kind) {
                if (const auto copied = own_numbers(run(kind, std::nullopt))) {
                    factors_ = copied->to;
                    first_field_ = copied->field;
                    return true;
                }
            }
        } catch (const FormatError&) {
        } catch (const NotAsExpected&) {
        }
        return false;
    }

    void fill(PropLightTable& table) {
        // The game has the three numbers hold the usual factors whenever it has not just set them
        // for a prop, from the start on.
        const X86Machine untouched(image_);
        const auto number = [&](std::uint32_t factor) {
            return std::bit_cast<float>(untouched.read_u32(factors_ + factor * 4));
        };
        table.usual = {number(0), number(1), number(2)};
        if (!PropLightTable::valid_factors(table.usual)) {
            throw FormatError("prop lights: light factors the importer cannot make sense of");
        }
        const auto indoors = kinds_lit(std::nullopt);
        table.lit_by_their_models = indoors.by_their_models;
        table.without_specular = indoors.without_specular;

        // Where there is terrain the routine takes another branch, on a global of the game's that
        // is initially 0.
        std::optional<KindsLit> outdoors;
        std::set<std::uint32_t> tried;
        for (const auto global : flow_of(entry_).consulted_globals) {
            if (!tried.insert(global).second) {
                continue;
            }
            std::optional<KindsLit> other;
            try {
                if (untouched.read_u32(global) == 0) {
                    other = kinds_lit(global);
                }
            } catch (const FormatError&) {
            }
            if (!other || other->by_their_models.empty() || *other == indoors) {
                continue;
            }
            if (outdoors && *outdoors != *other) {
                throw FormatError("prop lights: the game lights a prop in more ways than the importer knows");
            }
            outdoors = std::move(other);
        }
        if (!outdoors) {
            throw FormatError("prop lights: no way found by which the game lights a prop where there is terrain");
        }
        table.outdoors_lit_by_their_models = outdoors->by_their_models;
        table.outdoors_without_highlight = outdoors->without_specular;
    }

private:
    struct Store {
        std::uint32_t address = 0;
        std::uint32_t value = 0;

        bool operator==(const Store&) const = default;
    };

    struct Copied {
        std::uint32_t to = 0;
        std::uint32_t field = 0;
    };

    struct KindsLit {
        std::vector<std::uint16_t> by_their_models;
        std::vector<std::uint16_t> without_specular;

        bool operator==(const KindsLit&) const = default;
    };

    // Every field of the object passes for the one that marks it as a prop in the slot, and
    // encodes its own field index.
    static constexpr std::uint32_t field_mark(std::uint32_t field) { return is_a_prop | field << 16 | slot; }

    // The address a run copied three consecutive fields of the object to, in order, and which.
    static std::optional<Copied> own_numbers(const std::vector<Store>& stores) {
        std::vector<Copied> copies;
        for (const auto& store : stores) {
            const auto field = (store.value >> 16) % thing_fields;
            if (store.value == field_mark(field)) {
                copies.push_back({store.address, field});
            }
        }
        if (copies.empty()) {
            return std::nullopt;
        }
        const bool in_a_row = copies.size() == 3 && copies[1].to == copies[0].to + 4 &&
                              copies[2].to == copies[0].to + 8 && copies[1].field == copies[0].field + 1 &&
                              copies[2].field == copies[0].field + 2;
        if (!in_a_row) {
            throw NotAsExpected{};
        }
        return copies.front();
    }

    const X86Flow& flow_of(std::uint32_t target) { return callees_.flow_of(target); }

    // Which kinds take the light on them in a way of their own, with one global of the game's
    // set to 1 or with none.
    KindsLit kinds_lit(std::optional<std::uint32_t> raised) {
        KindsLit lit;
        std::optional<std::vector<Store>> elsewhere;
        for (std::uint32_t kind = 0; kind < kinds_; ++kind) {
            try {
                const auto stores = run(kind, raised);
                std::vector<Store> on_the_factors;
                std::vector<Store> others;
                for (const auto& store : stores) {
                    const bool factor = store.address >= factors_ && store.address < factors_ + 12;
                    (factor ? on_the_factors : others).push_back(store);
                }
                if (!elsewhere) {
                    elsewhere = others;
                }
                if (others != *elsewhere) {
                    throw NotAsExpected{};
                }
                if (const auto copied = own_numbers(stores)) {
                    if (copied->to != factors_ || copied->field != first_field_ || on_the_factors.size() != 3) {
                        throw NotAsExpected{};
                    }
                    lit.by_their_models.push_back(static_cast<std::uint16_t>(kind));
                } else if (on_the_factors == std::vector{Store{factors_ + 4, 0}}) {
                    lit.without_specular.push_back(static_cast<std::uint16_t>(kind));
                } else if (!on_the_factors.empty()) {
                    throw NotAsExpected{};
                }
            } catch (const FormatError& error) {
                throw FormatError("prop lights: the game lights a prop of kind " + std::to_string(kind) +
                                  " in a way the importer cannot follow (" + error.what() + ")");
            } catch (const NotAsExpected&) {
                throw FormatError("prop lights: the game lights a prop of kind " + std::to_string(kind) +
                                  " in a way the importer does not know");
            }
        }
        return lit;
    }

    // A routine that computes a length is run, as what follows branches on its result; any other
    // that could be run is skipped with the rest.
    bool on_call(X86Machine& machine, std::uint32_t target) {
        if (callees_.part_of(target) == Callees::Part::Run && !callees_.takes_a_root(target)) {
            return skip(machine, flow_of(target).stack_release);
        }
        return callees_.on_plain_call(machine, target);
    }

    // What the routine stores for a prop of a kind.
    std::vector<Store> run(std::uint32_t kind, std::optional<std::uint32_t> raised) {
        X86Machine machine(image_);
        machine.map(0, nothing_size);
        machine.map(thing, scratch_size);
        for (std::uint32_t field = 0; field < thing_fields; ++field) {
            machine.write_u32(thing + field * 4, field_mark(field));
        }
        machine.write_u32(kinds_by_slot_ + slot * 4, kind);
        if (raised) {
            machine.write_u32(*raised, 1);
        }
        std::vector<Store> stores;
        machine.watch_stores([&](std::uint32_t address, std::uint32_t value) {
            if (in_the_image(address)) {
                stores.push_back({address, value});
            }
        });
        machine.replace_calls([&](X86Machine& m, std::uint32_t target) { return on_call(m, target); });
        machine.set_reg(X86Machine::ECX, thing);
        machine.call(entry_, step_limit);
        return stores;
    }

    const PeImage& image_;
    std::uint32_t kinds_ = 0;
    std::uint32_t entry_ = 0;
    std::uint32_t kinds_by_slot_ = 0;
    // The address of the first of the three light factors, and the index of the object's field
    // it is set from for a prop that is lit by its model.
    std::uint32_t factors_ = 0;
    std::uint32_t first_field_ = 0;
    Callees callees_{image_};
};

void add_factors(const PeImage& image, PropMaker& maker, PropLightTable& table) {
    FactorSetter setter(image, maker.kinds());
    std::set<std::uint32_t> tried;
    for (const auto kinds_by_slot : maker.notes_of_the_kind()) {
        for (const auto& section : image.sections()) {
            if (!section.executable) {
                continue;
            }
            for (const auto mention : mentions_of(image, section, kinds_by_slot)) {
                for (const auto entry : call_targets_up_to(image, section, mention)) {
                    if (mention - entry > farthest_kind_from_entry) {
                        break;
                    }
                    if (tried.insert(entry).second && setter.take(entry, kinds_by_slot)) {
                        setter.fill(table);
                        return;
                    }
                }
            }
        }
    }
    throw FormatError("prop lights: no routine in the executable lights a prop of some kind by its model");
}

} // namespace

PropLightTable extract_prop_lights(const PeImage& image) {
    PropMaker maker(image);
    for (const auto message : find_text(image, failure_message)) {
        for (const auto& section : image.sections()) {
            if (!section.executable) {
                continue;
            }
            for (const auto push : pushes_of(image, section, message)) {
                for (const auto entry : call_targets_up_to(image, section, push)) {
                    if (push - entry > farthest_message_from_entry) {
                        break;
                    }
                    if (maker.take(entry)) {
                        auto table = maker.table();
                        add_factors(image, maker, table);
                        return table;
                    }
                }
            }
        }
    }
    throw FormatError("prop lights: no routine in the executable makes a prop and gives it a light");
}

} // namespace odl::importer
