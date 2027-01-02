#pragma once

#include "engine/data/character.h"
#include "engine/data/segment_state.h"
#include "engine/formats/npc_script.h"
#include "engine/formats/vec3.h"
#include "engine/rules/growth.h"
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
    // A monster, or an NPC that something has provoked.
    bool hostile = false;
    // See `Behaviour::ally`.
    bool ally = false;
    // The radius of its collision cylinder.
    float radius = 0;
    // No longer in the scene: it has left, or its corpse has disappeared.
    bool gone = false;
};

// The script of an NPC that talks: docs/systems/npc-scripts.md. Its texts are UTF-8.
// shortcut: every instruction about trade, training and the player's body is skipped; replace this with the full
// interpreter once there are more players.
class NpcScript {
public:
    struct Texts {
        std::vector<std::string> messages;
        // What `talkkey` compares with. A topic is spelled as it is here.
        std::vector<std::string> keywords;
    };

    using Line = data::ScriptState::Line;
    using Destination = data::ScriptState::Destination;
    using Orders = data::ScriptState::Orders;

    // Where the script puts its NPC at once.
    struct Place {
        Destination at;
        bool snaps_to_ground = false;
    };
    // An effect that the script shows on its NPC, and the sound effect that goes with it. None for 0 and below.
    struct ShownEffect {
        std::uint8_t kind = 0;
        std::int32_t sound = 0;
    };
    // A sound effect that the NPC makes.
    struct Sound {
        std::int32_t number = 0;
    };
    // Hit points that the NPC gets back. All that it lacks for 0.
    struct Heal {
        std::int32_t hit_points = 0;
    };
    // A prop that the script has do an action, by its number as a `simulation::PropAction`. `object` names the prop
    // as an event does: see `formats::SceneObjectId::in_segment`.
    struct AnimatedProp {
        std::uint32_t object = 0;
        std::int32_t action = 0;
    };
    using Command = std::variant<Place, ShownEffect, Sound, Heal, AnimatedProp>;

    struct Topic {
        // `Offered`: by the script itself, whatever the player has heard or asked.
        enum class Kind : std::uint8_t { Offered, New, Asked };

        std::string text;
        Kind kind = Kind::New;

        bool operator==(const Topic&) const = default;
    };

    // The player character, as the NPC sees them.
    struct Player {
        // The distance between the centres of the two, in world units.
        float distance = 0;
        bool in_sight = false;
        // In sight, and either in front of the NPC or close enough to be noticed.
        bool noticed = false;
        // The player's character sheet. Without it the player has nothing, and nothing about them is stored.
        data::Character* character = nullptr;
        // See `PlayerCharacter::is_in_combat_for_script`.
        bool in_combat = false;
    };

    struct Situation {
        Behaviour& behaviour;
        WorldFlags& flags;
        std::minstd_rand& random;
        // Whether the NPC is within so many world units of its destination.
        std::function<bool(float range)> at_destination;
        std::optional<Player> player;
        // Every creature of the scene, the NPC itself among them under `number`.
        std::span<const Fellow> creatures{};
        std::uint32_t number = 0;
        // Whether the NPC sees another creature. Without it, it sees them all.
        std::function<bool(const Fellow&)> sees{};
        // The level that the player is in, as a script numbers it: -1 on the overworld.
        std::int32_t player_level = -1;
    };

    // `instance` tells apart NPCs that share one script: it is the second option of the record that places the NPC.
    // `number` is the number of the script, for which the game makes some exceptions. `gold` is what its record in
    // D6NPC.DAT gives it.
    NpcScript(std::vector<formats::NpcInstruction> code, std::int32_t instance, std::int32_t number = 0,
              Texts texts = {}, std::int32_t gold = 0)
        : code_(std::move(code)), texts_(std::move(texts)), instance_(instance), number_(number) {
        state_.gold = gold;
    }

