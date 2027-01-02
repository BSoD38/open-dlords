#include "engine/simulation/npc_script.h"

#include "engine/formats/scene_tables.h"
#include "engine/formats/text.h"
#include "engine/level/creatures.h"
#include "engine/rules/making.h"
#include "engine/simulation/creature_animation.h"
#include "engine/simulation/walking.h"

#include <algorithm>
#include <limits>
#include <ranges>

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
    SetPlayerBit = 0x1A,
    SetWorldFlag = 0x1B,
    ChangeStat = 0x1C,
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
    Suicide = 0x34,
    SetPlayerBitWithOthers = 0x35,
    SetQuest = 0x37,
    SetTrading = 0x3A,
    SetGreetingRange = 0x3D,
    SetGoodbyeRange = 0x3E,
    Goodbye = 0x3F,
    SetBitOfParty = 0x40,
    GiveExperience = 0x43,
    BeVulnerable = 0x45,
    SetNpcBit = 0x47,
    Talk = 0x48,
    AnimateProp = 0x4C,
    Blurb = 0x4D,
    StartMessage = 0x4E,
    AddToMessage = 0x4F,
    OutMessage = 0x50,
    OfferTopic = 0x51,
    WithholdTopic = 0x52,
    OfferNoTopics = 0x53,
    OfferAgain = 0x54,
    AddTrainingOption = 0x55,
    ClearTrainingOptions = 0x57,
    Train = 0x58,
    SideWith = 0x59,
    SetFacing = 0x5A,
    Greet = 0x5B,
    TeachTopic = 0x5C,
    Flee = 0x5D,
    PlayAction = 0x5E,
    Jail = 0x5F,
    ClearConversation = 0x60,
    UrgentQuestion = 0x61,
    StartWorldTimer = 0x62,
    SetGlobalFlag = 0x63,
    ShowQuest = 0x66,
    MarkMap = 0x67,
    Run = 0x68,
    SetBit = 0x69,
    EquipItem = 0x6A,
    Teleport = 0x6B,
    PlayEffect = 0x6C,
    PlaySound = 0x6D,
    GoToPosition = 0x6E,
    Fade = 0x6F,
    DropItem = 0x70,
    SetHeading = 0x71,
    SetTimer = 0x72,
    SetPlayerFlag = 0x73,
    AddToPlayerFlag = 0x74,
    SubtractFromPlayerFlag = 0x75,
    GiveClass = 0x76,
    StartClassQuest = 0x77,
    Collide = 0x78,
    OfferHeraldry = 0x7B,
    Fly = 0x7C,
};

enum Function : std::uint8_t {
    Flag = 0x00,
    RandomBelow = 0x01,
    Gender = 0x02,
    Race = 0x03,
    ClassInSlot = 0x04,
    PlayerBit = 0x09,
    WorldFlag = 0x0A,
    HasItem = 0x0B,
    Gold = 0x0D,
    StandingOrLevel = 0x11,
    IsAtDestination = 0x13,
    IsLinked = 0x14,
    Mode = 0x15,
    Target = 0x16,
    TargetRange = 0x18,
    HitPoints = 0x1A,
    PartyHasItem = 0x1F,
    PlayerBitWithOthers = 0x20,
    Quest = 0x21,
    QuestOfParty = 0x22,
    NpcBit = 0x24,
    InCombat = 0x28,
    IsAlly = 0x29,
    WayToFlee = 0x2A,
    WorldTimer = 0x2B,
    GlobalFlag = 0x2C,
    Instance = 0x2D,
    IsPlayerInLevel = 0x2E,
    PartyRange = 0x2F,
    Timer = 0x30,
    PlayerFlag = 0x31,
    ClassQuestInSlot = 0x32,
    CanTakeClass = 0x33,
    Bit = 0x34,
    ShuffledDigits = 0x35,
    DigitAtPlace = 0x36,
    DifferingDigits = 0x37,
    DigitOfPlayerFlag = 0x38,
};

// The events that a script has handlers for: a player's attack has hit the NPC, the player has walked away, the player
// asks about a topic, nobody is left, the player has spoken to the NPC, and the player has ended the conversation.
constexpr std::size_t attacked = 0;
constexpr std::size_t player_gone = 1;
constexpr std::size_t topic_asked = 9;
constexpr std::size_t no_players_left = 11;
constexpr std::size_t spoken_to = 12;
constexpr std::size_t done_talking = 13;
constexpr std::size_t max_waits = 16;
// The maximum number of said lines kept until `take_lines` is called.
constexpr std::size_t max_lines = 16;
constexpr char topic_mark = '~';
// Operand values that stand for the player that the NPC deals with, for the NPC itself and for its target. From 0 to
// `level::first_placed_creature` - 1 they name a player character, and from there on a creature.
constexpr std::int32_t current_player = -1;
constexpr std::int32_t itself = -2;
constexpr std::int32_t current_target = -3;

// In this mode, and when dormant, an NPC greets nobody, unless its script is one of `can_greet_in_any_mode`.
constexpr std::int32_t no_greeting = 17;

