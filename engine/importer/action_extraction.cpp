#include "engine/importer/action_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <array>
#include <bit>
#include <map>
#include <optional>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

namespace odl::importer {

using data::ActionTable;
using formats::FormatError;

namespace {

constexpr std::string_view whole_body_message = "SetDAKModelBaseAnimation: AddAnimation Failure %d";
constexpr std::string_view next_message = "AppendDAKModelBaseAnimation: AddAnimation Failure %d";
constexpr std::string_view failure_message = "SetDAKModelPartAnimation: AddAnimation Failure %d";
constexpr std::uint64_t step_limit = 10'000;
constexpr std::uint32_t max_stack_arguments = 16;

// A creature number that is no player character's. Its record points to an object, which points to the object of the
// creature's model. Each of the two is filled with one repeated byte, so the offsets of the pointers do not matter.
constexpr std::uint32_t creature = 9;
constexpr std::uint32_t byte_of_record = 0x60606060;
constexpr std::uint32_t byte_of_object = 0x70707070;
constexpr std::uint32_t object_size = 0x1000;
// The part of the record that both routines read before they ask for the creature's idle animation.
constexpr std::uint32_t record_reach = 0x10;
// The whole record lies within this distance of the address the routines read first.
constexpr std::uint32_t max_record_distance = 0x1000;
// A body type that the game does not have, and the value that the stub for the idle animation picker
// returns.
constexpr std::uint32_t other_body_type = byte_of_record & 0xFFFF;
constexpr std::uint32_t idle = 0x7FF0;
constexpr std::uint32_t seeds_tried = 32;

bool contains(const std::vector<std::uint32_t>& addresses, std::uint32_t address) {
    return std::find(addresses.begin(), addresses.end(), address) != addresses.end();
}

struct Routines {
    std::vector<std::uint32_t> whole_body;
    std::vector<std::uint32_t> next;
    std::vector<std::uint32_t> over;
    // The routine that makes a creature do a single action, and the one that puts it in a state.
    std::array<std::uint32_t, 2> actions{};
};

// The single-action routine plays an animation on the body and also has it played on what the creature
// wears. The state routine is one that it calls.
Routines find_routines(Code& code) {
    Routines routines{code.find_text_routines(whole_body_message), code.find_text_routines(next_message),
                      code.find_text_routines(failure_message), {}};
    const auto calls_any = [&](std::uint32_t entry, const std::vector<std::uint32_t>& targets) {
        const auto& called = code.flow(entry).call_targets;
        return std::any_of(called.begin(), called.end(), [&](std::uint32_t call) { return contains(targets, call); });
    };
    std::vector<std::uint32_t> players;
    for (const auto over : routines.over) {
        for (const auto& [caller, calls] : code.callers_of(over)) {
            if (!contains(players, caller)) {
                players.push_back(caller);
            }
        }
    }
    for (const auto single : players) {
        if (!calls_any(single, players)) {
            continue;
        }
        for (const auto state : code.routines_called_by(single)) {
            if (!contains(players, state) && calls_any(state, routines.whole_body) &&
                calls_any(state, routines.next)) {
                routines.actions = {single, state};
                return routines;
            }
        }
    }
    throw FormatError("actions: no routine in the executable has a creature do an action");
}

// Runs an action routine for an idle, out-of-combat creature of any body type, and records the animations it
// plays.
class Creature {
public:
    Creature(Code& code, const Routines& routines, std::uint32_t routine, bool mirrored)
        : code_(code), routines_(routines), routine_(routine), machine_(code.image()) {
        machine_.map(byte_of_record, object_size);
        fill(byte_of_record, object_size, byte_of_object);
        machine_.map(byte_of_object, object_size);
        fill(byte_of_object, object_size, mirrored ? 0x01010101 : 0);
        machine_.watch_loads([this](std::uint32_t address) { on_load(address); });
        machine_.watch_stores([this](std::uint32_t address, std::uint32_t) { on_store(address); });
        machine_.replace_calls([this](X86Machine&, std::uint32_t target) { return on_call(target); });
        try {
            run(0);
        } catch (const X86MissingMemory&) {
        }
        if (!first_load_) {
            throw FormatError("actions: a routine that does not look at the creature it is for");
        }
        record_ = *first_load_;
        machine_.map(record_ - record_reach, 2 * record_reach);
        fill(record_ - record_reach, 2 * record_reach, byte_of_record);
        run(0);
        if (!body_type_at_) {
            throw FormatError("actions: a routine that does not look at the body type of the creature");
        }
    }

