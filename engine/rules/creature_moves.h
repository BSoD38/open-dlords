#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <vector>

// The melee attacks of each body type: an entry of the body table, which is the model and the animation set that a
// creature is drawn with (docs/systems/combat/moves.md).
namespace odl::rules {

// What the style of an attack adds to it: `strike` to the attacker's strike bonus, `damage_bonus_percent` to its damage
// in percent, and `more_reach` to the weapon's reach in world units.
struct StyleBonus {
    int strike = 0;
    int damage_bonus_percent = 0;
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
    // The second hit of a move, or its second sweep. A player character deals it with the weapon in its second hand, if
    // it holds one, and with less strike (`CombatRules::attacker`).
    bool second = false;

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
    // A combo: the next move can start `takes` seconds after this one starts, plus a random 0 to `extra_time`, and
    // for `window` seconds after that. All are 0 for a move that ends a combo or is not part of one.
    float takes = 0;
    float extra_time = 0;
    float window = 0;
    // The attacker's `Attacker::combo_state` for its next move. 0 after a move that nothing follows.
    std::uint8_t combo_state = 0;
    // The delay until the attacker's next attack is at least this, in seconds.
    float min_wait = 0;
    StyleBonus bonus{};
    // Steam release, player characters only. If the attack button is still held `held_for` seconds after this move
    // starts, and that hold began with a double click, the player starts the move of `combo_state_if_held`. Both are 0
    // when holding the button does nothing.
    float held_for = 0;
    std::uint8_t combo_state_if_held = 0;
    // When the weapon is heard cutting through the air, in seconds from the start of the move. Empty for 0.1 seconds
    // before each hit.
    std::vector<float> swings{};

    // Whether `hit` is the first of the two hits of this move, sweeps aside. See `push_of`.
    bool has_reduced_push(const Hit& hit) const;