// Scripts that the game's code treats specially (1.5C `00493850`, `004937c0`, `004939a0`).
bool can_greet_in_any_mode(std::int32_t script) {
    return script == 8 || script == 22 || script == 81 || script == 83 || script == 86 || script == 93;
}
bool can_greet_unseen(std::int32_t script) {
    constexpr std::array scripts{8, 15, 22, 25, 57, 81, 83, 86, 90, 137};
    return std::ranges::find(scripts, script) != scripts.end();
}
bool never_lets_go(std::int32_t script) {
    return script == 7 || script == 9 || script == 52 || (script >= 101 && script <= 103);
}

// What the game returns as the distance to a target when there is none.
constexpr std::int32_t range_without_target = 1000;
// Character bits: it cannot be hit, and it does not listen.
constexpr std::uint32_t unstruck = 1U << 2U;
constexpr std::uint32_t deaf = 1U << 3U;
// The distance to the player when there is none: far away.
constexpr std::int32_t no_player_range = 1'000'000;
// Ranges are in cells.
constexpr float range_unit = 1024.0F;
// Whom `findtarget` looks for, besides kinds of creatures.
constexpr std::int32_t first_player_slot = 0;
constexpr std::int32_t nearest_foe = -1;
constexpr std::int32_t whoever_attacked = -2;
constexpr std::int32_t no_destination = -2;
constexpr std::int32_t no_facing = -1;
// Positions are in tenths of a cell.
constexpr float position_unit = range_unit / 10.0F;
// A script that executes this many instructions without a wait continues in the next update.
constexpr int max_run_steps = 1000;
constexpr std::int32_t sword_of_flame = 258;
// An NPC forgets one of its `mbits` 0 to 30 this often, in seconds (1.5C `004d0d80`, Steam `004ed1c0`).
constexpr float forgetting_interval = 10.0F;
constexpr std::size_t forgettable_bits = 31;

std::int32_t wrapped(std::int64_t number) { return static_cast<std::int32_t>(static_cast<std::uint32_t>(number)); }

std::size_t action_of(const NpcInstruction& play_action) {
    return static_cast<std::size_t>(std::max(play_action.operands[0].value, 0));
}

data::Character* character_of(const NpcScript::Situation& situation) {
    return situation.player ? situation.player->character : nullptr;
}

std::uint32_t bit(std::int32_t number) { return 1U << (static_cast<std::uint32_t>(number) % 32U); }

const Fellow* fellow(const NpcScript::Situation& situation, std::uint32_t number) {
    const auto found = std::ranges::find(situation.creatures, number, &Fellow::number);
    return found != situation.creatures.end() ? &*found : nullptr;
}

bool is_among(const std::vector<std::string>& texts, std::string_view text) {
    return std::ranges::any_of(texts, [&](const auto& each) { return formats::same_ignoring_case(each, text); });
}

// Only for a letter from a to z, as the game does it.
std::string capitalized(std::string text) {
    if (!text.empty() && text.front() >= 'a' && text.front() <= 'z') {
        text.front() = static_cast<char>(text.front() - 'a' + 'A');
    }
    return text;
}

} // namespace