    // The rules of the version in play for the classes that an NPC gives. Without them no player may take a class
    // and `pclevel` gives 0. The tables of `growth` have to outlive the script.
    void set_growth_rules(const rules::Growth& growth) { growth_ = growth; }
    void update(float seconds, const Situation& situation);
    // The player speaks to the NPC. False when they are out of reach or it does not listen.
    bool speak(const Player& player);
    // What that goes by: whether it listens at all, how near the player has to be, in world units, and whether it
    // hears one that it does not see.
    bool listens() const;
    float hearing_range() const;
    bool can_hear_unseen() const;
    // How far the player can go from it before a conversation ends by the rules of Steam, in world units.
    float conversation_range() const;
    // Whether attacks can hit it. The script of one that cannot be hit is still told of each attack (1.5C `00418600`).
    bool can_be_struck() const;
    void be_attacked() { state_.attacked = true; }
    // Overrides what the script last said about it, until the script says it again.
    void set_can_be_hurt(bool can) { state_.orders.cannot_be_hurt = !can; }
    // The player has read its last message, and the script continues. A question waits for `answer`.
    void read_on() { state_.read = needs_reading() && state_.replies.empty(); }
    // The player picks one of `replies`, by its index.
    void answer(std::size_t reply) {
        if (reply < state_.replies.size()) {
            state_.answered = reply;
        }
    }
    // The player asks about one of `topics`, having read what was said.
    void ask(std::string topic) {
        read_on();
        state_.asked = std::move(topic);
    }
    // The player ends the conversation, having read what was said. Leaving a question picks its last reply (1.5C
    // `0043e300`), or by the rules of Steam its first (`0044c820`).
    void leave(bool is_steam_version) {
        read_on();
        if (!state_.replies.empty()) {
            answer(is_steam_version ? 0 : state_.replies.size() - 1);
        }
        state_.done = true;
    }

    // Whether it is in a conversation with the player, and whether it waits for them to read before it continues.
    bool talks() const { return state_.talks; }
    bool needs_reading() const { return state_.awaits.has_value(); }
    // Whether the player has its window open: in a conversation, or at a question outside one.
    bool is_in_conversation() const { return state_.talks || !state_.replies.empty(); }
    // The replies to the question that it waits for an answer to. Empty when what it said last is no question.
    std::span<const std::string> replies() const { return state_.replies; }
    // The topics that the player can ask about now, in the order of `Topic::Kind`: the offered ones as the script has
    // them, the new ones from the last learned, and those already asked by the alphabet.
    std::vector<Topic> topics(const data::Character& character) const;
    // The lines that were said since the last call, oldest first, and the quest that it has shown.
    std::vector<Line> take_lines() { return std::exchange(state_.lines, {}); }
    // The number of lines over its head that are not over yet. The script continues after a line only once it is over.
    std::size_t overhead_lines() const { return state_.overhead.size() - expired_overhead_count_; }
    // Ends the oldest of them. Lines that nobody takes with `take_lines` end with the next update.
    void end_overhead_line() { expired_overhead_count_ += overhead_lines() > 0 ? 1U : 0U; }
    std::optional<std::int32_t> take_shown_quest() { return std::exchange(state_.shown_quest, std::nullopt); }

    const Orders& orders() const { return state_.orders; }
    std::int32_t number() const { return number_; }
    // Whether the player character is linked to the NPC and has not walked away since.
    bool is_with_player() const { return state_.linked && !state_.left; }
    // Whether its bit 1 is set, which has the NPC go about while a player talks with somebody.
    bool can_wander_in_conversation() const { return (state_.bits & 2U) != 0; }
    // Whether the NPC stands still then: one that a player is linked to, without that bit (1.5C `00497230`).
    bool must_stand_in_conversation() const { return state_.linked && !can_wander_in_conversation(); }
    // The action that the script last asked for. Returned once.
    std::optional<std::size_t> take_action() { return std::exchange(state_.action, std::nullopt); }
    // Whether it has its NPC fly or come down from now on. Returned once.
    std::optional<bool> take_flight() { return std::exchange(flight_, std::nullopt); }
    // The heading that it turns its NPC to at once, in units of angle (1024 to a turn). Returned once.
    std::optional<float> take_heading() { return std::exchange(heading_, std::nullopt); }
    // Whether it has its NPC attack its target now, and whether it kills its NPC. Each is returned once.
    bool take_attack() { return std::exchange(attacks_, false); }
    bool take_suicide() { return std::exchange(kills_itself_, false); }
    // The number of the spell that it casts at its target now. Returned once.
    std::optional<std::uint16_t> take_spell() { return std::exchange(spell_, std::nullopt); }
    // The items that it has dropped since the last call.
    std::vector<std::uint16_t> take_dropped() { return std::exchange(dropped_, {}); }
    // The items that it has given the player since the last call.
    std::vector<std::int32_t> take_given() { return std::exchange(given_, {}); }
    // The experience that it has awarded the player since the last call.
    std::int32_t take_experience() { return std::exchange(experience_, 0); }
    // What it has done to its NPC since the last call, in order.
    std::vector<Command> take_commands() { return std::exchange(commands_, {}); }
    // The instructions and functions that it has met since the last call and that the interpreter does not know: the
    // keyword of each, or its number for one without a keyword. Each is returned once.
    std::vector<std::string> take_unknown_keywords() { return std::exchange(unreported_keywords_, {}); }
    // Has its NPC go somewhere, or no longer go there, as if the script had said so. Called for an event.
    void send_to(const std::optional<Destination>& where) { state_.orders.destination = where; }
    // Every action that it may ask for.
    std::set<std::size_t> actions() const;
    // Every item that it may put on its NPC.
    std::vector<std::uint16_t> equipped_items() const;