    ActionTable::Plays plays(std::uint32_t action, std::uint32_t body_type) {
        machine_.write_u32(*body_type_at_, (byte_of_record & 0xFFFF0000) | body_type);
        ActionTable::Plays plays;
        const auto add = [&] {
            if (const auto play = run(action); play && std::find(plays.begin(), plays.end(), *play) == plays.end()) {
                plays.push_back(*play);
            }
        };
        add();
        const bool known = chance_at_.contains(action);
        const auto addresses = known ? chance_at_[action] : stores_;
        for (const auto address : addresses) {
            const auto before = plays.size();
            std::mt19937 seeds;
            for (std::uint32_t tried = 0; tried < seeds_tried; ++tried) {
                machine_.write_u32(address, static_cast<std::uint32_t>(seeds()));
                add();
            }
            if (!known && plays.size() > before) {
                chance_at_[action].push_back(address);
            }
        }
        chance_at_.try_emplace(action);
        std::sort(plays.begin(), plays.end(), [](const auto& a, const auto& b) { return a.animation < b.animation; });
        return plays;
    }

private:
    struct Call {
        enum class To { WholeBody, Next, Over } to;
        std::uint32_t animation = 0;
        std::uint32_t loops = 0;
        float ease = 0;
    };

    void fill(std::uint32_t address, std::uint32_t size, std::uint32_t value) {
        for (std::uint32_t at = 0; at < size; at += 4) {
            machine_.write_u32(address + at, value);
        }
    }

    void on_load(std::uint32_t address) {
        if (!first_load_) {
            first_load_ = address;
        }
        if (record_ != 0 && !called_ && address >= record_ - record_reach && address < record_ + record_reach) {
            body_type_at_ = address;
        }
    }

    void on_store(std::uint32_t address) {
        const bool is_creature_action =
            address / object_size == byte_of_object / object_size ||
            (address + max_record_distance > record_ && address < record_ + max_record_distance);
        if (!is_creature_action && !contains(stores_, address)) {
            stores_.push_back(address);
        }
    }

    bool on_call(std::uint32_t target) {
        const auto stack = machine_.reg(X86Machine::ESP);
        const auto note = [&](Call::To to) {
            calls_.push_back({to, machine_.reg(X86Machine::EDX), machine_.read_u32(stack),
                              std::bit_cast<float>(machine_.read_u32(stack + 4))});
        };
        // The first call asks for the animation that the creature stands in.
        const std::uint32_t result = called_ ? 0 : idle;
        called_ = true;
        if (contains(routines_.whole_body, target)) {
            note(Call::To::WholeBody);
        } else if (contains(routines_.next, target)) {
            note(Call::To::Next);
        } else if (contains(routines_.over, target)) {
            note(Call::To::Over);
        }
        machine_.set_reg(X86Machine::ESP, stack + code_.stack_release_of(target));
        machine_.set_reg(X86Machine::EAX, result);
        return true;
    }

    std::optional<ActionTable::Play> run(std::uint32_t action) {
        calls_.clear();
        stores_.clear();
        called_ = false;
        const auto stack = machine_.reg(X86Machine::ESP);
        machine_.set_reg(X86Machine::ESP, stack - max_stack_arguments);
        fill(stack - max_stack_arguments, max_stack_arguments, 0);
        machine_.set_reg(X86Machine::ECX, creature);
        machine_.set_reg(X86Machine::EDX, action);
        machine_.call(routine_, step_limit);
        machine_.set_reg(X86Machine::ESP, stack);
        return play_of(calls_);
    }

    static std::optional<std::uint8_t> animation_of(const Call& call) {
        if (call.animation == idle) {
            return std::nullopt;
        }
        if (call.animation > 0xFF) {
            throw FormatError("actions: an action with an animation that no body type can have");
        }
        return static_cast<std::uint8_t>(call.animation);
    }

