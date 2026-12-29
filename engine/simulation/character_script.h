#pragma once

#include "engine/data/character.h"
#include "engine/data/segment_state.h"
#include "engine/formats/npc_script.h"
#include "engine/formats/vec3.h"
#include "engine/simulation/world_flags.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace odl::simulation {

using data::Behaviour;

// The script of a talking character: docs/systems/npc-scripts.md. Its texts are UTF-8.
// shortcut: a question that it asks a player waits for ever, and every instruction about gold,
// trade, classes and other creatures is passed over; the whole interpreter takes its place once
// there is a party.
class CharacterScript {
public:
    struct Texts {
        std::vector<std::string> messages;
        // What `talkkey` compares with.
        std::vector<std::string> keywords;
    };

    using Line = data::ScriptState::Line;
    using Destination = data::ScriptState::Destination;
    using Orders = data::ScriptState::Orders;

    struct Topic {
        std::string text;
        bool asked = false;

        bool operator==(const Topic&) const = default;
    };

    // The member of the party, as the character has them before it.
    struct Member {
        // Between the middles of the two, in world units.
        float distance = 0;
        bool in_sight = false;
        // In sight, and in front of it or so near that it notices them.
        bool noticed = false;
        // What they are, have and know. Without it they have nothing, and nothing is kept of them.
        data::Character* character = nullptr;
    };

    struct Situation {
        Behaviour& behaviour;
        WorldFlags& flags;
        std::minstd_rand& random;
        // Whether the character is within so many world units of its destination.
        std::function<bool(float range)> at_destination;
        std::optional<Member> member;
    };

    // `instance` tells the characters of one script apart: the second option of the record that
    // places one. `number` is the script's own, by which the game makes some exceptions.
    CharacterScript(std::vector<formats::NpcInstruction> code, std::int32_t instance, std::int32_t number = 0,
                    Texts texts = {})
        : code_(std::move(code)), texts_(std::move(texts)), instance_(instance), number_(number) {}

    void update(float seconds, const Situation& situation);
    // The member speaks to the character. False when they are out of its reach or it does not listen.
    bool speak(const Member& member);
    // Whether a blow can strike it. One that none can is still told of each (1.5C `00418600`).
    bool can_be_struck() const;
    // A blow of the member's has met it.
    void be_attacked() { state_.attacked = true; }
    // The member has read what it said last, and it goes on.
    void read_on() { state_.read = waits_to_be_read(); }
    // The member asks about one of `topics`, having read what was said.
    void ask(std::string topic) {
        read_on();
        state_.asked = std::move(topic);
    }
    // The member ends the conversation, having read what was said.
    void leave() {
        read_on();
        state_.done = true;
    }

    // Whether it is in a conversation with the member, and whether it says no more until they have read on.
    bool talks() const { return state_.talks; }
    bool waits_to_be_read() const { return state_.awaits.has_value(); }
    // What the member can ask it about now: what it offers by itself, then what they have not asked
    // yet, then the rest, each by the alphabet.
    std::vector<Topic> topics(const data::Character& member) const;
    // What it has said since this was last asked, the oldest first, and the quest that it has shown.
    std::vector<Line> take_lines() { return std::exchange(state_.lines, {}); }
    std::optional<std::int32_t> take_shown_quest() { return std::exchange(state_.shown_quest, std::nullopt); }

    const Orders& orders() const { return state_.orders; }
    std::int32_t number() const { return number_; }
    // Whether the member of the party takes part in what the character does, and has not gone away since.
    bool is_with_member() const { return state_.linked && !state_.left; }
    // The action that the script has last asked for, once.
    std::optional<std::size_t> take_action() { return std::exchange(state_.action, std::nullopt); }
    // Every action that it may ask for.
    std::set<std::size_t> actions() const;

    // What a saved game has of it, and how it goes on from there.
    const data::ScriptState& state() const { return state_; }
    void resume(const data::ScriptState& state) { state_ = state; }

private:
    // Greets the member once they are near, and notes when they have gone away again.
    void mind_member(const Situation& situation);
    void greet();
    // Has the member take part in what the character does, as an event of theirs does.
    void link();
    void wait(std::size_t next, float seconds);
    // Goes on from an instruction until one suspends the script.
    void run(std::size_t from, const Situation& situation);
    // Does one instruction. False when it suspends the script.
    bool step(const formats::NpcInstruction& instruction, const Situation& situation);
    std::optional<std::size_t> index_of(std::int32_t offset) const;
    std::int32_t value(const formats::NpcOperand& operand, const Situation& situation) const;
    std::int32_t call(const formats::NpcOperand& function, const Situation& situation) const;
    // Of a message or a keyword. Empty for one that the script does not have.
    std::string_view text(const formats::NpcOperand& operand) const;
    // Has the member see a text, and learn the topics that it marks.
    void show(std::string_view marked, bool overhead, const Situation& situation);
    // Shows a message, and waits for the member to have read it. False without a member.
    bool tell(std::string_view marked, const Situation& situation);

    std::vector<formats::NpcInstruction> code_;
    Texts texts_;
    std::int32_t instance_ = 0;
    std::int32_t number_ = 0;
    // The index of the next instruction, while it runs.
    std::optional<std::size_t> next_;
    data::ScriptState state_;
};

} // namespace odl::simulation
