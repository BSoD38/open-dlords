#include "engine/level/character_script.h"

#include "engine/level/walking.h"

#include <algorithm>

namespace odl::level {

namespace {

using formats::NpcInstruction;
using formats::NpcOperand;

enum Opcode : std::uint8_t {
    Message = 0x08,
    Question = 0x09,
    SetFlag = 0x0B,
    Delay = 0x21,
    Vanish = 0x22,
    GoToWaypoint = 0x25,
    SetMode = 0x26,
    Choose = 0x2D,
    AddToFlag = 0x2F,
    SubtractFromFlag = 0x30,
    Blurb = 0x4D,
    OutMessage = 0x50,
    SetFacing = 0x5A,
    PlayAction = 0x5E,
    UrgentQuestion = 0x61,
    Run = 0x68,
    SetBit = 0x69,
    GoToPosition = 0x6E,
    SetTimer = 0x72,
};

enum Function : std::uint8_t {
    Flag = 0x00,
    RandomBelow = 0x01,
    IsAtDestination = 0x13,
    Mode = 0x15,
    Target = 0x16,
    TargetRange = 0x18,
    HitPoints = 0x1A,
    WayToFlee = 0x2A,
    Instance = 0x2D,
    PartyRange = 0x2F,
    Timer = 0x30,
    Bit = 0x34,
};

// What the game answers for the distance to a target when there is none.
constexpr std::int32_t range_without_target = 1000;
// The party is there, and far away.
constexpr std::int32_t party_range = 1'000'000;
constexpr std::int32_t no_destination = -2;
constexpr std::int32_t no_facing = -1;
// Positions are in tenths of a cell.
constexpr float position_unit = 102.4F;
// One that runs on for longer without a wait goes on with the next update.
constexpr int longest_run = 1000;

std::int32_t wrapped(std::int64_t number) { return static_cast<std::int32_t>(static_cast<std::uint32_t>(number)); }

std::size_t action_of(const NpcInstruction& play_action) {
    return static_cast<std::size_t>(std::max(play_action.operands[0].value, 0));
}

} // namespace

void CharacterScript::update(float seconds, const AtDestination& at_destination, std::minstd_rand& random) {
    for (auto& timer : timers_) {
        timer = std::max(timer - seconds, 0.0F);
    }
    if (!next_) {
        return;
    }
    wait_ -= seconds;
    if (wait_ <= 0.0F) {
        wait_ = 0.0F;
        run({at_destination, random});
    }
}

void CharacterScript::run(const Surroundings& around) {
    for (int steps = 0; steps < longest_run; ++steps) {
        if (!next_ || *next_ >= code_.size()) {
            next_.reset();
            return;
        }
        const auto& instruction = code_[*next_];
        next_ = *next_ + 1;
        if (!step(instruction, around)) {
            return;
        }
    }
}

std::set<std::size_t> CharacterScript::actions() const {
    std::set<std::size_t> actions;
    for (const auto& instruction : code_) {
        if (instruction.opcode == PlayAction) {
            actions.insert(action_of(instruction));
        }
    }
    return actions;
}

bool CharacterScript::step(const NpcInstruction& instruction, const Surroundings& around) {
    const auto& operands = instruction.operands;
    const auto operand = [&](std::size_t i) { return value(operands[i], around); };
    const auto flag = [&] { return flags_.data() + (static_cast<std::uint32_t>(operand(0)) % flags_.size()); };
    switch (instruction.opcode) {
    case formats::npc_opcode_end:
    case Message:
    case Question:
    case UrgentQuestion:
    case OutMessage:
        next_.reset();
        return false;
    case Blurb: return false;
    case Vanish:
        orders_.gone = true;
        next_.reset();
        return false;
    case Delay:
        wait_ = static_cast<float>(operand(0)) / 1000.0F;
        return false;
    case formats::npc_opcode_goto: jump(operand(0)); break;
    case formats::npc_opcode_if:
    case formats::npc_opcode_if_not: {
        const auto left = operand(0);
        const auto right = operand(2);
        const auto comparison = operand(1);
        const bool holds = comparison == 0   ? left == right
                           : comparison == 1 ? left != right
                           : comparison == 2 ? left < right
                                             : left > right;
        // What follows is the jump that is taken when the condition fails.
        if (holds == (instruction.opcode == formats::npc_opcode_if)) {
            next_ = *next_ + 1;
        }
        break;
    }
    case Choose: {
        const auto choice = operand(0);
        const auto choices = static_cast<std::int32_t>(operands.size()) - 2;
        jump(operand(choice >= 0 && choice < choices ? static_cast<std::size_t>(choice) + 2 : 1));
        break;
    }
    case SetFlag: *flag() = operand(1); break;
    case AddToFlag: *flag() = wrapped(std::int64_t{*flag()} + operand(1)); break;
    case SubtractFromFlag: *flag() = wrapped(std::int64_t{*flag()} - operand(1)); break;
    case SetBit: {
        const auto bit = 1U << (static_cast<std::uint32_t>(operand(0)) % 32U);
        bits_ = operand(1) != 0 ? bits_ | bit : bits_ & ~bit;
        break;
    }
    case SetTimer:
        timers_[static_cast<std::uint32_t>(operand(0)) % timers_.size()] = static_cast<float>(operand(1));
        break;
    case SetMode: orders_.mode = operand(0); break;
    case SetFacing: {
        const auto facing = operand(0);
        orders_.facing = facing != no_facing ? std::optional(static_cast<float>(facing)) : std::nullopt;
        break;
    }
    case Run: orders_.runs = operand(0) != 0; break;
    case PlayAction: action_ = action_of(instruction); break;
    case GoToWaypoint: {
        const auto waypoint = operand(1);
        orders_.destination = waypoint > 0
                                  ? std::optional(Destination{operand(0), static_cast<std::uint16_t>(waypoint), {}})
                                  : std::nullopt;
        break;
    }
    case GoToPosition: {
        const auto at = [&](std::size_t i) { return static_cast<float>(operand(i)) * position_unit; };
        const auto level = operand(0);
        orders_.destination = level != no_destination
                                  ? std::optional(Destination{level, std::nullopt, {at(1), at(2), at(3)}})
                                  : std::nullopt;
        break;
    }
    default: break;
    }
    return true;
}

void CharacterScript::jump(std::int32_t offset) {
    const auto to = std::ranges::lower_bound(code_, static_cast<std::uint32_t>(offset), {}, &NpcInstruction::offset);
    next_ = to != code_.end() && to->offset == static_cast<std::uint32_t>(offset)
                ? std::optional(static_cast<std::size_t>(to - code_.begin()))
                : std::nullopt;
}

std::int32_t CharacterScript::value(const NpcOperand& operand, const Surroundings& around) const {
    return operand.kind == NpcOperand::Kind::Call ? call(operand, around) : operand.value;
}

std::int32_t CharacterScript::call(const NpcOperand& function, const Surroundings& around) const {
    const auto argument = [&] { return function.arguments.empty() ? 0 : std::int32_t{function.arguments.front()}; };
    const auto index = static_cast<std::uint32_t>(argument());
    switch (function.function) {
    case Flag: return flags_[index % flags_.size()];
    case RandomBelow:
        return static_cast<std::int32_t>(
            random_below(around.random, static_cast<std::size_t>(std::max(argument(), 0))));
    case IsAtDestination: return around.at_destination(static_cast<float>(argument())) ? 1 : 0;
    case Mode: return orders_.mode;
    case Target:
    case WayToFlee: return -1;
    case HitPoints: return 1;
    case TargetRange: return range_without_target;
    case PartyRange: return party_range;
    case Instance: return instance_;
    case Timer: return static_cast<std::int32_t>(timers_[index % timers_.size()] * 1000.0F);
    case Bit: return static_cast<std::int32_t>((bits_ >> (index % 32U)) & 1U);
    default: return 0;
    }
}

} // namespace odl::level
