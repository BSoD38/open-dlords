#include "engine/importer/body_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <bit>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace odl::importer {

using data::BodyType;
using data::BodyTable;
using data::Model;
using data::ModelTable;
using formats::FormatError;

namespace {

// The message both routines log when a slot exceeds the game's model capacity.
constexpr std::string_view out_of_room_message = "DAKGRANNY_MAX_MODELINFO EXCEEDED";
constexpr std::uint32_t farthest_message_from_entry = 0x40;
constexpr std::uint64_t step_limit = 1'000'000;
constexpr std::uint32_t animation_numbers = 0x100;
// Both routines take a slot and a body type in registers and two more arguments on the stack.
constexpr std::uint32_t stack_bytes = 8;
constexpr std::uint32_t slot = 0x200;
// The offset of the scale in a slot's record, the same in both releases. The file name is
// at its start.
constexpr std::uint32_t scale_offset = 0x4200;
// The game sets up every number without a body type as body type 0.
constexpr std::size_t copies_of_body_type_0_that_end_the_table = 64;

using Animations = std::map<std::uint8_t, std::string>;

struct NotAsExpected {};

std::vector<Model::Animation> in_order(const Animations& animations) {
    std::vector<Model::Animation> list;
    for (const auto& [number, file] : animations) {
        list.push_back({number, file});
    }
    return list;
}

// Runs the game's routines for an empty slot and records what they pass to their callees: each animation's
// file to one, the sprite kind of the leaves to another.
class Routines {
public:
    struct SetUp {
        bool finished = false;
        BodyType body_type;
    };

    explicit Routines(const PeImage& image) : image_(image) {}

    // Returns whether `entry` sets up a body type's model. If it does, later `set_up` calls run it.
    bool take_set_up(std::uint32_t entry) {
        set_up_ = entry;
        file_routine_.reset();
        const auto first = set_up(0);
        return first.finished && !first.body_type.model.file.empty() && !first.body_type.model.animations.empty();
    }

    // Returns whether `entry` gives a body type the animations of a style when told to add them, and none when
    // told to remove them.
    bool take_style_routine(std::uint32_t entry) {
        if (entry == set_up_) {
            return false;
        }
        style_routine_ = entry;
        bool gives = false;
        for (std::uint32_t style = 0; style < BodyTable::style_count; ++style) {
            const auto given = run_style_routine(0, style, true);
            const auto taken = run_style_routine(0, style, false);
            if (!given || !taken || !taken->empty()) {
                style_routine_.reset();
                return false;
            }
            gives = gives || !given->empty();
        }
        if (!gives) {
            style_routine_.reset();
        }
        return gives;
    }

