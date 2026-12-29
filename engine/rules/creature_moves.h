#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <vector>

// The melee attacks of each body type: an entry of the body table, which is the model and the animation set that a
// creature is drawn with (docs/systems/combat.md, "The moves of each body type").
namespace odl::rules {

// What the style of an attack adds to it: `strike` to the attacker's strike bonus, `more_harm` to its damage in
// percent, and `more_reach` to the weapon's reach in world units.
struct StyleBonus {
    int strike = 0;
    int more_harm = 0;
    float more_reach = 0;

    bool operator==(const StyleBonus&) const = default;
};

// One hit of a move.
struct Hit {
    // An arc in units of angle (1024 to a turn) relative to the attacker's heading, swept from `from` to `to`.
    struct Sweep {
        float from = 0;
        float to = 0;
        // The hit lands up to this many seconds later, in proportion to how far along the arc the target is.
        float seconds = 0;

        bool operator==(const Sweep&) const = default;
    };

    // Seconds from the start of the move.
    float after = 0;
    // Without a sweep, the hit meets whoever is in front of the attacker when it lands. With one, it meets
    // whoever is inside the arc when the move starts.
    std::optional<Sweep> sweep{};

    bool operator==(const Hit&) const = default;
};

// One attack move of a creature.
struct Move {
    // The game's number for the kind of attack. It sets the bonus and which move can follow.
    std::uint8_t style = 0;
    // The creature action that shows it. Empty for the two body types that attack without an animation.
    std::optional<std::size_t> action = 10;
    std::vector<Hit> hits{};
    // Seconds from the start for which the attacker cannot walk.
    float busy = 0;
    // A combo: the next move can start `takes` seconds after this one starts, plus a random 0 to `takes_more`, and
    // for `window` seconds after that. All are 0 for a move that ends a combo or is not part of one.
    float takes = 0;
    float takes_more = 0;
    float window = 0;
    // The attacker's `Attacker::row` for its next move. 0 after a move that nothing follows.
    std::uint8_t row = 0;
    // The delay until the attacker's next attack is at least this, in seconds.
    float least_wait = 0;
    StyleBonus bonus{};

    bool operator==(const Move&) const = default;
};

// What decides the next move of a creature.
struct Attacker {
    // The index of its body type in the body table, the index of its monster record and its instance number in the
    // level.
    std::size_t body_type = 0;
    std::size_t kind = 0;
    std::uint32_t instance = 0;
    // `Move::row` of its last move while that move's combo can still go on, else 0.
    std::uint8_t row = 0;
    // The item id of its weapon, the weapon's stance, and whether its attack flags mark a claw or a bite.
    std::uint16_t weapon = 0;
    std::uint16_t stance = 0;
    bool claws = false;
    bool bites = false;
    bool has_second_weapon = false;
    // Whether it is in the air from a leap, and whether it is flying.
    bool leaps = false;
    bool flies = false;
    // The distance to its target in world units.
    float distance = 0;
};

// How far along a sweep its hit meets a target that is `aside` units of angle from the attacker's heading: from 0 at
// the start of the arc to 1 at its end. Nothing when the target is outside the arc (1.5C `004181f0`).
std::optional<float> met_along(const Hit::Sweep& sweep, float aside);

// Returns a random number from 0 to `below` - 1.
using Roll = std::function<std::size_t(std::size_t below)>;

// The move that the creature starts (1.5C `0042cbb0`, Steam `004389d0`: the same in both).
// shortcut: a clawed weapon does not light up before a combo, which in the game costs the opener 0.3 to 0.4 seconds;
// add it with the effects that creatures carry.
Move next_move(const Attacker& who, const Roll& roll);
// Every move that `next_move` can return for the creature, whatever is rolled.
std::vector<Move> every_move(const Attacker& who);
// The actions of every move that the creature can make from any `Attacker::row`.
std::set<std::size_t> attack_actions(Attacker who);

// How a creature of a body type shoots a bow or throws a weapon (1.5C `0042c1e0` and `0042c620`, Steam `00437f40` and
// `004383c0`: the same in both). Times are in seconds from the start of the shot.
struct Shot {
    // The creature action that shows it.
    std::size_t action = 61;
    // The missile is the arrow of a bow, or the thrown weapon itself. `ready`: it is in the creature's hand from when
    // the creature takes the weapon. A missile that is not there when the shot starts appears at `appears`.
    bool ready = false;
    float appears = 0;
    float leaves = 0;
    // When the next weapon to throw appears. Nothing for an arrow, and for a body type that takes it out only for
    // the next throw.
    std::optional<float> appears_again{};
    // The creature cannot walk for this long, and never before the missile has left.
    float busy = 0;

    bool operator==(const Shot&) const = default;
};
// `thrown`: it throws its weapon. Otherwise it shoots a bow.
// shortcut: a creature of body type 40 throws like any other; the game has it take out its weapon with an action of
// its own and throw only one time in ten, add that with the first creature of that body type that the party meets.
Shot shot_of(std::size_t body_type, bool thrown);
// How a party member shoots or throws, whatever its body type.
Shot shot_of_a_member(bool thrown);

} // namespace odl::rules
