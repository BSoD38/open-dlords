#pragma once

#include "engine/data/character.h"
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

// How a creature behaves, and whom it minds. The script of a character reads it and changes it.
struct Behaviour {
    // The modes. In any other, which only scripts ask for, a creature stays where it is.
    static constexpr std::int32_t goes_about = 0;
    static constexpr std::int32_t stays = -1;
    static constexpr std::int32_t waking = 12;
    static constexpr std::int32_t dormant = 13;

    std::int32_t mode = goes_about;
    // Whether it stays where it is once it has woken.
    bool stays_awake_in_place = false;
    // Whether the member of the party is its target, which it goes after and faces.
    bool has_target = false;
    // A character minds nobody but those its script tells it to until something provokes it.
    bool provoked = false;
    // Takes no target by itself.
    bool ignores = false;
};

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

    // What the character says to the member of the party, without the marks of its topics.
    struct Line {
        std::string text;
        // A short one over its head, which is no part of a conversation.
        bool overhead = false;

        bool operator==(const Line&) const = default;
    };

    struct Topic {
        std::string text;
        bool asked = false;

        bool operator==(const Topic&) const = default;
    };

    struct Destination {
        // The level's number in its segment, or a negative number for the open.
        std::int32_t level = 0;
        // A waypoint's id, or else a position in world units from the level's origin.
        std::optional<std::uint16_t> waypoint;
        formats::Vec3 position;

        bool operator==(const Destination&) const = default;
    };

    // What the script has asked of its character so far, besides how it is to behave.
    struct Orders {
        // Where it goes and then stays. Without one it strolls about.
        std::optional<Destination> destination;
        // The heading that it turns to while it stands.
        std::optional<float> facing;
        bool runs = false;
        bool flees = false;
        bool gone = false;
        bool cannot_be_hurt = false;
        // shortcut: it fades out and in at once; fade it over a while once the renderer blends
        // the bodies of creatures.
        bool unseen = false;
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
    void be_attacked() { attacked_ = true; }
    // The member has read what it said last, and it goes on.
    void read_on() { read_ = waits_to_be_read(); }
    // The member asks about one of `topics`, having read what was said.
    void ask(std::string topic) {
        read_on();
        asked_ = std::move(topic);
    }
    // The member ends the conversation, having read what was said.
    void leave() {
        read_on();
        done_ = true;
    }

    // Whether it is in a conversation with the member, and whether it says no more until they have read on.
    bool talks() const { return talks_; }
    bool waits_to_be_read() const { return awaits_.has_value(); }
    // What the member can ask it about now: what it offers by itself, then what they have not asked
    // yet, then the rest, each by the alphabet.
    std::vector<Topic> topics(const data::Character& member) const;
    // What it has said since this was last asked, the oldest first, and the quest that it has shown.
    std::vector<Line> take_lines() { return std::exchange(lines_, {}); }
    std::optional<std::int32_t> take_shown_quest() { return std::exchange(shown_quest_, std::nullopt); }

    const Orders& orders() const { return orders_; }
    std::int32_t number() const { return number_; }
    // Whether the member of the party takes part in what the character does, and has not gone away since.
    bool is_with_member() const { return linked_ && !left_; }
    // The action that the script has last asked for, once.
    std::optional<std::size_t> take_action() { return std::exchange(action_, std::nullopt); }
    // Every action that it may ask for.
    std::set<std::size_t> actions() const;

private:
    // A time at which the script goes on by itself.
    struct Wait {
        std::size_t next = 0;
        float seconds = 0;
        // It greets the member, unless they have gone by then.
        bool greets = false;
    };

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
    std::vector<Wait> waits_{Wait{}};
    // The index of the instruction that handles each event.
    std::array<std::optional<std::size_t>, 17> handlers_{};
    float greets_within_ = 4096.0F;
    float lets_go_beyond_ = 10240.0F;
    // Whether the member takes part in what the character does, and has gone away since.
    bool linked_ = false;
    bool left_ = false;
    // What the next update begins with, or this one ends with.
    bool goes_ = false;
    bool alone_ = false;
    bool spoken_to_ = false;
    bool attacked_ = false;
    bool said_goodbye_ = false;
    std::array<std::int32_t, 32> flags_{};
    std::array<std::int32_t, 8> member_flags_{};
    std::uint32_t bits_ = 0;
    std::array<float, 4> timers_{};
    Orders orders_;
    std::optional<std::size_t> action_;

    bool talks_ = false;
    // Offers no topics, between the parts of a long speech.
    bool holds_topics_ = false;
    // The topics that it offers to everybody.
    std::vector<std::string> offered_;
    // Where it goes on once the member has read what it said.
    std::optional<std::size_t> awaits_;
    bool read_ = false;
    bool done_ = false;
    std::optional<std::string> asked_;
    // What the member asked about last.
    std::string keyword_;
    // A message that it puts together from parts.
    std::string in_parts_;
    std::vector<Line> lines_;
    std::optional<std::int32_t> shown_quest_;
};

} // namespace odl::simulation
