#include "engine/simulation/character_script.h"

#include "engine/formats/text.h"
#include "engine/level/creatures.h"
#include "engine/simulation/creature_animation.h"
#include "engine/simulation/walking.h"

#include <algorithm>
#include <limits>

namespace odl::simulation {

namespace {

using formats::NpcInstruction;
using formats::NpcOperand;

enum Opcode : std::uint8_t {
    Message = 0x08,
    Question = 0x09,
    ContinueByReply = 0x0A,
    SetFlag = 0x0B,
    GiveItem = 0x0C,
    TakeItem = 0x0D,
    GiveGold = 0x0E,
    TakeGold = 0x0F,
    Attack = 0x14,
    HandleEvent = 0x18,
    SetMemberBit = 0x1A,
    SetWorldFlag = 0x1B,
    AskedAbout = 0x20,
    Delay = 0x21,
    Vanish = 0x22,
    DropWaits = 0x24,
    GoToWaypoint = 0x25,
    SetMode = 0x26,
    Ignore = 0x27,
    HoldTopics = 0x28,
    BePassive = 0x29,
    CastSpell = 0x2A,
    FightFoe = 0x2B,
    FindTarget = 0x2C,
    Choose = 0x2D,
    AddToFlag = 0x2F,
    SubtractFromFlag = 0x30,
    TakeBackMessages = 0x33,
    SetMemberBitWithOthers = 0x35,
    SetQuest = 0x37,
    SetGreetingRange = 0x3D,
    SetGoodbyeRange = 0x3E,
    Goodbye = 0x3F,
    SetBitOfParty = 0x40,
    BeVulnerable = 0x45,
    Talk = 0x48,
    Blurb = 0x4D,
    StartMessage = 0x4E,
    AddToMessage = 0x4F,
    OutMessage = 0x50,
    OfferTopic = 0x51,
    OfferNoTopics = 0x53,
    SideWith = 0x59,
    SetFacing = 0x5A,
    Greet = 0x5B,
    TeachTopic = 0x5C,
    Flee = 0x5D,
    PlayAction = 0x5E,
    UrgentQuestion = 0x61,
    ShowQuest = 0x66,
    Run = 0x68,
    SetBit = 0x69,
    Teleport = 0x6B,
    PlayEffect = 0x6C,
    GoToPosition = 0x6E,
    Fade = 0x6F,
    DropItem = 0x70,
    SetTimer = 0x72,
    SetMemberFlag = 0x73,
    AddToMemberFlag = 0x74,
    SubtractFromMemberFlag = 0x75,
    Fly = 0x7C,
};

enum Function : std::uint8_t {
    Flag = 0x00,
    RandomBelow = 0x01,
    Gender = 0x02,
    Race = 0x03,
    ClassInSlot = 0x04,
    MemberBit = 0x09,
    WorldFlag = 0x0A,
    HasItem = 0x0B,
    Gold = 0x0D,
    IsAtDestination = 0x13,
    IsLinked = 0x14,
    Mode = 0x15,
    Target = 0x16,
    TargetRange = 0x18,
    HitPoints = 0x1A,
    PartyHasItem = 0x1F,
    MemberBitWithOthers = 0x20,
    Quest = 0x21,
    QuestOfParty = 0x22,
    IsAlly = 0x29,
    WayToFlee = 0x2A,
    Instance = 0x2D,
    PartyRange = 0x2F,
    Timer = 0x30,
    MemberFlag = 0x31,
    Bit = 0x34,
};

// The events that a script has handlers for: a member's attack has hit the character, the member has walked away, the
// member asks about a topic, nobody is left, the member has spoken to the character, and the member has ended the
// conversation.
constexpr std::size_t attacked = 0;
constexpr std::size_t member_gone = 1;
constexpr std::size_t asked_about = 9;
constexpr std::size_t nobody_left = 11;
constexpr std::size_t spoken_to = 12;
constexpr std::size_t done_talking = 13;
constexpr std::size_t max_waits = 16;
// The maximum number of said lines kept until `take_lines` is called.
constexpr std::size_t max_lines = 16;
constexpr char topic_mark = '~';
// Operand values that stand for the member that the character deals with, for the character itself and for its
// target. From 0 to `level::first_placed_creature` - 1 they name a member of the party, and from there on a creature.
constexpr std::int32_t the_member = -1;
constexpr std::int32_t itself = -2;
constexpr std::int32_t its_target = -3;

// In this mode, and when dormant, a character greets nobody, unless its script is one of `greets_in_any_mode`.
constexpr std::int32_t passed_over = 17;

// Scripts that the game's code treats specially (1.5C `00493850`, `004937c0`, `004939a0`).
bool greets_in_any_mode(std::int32_t script) {
    return script == 8 || script == 22 || script == 81 || script == 83 || script == 86 || script == 93;
}
bool greets_unseen(std::int32_t script) {
    constexpr std::array scripts{8, 15, 22, 25, 57, 81, 83, 86, 90, 137};
    return std::ranges::find(scripts, script) != scripts.end();
}
// The maximum distance at which a character hears the member. The mimic script only hears from where a chest can be
// opened (1.5C `00494bf0`).
float hears_within(std::int32_t script) { return script == 139 ? 2048.0F : 4096.0F; }
bool hears_unseen(std::int32_t script) { return script != 8 && greets_unseen(script); }
bool never_lets_go(std::int32_t script) {
    return script == 7 || script == 9 || script == 52 || (script >= 101 && script <= 103);
}

// What the game returns as the distance to a target when there is none.
constexpr std::int32_t range_without_target = 1000;
// Character bits: it cannot be hit, and it does not listen.
constexpr std::uint32_t unstruck = 1U << 2U;
constexpr std::uint32_t deaf = 1U << 3U;
// The party distance when there is no member: far away.
constexpr std::int32_t party_range = 1'000'000;
// Ranges are in cells.
constexpr float range_unit = 1024.0F;
// Whom `findtarget` looks for, besides kinds of creatures.
constexpr std::int32_t party_member = 0;
constexpr std::int32_t nearest_foe = -1;
constexpr std::int32_t whoever_attacked = -2;
constexpr std::int32_t no_destination = -2;
constexpr std::int32_t no_facing = -1;
// Positions are in tenths of a cell.
constexpr float position_unit = range_unit / 10.0F;
// A script that executes this many instructions without a wait continues in the next update.
constexpr int max_run_steps = 1000;

std::int32_t wrapped(std::int64_t number) { return static_cast<std::int32_t>(static_cast<std::uint32_t>(number)); }

std::size_t action_of(const NpcInstruction& play_action) {
    return static_cast<std::size_t>(std::max(play_action.operands[0].value, 0));
}

data::Character* character_of(const CharacterScript::Situation& situation) {
    return situation.member ? situation.member->character : nullptr;
}

std::uint32_t bit(std::int32_t number) { return 1U << (static_cast<std::uint32_t>(number) % 32U); }

const Fellow* fellow(const CharacterScript::Situation& situation, std::uint32_t number) {
    const auto found = std::ranges::find(situation.creatures, number, &Fellow::number);
    return found != situation.creatures.end() ? &*found : nullptr;
}

// Only the letters a to z, as the game does it.
std::string upper(std::string text) {
    for (auto& c : text) {
        c = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    }
    return text;
}

} // namespace

void CharacterScript::update(float seconds, const Situation& situation) {
    for (auto& timer : state_.timers) {
        timer = std::max(timer - seconds, 0.0F);
    }
    if (state_.orders.gone) {
        return;
    }
    if (auto& target = situation.behaviour.target; target) {
        if (const auto* whom = fellow(situation, *target); whom == nullptr || !whom->alive) {
            target.reset();
        }
    }
    if (std::exchange(state_.alone, false) && state_.handlers[nobody_left]) {
        run(*state_.handlers[nobody_left], situation);
    }
    if (std::exchange(state_.goes, false)) {
        state_.waits.clear();
        if (state_.handlers[member_gone]) {
            run(*state_.handlers[member_gone], situation);
        } else {
            state_.said_goodbye = true;
        }
    }
    if (std::exchange(state_.attacked, false) && state_.handlers[attacked]) {
        link();
        run(*state_.handlers[attacked], situation);
    }
    if (std::exchange(state_.spoken_to, false) && state_.handlers[spoken_to]) {
        link();
        run(*state_.handlers[spoken_to], situation);
    }
    if (std::exchange(state_.read, false) && state_.awaits) {
        run(*std::exchange(state_.awaits, std::nullopt), situation);
    }
    if (const auto reply = std::exchange(state_.answered, std::nullopt);
        reply && state_.awaits && *reply < state_.replies.size()) {
        // The reply is shown as a line of the member's (1.5C `004c7c10`).
        if (const auto* member = character_of(situation)) {
            show(upper(member->name) + ": " + state_.replies[*reply], false, situation);
        }
        state_.reply = *reply;
        state_.replies.clear();
        run(*std::exchange(state_.awaits, std::nullopt), situation);
    }
    if (auto topic = std::exchange(state_.asked, std::nullopt); topic && state_.talks && state_.handlers[asked_about]) {
        if (auto* member = character_of(situation)) {
            for (auto& known : member->dialogue_states[number_].topics) {
                known.asked = known.asked || formats::same_ignoring_case(known.word, *topic);
            }
        }
        state_.keyword = std::move(*topic);
        run(*state_.handlers[asked_about], situation);
    }
    if (std::exchange(state_.done, false) && std::exchange(state_.talks, false) && state_.handlers[done_talking]) {
        run(*state_.handlers[done_talking], situation);
    }
    if (!state_.waits.empty()) {
        state_.waits.front().seconds -= seconds;
        if (const auto first = state_.waits.front(); first.greets || first.seconds <= 0.0F) {
            state_.waits.erase(state_.waits.begin());
            if (!first.greets || state_.linked) {
                run(first.next, situation);
            }
        }
    }
    if (std::exchange(state_.said_goodbye, false)) {
        state_.linked = false;
        state_.left = false;
        state_.alone = true;
        state_.talks = false;
        take_back();
        state_.waits.clear();
        if (!situation.behaviour.provoked) {
            situation.behaviour.has_target = false;
        }
    }
    mind_member(situation);
}

bool CharacterScript::can_be_struck() const { return (state_.bits & unstruck) == 0; }

void CharacterScript::link() {
    state_.left = state_.left && state_.linked;
    state_.linked = true;
}

bool CharacterScript::speak(const Member& member) {
    state_.spoken_to = !state_.orders.gone && (state_.bits & deaf) == 0 && member.distance <= hears_within(number_) &&
                 (member.in_sight || hears_unseen(number_));
    return state_.spoken_to;
}

void CharacterScript::mind_member(const Situation& situation) {
    const auto& behaviour = situation.behaviour;
    const auto nobody = Member{std::numeric_limits<float>::infinity()};
    const auto member = situation.member.value_or(nobody);
    if (state_.linked) {
        if (!state_.left && member.distance > state_.lets_go_beyond && !never_lets_go(number_)) {
            state_.left = true;
            state_.goes = true;
        }
        return;
    }
    const bool greets_in_this_mode = greets_in_any_mode(number_) ||
                                     (behaviour.mode != Behaviour::dormant && behaviour.mode != passed_over);
    const bool greets_provoked = (state_.bits & 1U) != 0;
    if (greets_in_this_mode && (!behaviour.provoked || greets_provoked) && member.distance < state_.greets_within &&
        (member.in_sight || greets_unseen(number_))) {
        greet();
    }
}

void CharacterScript::greet() {
    state_.linked = true;
    if (state_.waits.size() < max_waits) {
        state_.waits.push_back({0, 0.0F, true});
    }
}

void CharacterScript::wait(std::size_t next, float seconds) {
    if (state_.waits.size() < max_waits) {
        state_.waits.push_back({next, seconds, false});
    }
}

void CharacterScript::run(std::size_t from, const Situation& situation) {
    next_ = from;
    for (int steps = 0; steps < max_run_steps; ++steps) {
        if (!next_ || *next_ >= code_.size()) {
            return;
        }
        const auto& instruction = code_[*next_];
        next_ = *next_ + 1;
        if (!step(instruction, situation)) {
            return;
        }
    }
    if (next_) {
        wait(*next_, 0.0F);
    }
}

std::string_view CharacterScript::text(const NpcOperand& operand) const {
    const auto& texts = operand.kind == NpcOperand::Kind::Keyword ? texts_.keywords : texts_.messages;
    const auto index = static_cast<std::size_t>(operand.value);
    return operand.value >= 0 && index < texts.size() ? std::string_view(texts[index]) : std::string_view();
}

void CharacterScript::show(std::string_view marked, bool overhead, const Situation& situation) {
    Line line{{}, overhead};
    for (bool in_a_topic = false; !marked.empty(); in_a_topic = !in_a_topic) {
        const auto part = marked.substr(0, marked.find(topic_mark));
        line.text += part;
        const bool closed = part.size() < marked.size();
        if (auto* member = character_of(situation); member != nullptr && in_a_topic && closed) {
            member->learn(number_, part);
        }
        marked.remove_prefix(std::min(part.size() + 1, marked.size()));
    }
    if (state_.lines.size() == max_lines) {
        state_.lines.erase(state_.lines.begin());
    }
    state_.lines.push_back(std::move(line));
}

bool CharacterScript::tell(std::string_view marked, const Situation& situation) {
    if (situation.member) {
        show(marked, false, situation);
        state_.awaits = next_;
    }
    return false;
}

void CharacterScript::take_back() {
    state_.awaits.reset();
    state_.read = false;
    state_.replies.clear();
    state_.answered.reset();
}

// shortcut: the nearest foe in sight is taken; the game also weighs the level of each and prefers one that the
// character faces (1.5C `00494f20`). Read that with the first character that picks the wrong one of two.
void CharacterScript::find_creature(std::int32_t whom, float range, const Situation& situation) {
    auto& behaviour = situation.behaviour;
    const bool a_foe = whom == nearest_foe;
    if (a_foe) {
        behaviour.has_target = false;
        if (behaviour.ignores) {
            behaviour.target.reset();
            return;
        }
    }
    const auto* self = fellow(situation, situation.number);
    if (self == nullptr) {
        return;
    }
    const Fellow* nearest = nullptr;
    for (const auto& other : situation.creatures) {
        const bool sought = a_foe ? other.hostile && !other.ally : std::int32_t{other.kind} == whom;
        if (other.number == self->number || !other.alive || !sought) {
            continue;
        }
        const float away = length(other.feet - self->feet);
        if (away < range && (!a_foe || !situation.sees || situation.sees(other))) {
            if (!a_foe && behaviour.target == other.number) {
                return;
            }
            range = away;
            nearest = &other;
        }
    }
    if (nearest != nullptr) {
        behaviour.target = nearest->number;
        behaviour.has_target = false;
    }
}

std::vector<CharacterScript::Topic> CharacterScript::topics(const data::Character& member) const {
    std::vector<Topic> topics;
    if (!state_.talks || state_.holds_topics) {
        return topics;
    }
    for (const auto& offered : state_.offered) {
        topics.push_back({offered, false});
    }
    const auto own = static_cast<std::ptrdiff_t>(topics.size());
    if (const auto known = member.dialogue_states.find(number_); known != member.dialogue_states.end()) {
        for (const auto& topic : known->second.topics) {
            const auto answered = std::ranges::find_if(texts_.keywords, [&](const std::string& keyword) {
                return formats::same_ignoring_case(keyword, topic.word);
            });
            if (answered != texts_.keywords.end()) {
                topics.push_back({*answered, topic.asked});
            }
        }
    }
    std::ranges::sort(topics.begin() + own, topics.end(), {}, [](const Topic& topic) {
        return std::pair(topic.asked, formats::lower(topic.text));
    });
    return topics;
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

bool CharacterScript::step(const NpcInstruction& instruction, const Situation& situation) {
    const auto& operands = instruction.operands;
    const auto operand = [&](std::size_t i) { return value(operands[i], situation); };
    const auto flag = [&] { return state_.flags.data() + (static_cast<std::uint32_t>(operand(0)) % state_.flags.size()); };
    const auto position = [&] {
        const auto at = [&](std::size_t i) { return static_cast<float>(operand(i)) * position_unit; };
        return Destination{operand(0), std::nullopt, {at(1), at(2), at(3)}};
    };
    const auto member_flag = [&] {
        return state_.member_flags.data() + (static_cast<std::uint32_t>(operand(0)) % state_.member_flags.size());
    };
    const auto set_bit = [&](std::uint32_t& bits, std::size_t first = 0) {
        bits = operand(first + 1) != 0 ? bits | bit(operand(first)) : bits & ~bit(operand(first));
    };
    const auto jump = [&](std::int32_t offset) { next_ = index_of(offset); };
    auto& behaviour = situation.behaviour;
    auto* member = character_of(situation);
    switch (instruction.opcode) {
    case formats::npc_opcode_end: return false;
    // A question without replies is a message, as in the game.
    case Question:
    case UrgentQuestion:
        if (situation.member && !operands.empty()) {
            state_.replies.clear();
            for (const auto& reply : std::span(operands).subspan(1)) {
                state_.replies.emplace_back(text(reply));
            }
            return tell(text(operands[0]), situation);
        }
        return false;
    case ContinueByReply:
        if (state_.reply < operands.size()) {
            jump(operand(state_.reply));
        }
        break;
    case Message: return tell(text(operands[0]), situation);
    case StartMessage: state_.in_parts = text(operands[0]); break;
    case AddToMessage: state_.in_parts += text(operands[0]); break;
    case OutMessage: return tell(std::exchange(state_.in_parts, {}) + std::string(text(operands[0])), situation);
    case Blurb:
        show(text(operands[0]), true, situation);
        wait(*next_, 0.0F);
        return false;
    case AskedAbout:
        if (formats::same_ignoring_case(text(operands[0]), state_.keyword)) {
            next_ = *next_ + 1;
        }
        break;
    case Talk: state_.talks = operand(0) != 0 && situation.member.has_value(); break;
    case HoldTopics: state_.holds_topics = operand(0) != 0; break;
    case TakeBackMessages: take_back(); break;
    case OfferNoTopics: state_.offered.clear(); break;
    case OfferTopic: state_.offered.emplace_back(text(operands[0])); break;
    case TeachTopic:
        if (member != nullptr) {
            member->learn(operand(1) == itself ? number_ : operand(1), text(operands[2]));
        }
        break;
    case GiveItem:
        if (member != nullptr) {
            member->give(operand(0));
        }
        break;
    case TakeItem:
        if (member != nullptr) {
            member->take(operand(0));
        }
        break;
    case DropItem:
        if (const auto item = operand(0); item > 0) {
            dropped_.push_back(static_cast<std::uint16_t>(item));
        }
        break;
    // The character gives even what it does not have.
    case GiveGold:
        if (member != nullptr) {
            member->gold = wrapped(std::int64_t{member->gold} + operand(0));
            state_.gold = std::max(wrapped(std::int64_t{state_.gold} - operand(0)), 0);
        }
        break;
    case TakeGold:
        if (member != nullptr) {
            const auto taken = std::min(operand(0), member->gold);
            member->gold -= taken;
            state_.gold = wrapped(std::int64_t{state_.gold} + taken);
        }
        break;
    case SetQuest:
        if (const auto quest = operand(1); member != nullptr && data::Character::is_a_quest(quest)) {
            member->quests[static_cast<std::size_t>(quest)] = static_cast<std::int8_t>(operand(2));
        }
        break;
    case ShowQuest:
        if (member != nullptr) {
            state_.shown_quest = operand(0);
        }
        break;
    case Fade: state_.orders.unseen = operand(0) == 0; break;
    case Vanish: state_.orders.gone = true; return false;
    case Delay: wait(*next_, static_cast<float>(operand(0)) / 1000.0F); return false;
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
        // The next instruction is the jump that is taken when the condition fails.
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
    case SetBit: set_bit(state_.bits); break;
    case SetMemberBit:
    case SetBitOfParty:
        if (member != nullptr) {
            set_bit(member->dialogue_states[number_].flags);
        }
        break;
    case SetMemberBitWithOthers:
        if (member != nullptr) {
            set_bit(member->dialogue_states[operand(0) == itself ? number_ : operand(0)].flags, 1);
        }
        break;
    case SetTimer:
        state_.timers[static_cast<std::uint32_t>(operand(0)) % state_.timers.size()] = static_cast<float>(operand(1));
        break;
    case SetMemberFlag: *member_flag() = operand(1); break;
    case AddToMemberFlag: *member_flag() = wrapped(std::int64_t{*member_flag()} + operand(1)); break;
    case SubtractFromMemberFlag: *member_flag() = wrapped(std::int64_t{*member_flag()} - operand(1)); break;
    case SetWorldFlag: situation.flags.set(operand(0), operand(1), operand(2)); break;
    case HandleEvent:
        if (const auto event = static_cast<std::uint32_t>(operand(0)); event < state_.handlers.size()) {
            state_.handlers[event] = index_of(operand(1));
        }
        break;
    // 1 to 7 name other party members, who do not exist yet.
    case DropWaits:
        if (const auto whose = operand(0); whose < 1 || whose > 7) {
            state_.waits.clear();
        }
        break;
    case SetGreetingRange: state_.greets_within = static_cast<float>(operand(0)); break;
    case SetGoodbyeRange: state_.lets_go_beyond = static_cast<float>(operand(0)); break;
    case Greet: greet(); break;
    case Goodbye: state_.said_goodbye = state_.linked; break;
    case SetMode: {
        const auto mode = operand(0);
        behaviour.stays_awake_in_place = mode == Behaviour::stays;
        if (behaviour.mode != Behaviour::dormant && behaviour.mode != Behaviour::waking && behaviour.mode != mode) {
            behaviour.mode = mode;
            state_.action = level::creature_action::stand;
        }
        break;
    }
    case Attack:
        if (situation.member) {
            behaviour.provoked = true;
            behaviour.ignores = false;
            behaviour.has_target = true;
            behaviour.target.reset();
        }
        break;
    case BePassive:
        behaviour.provoked = false;
        behaviour.has_target = false;
        behaviour.target.reset();
        break;
    case Ignore:
        behaviour.ignores = operand(0) != 0;
        behaviour.has_target = behaviour.has_target && !behaviour.ignores;
        if (behaviour.ignores) {
            behaviour.target.reset();
        }
        break;
    case FightFoe:
        if (!behaviour.target) {
            behaviour.has_target = situation.member.has_value();
        }
        break;
    case CastSpell:
        if (behaviour.has_target || behaviour.target) {
            spell_ = static_cast<std::uint16_t>(operand(0));
        }
        break;
    case FindTarget: {
        const auto whom = operand(0);
        const auto& them = situation.member;
        const float range = static_cast<float>(operand(1)) * range_unit;
        if (whom == whoever_attacked) {
            behaviour.ignores = false;
            behaviour.provoked = behaviour.provoked || them;
            behaviour.has_target = them && (behaviour.has_target || them->noticed);
            if (behaviour.has_target) {
                behaviour.target.reset();
            }
        } else if (whom == party_member) {
            if (them && them->distance < range) {
                behaviour.has_target = true;
                behaviour.target.reset();
            }
        } else if (whom >= nearest_foe) {
            find_creature(whom, range, situation);
        }
        break;
    }
    // The first creature of a kind is not picked by how near it is. One that stays with somebody stays with the
    // member whose ally it becomes (1.5C `004caed0`).
    case SideWith: {
        const auto with = operand(0);
        behaviour.ally = with > 0;
        if (with > 0) {
            if (behaviour.follows) {
                behaviour.follows = level::first_party_member;
            }
            break;
        }
        behaviour.follows.reset();
        const auto leader = std::ranges::find_if(situation.creatures, [&](const Fellow& other) {
            return with < 0 && other.alive && std::int32_t{other.kind} == -with;
        });
        if (leader != situation.creatures.end()) {
            behaviour.follows = leader->number;
        }
        break;
    }
    case BeVulnerable: state_.orders.cannot_be_hurt = operand(0) != 0; break;
    case Flee: state_.orders.flees = operand(0) != 0; break;
    case SetFacing: {
        const auto facing = operand(0);
        state_.orders.facing = facing != no_facing ? std::optional(static_cast<float>(facing)) : std::nullopt;
        break;
    }
    case Run: state_.orders.runs = operand(0) != 0; break;
    case Fly: flight_ = operand(0) != 0; break;
    case PlayAction: state_.action = action_of(instruction); break;
    case GoToWaypoint: {
        const auto waypoint = operand(1);
        state_.orders.destination = waypoint > 0
                                  ? std::optional(Destination{operand(0), static_cast<std::uint16_t>(waypoint), {}})
                                  : std::nullopt;
        break;
    }
    case GoToPosition: {
        const auto to = position();
        state_.orders.destination = to.level != no_destination ? std::optional(to) : std::nullopt;
        break;
    }
    // 1.5C `004caed0`, `00457060`.
    case Teleport: {
        const auto to = position();
        if (state_.orders.destination) {
            state_.orders.destination = to;
        }
        commands_.emplace_back(Place{to, operand(4) != 0});
        break;
    }
    // shortcut: its sound is left out, and the spell that it can name, which no script of the game does. Add the sound
    // with the others.
    case PlayEffect:
        if (const auto kind = operand(0); std::in_range<std::uint8_t>(kind)) {
            commands_.emplace_back(static_cast<std::uint8_t>(kind));
        }
        break;
    default: break;
    }
    return true;
}

std::optional<std::size_t> CharacterScript::index_of(std::int32_t offset) const {
    const auto to = std::ranges::lower_bound(code_, static_cast<std::uint32_t>(offset), {}, &NpcInstruction::offset);
    return to != code_.end() && to->offset == static_cast<std::uint32_t>(offset)
               ? std::optional(static_cast<std::size_t>(to - code_.begin()))
               : std::nullopt;
}

std::int32_t CharacterScript::value(const NpcOperand& operand, const Situation& situation) const {
    return operand.kind == NpcOperand::Kind::Call ? call(operand, situation) : operand.value;
}

std::int32_t CharacterScript::call(const NpcOperand& function, const Situation& situation) const {
    const auto argument = [&](std::size_t i = 0) {
        return i < function.arguments.size() ? std::int32_t{function.arguments[i]} : 0;
    };
    const auto index = static_cast<std::uint32_t>(argument());
    const auto range_or = [&](bool known, std::int32_t otherwise) {
        return known && situation.member ? static_cast<std::int32_t>(situation.member->distance / range_unit)
                                         : otherwise;
    };
    const auto* member = character_of(situation);
    const auto* self = fellow(situation, situation.number);
    const auto& behaviour = situation.behaviour;
    const auto* target = behaviour.target ? fellow(situation, *behaviour.target) : nullptr;
    // What a number says of a member of the party or of a creature: the member that the character deals with, the
    // character itself, its target, or one by its number. 0 for somebody who is not there.
    const auto of = [&](std::int32_t who, auto&& of_a_member, auto&& of_a_creature) -> std::int32_t {
        const auto first_creature = std::int32_t{level::first_placed_creature};
        const Fellow* creature = who == itself                ? self
                                 : who == its_target          ? target
                                 : who >= first_creature      ? fellow(situation, static_cast<std::uint32_t>(who))
                                                              : nullptr;
        if (creature != nullptr) {
            return of_a_creature(*creature);
        }
        const bool a_member = who == its_target ? behaviour.has_target : who >= the_member && who < first_creature;
        return a_member && member != nullptr ? of_a_member(*member) : 0;
    };
    // Only the member can be asked about: the result is 0 without one, or for any other `who`.
    const auto of_member = [&](std::int32_t who, auto&& what) {
        return member != nullptr && who > itself ? static_cast<std::int32_t>(what(*member)) : 0;
    };
    const auto member_bit = [&](std::int32_t script, std::int32_t number) {
        if (member == nullptr) {
            return 0;
        }
        const auto known = member->dialogue_states.find(script);
        return known != member->dialogue_states.end() && (known->second.flags & bit(number)) != 0 ? 1 : 0;
    };
    const auto quest = [&](std::int32_t number) {
        return member != nullptr && data::Character::is_a_quest(number)
                   ? std::int32_t{member->quests[static_cast<std::size_t>(number)]}
                   : 0;
    };
    switch (function.function) {
    case Flag: return state_.flags[index % state_.flags.size()];
    case RandomBelow:
        return static_cast<std::int32_t>(
            random_below(situation.random, static_cast<std::size_t>(std::max(argument(), 0))));
    case IsAtDestination: return situation.at_destination(static_cast<float>(argument())) ? 1 : 0;
    case Mode: return situation.behaviour.mode;
    case Target: return target != nullptr ? std::int32_t{target->kind} : behaviour.has_target ? 0 : -1;
    case WayToFlee: return -1;
    // A character that is not among the creatures counts as unhurt.
    case HitPoints:
        return argument() == itself && self == nullptr
                   ? 1
                   : of(argument(), [](const data::Character& who) { return who.hit_points; },
                        [](const Fellow& who) { return who.hit_points; });
    case Gold:
        return argument() == itself ? state_.gold
                                    : of(argument(), [](const data::Character& who) { return who.gold; },
                                         [](const Fellow&) { return 0; });
    case IsAlly: return behaviour.ally ? 1 : 0;
    case TargetRange:
        return target != nullptr && self != nullptr
                   ? static_cast<std::int32_t>(length(target->feet - self->feet) / range_unit)
                   : range_or(behaviour.has_target, range_without_target);
    case PartyRange: return range_or(true, party_range);
    // The argument -1 means any member.
    case IsLinked: return state_.linked && argument() <= 0 ? 1 : 0;
    case WorldFlag: return situation.flags.get(argument(0), argument(1));
    case MemberFlag: return state_.member_flags[index % state_.member_flags.size()];
    case Instance: return instance_;
    case Timer: return static_cast<std::int32_t>(state_.timers[index % state_.timers.size()] * 1000.0F);
    case Bit: return static_cast<std::int32_t>((state_.bits >> (index % 32U)) & 1U);
    case MemberBit: return member_bit(number_, argument());
    case MemberBitWithOthers: return member_bit(argument() == itself ? number_ : argument(), argument(1));
    case HasItem:
    case PartyHasItem: return member != nullptr && member->carries(argument()) ? 1 : 0;
    case Quest: return quest(argument(1));
    // With a value of 0, this asks whether nobody has started the quest.
    case QuestOfParty: return quest(argument()) == argument(1) ? 1 : 0;
    case Gender: return of_member(argument(), [](const data::Character& who) { return who.is_female ? 1 : 0; });
    case Race: return of_member(argument(), [](const data::Character& who) { return who.race; });
    case ClassInSlot:
        return of_member(-1, [&](const data::Character& who) {
            return std::max<std::int32_t>(who.classes[index % who.classes.size()], 0);
        });
    default: return 0;
    }
}

} // namespace odl::simulation
