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
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace odl::simulation {

using data::Behaviour;

// A creature of the scene, as the others see it.
struct Fellow {
    // `level::Creature::number` and `kind`.
    std::uint32_t number = 0;
    std::uint16_t kind = 0;
    // The position of its feet in world units, and the height of its body.
    formats::Vec3 feet;
    float height = 0;
    std::int32_t hit_points = 0;
    // Alive, seen and not gone.
    bool alive = false;
    // A monster, or a character that something has provoked.
    bool hostile = false;
    // See `Behaviour::ally`.
    bool ally = false;
    // The radius of its collision cylinder.
    float radius = 0;
    // No longer in the scene: it has left, or its corpse has disappeared.
    bool gone = false;
};

// The script of an NPC that talks: docs/systems/npc-scripts.md. Its texts are UTF-8.
// shortcut: every instruction about trade, training, classes and the member's body is skipped; replace this with the
// full interpreter once there is a party.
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

    // Where the script puts its character at once.
    struct Place {
        Destination at;
        bool onto_the_ground = false;
    };
    // A place, or the kind of an effect that the script shows on its character.
    using Command = std::variant<Place, std::uint8_t>;

    struct Topic {
        std::string text;
        bool asked = false;

        bool operator==(const Topic&) const = default;
    };

    // The party member, as the character sees them.
    struct Member {
        // The distance between the centres of the two, in world units.
        float distance = 0;
        bool in_sight = false;
        // In sight, and either in front of the character or close enough to be noticed.
        bool noticed = false;
        // The member's character sheet. Without it the member has nothing, and nothing about them is stored.
        data::Character* character = nullptr;
    };

    struct Situation {
        Behaviour& behaviour;
        WorldFlags& flags;
        std::minstd_rand& random;
        // Whether the character is within so many world units of its destination.
        std::function<bool(float range)> at_destination;
        std::optional<Member> member;
        // Every creature of the scene, the character itself among them under `number`.
        std::span<const Fellow> creatures{};
        std::uint32_t number = 0;
        // Whether the character sees another creature. Without it, it sees them all.
        std::function<bool(const Fellow&)> sees{};
    };

    // `instance` tells apart characters that share one script: it is the second option of the record that places the
    // character. `number` is the number of the script, for which the game makes some exceptions. `gold` is what its
    // record in D6NPC.DAT gives it.
    CharacterScript(std::vector<formats::NpcInstruction> code, std::int32_t instance, std::int32_t number = 0,
                    Texts texts = {}, std::int32_t gold = 0)
        : code_(std::move(code)), texts_(std::move(texts)), instance_(instance), number_(number) {
        state_.gold = gold;
    }

    void update(float seconds, const Situation& situation);
    // The member speaks to the character. False when they are out of reach or it does not listen.
    bool speak(const Member& member);
    // Whether attacks can hit it. The script of one that cannot be hit is still told of each attack (1.5C `00418600`).
    bool can_be_struck() const;
    void be_attacked() { state_.attacked = true; }
    // Overrides what the script last said about it, until the script says it again.
    void set_can_be_hurt(bool can) { state_.orders.cannot_be_hurt = !can; }
    // The member has read its last message, and the script continues. A question waits for `answer`.
    void read_on() { state_.read = waits_to_be_read() && state_.replies.empty(); }
    // The member picks one of `replies`, by its index.
    void answer(std::size_t reply) {
        if (reply < state_.replies.size()) {
            state_.answered = reply;
        }
    }
    // The member asks about one of `topics`, having read what was said.
    void ask(std::string topic) {
        read_on();
        state_.asked = std::move(topic);
    }
    // The member ends the conversation, having read what was said. Leaving a question picks its last reply (1.5C
    // `0043e300`).
    void leave() {
        read_on();
        if (!state_.replies.empty()) {
            answer(state_.replies.size() - 1);
        }
        state_.done = true;
    }

    // Whether it is in a conversation with the member, and whether it waits for them to read before it continues.
    bool talks() const { return state_.talks; }
    bool waits_to_be_read() const { return state_.awaits.has_value(); }
    // The replies to the question that it waits for an answer to. Empty when what it said last is no question.
    std::span<const std::string> replies() const { return state_.replies; }
    // The topics that the member can ask about now: first those that the character offers, then those not yet asked,
    // then those already asked. The last two groups are sorted alphabetically.
    std::vector<Topic> topics(const data::Character& member) const;
    // The lines it has said since the last call, oldest first, and the quest that it has shown.
    std::vector<Line> take_lines() { return std::exchange(state_.lines, {}); }
    std::optional<std::int32_t> take_shown_quest() { return std::exchange(state_.shown_quest, std::nullopt); }

    const Orders& orders() const { return state_.orders; }
    std::int32_t number() const { return number_; }
    // Whether the party member is linked to the character and has not walked away since.
    bool is_with_member() const { return state_.linked && !state_.left; }
    // Whether the character stands still while a member talks with somebody: one that a member is linked to, unless
    // its bit 1 is set (1.5C `00497230`).
    bool stands_during_a_talk() const { return state_.linked && (state_.bits & 2U) == 0; }
    // The action that the script last asked for. Returned once.
    std::optional<std::size_t> take_action() { return std::exchange(state_.action, std::nullopt); }
    // Whether it has its character fly or come down from now on. Returned once.
    std::optional<bool> take_flight() { return std::exchange(flight_, std::nullopt); }
    // The number of the spell that it casts at its target now. Returned once.
    std::optional<std::uint16_t> take_spell() { return std::exchange(spell_, std::nullopt); }
    // The items that it has dropped since the last call.
    std::vector<std::uint16_t> take_dropped() { return std::exchange(dropped_, {}); }
    // What it has done to its character since the last call, in order.
    std::vector<Command> take_commands() { return std::exchange(commands_, {}); }
    // Has its character go somewhere, or no longer go there, as if the script had said so. Called for an event.
    void send_to(const std::optional<Destination>& where) { state_.orders.destination = where; }
    // Every action that it may ask for.
    std::set<std::size_t> actions() const;

    // Saving and restoring.
    const data::ScriptState& state() const { return state_; }
    void resume(const data::ScriptState& state) { state_ = state; }

private:
    // Greets the member once they are near, and notes when they have walked away again.
    void mind_member(const Situation& situation);
    void greet();
    // Links the party member to the character, as an event from the member does.
    void link();
    void wait(std::size_t next, float seconds);
    // Runs the script from an instruction until one suspends it.
    void run(std::size_t from, const Situation& situation);
    // Executes one instruction. False when it suspends the script.
    bool step(const formats::NpcInstruction& instruction, const Situation& situation);
    std::optional<std::size_t> index_of(std::int32_t offset) const;
    std::int32_t value(const formats::NpcOperand& operand, const Situation& situation) const;
    std::int32_t call(const formats::NpcOperand& function, const Situation& situation) const;
    // The text of a message or keyword operand. Empty when the script does not have it.
    std::string_view text(const formats::NpcOperand& operand) const;
    // Shows a text to the member, who learns the topics marked in it.
    void show(std::string_view marked, bool overhead, const Situation& situation);
    // Shows a message and waits until the member has read it. Always returns false, which suspends the script.
    bool tell(std::string_view marked, const Situation& situation);
    // Takes back what it has said and the member has not read or answered.
    void take_back();
    // `findtarget` for a kind of creature, or for the nearest foe.
    void find_creature(std::int32_t whom, float range, const Situation& situation);

    std::vector<formats::NpcInstruction> code_;
    Texts texts_;
    std::int32_t instance_ = 0;
    std::int32_t number_ = 0;
    // The index of the next instruction, while it runs.
    std::optional<std::size_t> next_;
    std::optional<std::uint16_t> spell_;
    std::optional<bool> flight_;
    std::vector<std::uint16_t> dropped_;
    std::vector<Command> commands_;
    data::ScriptState state_;
};

} // namespace odl::simulation
