#pragma once

#include "engine/formats/npc_script.h"
#include "engine/formats/vec3.h"
#include "engine/simulation/world_flags.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <set>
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

// The script of a talking character: docs/systems/npc-scripts.md.
// shortcut: knows no dialogue, so what it asks a player waits for ever, and every instruction about
// items, quests and other creatures is passed over; the whole interpreter takes its place once
// there is a party.
class CharacterScript {
public:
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
    };

    // The member of the party, as the character has them before it.
    struct Member {
        // Between the middles of the two, in world units.
        float distance = 0;
        bool in_sight = false;
        // In sight, and in front of it or so near that it notices them.
        bool noticed = false;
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
    CharacterScript(std::vector<formats::NpcInstruction> code, std::int32_t instance, std::int32_t number = 0)
        : code_(std::move(code)), instance_(instance), number_(number) {}

    void update(float seconds, const Situation& situation);
    // The member speaks to the character. False when they are out of its reach or it does not listen.
    bool speak(const Member& member);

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
    void wait(std::size_t next, float seconds);
    // Goes on from an instruction until one suspends the script.
    void run(std::size_t from, const Situation& situation);
    // Does one instruction. False when it suspends the script.
    bool step(const formats::NpcInstruction& instruction, const Situation& situation);
    std::optional<std::size_t> index_of(std::int32_t offset) const;
    std::int32_t value(const formats::NpcOperand& operand, const Situation& situation) const;
    std::int32_t call(const formats::NpcOperand& function, const Situation& situation) const;

    std::vector<formats::NpcInstruction> code_;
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
    bool said_goodbye_ = false;
    std::array<std::int32_t, 32> flags_{};
    std::array<std::int32_t, 8> member_flags_{};
    std::uint32_t bits_ = 0;
    // Those that it keeps of the member.
    std::uint32_t member_bits_ = 0;
    std::array<float, 4> timers_{};
    Orders orders_;
    std::optional<std::size_t> action_;
};

} // namespace odl::simulation