    // Saving and restoring.
    const data::ScriptState& state() const { return state_; }
    void resume(const data::ScriptState& state) { state_ = state; }

private:
    // Greets the player once they are near, and notes when they have walked away again.
    void mind_player(const Situation& situation);
    void greet();
    // Links the player character to the NPC, as an event from the player does.
    void link();
    void wait(std::size_t next, float seconds);
    // Runs the script from an instruction until one suspends it.
    void run(std::size_t from, const Situation& situation);
    // Executes one instruction. False when it suspends the script.
    bool step(const formats::NpcInstruction& instruction, const Situation& situation);
    std::optional<std::size_t> index_of(std::int32_t offset) const;
    std::int32_t value(const formats::NpcOperand& operand, const Situation& situation);
    std::int32_t call(const formats::NpcOperand& function, const Situation& situation);
    void note_unknown(std::string_view keyword, std::string_view kind, std::uint8_t number);
    // `setpcdata`: changes a stat of the NPC or of the player character. `character`: null without a player.
    void change_stat(std::int32_t who, std::int32_t stat, std::int32_t number, data::Character* character);
    // The text of a message or keyword operand. Empty when the script does not have it.
    std::string_view text(const formats::NpcOperand& operand) const;
    // The script's keyword for a topic. Null without one: the script then has no answer.
    const std::string* keyword_for(std::string_view topic) const;
    // Holds back one of the topics that the script offers.
    void withhold(std::string_view topic);
    // Shows a text to the player, who learns the topics marked in it. `message` is as in `Line`.
    void show(std::string_view marked, bool overhead, const Situation& situation,
              std::optional<std::int32_t> message = std::nullopt);
    void add(Line line);
    // Shows a message and waits until the player has read it. Always returns false, which suspends the script.
    bool tell(std::string_view marked, const Situation& situation, std::optional<std::int32_t> message = std::nullopt);
    // Takes back what it has said and the player has not read or answered.
    void take_back();
    // `findtarget` for a kind of creature, or for the nearest foe.
    void find_creature(std::int32_t whom, float range, const Situation& situation);

    std::vector<formats::NpcInstruction> code_;
    Texts texts_;
    std::int32_t instance_ = 0;
    std::int32_t number_ = 0;
    std::optional<rules::Growth> growth_;
    // The index of the next instruction, while it runs.
    std::optional<std::size_t> next_;
    std::optional<std::uint16_t> spell_;
    std::optional<bool> flight_;
    std::optional<float> heading_;
    bool attacks_ = false;
    bool kills_itself_ = false;
    std::vector<std::uint16_t> dropped_;
    std::vector<std::int32_t> given_;
    std::int32_t experience_ = 0;
    std::vector<Command> commands_;
    std::set<std::string, std::less<>> unknown_keywords_;
    std::vector<std::string> unreported_keywords_;
    // The seconds since the NPC last forgot one of its `mbits`.
    float forgetting_clock_ = 0;
    // How many of the oldest `ScriptState::overhead` are over.
    std::size_t expired_overhead_count_ = 0;
    data::ScriptState state_;
};

} // namespace odl::simulation