void NpcScript::update(float seconds, const Situation& situation) {
    for (auto& timer : state_.timers) {
        timer = std::max(timer - seconds, 0.0F);
    }
    if (state_.orders.gone) {
        return;
    }
    if ((forgetting_clock_ += seconds) > forgetting_interval) {
        forgetting_clock_ = 0.0F;
        situation.flags.npc_bits(number_) &= ~(1U << random_below(situation.random, forgettable_bits));
    }
    if (auto& target = situation.behaviour.target; target) {
        if (const auto* whom = fellow(situation, *target); whom == nullptr || !whom->alive) {
            target.reset();
        }
    }
    // Nobody has taken what it said in the updates before.
    if (std::ranges::any_of(state_.lines, &Line::overhead)) {
        expired_overhead_count_ = state_.overhead.size();
    }
    if (std::exchange(state_.alone, false) && state_.handlers[no_players_left]) {
        run(*state_.handlers[no_players_left], situation);
    }
    if (std::exchange(state_.goes, false)) {
        state_.waits.clear();
        if (state_.handlers[player_gone]) {
            run(*state_.handlers[player_gone], situation);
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
    const auto over = state_.overhead.begin() + static_cast<std::ptrdiff_t>(std::exchange(expired_overhead_count_, 0));
    const std::vector goes_on_from(state_.overhead.begin(), over);
    state_.overhead.erase(state_.overhead.begin(), over);
    for (const auto next : goes_on_from) {
        run(next, situation);
    }
    if (const auto reply = std::exchange(state_.answered, std::nullopt);
        reply && state_.awaits && *reply < state_.replies.size()) {
        // 1.5C `004c7c10`.
        show(state_.replies[*reply], false, situation);
        state_.lines.back().kind = Line::Kind::Player;
        state_.reply = *reply;
        state_.replies.clear();
        run(*std::exchange(state_.awaits, std::nullopt), situation);
    }
    if (auto topic = std::exchange(state_.asked, std::nullopt); topic && state_.talks) {
        if (auto* character = character_of(situation); character != nullptr && !is_among(state_.offered, *topic)) {
            for (auto& known : character->dialogue_states[number_].topics) {
                known.asked = known.asked || formats::same_ignoring_case(known.word, *topic);
            }
        }
        // 1.5C `004c7d40`.
        add({.text = capitalized(*topic), .kind = Line::Kind::Player});
        if (state_.handlers[topic_asked]) {
            state_.keyword = std::move(*topic);
            run(*state_.handlers[topic_asked], situation);
        }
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
    mind_player(situation);
}

bool NpcScript::can_be_struck() const { return (state_.bits & unstruck) == 0; }

void NpcScript::link() {
    state_.left = state_.left && state_.linked;
    state_.linked = true;
}

bool NpcScript::listens() const { return !state_.orders.gone && (state_.bits & deaf) == 0; }

// The mimic script only hears from where a chest can be opened (1.5C `00494bf0`).
float NpcScript::hearing_range() const { return number_ == 139 ? 2048.0F : 4096.0F; }

bool NpcScript::can_hear_unseen() const { return number_ != 8 && can_greet_unseen(number_); }

// Steam `0044b3c0`, `00453d80`.
float NpcScript::conversation_range() const {
    constexpr std::array far{55, 90, 96};
    constexpr std::array farthest{59, 101, 102, 103, 121, 122, 132, 134, 137, 147};
    const auto is_one_of = [this](const auto& scripts) { return std::ranges::find(scripts, number_) != scripts.end(); };
    const float reach = is_one_of(far) ? 8192.0F : is_one_of(farthest) ? 20480.0F : 4096.0F;
    return reach + 256.0F;
}

bool NpcScript::speak(const Player& player) {
    state_.spoken_to = listens() && player.distance <= hearing_range() && (player.in_sight || can_hear_unseen());
    return state_.spoken_to;
}

void NpcScript::mind_player(const Situation& situation) {
    const auto& behaviour = situation.behaviour;
    const auto nobody = Player{std::numeric_limits<float>::infinity()};
    const auto player = situation.player.value_or(nobody);
    if (state_.linked) {
        if (!state_.left && player.distance > state_.goodbye_range && !never_lets_go(number_)) {
            state_.left = true;
            state_.goes = true;
        }
        return;
    }
    const bool can_greet_now = can_greet_in_any_mode(number_) ||
                               (behaviour.mode != Behaviour::dormant && behaviour.mode != no_greeting);
    const bool greets_provoked = (state_.bits & 1U) != 0;
    if (can_greet_now && (!behaviour.provoked || greets_provoked) && player.distance < state_.greeting_range &&
        (player.in_sight || can_greet_unseen(number_))) {
        greet();
    }
}

void NpcScript::greet() {
    state_.linked = true;
    if (state_.waits.size() < max_waits) {
        state_.waits.push_back({0, 0.0F, true});
    }
}

void NpcScript::wait(std::size_t next, float seconds) {
    if (state_.waits.size() < max_waits) {
        state_.waits.push_back({next, seconds, false});
    }
}

void NpcScript::run(std::size_t from, const Situation& situation) {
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

std::string_view NpcScript::text(const NpcOperand& operand) const {
    const auto& texts = operand.kind == NpcOperand::Kind::Keyword ? texts_.keywords : texts_.messages;
    const auto index = static_cast<std::size_t>(operand.value);
    return operand.value >= 0 && index < texts.size() ? std::string_view(texts[index]) : std::string_view();
}

const std::string* NpcScript::keyword_for(std::string_view topic) const {
    const auto found = std::ranges::find_if(
        texts_.keywords, [&](const std::string& keyword) { return formats::same_ignoring_case(keyword, topic); });
    return found != texts_.keywords.end() ? &*found : nullptr;
}

void NpcScript::withhold(std::string_view topic) {
    if (is_among(state_.offered, topic) && !is_among(state_.withheld, topic)) {
        state_.withheld.emplace_back(topic);
    }
}

void NpcScript::show(std::string_view marked, bool overhead, const Situation& situation,
                     std::optional<std::int32_t> message) {
    Line line{{}, overhead, message};
    for (bool is_topic = false; !marked.empty(); is_topic = !is_topic) {
        const auto part = marked.substr(0, marked.find(topic_mark));
        line.text += part;
        const bool closed = part.size() < marked.size();
        if (auto* character = character_of(situation); character != nullptr && is_topic && closed) {
            character->learn(number_, part);
        }
        marked.remove_prefix(std::min(part.size() + 1, marked.size()));
    }
    add(std::move(line));
}

void NpcScript::add(Line line) {
    if (state_.lines.size() == max_lines) {
        state_.lines.erase(state_.lines.begin());
    }
    state_.lines.push_back(std::move(line));
}

bool NpcScript::tell(std::string_view marked, const Situation& situation, std::optional<std::int32_t> message) {
    if (situation.player) {
        show(marked, false, situation, message);
        state_.awaits = next_;
        state_.read = false;
    }
    return false;
}

void NpcScript::take_back() {
    state_.awaits.reset();
    state_.read = false;
    state_.replies.clear();
    state_.answered.reset();
    state_.overhead.clear();
    expired_overhead_count_ = 0;
}

// shortcut: the nearest foe in sight is taken; the game also weighs the level of each and prefers one that the NPC
// faces (1.5C `00494f20`). Read that with the first character that picks the wrong one of two.
void NpcScript::find_creature(std::int32_t whom, float range, const Situation& situation) {
    auto& behaviour = situation.behaviour;
    const bool is_foe = whom == nearest_foe;
    if (is_foe) {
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
        const bool sought = is_foe ? other.hostile && !other.ally : std::int32_t{other.kind} == whom;
        if (other.number == self->number || !other.alive || !sought) {
            continue;
        }
        const float away = length(other.feet - self->feet);
        if (away < range && (!is_foe || !situation.sees || situation.sees(other))) {
            if (!is_foe && behaviour.target == other.number) {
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

std::vector<NpcScript::Topic> NpcScript::topics(const data::Character& character) const {
    std::vector<Topic> topics;
    if (!state_.talks || state_.holds_topics) {
        return topics;
    }
    for (const auto& offered : state_.offered) {
        if (!is_among(state_.withheld, offered)) {
            topics.push_back({offered, Topic::Kind::Offered});
        }
    }
    if (const auto known = character.dialogue_states.find(number_); known != character.dialogue_states.end()) {
        for (const auto& topic : std::views::reverse(known->second.topics)) {
            const auto* keyword = keyword_for(topic.word);
            if (keyword != nullptr && !is_among(state_.offered, *keyword)) {
                topics.push_back({*keyword, topic.asked ? Topic::Kind::Asked : Topic::Kind::New});
            }
        }
    }
    std::ranges::stable_sort(topics, {}, [](const Topic& topic) {
        return std::pair(topic.kind, topic.kind == Topic::Kind::Asked ? formats::lower(topic.text) : std::string());
    });
    return topics;
}

std::set<std::size_t> NpcScript::actions() const {
    std::set<std::size_t> actions;
    for (const auto& instruction : code_) {
        if (instruction.opcode == PlayAction) {
            actions.insert(action_of(instruction));
        }
    }
    return actions;
}

std::vector<std::uint16_t> NpcScript::equipped_items() const { return formats::npc_equipped_items(code_); }

bool NpcScript::step(const NpcInstruction& instruction, const Situation& situation) {
    const auto& operands = instruction.operands;
    const auto operand = [&](std::size_t i) { return value(operands[i], situation); };
    const auto flag = [&] { return state_.flags.data() + (static_cast<std::uint32_t>(operand(0)) % state_.flags.size()); };
    const auto position = [&] {
        const auto at = [&](std::size_t i) { return static_cast<float>(operand(i)) * position_unit; };
        return Destination{operand(0), std::nullopt, {at(1), at(2), at(3)}};
    };
    const auto player_flag = [&] {
        return state_.player_flags.data() + (static_cast<std::uint32_t>(operand(0)) % state_.player_flags.size());
    };
    const auto set_bit = [&](std::uint32_t& bits, std::size_t first = 0) {
        bits = operand(first + 1) != 0 ? bits | bit(operand(first)) : bits & ~bit(operand(first));
    };
    const auto jump = [&](std::int32_t offset) { next_ = index_of(offset); };
    auto& behaviour = situation.behaviour;
    auto& shared = situation.flags.script_state;
    auto* character = character_of(situation);
    switch (instruction.opcode) {
    case formats::npc_opcode_end: return false;
    // A question without replies is a message, as in the game.
    case Question:
    case UrgentQuestion:
        if (situation.player && !operands.empty()) {
            state_.replies.clear();
            for (const auto& reply : std::span(operands).subspan(1)) {
                state_.replies.emplace_back(text(reply));
            }
            return tell(text(operands[0]), situation, operands[0].value);
        }
        return false;
    case ContinueByReply:
        if (state_.reply < operands.size()) {
            jump(operand(state_.reply));
        }
        break;
    case Message: return tell(text(operands[0]), situation, operands[0].value);
    case StartMessage: state_.in_parts = text(operands[0]); break;
    case AddToMessage: state_.in_parts += text(operands[0]); break;
    case OutMessage: return tell(std::exchange(state_.in_parts, {}) + std::string(text(operands[0])), situation);
    case Blurb:
        show(text(operands[0]), true, situation, operands[0].value);
        state_.overhead.push_back(*next_);
        return false;
    case AskedAbout:
        if (formats::same_ignoring_case(text(operands[0]), state_.keyword)) {
            next_ = *next_ + 1;
        }
        break;
    // 1.5C `004ab750`.
    case Talk:
        state_.talks = operand(0) != 0 && situation.player.has_value();
        if (state_.talks) {
            add({.kind = Line::Kind::Cleared});
        }
        break;
    case HoldTopics: state_.holds_topics = operand(0) != 0; break;
    case TakeBackMessages: take_back(); break;
    case ClearConversation: add({.kind = Line::Kind::Cleared}); break;
    case OfferNoTopics:
        state_.offered.clear();
        state_.withheld.clear();
        break;
    // 1.5C `004c6100`.
    case OfferTopic:
        if (const auto* keyword = keyword_for(text(operands[0]))) {
            state_.offered.push_back(*keyword);
        }
        break;
    case WithholdTopic: withhold(text(operands[1])); break;
    case OfferAgain:
        std::erase_if(state_.withheld,
                      [&](const auto& each) { return formats::same_ignoring_case(each, text(operands[0])); });
        break;
    case TeachTopic:
        if (character != nullptr) {
            character->learn(operand(1) == itself ? number_ : operand(1), text(operands[2]));
        }
        break;
    case GiveItem:
        if (character != nullptr) {
            character->give(operand(0));
            given_.push_back(operand(0));
            add({.kind = Line::Kind::ItemGiven, .number = operand(0)});
        }
        break;
    case TakeItem:
        if (character != nullptr) {
            // 1.5C `004caed0`, Steam `004e8950`. Only script 64 takes it: in 1.5C that keyword is the return of the
            // sword, in Steam another topic.
            if (operand(0) == sword_of_flame) {
                withhold(text({NpcOperand::Kind::Keyword, 9, 0, {}}));
            }
            character->take(operand(0));
            add({.kind = Line::Kind::ItemTaken, .number = operand(0)});
        }
        break;
    case DropItem:
        if (const auto item = operand(0); item > 0) {
            dropped_.push_back(static_cast<std::uint16_t>(item));
        }
        break;
    // 1.5C `0047ee90`, `0047ef60`; Steam `00499d00`, `00499e80`.
    case EquipItem:
        if (const auto item = operand(0); item > 0 && item <= 0xFFFF) {
            auto& equipped = state_.orders.equipped;
            const auto worn = std::ranges::find(equipped, item);
            if (operand(1) == 0 && worn != equipped.end()) {
                equipped.erase(worn);
            } else if (operand(1) != 0 && worn == equipped.end()) {
                equipped.push_back(static_cast<std::uint16_t>(item));
            }
        }
        break;
    // The NPC gives even what it does not have.
    case GiveGold:
        if (character != nullptr) {
            character->gold = wrapped(std::int64_t{character->gold} + operand(0));
            state_.gold = std::max(wrapped(std::int64_t{state_.gold} - operand(0)), 0);
            add({.kind = Line::Kind::GoldGiven, .number = operand(0)});
        }
        break;
    case TakeGold:
        if (character != nullptr) {
            const auto taken = std::min(operand(0), character->gold);
            character->gold -= taken;
            state_.gold = wrapped(std::int64_t{state_.gold} + taken);
            add({.kind = Line::Kind::GoldTaken, .number = taken});
        }
        break;
    // The dead gain none.
    case GiveExperience:
        if (character != nullptr && character->hit_points > 0) {
            experience_ = wrapped(std::int64_t{experience_} + operand(1));
            add({.kind = Line::Kind::Experience, .number = operand(1)});
        }
        break;
    case SetQuest:
        if (const auto quest = operand(1); character != nullptr && data::Character::is_valid_quest(quest)) {
            character->quests[static_cast<std::size_t>(quest)] = static_cast<std::int8_t>(operand(2));
        }
        break;
    case ShowQuest:
        if (character != nullptr) {
            state_.shown_quest = operand(0);
        }
        break;
    // The script does not wait for the choice (1.5C `004aa9a0`, Steam `004c4c10`).
    case OfferHeraldry:
        if (const auto rank = operand(0);
            character != nullptr && rank > 0 && !rules::offered_heraldries(*character, rank).empty()) {
            character->heraldry_offer = rank;
        }
        break;
    case ChangeStat: change_stat(operand(0), operand(1), operand(2), character); break;
    // 1.5C `004caed0`, Steam `004e8950`: a class goes into an empty slot, and a class that is given also into the
    // slot that holds its open quest. The ability that comes with it makes no line of the conversation.
    case GiveClass:
    case StartClassQuest:
        if (const auto slot = static_cast<std::uint32_t>(operand(0));
            character != nullptr && slot < character->classes.size()) {
            const bool is_given = instruction.opcode == GiveClass;
            const auto number = static_cast<std::int8_t>(operand(1));
            auto& held = character->classes[slot];
            if (held != 0 && !(is_given && held == -number)) {
                break;
            }
            held = is_given ? number : static_cast<std::int8_t>(-number);
            if (const auto ability = is_given && growth_ ? growth_->ability_of_class(number) : 0; ability != 0) {
                character->give(ability);
                given_.push_back(ability);
            }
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
    case SetPlayerBit:
    case SetBitOfParty:
        if (character != nullptr) {
            set_bit(character->dialogue_states[number_].flags);
        }
        break;
    case SetPlayerBitWithOthers:
        if (character != nullptr) {
            set_bit(character->dialogue_states[operand(0) == itself ? number_ : operand(0)].flags, 1);
        }
        break;
    case SetTimer:
        state_.timers[static_cast<std::uint32_t>(operand(0)) % state_.timers.size()] = static_cast<float>(operand(1));
        break;
    case SetPlayerFlag: *player_flag() = operand(1); break;
    case AddToPlayerFlag: *player_flag() = wrapped(std::int64_t{*player_flag()} + operand(1)); break;
    case SubtractFromPlayerFlag: *player_flag() = wrapped(std::int64_t{*player_flag()} - operand(1)); break;
    case SetWorldFlag: situation.flags.set(operand(0), operand(1), operand(2)); break;
    // 1.5C `004caed0`, Steam `004e8950`: a number out of range changes nothing.
    case SetNpcBit:
        if (const auto number = operand(0); number >= 0 && number < 32) {
            set_bit(situation.flags.npc_bits(number_));
        }
        break;
    case StartWorldTimer:
        if (const auto number = static_cast<std::uint32_t>(operand(0)); number < shared.timers.size()) {
            shared.timers[number] = static_cast<float>(operand(1));
        }
        break;
    case SetGlobalFlag:
        if (const auto number = static_cast<std::uint32_t>(operand(0)); number < shared.global_flags.size()) {
            shared.global_flags[number] = operand(1);
        }
        break;
    case HandleEvent:
        if (const auto event = static_cast<std::uint32_t>(operand(0)); event < state_.handlers.size()) {
            state_.handlers[event] = index_of(operand(1));
        }
        break;
    // 1 to 7 name other player characters, who do not exist yet.
    case DropWaits:
        if (const auto whose = operand(0); whose < 1 || whose > 7) {
            state_.waits.clear();
        }
        break;
    case SetGreetingRange: state_.greeting_range = static_cast<float>(operand(0)); break;
    case SetGoodbyeRange: state_.goodbye_range = static_cast<float>(operand(0)); break;
    case Greet: greet(); break;
    case Goodbye: state_.said_goodbye = state_.linked; break;
    case SetMode: {
        const auto mode = operand(0);
        behaviour.is_stationary = mode == Behaviour::stays;
        if (behaviour.mode != Behaviour::dormant && behaviour.mode != Behaviour::waking && behaviour.mode != mode) {
            behaviour.mode = mode;
            state_.action = level::creature_action::stand;
        }
        break;
    }
    case Attack:
        if (situation.player) {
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
    // 1.5C `004caed0`, Steam `004e8950`: it attacks at once.
    case FightFoe:
        if (!behaviour.target) {
            behaviour.has_target = situation.player.has_value();
        }
        attacks_ = behaviour.has_target || behaviour.target;
        break;
    case CastSpell:
        if (behaviour.has_target || behaviour.target) {
            spell_ = static_cast<std::uint16_t>(operand(0));
        }
        break;
    case FindTarget: {
        const auto whom = operand(0);
        const auto& them = situation.player;
        const float range = static_cast<float>(operand(1)) * range_unit;
        if (whom == whoever_attacked) {
            behaviour.ignores = false;
            behaviour.provoked = behaviour.provoked || them;
            behaviour.has_target = them && (behaviour.has_target || them->noticed);
            if (behaviour.has_target) {
                behaviour.target.reset();
            }
        } else if (whom == first_player_slot) {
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
    // player whose ally it becomes (1.5C `004caed0`).
    case SideWith: {
        const auto with = operand(0);
        behaviour.ally = with > 0;
        if (with > 0) {
            if (behaviour.follows) {
                behaviour.follows = level::player_number;
            }
            break;
        }
        behaviour.follows.reset();
        const auto followed = std::ranges::find_if(situation.creatures, [&](const Fellow& other) {
            return with < 0 && other.alive && std::int32_t{other.kind} == -with;
        });
        if (followed != situation.creatures.end()) {
            behaviour.follows = followed->number;
        }
        break;
    }
    case BeVulnerable: state_.orders.cannot_be_hurt = operand(0) != 0; break;
    case Flee: state_.orders.flees = operand(0) != 0; break;
    case Collide: state_.orders.collides = operand(0) != 0; break;
    case SetHeading: heading_ = static_cast<float>(operand(0)); break;
    // 1.5C `0041c600`, Steam `00428bb0`.
    case Suicide:
        state_.orders.cannot_be_hurt = false;
        kills_itself_ = true;
        break;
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
    // shortcut: the spell that it can name is left out, which no script of the game does. Launch it once a mod does.
    case PlayEffect:
        if (const auto kind = operand(0); std::in_range<std::uint8_t>(kind)) {
            commands_.emplace_back(ShownEffect{static_cast<std::uint8_t>(kind), operand(1)});
        }
        break;
    case PlaySound: commands_.emplace_back(Sound{operand(0)}); break;
    // 1.5C `004caed0`, `0053c930`; Steam `004e8950`, `0056fb50`. The operands are the record of the prop, its level
    // and the action.
    case AnimateProp: {
        const auto object = std::int64_t{operand(1)} * formats::SceneObjectId::ids_per_level + operand(0);
        commands_.emplace_back(AnimatedProp{static_cast<std::uint32_t>(object), operand(2)});
        break;
    }
    // Nothing in the game comes of these: docs/systems/npc-scripts.md, "Instructions that do nothing".
    case AddTrainingOption:
    case ClearTrainingOptions:
    case Train:
    case Jail:
    case MarkMap:
    // shortcut: whether the NPC trades is not kept, as only `tradepc` asks for it; keep it once NPCs trade.
    case SetTrading: break;
    default: note_unknown(formats::npc_opcode_name(instruction.opcode), "instruction", instruction.opcode); break;
    }
    return true;
}

std::optional<std::size_t> NpcScript::index_of(std::int32_t offset) const {
    const auto to = std::ranges::lower_bound(code_, static_cast<std::uint32_t>(offset), {}, &NpcInstruction::offset);
    return to != code_.end() && to->offset == static_cast<std::uint32_t>(offset)
               ? std::optional(static_cast<std::size_t>(to - code_.begin()))
               : std::nullopt;
}

std::int32_t NpcScript::value(const NpcOperand& operand, const Situation& situation) {
    return operand.kind == NpcOperand::Kind::Call ? call(operand, situation) : operand.value;
}

void NpcScript::note_unknown(std::string_view keyword, std::string_view kind, std::uint8_t number) {
    if (unknown_keywords_.contains(keyword)) {
        return;
    }
    auto name = keyword.empty() ? std::string(kind) + ' ' + std::to_string(number) : std::string(keyword);
    if (unknown_keywords_.insert(name).second) {
        unreported_keywords_.push_back(std::move(name));
    }
}

// 1.5C `004caed0`, Steam `004e8950`.
// shortcut: only the stats and the forms that a script of the game uses (docs/systems/npc-scripts.md, `setpcdata`);
// build the others once a mod uses one.
void NpcScript::change_stat(std::int32_t who, std::int32_t stat, std::int32_t number, data::Character* character) {
    constexpr std::int32_t hit_points = 1;
    constexpr std::int32_t raised_attribute = 3;
    constexpr std::int32_t lowered_attribute = 4;
    constexpr std::int32_t gained_heraldry = 5;
    constexpr std::int32_t current_player_by_five = -4;
    constexpr int max_attribute = 1000;
    if (stat == hit_points) {
        if (who == itself && number >= 0) {
            commands_.emplace_back(Heal{number});
        }
        return;
    }
    // Here -3 is the player too, not the target: the one whom the game tells nothing.
    const bool is_told = who == current_player || who == current_player_by_five;
    if (character == nullptr || !(is_told || who == current_target || who == first_player_slot) || number < 0) {
        return;
    }
    const auto index = static_cast<std::size_t>(number);
    if (stat == gained_heraldry) {
        if (index < data::Character::heraldry_count && ((character->heraldries >> index) & 1U) == 0) {
            character->add_heraldry(index);
            add({.kind = Line::Kind::HeraldryGained, .number = number});
        }
        return;
    }
    if ((stat != raised_attribute && stat != lowered_attribute) || index >= character->attributes.size()) {
        return;
    }
    const bool is_raised = stat == raised_attribute;
    auto& attribute = character->attributes[index];
    if (is_raised ? attribute >= max_attribute : attribute <= 1) {
        return;
    }
    const int change = !is_raised ? -1 : who == current_player_by_five ? 5 : 1;
    attribute = static_cast<std::int16_t>(std::min(attribute + change, max_attribute));
    if (is_told) {
        add({.kind = is_raised ? Line::Kind::AttributeGained : Line::Kind::AttributeLost,
             .number = number,
             .value = attribute});
    }
}

std::int32_t NpcScript::call(const NpcOperand& function, const Situation& situation) {
    const auto argument = [&](std::size_t i = 0) {
        return i < function.arguments.size() ? std::int32_t{function.arguments[i]} : 0;
    };
    const auto index = static_cast<std::uint32_t>(argument());
    const auto range_or_default = [&](bool known, std::int32_t otherwise) {
        return known && situation.player ? static_cast<std::int32_t>(situation.player->distance / range_unit)
                                         : otherwise;
    };
    const auto* character = character_of(situation);
    const auto* self = fellow(situation, situation.number);
    const auto& behaviour = situation.behaviour;
    const auto& shared = situation.flags.script_state;
    const auto* target = behaviour.target ? fellow(situation, *behaviour.target) : nullptr;
    // What a number says of a player character or of a creature: the player that the NPC deals with, the NPC itself,
    // its target, or one by its number. 0 for somebody who is not there.
    const auto of = [&](std::int32_t who, auto&& player_value, auto&& creature_value) -> std::int32_t {
        const auto first_creature = std::int32_t{level::first_placed_creature};
        const Fellow* creature = who == itself                ? self
                                 : who == current_target          ? target
                                 : who >= first_creature      ? fellow(situation, static_cast<std::uint32_t>(who))
                                                              : nullptr;
        if (creature != nullptr) {
            return creature_value(*creature);
        }
        const bool is_player =
            who == current_target ? behaviour.has_target : who >= current_player && who < first_creature;
        return is_player && character != nullptr ? player_value(*character) : 0;
    };
    // Only the player can be asked about: the result is 0 without one, or for any other `who`.
    const auto current_player_value = [&](std::int32_t who, auto&& what) {
        return character != nullptr && who > itself ? static_cast<std::int32_t>(what(*character)) : 0;
    };
    const auto player_bit = [&](std::int32_t script, std::int32_t number) {
        if (character == nullptr) {
            return 0;
        }
        const auto known = character->dialogue_states.find(script);
        return known != character->dialogue_states.end() && (known->second.flags & bit(number)) != 0 ? 1 : 0;
    };
    const auto quest = [&](std::int32_t number) {
        return character != nullptr && data::Character::is_valid_quest(number)
                   ? std::int32_t{character->quests[static_cast<std::size_t>(number)]}
                   : 0;
    };
    // The player flag that an argument names.
    const auto player_flag = [&](std::size_t i) {
        return state_.player_flags[static_cast<std::uint32_t>(argument(i)) % state_.player_flags.size()];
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
    // An NPC that is not among the creatures counts as unhurt.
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
    // The argument -1 means the current player.
    case InCombat: return situation.player && situation.player->in_combat && argument() <= 0 ? 1 : 0;
    case TargetRange:
        return target != nullptr && self != nullptr
                   ? static_cast<std::int32_t>(length(target->feet - self->feet) / range_unit)
                   : range_or_default(behaviour.has_target, range_without_target);
    case PartyRange: return range_or_default(true, no_player_range);
    // The argument -1 means any player.
    case IsLinked: return state_.linked && argument() <= 0 ? 1 : 0;
    case WorldFlag: return situation.flags.get(argument(0), argument(1));
    case NpcBit: return static_cast<std::int32_t>((situation.flags.npc_bits(number_) >> (index % 32U)) & 1U);
    // In milliseconds. 0 for a timer that does not run, and for a number out of range.
    case WorldTimer:
        return index < shared.timers.size() ? static_cast<std::int32_t>(shared.timers[index] * 1000.0F) : 0;
    case GlobalFlag: return index < shared.global_flags.size() ? shared.global_flags[index] : 0;
    case PlayerFlag: return state_.player_flags[index % state_.player_flags.size()];
    case Instance: return instance_;
    // 1.5C `004c9610`, `00417580`; Steam `004e4870`, `0041d2f0`.
    // shortcut: the player's level is the only one that runs, ask for the level of each player once several run.
    case IsPlayerInLevel: return situation.player && argument() == situation.player_level ? 1 : 0;
    case Timer: return static_cast<std::int32_t>(state_.timers[index % state_.timers.size()] * 1000.0F);
    case Bit: return static_cast<std::int32_t>((state_.bits >> (index % 32U)) & 1U);
    case PlayerBit: return player_bit(number_, argument());
    case PlayerBitWithOthers: return player_bit(argument() == itself ? number_ : argument(), argument(1));
    case HasItem:
    case PartyHasItem: return character != nullptr && character->carries(argument()) ? 1 : 0;
    case Quest: return quest(argument(1));
    // With a value of 0, this asks whether nobody has started the quest.
    case QuestOfParty: return quest(argument()) == argument(1) ? 1 : 0;
    case Gender:
        return current_player_value(argument(), [](const data::Character& who) { return who.is_female ? 1 : 0; });
    case Race: return current_player_value(argument(), [](const data::Character& who) { return who.race; });
    // Below 0 while the quest for the class is open (1.5C `004c9610`, Steam `004e4870`).
    case ClassInSlot:
        return current_player_value(-1, [&](const data::Character& who) {
            return index < who.classes.size() ? int{who.classes[index]} : 0;
        });
    case ClassQuestInSlot:
        return current_player_value(-1, [&](const data::Character& who) {
            return index < who.classes.size() ? std::max(-who.classes[index], 0) : 0;
        });
    case CanTakeClass:
        return growth_ && character != nullptr &&
                       growth_->can_take_class(*character, index, static_cast<std::uint32_t>(argument(1)),
                                               static_cast<std::uint32_t>(argument(2)))
                   ? 1
                   : 0;
    // The player's level in the Steam version (`004e4870`). In the Collector's Edition the player's standing with
    // the NPC, from -100 to 100 (`004c9610`).
    // shortcut: the standing is not kept and is 0, as no instruction of a shipped script changes it; keep it once a
    // mod uses instructions 0x1E and 0x1F.
    case StandingOrLevel: return growth_ && growth_->is_steam_version() && character != nullptr ? character->level : 0;
    // The riddle of script 84 keeps the order that it drew and the player's answers in two player flags: a decimal
    // digit for each answer, the first one in the ones' place (1.5C `004c9610`, Steam `004e4870`).
    case ShuffledDigits: {
        // The game's buffers hold 32 digits.
        const auto count = static_cast<std::size_t>(std::clamp(argument(), 0, 32));
        std::array<bool, 32> is_drawn{};
        std::uint32_t digits = 0;
        std::uint32_t place = 1;
        for (std::size_t drawn = 0; drawn < count;) {
            const auto digit = random_below(situation.random, count);
            if (!std::exchange(is_drawn[digit], true)) {
                digits += static_cast<std::uint32_t>(digit + 1) * place;
                place *= 10;
                ++drawn;
            }
        }
        return wrapped(digits);
    }
    case DigitAtPlace: {
        auto digit = static_cast<std::uint32_t>(argument(1));
        // From 32 places on, nothing of the digit is left in the 32 bits of the game's number.
        for (auto places = std::min(player_flag(0), 32); places > 0; --places) {
            digit *= 10;
        }
        return wrapped(digit);
    }
    // Only the digits of the first number are gone through.
    case DifferingDigits: {
        std::int32_t count = 0;
        for (auto left = player_flag(0), right = player_flag(1); left != 0; left /= 10, right /= 10) {
            count += left % 10 != right % 10 ? 1 : 0;
        }
        return count;
    }
    // The places are counted from 1.
    case DigitOfPlayerFlag: {
        auto digits = player_flag(0);
        for (auto place = argument(1); place > 1; --place) {
            digits /= 10;
        }
        return digits % 10;
    }
    default:
        note_unknown(formats::npc_function_name(function.function), "function", function.function);
        return 0;
    }
}

} // namespace odl::simulation
