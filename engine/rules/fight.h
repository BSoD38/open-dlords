#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"
#include "engine/formats/data_tables.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>

// A blow, from the roll to the harm that it does (docs/systems/combat.md).
namespace odl::rules {

// What one side brings to a blow. The two releases read different numbers of it.
struct Fighter {
    bool member = false;
    int level = 1;
    // The Collector's Edition: its strike, what a strike at it is set against first, and what it
    // adds to the harm that it does, in percent.
    int strike = 0;
    int parry = 0;
    int more_harm = 0;
    int armour = 0;
    // The Steam release. For a creature `agility` is the parry of its record, and `skill` is the one
    // with what it strikes with.
    int strength = 0;
    int dexterity = 0;
    int agility = 0;
    int skill = 0;
    // Of a member of the Steam release: what it wears adds to its chance of a dodge, in percent, its
    // armour is taken times its skill with the pieces, and their quality lessens what the armour takes off.
    int dodge = 0;
    double armour_skill = 1.0;
    int armour_quality = 1;
    // The rating of the shield that it wears while that is whole, how much of it is left, in percent, and
    // whether it holds its guard up towards the one that strikes.
    int shield = 0;
    float shield_left = 100.0F;
    bool guards = false;
    // For the push of a blow. The kind is the record of a creature, and its body is as in the table of bodies.
    int weight = 150;
    bool pushes = true;
    // Of a member: what it has of the skill that the strike effects of weapons ask for.
    int magic_weaponry = 0;
    std::size_t kind = 0;
    std::size_t body = 0;
};

struct Weapon {
    formats::Dice harm;
    int accuracy = 0;
    // The Steam release alone, 1 at the least.
    int quality = 1;
};

struct Blow {
    // `Stopped` is by what the target wears, or because nothing hurts it.
    enum class End : std::uint8_t { Missed, Parried, Dodged, Blocked, Stopped, Hit };

    End end = End::Hit;
    // The hit points that it takes off. A hit can take none.
    int harm = 0;
    // The harm that it would do past a shield and armour, by which it pushes.
    int force = 0;
    // The harm that came at a raised shield, which may let some of it through.
    int on_shield = 0;
    // The Steam release: a creature has warded it off by striking back, which leaves nothing to come through.
    bool answered = false;

    bool meets_shield() const { return end == End::Blocked || on_shield > 0; }
    bool throws_sparks() const { return meets_shield() || end == End::Stopped; }
    bool shows_hit_effect() const { return throws_sparks() || end == End::Hit; }

    bool operator==(const Blow&) const = default;
};

// How one that is hurt reels, and for how long it does nothing else.
struct Reeling {
    // A member only waits when it reels lightly. `ThrownDown` is for the few bodies that fall.
    enum class How : std::uint8_t { Lightly, Plainly, Hard, ThrownDown };

    How how = How::Lightly;
    float seconds = 0;

    bool operator==(const Reeling&) const = default;
};

// What it lost, of how many hit points that it has left and that it has at the most.
struct Harm {
    std::int32_t lost = 0;
    std::int32_t left = 0;
    std::int32_t most = 0;
};

// Where a blow throws its sparks: so far from its target towards the one that strikes, and so far under the
// height that it comes from (1.5C `00426340`, Steam `00429290`).
struct Sparks {
    float apart = 380;
    float lower = 0;
    // The kind of the effect, and that of a blow that its guard blocks: three bodies have a shield of magic.
    std::uint8_t kind = 109;
    std::uint8_t kind_at_its_guard = 109;
};
Sparks sparks_of(std::size_t body);
// Whether one of a body guards with a shield that wears: a few have magic or their own hide for one (1.5C
// `00426020`, Steam `00428f40`).
bool wears_out_its_shield(std::size_t body);
// Whether the blow of one of a body has its target reel even when a shield or armour stops it (1.5C `00426d60`,
// Steam `0042b0d0`).
bool is_felt_though_stopped(std::size_t body);
// The kind of the effect that a blow with an item shows on its target: that of the claws of a few bodies, or that
// of the weapon (1.5C `00426d60` and `00426780`, Steam `0042b0d0` and `00429580`). Nothing for most.
// shortcut: no enchantment and no status gives one; ask those once an item or a fighter has them.
std::optional<std::uint8_t> hit_effect_of(const data::ItemRecord& item, const Fighter& striker);
// How fast a blow throws its target back, in world units a second, and 0 for one that does not (1.5C `00426890`
// and `00543ca0`, Steam `00425d20` and `005755b0`).
float push_of(const Blow& blow, const Fighter& striker, const Fighter& target);

// A shield that one holds up.
struct HeldShield {
    const data::ItemRecord& item;
    std::int32_t condition = 0;
    // Of a member: its skill with shields, and the grade of this one.
    std::optional<int> skill{};
    int grade = 1;
};

// How a member holds up its guard (1.5C `00443e00`, `00442420` and `00497f80`; Steam `0044bf70`, `0044ab40`
// and `004064b0`).
struct Guard {
    // What a step behind it takes the member's speed times, and how fast its animation plays.
    struct Step {
        float pace = 1;
        float speed = 1;
    };
    Step forward;
    Step sideways;
    Step back;
    // Which of the two steps one takes that goes back and sideways at once.
    bool back_before_sideways = false;
    // It is up for as long as the button is held: a swing takes it down, and the member can jump behind it.
    // Else it goes up at a press, no swing and no jump starts behind it, and it comes down by itself after
    // `seconds` and up to `more_seconds` more, or when the member reels: then it takes a new press.
    bool while_held = false;
    float seconds = 0;
    float more_seconds = 0;
};

// The rules of one release.
// shortcut: the normal difficulty, and no status or heraldry counts, and of the skills only those of
// armour in the Steam release; add each with what gives it to a fighter.
class Fights {
public:
    explicit Fights(bool steam_release) : steam_release_(steam_release) {}
    bool are_of_the_steam_release() const { return steam_release_; }