    bool operator==(const Move&) const = default;
};

// What decides the next move of a creature.
struct Attacker {
    // The index of its body type in the body table, the index of its monster record and its instance number in the
    // level.
    std::size_t body_type = 0;
    std::size_t kind = 0;
    std::uint32_t instance = 0;
    // `Move::combo_state` of its last move while that move's combo can still go on, else 0.
    std::uint8_t combo_state = 0;
    // The item id of its weapon, the weapon's stance, and whether its attack flags mark a claw or a bite.
    std::uint16_t weapon = 0;
    std::uint16_t stance = 0;
    bool claws = false;
    bool bites = false;
    // Whether it has a weapon for its second hand, whichever of the two `weapon` is.
    bool has_second_weapon = false;
    // Whether it is in the air from a leap, and whether it is flying.
    bool leaps = false;
    bool flies = false;
    // The distance to its target in world units.
    float distance = 0;
};

// How a player character moves when it starts an attack.
enum class Footing : std::uint8_t { Ahead, Left, Right, Back, Jump };
// What the damage of a hit that lands during a jump gains, in percent (1.5C `00426d60`, Steam `0042b0d0`).
inline constexpr int jump_damage_bonus = 25;

// What decides the next move of a player character.
struct PlayerAttacker {
    bool steam_version = false;
    std::uint8_t weapon_stance = 0;
    // `Move::combo_state` of its last move while that move's combo can still go on, else 0. In the Steam release also
    // `Move::combo_state_if_held` of its last move, once the button was held for long enough.
    std::uint8_t combo_state = 0;
    Footing footing = Footing::Ahead;
    // Whether its level in the skill of the weapon in its main hand is 5 or more. A combo with a weapon ends with its
    // strongest move only for such a player. Bare hands have the hidden skill 0, which nothing raises.
    bool skilled = false;
};

// Whether a move of this style is a punch or a kick that counts the Kung Fu skill of a player character.
constexpr bool counts_kung_fu(std::uint8_t style) {
    return (style >= 0x2B && style <= 0x2D) || (style >= 0x2F && style <= 0x3B);
}

// The style of a kick in a jump.
inline constexpr std::uint8_t jump_kick_style = 0x3B;
constexpr bool is_kick(std::uint8_t style) {
    return style == jump_kick_style || (style >= 0x30 && style <= 0x3A && style % 2 == 0);
}

// How far along a sweep its hit meets a target that is `aside` units of angle from the attacker's heading: from 0 at
// the start of the arc to 1 at its end. Nothing when the target is outside the arc (1.5C `004181f0`).
std::optional<float> arc_position(const Hit::Sweep& sweep, float aside);

// Returns a random number from 0 to `below` - 1.
using Roll = std::function<std::size_t(std::size_t below)>;

// The move that the creature starts (1.5C `0042cbb0`, Steam `004389d0`: the same in both).
Move next_move(const Attacker& who, const Roll& roll);

// Whether a creature of this body type shouts with every attack of this style. Any other shouts every second time at
// random (1.5C `0042cbb0`, Steam `004389d0`: the same in both).
bool is_shout_certain(std::size_t body_type, std::uint8_t style);

// The light of a weapon with claws: a creature of thirteen body types lights each of its two claws up before it
// strikes with it, and both go out a while after an attack (1.5C `0042cbb0`, Steam `004389d0`: the same in both).
struct ClawLight {
    // The kind of emitter on the hand of a lit claw.
    std::uint8_t emitter = 0;
    // Which of the two claws the move lights, if that one is out.
    std::array<bool, 2> lights{};
    // Whether lighting one takes the try: no attack starts, and the creature waits `wait` seconds and `wait_share` of
    // its attack interval.
    bool uses_attempt = false;
    float wait = 0;
    float wait_share = 0;
    // Both claws go out this many seconds after the start of a move.
    float claws_delay = 0;
};
// Nothing for a weapon without claws, and for a body type whose claws take no light.
std::optional<ClawLight> claw_light_of(const Attacker& who, const Move& move);
// The move that a player character starts (1.5C `0042cbb0`, Steam `004389d0`). The Collector's Edition ends a combo
// with its strongest move at the next click. The Steam release never does: it starts that move after any move of the
// combo, when the button is held (`0044be60`).
// shortcut: a player attacks only on the ground. The game has a move for one in a jump (style 1, and 0x3B with Kung
// Fu); add them once it is known whether a player in the air can attack.
Move next_move(const PlayerAttacker& who, const Roll& roll);
// Every move that `next_move` can return for the creature, whatever is rolled.
std::vector<Move> every_move(const Attacker& who);
// The actions of every move that the creature can make from any `Attacker::combo_state`.
std::set<std::size_t> attack_actions(Attacker who);
// The same for a player character with this weapon stance in this release, however it moves and whatever its skill in
// its weapon. Bare hands have none.
std::set<std::size_t> attack_actions(PlayerAttacker who);

// A creature's theft of a player's gold (1.5C `0042ad90`, Steam `00436b90`: the same in both).
namespace theft {
// In percent: the theft works when a roll below 100 is no more than this.
int chance(int thief_level, int victim_level);
// The gold that the thief is after. What the player has caps it.
int gold(int victim_level, const Roll& roll);
// The item id of the pile of gold that the thief then holds. For 501 to 1,000 pieces the game gives item 720, a
// scroll, where the pile 730 belongs.
std::uint16_t pile(int gold);
// In percent: how likely a thief that holds its pile is to run off with it.
int flee_chance(int thief_level);
} // namespace theft

// A creature's leap at its target (1.5C `00497f80` and `005419f0`, Steam `004b1470` and `00575b10`).
struct Leap {
    // It rolls for a leap every `leap_roll_interval` seconds while its target is farther than `min_distance` and nearer
    // than `max_distance`, in world units.
    static constexpr float min_distance = 2048.0F;
    static constexpr float max_distance = 6000.0F;
    static constexpr float leap_roll_interval = 0.25F;
    // Its speed in the air, as a multiple of its walking speed.
    float pace = 4.0F;
    // Its upward speed in world units a second, and what the cube of its seconds in the air is multiplied by to pull
    // it down.
    float rise = 3200.0F;
    float drop = 0;

    // Its height over the ground that it left, `seconds` after it left it.
    float height(float seconds) const { return rise * seconds - drop * seconds * seconds * seconds; }
};
// shortcut: it always rises at the speed that the game asks for; the game then reads the movement keys of the player
// who leads and rises at 2,560 when forward is not held. Copy or fix that with the other jank of the game.
Leap leap_of(std::size_t body_type, bool steam_version);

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
    std::optional<float> reappear_delay{};
    // The creature cannot walk for this long, and never before the missile has left.
    float busy = 0;
    // A throw is heard this long before the weapon leaves, for one body type as the swing of a large weapon.
    float is_drawn_silently = 0;
    bool sounds_like_swing = false;

    bool operator==(const Shot&) const = default;
};
// `thrown`: it throws its weapon. Otherwise it shoots a bow.
// shortcut: a creature of body type 40 throws like any other; the game has it take out its weapon with an action of
// its own and throw only one time in ten, add that with the first creature of that body type that the player meets.
Shot shot_of(std::size_t body_type, bool thrown);
// How a player character shoots or throws, whatever its body type.
Shot player_shot(bool thrown);

} // namespace odl::rules
