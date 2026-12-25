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

using data::Body;
using data::BodyTable;
using data::Model;
using data::ModelTable;
using formats::FormatError;

namespace {

// What both routines say when a slot is past the room the game has for models.
constexpr std::string_view out_of_room_message = "DAKGRANNY_MAX_MODELINFO EXCEEDED";
constexpr std::uint32_t farthest_message_from_entry = 0x40;
constexpr std::uint64_t step_limit = 1'000'000;
constexpr std::uint32_t animation_numbers = 0x100;
// Both routines take a slot and a body in registers and two more arguments on the stack.
constexpr std::uint32_t stack_bytes = 8;
constexpr std::uint32_t slot = 0x200;
// Where a slot's record holds the scale, the same in both releases. The file name is at
// its start.
constexpr std::uint32_t scale_offset = 0x4200;
// The game sets up every number it has no body for as body 0.
constexpr std::size_t bodies_like_body_0_that_end_the_table = 64;

using Animations = std::map<std::uint8_t, std::string>;

struct NotAsExpected {};

std::optional<std::string> text_at(const X86Machine& machine, std::uint32_t address) {
    std::string text;
    try {
        for (;; ++address) {
            const auto c = static_cast<char>(machine.read(address, 1).front());
            if (c == '\0') {
                return text;
            }
            if (text.size() == ModelTable::max_file_length) {
                return std::nullopt;
            }
            text.push_back(c);
        }
    } catch (const FormatError&) {
        return std::nullopt;
    }
}

std::vector<Model::Animation> in_order(const Animations& animations) {
    std::vector<Model::Animation> list;
    for (const auto& [number, file] : animations) {
        list.push_back({number, file});
    }
    return list;
}

// Runs the game's routines for a slot that holds nothing yet and notes what they hand to
// the routines they call: each animation's file to one, the sprite kind of the leaves to
// another.
class Routines {
public:
    struct SetUp {
        bool finished = false;
        Body body;
    };

    explicit Routines(const PeImage& image) : image_(image) {}

    // Whether `entry` sets up a body's model. A routine that does is the one that every
    // later call runs.
    bool take_set_up(std::uint32_t entry) {
        set_up_ = entry;
        file_routine_.reset();
        const auto first = set_up(0);
        return first.finished && !first.body.model.file.empty() && !first.body.model.animations.empty();
    }

    // Whether `entry` gives a body the animations of a style when told to, and none when
    // told to take them away.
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

    SetUp set_up(std::uint32_t body_number) {
        SetUp result;
        Animations animations;
        std::optional<std::uint32_t> record;
        try {
            X86Machine machine(image_);
            machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
                const auto stack = m.reg(X86Machine::ESP);
                const auto release = stack_release_of(target);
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
                        result.body.style = static_cast<std::uint8_t>(style);
                    }
                    return done();
                }
                if (keeps_a_file(m, target, release, for_the_slot)) {
                    const auto name = text_at(m, m.read_u32(stack));
                    const auto number = m.reg(X86Machine::EDX);
                    if (!name || number >= animation_numbers || (record && *record != m.reg(X86Machine::ECX))) {
                        throw NotAsExpected{};
                    }
                    record = m.reg(X86Machine::ECX);
                    animations[static_cast<std::uint8_t>(number)] = *name;
                    return done();
                }
                if (for_the_slot && release == 4) {
                    // With the files named, the routine goes on to make the object.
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
                    result.body.model.leaves = static_cast<std::uint16_t>(kind);
                    if (second != 0) {
                        result.body.model.second_leaves = static_cast<std::uint16_t>(second);
                    }
                    return done();
                }
                return false;
            });
            run(machine, set_up_, body_number, 0, 0);
            const auto file = record ? text_at(machine, *record) : std::string();
            if (!file) {
                return {};
            }
            if (file->empty()) {
                // A number the game names no model for is no body, whatever else it gets.
                result.body = {};
            } else {
                result.body.model.file = *file;
                result.body.model.scale = std::bit_cast<float>(machine.read_u32(*record + scale_offset));
                result.body.model.animations = in_order(animations);
            }
        } catch (const FormatError&) {
            return {};
        } catch (const NotAsExpected&) {
            return {};
        }
        result.finished = true;
        return result;
    }

    std::vector<Model::Animation> style(std::uint32_t body_number, std::uint32_t style_number) {
        const auto animations = run_style_routine(body_number, style_number, true);
        if (!animations) {
            throw FormatError("bodies: a style the importer cannot make sense of");
        }
        return in_order(*animations);
    }