    SetUp set_up(std::uint32_t body_type) {
        SetUp result;
        Animations animations;
        std::optional<std::uint32_t> record;
        try {
            X86Machine machine(image_);
            machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
                const auto stack = m.reg(X86Machine::ESP);
                const auto release = stack_releases_.of(target);
                const bool for_the_slot = m.reg(X86Machine::ECX) == slot;
                const auto done = [&] {
                    m.set_reg(X86Machine::ESP, stack + release);
                    return true;
                };
                if (style_routine_ && target == *style_routine_) {
                    if (m.read_u32(stack + 4) != 0) {
                        const auto style = m.read_u32(stack);
                        if (style >= BodyTable::style_count) {
                            throw NotAsExpected{};
                        }
                        result.body_type.style = static_cast<std::uint8_t>(style);
                    }
                    return done();
                }
                if (keeps_a_file(m, target, release, for_the_slot)) {
                    const auto name = m.text(m.read_u32(stack), ModelTable::max_file_length);
                    const auto number = m.reg(X86Machine::EDX);
                    if (!name || number >= animation_numbers || (record && *record != m.reg(X86Machine::ECX))) {
                        throw NotAsExpected{};
                    }
                    record = m.reg(X86Machine::ECX);
                    animations[static_cast<std::uint8_t>(number)] = *name;
                    return done();
                }
                if (for_the_slot && release == 4) {
                    // Once the files are named, the routine goes on to create the object, so stop here.
                    m.stop();
                    return true;
                }
                if (for_the_slot && release == 8 && !calls_the_style_routine(target)) {
                    // The leaf routine takes a sprite kind, a second one or 0, and a scale.
                    const auto kind = m.reg(X86Machine::EDX);
                    const auto second = m.read_u32(stack);
                    if (kind == 0 || kind > 0xFFFF || second > 0xFFFF) {
                        throw NotAsExpected{};
                    }
                    result.body_type.model.leaves = static_cast<std::uint16_t>(kind);
                    if (second != 0) {
                        result.body_type.model.second_leaves = static_cast<std::uint16_t>(second);
                    }
                    return done();
                }
                return false;
            });
            run(machine, set_up_, body_type, 0, 0);
            const auto file = record ? machine.text(*record, ModelTable::max_file_length) : std::string();
            if (!file) {
                return {};
            }
            if (file->empty()) {
                // A number with no model file is not a body type, even if other things are set for it.
                result.body_type = {};
            } else {
                result.body_type.model.file = *file;
                result.body_type.model.scale = std::bit_cast<float>(machine.read_u32(*record + scale_offset));
                result.body_type.model.animations = in_order(animations);
            }
        } catch (const FormatError&) {
            return {};
        } catch (const NotAsExpected&) {
            return {};
        }
        result.finished = true;
        return result;
    }

    std::vector<Model::Animation> style(std::uint32_t body_type, std::uint32_t style_number) {
        const auto animations = run_style_routine(body_type, style_number, true);
        if (!animations) {
            throw FormatError("bodies: a style the importer cannot make sense of");
        }
        return in_order(*animations);
    }

private:
    static void run(X86Machine& machine, std::uint32_t entry, std::uint32_t body_type, std::uint32_t first,
                    std::uint32_t second) {
        machine.set_reg(X86Machine::ECX, slot);
        machine.set_reg(X86Machine::EDX, body_type);
        const auto stack = machine.reg(X86Machine::ESP) - stack_bytes;
        machine.set_reg(X86Machine::ESP, stack);
        machine.write_u32(stack, first);
        machine.write_u32(stack + 4, second);
        machine.call(entry, step_limit);
    }

    std::optional<Animations> run_style_routine(std::uint32_t body_type, std::uint32_t style_number, bool give) {
        Animations animations;
        try {
            X86Machine machine(image_);
            machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
                if (target != *file_routine_) {
                    return false;
                }
                const auto stack = m.reg(X86Machine::ESP);
                const auto name = m.text(m.read_u32(stack), ModelTable::max_file_length);
                const auto number = m.reg(X86Machine::EDX);
                if (!name || number >= animation_numbers) {
                    throw NotAsExpected{};
                }
                animations[static_cast<std::uint8_t>(number)] = *name;
                m.set_reg(X86Machine::ESP, stack + 4);
                return true;
            });
            run(machine, *style_routine_, body_type, style_number, give ? 1 : 0);
        } catch (const FormatError&) {
            return std::nullopt;
        } catch (const NotAsExpected&) {
            return std::nullopt;
        }
        return animations;
    }

    // The file routine takes the slot's record, an animation number and a file name. It is the first
    // routine that the setup passes a file name to in this way.
    bool keeps_a_file(const X86Machine& m, std::uint32_t target, std::uint32_t release, bool for_the_slot) {
        if (file_routine_) {
            return target == *file_routine_;
        }
        if (release != 4 || for_the_slot || m.reg(X86Machine::EDX) >= animation_numbers) {
            return false;
        }
        const auto name = m.text(m.read_u32(m.reg(X86Machine::ESP)), ModelTable::max_file_length);
        if (!name || !ModelTable::valid_file(*name)) {
            return false;
        }
        file_routine_ = target;
        return true;
    }

    bool calls_the_style_routine(std::uint32_t target) {
        if (!style_routine_) {
            return false;
        }
        auto found = callers_of_the_style_routine_.find(target);
        if (found == callers_of_the_style_routine_.end()) {
            const auto targets = x86_read_routine(image_, target).call_targets;
            const bool calls = std::find(targets.begin(), targets.end(), *style_routine_) != targets.end();
            found = callers_of_the_style_routine_.emplace(target, calls).first;
        }
        return found->second;
    }

    const PeImage& image_;
    std::uint32_t set_up_ = 0;
    std::optional<std::uint32_t> file_routine_;
    std::optional<std::uint32_t> style_routine_;
    StackReleases stack_releases_{image_};
    std::unordered_map<std::uint32_t, bool> callers_of_the_style_routine_;
};