    // As it is made. The Steam release rolls its attributes, and makes it tougher by the difficulty.
    Fighter creature(const formats::MonsterRecord& kind, std::minstd_rand& random) const;
    // With what it wears to protect it (1.5C `004defe0`, Steam `004fae80`, `0041e5a0` and `0041e520`).
    // shortcut: what it wears adds nothing to its strike, its harm and its wait, a piece that asks for more
    // than its wearer has takes nothing off (1.5C `004def50`), and the bonuses of a piece's make count for
    // nothing; add the first two with a member that grows, and the third once a member can put on what it finds.
    Fighter member(const data::Character& character, const data::ItemTable& items) const;
    std::int32_t most_hit_points(const data::Character& member) const;
    // The seconds for which it can hold its breath (1.5C `004d7380`, Steam `004f31a0`).
    std::int32_t most_breath(const data::Character& member) const;
    // What the water does to one without any left (1.5C `00496ac0`, Steam `004ac530`).
    std::int32_t harm_of_drowning(const data::Character& member, std::minstd_rand& random) const;
    // What one strikes with.
    // shortcut: a worn weapon does as much as a whole one; have the Steam release's do less once weapons wear.
    Weapon weapon(const data::ItemRecord& item, const std::optional<data::ItemMake>& make = std::nullopt) const;
    // Of a creature, from those that its record rolled.
    std::int32_t hit_points(const formats::MonsterRecord& kind, std::int32_t rolled, std::minstd_rand& random) const;
    // The seconds that a creature waits after a blow.
    float wait_after_a_blow(const formats::MonsterRecord& kind, std::minstd_rand& random) const;
    // Those that a member waits at the least, and what the times of its swings are divided by when it
    // holds what is in its hands in the way `holding`.
    float wait_after_a_blow(const data::Character& member) const;
    float quickness_of_swings(const data::Character& member, std::uint8_t holding) const;
    // What a kill is worth to the one member of a party.
    // shortcut: its level stays as it is; work it out where the game does once a member can rise.
    void pay(data::Character& member, std::int32_t worth) const;

    Blow blow(const Fighter& attacker, const Weapon& weapon, const Fighter& target, std::minstd_rand& random) const;
    // The condition of a shield once a blow has met it (1.5C `00426020`, Steam `00428f40`). At 0 it breaks, but
    // in the Steam release, where it stays and wards off little.
    std::int32_t condition_after(const Blow& blow, const HeldShield& shield, std::minstd_rand& random) const;
    // Has the shield of a member wear, which is gone if it breaks.
    // shortcut: armour does not wear, nor weapons in the Steam release (1.5C `00425a40`, Steam `00425380` and
    // `004258f0`); have them do so along with repairs.
    void wear_shield(data::Character& member, const data::ItemTable& items, const Blow& blow,
                     std::minstd_rand& random) const;
    // Whether a creature that such a blow came at takes its guard down and need wait no longer before it
    // strikes.
    bool answers_at_once(const Blow& blow, std::minstd_rand& random) const;
    // How one of a body reels of harm (1.5C `0041ba50` and `0041b760`, Steam `00427eb0` and `00427b00`).
    // Nothing when it takes it steadily: `shaken` is whether it was hurt within `seconds_shaken` before.
    // shortcut: the big bodies reel like any other, and Iron Will counts for nothing.
    std::optional<Reeling> reeling(const Harm& harm, bool shaken, std::size_t body, std::minstd_rand& random) const;
    float seconds_shaken() const { return steam_release_ ? 0.1F : 3.0F; }
    // How long a body with nothing on it lies there (1.5C `0041ba50`, Steam `00427eb0`).
    // shortcut: five kinds of body go as soon as they have fallen, tell them apart once bodies fade away.
    float seconds_a_body_lies() const { return steam_release_ ? 15.0F : 5.0F; }
    Guard guard() const {
        return steam_release_ ? Guard{{0.75F, 1.675F}, {0.75F, 1.5F}, {0.9F, 1.35F}, true, true}
                              : Guard{{0.45F}, {0.6F}, {1.0F}, false, false, 1.0F, 1.0F};
    }
    // How far ahead, and how far to either side in units of angle, a member looks for one to fight, which
    // has it stand as in a fight (1.5C `00494910` as `00442700` calls it, Steam `004a9e60` and `0044b450`).
    float reach_of_a_fight() const { return steam_release_ ? 32768.0F : 24576.0F; }
    float arc_of_a_fight() const { return steam_release_ ? 192.0F : 128.0F; }

private:
    bool steam_release_;
};

// What a member strikes with: the first weapon for blows that it wears. Null for its fists.
const data::Character::Carried* carried_in_hand(const data::Character& member, const data::ItemTable& items);
const data::ItemRecord* weapon_in_hand(const data::Character& member, const data::ItemTable& items);
// How it holds what is in its hands, of the seven ways that a body has animations for (1.5C `004825a0`,
// Steam `00498fb0`): as that weapon is held, or as two daggers with a second weapon for blows that shows.
// shortcut: no skill counts, so that the empty hands of one that knows Kung Fu are fists like any other.
std::uint8_t way_of_holding(const data::Character& member, const data::ItemTable& items);

} // namespace odl::rules
