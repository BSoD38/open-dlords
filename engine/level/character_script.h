#pragma once

#include "engine/formats/npc_script.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <set>
#include <utility>
#include <vector>

namespace odl::level {

// The script of a talking character as it goes about by itself: docs/systems/npc-scripts.md.
// shortcut: runs with nobody near and in a world where nothing has happened yet, so every
// instruction about the party is passed over; the whole interpreter takes its place once there
// is a party.
class CharacterScript {
public:
    // How a character behaves, as far as was read. In any other mode it stays where it is.
    static constexpr std::int32_t goes_about = 0;

    struct Destination {
        // The level's number in its segment, or a negative number for the open.
        std::int32_t level = 0;
        // A waypoint's id, or else a position in world units from the level's origin.
        std::optional<std::uint16_t> waypoint;
        formats::Vec3 position;

        bool operator==(const Destination&) const = default;
    };

    // What the script has asked of its character so far.
    struct Orders {
        std::int32_t mode = goes_about;
        // Where it goes and then stays. Without one it strolls about.
        std::optional<Destination> destination;
        // The heading that it turns to while it stands.
        std::optional<float> facing;
        bool runs = false;
        bool gone = false;
    };

    // `instance` tells the characters of one script apart: the second option of the record that
    // places one.
    CharacterScript(std::vector<formats::NpcInstruction> code, std::int32_t instance)
        : code_(std::move(code)), instance_(instance) {}

    // Whether the character is within so many world units of its destination.
    using AtDestination = std::function<bool(float range)>;
    void update(float seconds, const AtDestination& at_destination, std::minstd_rand& random);

    const Orders& orders() const { return orders_; }
    // The action that the script has last asked for, once.
    std::optional<std::size_t> take_action() { return std::exchange(action_, std::nullopt); }
    // Every action that it may ask for.
    std::set<std::size_t> actions() const;

private:
    struct Surroundings {
        const AtDestination& at_destination;
        std::minstd_rand& random;
    };

    // Goes on until an instruction suspends the script.
    void run(const Surroundings& around);
    // Does one instruction. False when it suspends the script.
    bool step(const formats::NpcInstruction& instruction, const Surroundings& around);
    void jump(std::int32_t offset);
    std::int32_t value(const formats::NpcOperand& operand, const Surroundings& around) const;
    std::int32_t call(const formats::NpcOperand& function, const Surroundings& around) const;

    std::vector<formats::NpcInstruction> code_;
    std::int32_t instance_ = 0;
    // The index of the next instruction, and the seconds until it is run. Without one the script
    // waits for a player.
    std::optional<std::size_t> next_ = 0;
    float wait_ = 0;
    std::array<std::int32_t, 32> flags_{};
    std::uint32_t bits_ = 0;
    std::array<float, 4> timers_{};
    Orders orders_;
    std::optional<std::size_t> action_;
};

} // namespace odl::level