std::vector<Mention> routines_that_complain(const PeImage& image) {
    return routines_mentioning(image, find_text(image, out_of_room_message), farthest_message_from_entry);
}

std::vector<BodyType> body_types_set_up_by(Routines& routines) {
    std::vector<BodyType> body_types;
    std::size_t copies_of_body_type_0 = 0;
    for (std::uint32_t number = 0; copies_of_body_type_0 < copies_of_body_type_0_that_end_the_table; ++number) {
        const auto set_up = routines.set_up(number);
        if (!set_up.finished || !ModelTable::valid_model(set_up.body_type.model)) {
            throw FormatError("bodies: a body type the importer cannot make sense of");
        }
        if (body_types.size() == BodyTable::max_body_types) {
            throw FormatError("bodies: more body types than the importer takes");
        }
        body_types.push_back(set_up.body_type);
        copies_of_body_type_0 = number > 0 && body_types.back() == body_types.front() ? copies_of_body_type_0 + 1 : 0;
    }
    body_types.resize(body_types.size() - copies_of_body_type_0);
    return body_types;
}

void read_styles(Routines& routines, BodyTable& table) {
    for (std::uint32_t number = 0; number < table.body_types.size(); ++number) {
        BodyTable::StyleSet set;
        for (std::uint32_t style = 0; style < BodyTable::style_count; ++style) {
            set[style] = routines.style(number, style);
        }
        auto known = std::find(table.style_sets.begin(), table.style_sets.end(), set);
        if (known == table.style_sets.end()) {
            if (table.style_sets.size() == BodyTable::max_style_sets) {
                throw FormatError("bodies: more sets of styles than the importer takes");
            }
            known = table.style_sets.insert(table.style_sets.end(), std::move(set));
        }
        table.body_types[number].style_set = static_cast<std::uint8_t>(known - table.style_sets.begin());
    }
}

// Leaves `routines` with the routine that sets up a body type's model, and returns its entry address.
std::uint32_t take_set_up(Routines& routines, const std::vector<Mention>& candidates) {
    const auto set_up = std::find_if(candidates.begin(), candidates.end(),
                                     [&](const Mention& mention) { return routines.take_set_up(mention.entry); });
    if (set_up == candidates.end()) {
        throw FormatError("bodies: no routine in the executable sets up a body type's model");
    }
    return set_up->entry;
}

} // namespace

std::uint32_t body_set_up_routine(const PeImage& image) {
    Routines routines(image);
    return take_set_up(routines, routines_that_complain(image));
}

BodyTable extract_bodies(const PeImage& image) {
    const auto candidates = routines_that_complain(image);
    Routines routines(image);
    take_set_up(routines, candidates);
    if (std::none_of(candidates.begin(), candidates.end(),
                     [&](const Mention& mention) { return routines.take_style_routine(mention.entry); })) {
        throw FormatError("bodies: no routine in the executable gives a body type the animations of a style");
    }
    BodyTable table;
    table.body_types = body_types_set_up_by(routines);
    read_styles(routines, table);
    return table;
}

} // namespace odl::importer