private:
    static void run(X86Machine& machine, std::uint32_t entry, std::uint32_t body_number, std::uint32_t first,
                    std::uint32_t second) {
        machine.set_reg(X86Machine::ECX, slot);
        machine.set_reg(X86Machine::EDX, body_number);
        const auto stack = machine.reg(X86Machine::ESP) - stack_bytes;
        machine.set_reg(X86Machine::ESP, stack);
        machine.write_u32(stack, first);
        machine.write_u32(stack + 4, second);
        machine.call(entry, step_limit);
    }

    std::optional<Animations> run_style_routine(std::uint32_t body_number, std::uint32_t style_number, bool give) {
        Animations animations;
        try {
            X86Machine machine(image_);
            machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
                if (target != *file_routine_) {
                    return false;
                }
                const auto stack = m.reg(X86Machine::ESP);
                const auto name = text_at(m, m.read_u32(stack));
                const auto number = m.reg(X86Machine::EDX);
                if (!name || number >= animation_numbers) {
                    throw NotAsExpected{};
                }
                animations[static_cast<std::uint8_t>(number)] = *name;
                m.set_reg(X86Machine::ESP, stack + 4);
                return true;
            });
            run(machine, *style_routine_, body_number, style_number, give ? 1 : 0);
        } catch (const FormatError&) {
            return std::nullopt;
        } catch (const NotAsExpected&) {
            return std::nullopt;
        }
        return animations;
    }

    // The file routine takes the slot's record, an animation's number and its file name.
    // It is the first routine the set-up hands a file name to in that way.
    bool keeps_a_file(const X86Machine& m, std::uint32_t target, std::uint32_t release, bool for_the_slot) {
        if (file_routine_) {
            return target == *file_routine_;
        }
        if (release != 4 || for_the_slot || m.reg(X86Machine::EDX) >= animation_numbers) {
            return false;
        }
        const auto name = text_at(m, m.read_u32(m.reg(X86Machine::ESP)));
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

    std::uint32_t stack_release_of(std::uint32_t target) {
        auto found = stack_releases_.find(target);
        if (found == stack_releases_.end()) {
            found = stack_releases_.emplace(target, x86_read_routine(image_, target).stack_release).first;
        }
        return found->second;
    }

    const PeImage& image_;
    std::uint32_t set_up_ = 0;
    std::optional<std::uint32_t> file_routine_;
    std::optional<std::uint32_t> style_routine_;
    std::unordered_map<std::uint32_t, std::uint32_t> stack_releases_;
    std::unordered_map<std::uint32_t, bool> callers_of_the_style_routine_;
};

// The routines that name the message, nearest entry first for each place that names it.
std::vector<std::uint32_t> routines_that_complain(const PeImage& image) {
    std::vector<std::uint32_t> entries;
    for (const auto message : find_text(image, out_of_room_message)) {
        for (const auto& section : image.sections()) {
            if (!section.executable) {
                continue;
            }
            for (const auto mention : mentions_of(image, section, message)) {
                for (const auto entry : call_targets_up_to(image, section, mention)) {
                    if (mention - entry > farthest_message_from_entry) {
                        break;
                    }
                    if (std::find(entries.begin(), entries.end(), entry) == entries.end()) {
                        entries.push_back(entry);
                    }
                }
            }
        }
    }
    return entries;
}

std::vector<Body> bodies_set_up_by(Routines& routines) {
    std::vector<Body> bodies;
    std::size_t like_body_0 = 0;
    for (std::uint32_t number = 0; like_body_0 < bodies_like_body_0_that_end_the_table; ++number) {
        const auto set_up = routines.set_up(number);
        if (!set_up.finished || !ModelTable::valid_model(set_up.body.model)) {
            throw FormatError("bodies: a body the importer cannot make sense of");
        }
        if (bodies.size() == BodyTable::max_bodies) {
            throw FormatError("bodies: more bodies than the importer takes");
        }
        bodies.push_back(set_up.body);
        like_body_0 = number > 0 && bodies.back() == bodies.front() ? like_body_0 + 1 : 0;
    }
    bodies.resize(bodies.size() - like_body_0);
    return bodies;
}

void read_styles(Routines& routines, BodyTable& table) {
    for (std::uint32_t number = 0; number < table.bodies.size(); ++number) {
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
        table.bodies[number].style_set = static_cast<std::uint8_t>(known - table.style_sets.begin());
    }
}

// Leaves `routines` with the routine that sets up a body's model, and gives where it starts.
std::uint32_t take_set_up(Routines& routines, const std::vector<std::uint32_t>& candidates) {
    const auto set_up = std::find_if(candidates.begin(), candidates.end(),
                                     [&](std::uint32_t entry) { return routines.take_set_up(entry); });
    if (set_up == candidates.end()) {
        throw FormatError("bodies: no routine in the executable sets up a body's model");
    }
    return *set_up;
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
                     [&](std::uint32_t entry) { return routines.take_style_routine(entry); })) {
        throw FormatError("bodies: no routine in the executable gives a body the animations of a style");
    }
    BodyTable table;
    table.bodies = bodies_set_up_by(routines);
    read_styles(routines, table);
    return table;
}

} // namespace odl::importer