    static std::optional<ActionTable::Play> play_of(const std::vector<Call>& calls) {
        using PlaybackMode = ActionTable::PlaybackMode;
        if (calls.empty()) {
            return std::nullopt;
        }
        const auto& first = calls.front();
        const bool once = first.loops == 1;
        const bool whole_body = first.to == Call::To::WholeBody;
        const bool plays_next = calls.size() == 2 && calls[1].to == Call::To::Next && calls[1].loops == 0;
        if (first.to == Call::To::Next || first.loops > 1 || (whole_body && once ? !plays_next : calls.size() != 1)) {
            throw FormatError("actions: an action played in a way the importer does not know");
        }
        ActionTable::Play play;
        play.mode = whole_body ? (once ? PlaybackMode::Once : PlaybackMode::Loop)
                               : (once ? PlaybackMode::Overlay : PlaybackMode::OverlayLoop);
        play.animation = play.mirrored = animation_of(first);
        play.ease = first.ease;
        if (plays_next) {
            play.next = animation_of(calls[1]);
            play.next_ease = calls[1].ease;
        }
        return play;
    }

    Code& code_;
    const Routines& routines_;
    std::uint32_t routine_ = 0;
    X86Machine machine_;
    std::optional<std::uint32_t> first_load_;
    std::uint32_t record_ = 0;
    std::optional<std::uint32_t> body_type_at_;
    bool called_ = false;
    std::vector<Call> calls_;
    // The addresses in the game's memory, outside the creature's, that the run stored a number to.
    std::vector<std::uint32_t> stores_;
    // For each action, those of the stored addresses that affect which animation plays: the state of the
    // game's random number generator.
    std::map<std::uint32_t, std::vector<std::uint32_t>> chance_at_;
};

// The animations a creature plays for an action, each with its mirrored variant.
ActionTable::Plays plays_of(Creature& usual, Creature& mirrored, std::uint32_t action, std::uint32_t body_type) {
    auto plays = usual.plays(action, body_type);
    const auto mirrored_plays = mirrored.plays(action, body_type);
    if (plays.size() != mirrored_plays.size()) {
        throw FormatError("actions: an action that a mirrored creature does in another way");
    }
    for (std::size_t i = 0; i < plays.size(); ++i) {
        plays[i].mirrored = mirrored_plays[i].animation;
    }
    return plays;
}

} // namespace

ActionTable extract_actions(const PeImage& image, std::size_t body_type_count) {
    if (body_type_count > other_body_type) {
        throw FormatError("actions: more body types than the importer takes");
    }
    Code code(image);
    const auto routines = find_routines(code);
    ActionTable table;
    table.actions.resize(ActionTable::max_actions);
    for (const auto routine : routines.actions) {
        Creature usual(code, routines, routine, false);
        Creature mirrored(code, routines, routine, true);
        for (std::uint32_t number = 0; number < ActionTable::max_actions; ++number) {
            auto plays = plays_of(usual, mirrored, number, other_body_type);
            if (plays.empty()) {
                continue;
            }
            auto& action = table.actions[number];
            if (!action.plays.empty()) {
                throw FormatError("actions: two routines in the executable have a creature do the same action");
            }
            action.plays = std::move(plays);
            for (std::uint32_t body_type = 0; body_type < body_type_count; ++body_type) {
                auto body_type_plays = plays_of(usual, mirrored, number, body_type);
                if (body_type_plays == action.plays) {
                    continue;
                }
                const auto alike = std::find_if(action.exceptions.begin(), action.exceptions.end(),
                                                [&](const auto& one) { return one.plays == body_type_plays; });
                if (alike != action.exceptions.end()) {
                    alike->body_types.push_back(static_cast<std::uint16_t>(body_type));
                } else {
                    action.exceptions.push_back({{static_cast<std::uint16_t>(body_type)}, std::move(body_type_plays)});
                }
            }
        }
    }
    while (!table.actions.empty() && table.actions.back().plays.empty()) {
        table.actions.pop_back();
    }
    return table;
}

} // namespace odl::importer
