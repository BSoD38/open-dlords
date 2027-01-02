#pragma once

#include "engine/data/character.h"
#include "engine/data/character_rules.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>

// How a player character earns experience, gains levels and raises its attributes and skills
// (docs/systems/character-growth.md).
namespace odl::rules {

class Growth {
public:
    // `rules` has to outlive this object.
    Growth(bool steam_version, const data::CharacterRules& rules) : steam_version_(steam_version), rules_(&rules) {}

    // Gives a living player its share of a kill or of another award (1.5C `0049b4b0`, Steam `004ad750`). Returns the
    // experience that it gains.
    std::int32_t earn(data::Character& character, std::int32_t worth) const;
    // Counts one more award for a relic of segment 12 and gives it to the player, alive or dead (1.5C `004ece90` and
    // `004aa5f0`, Steam `004fe1c0` and `004c4860`). Returns whether it gave anything, which the first four do.
    bool give_relic_award(data::Character& character) const;
    // Sets the level that the player's experience has reached and gives what each new level brings. Returns the number
    // of levels gained. The Collector's Edition does this when the character page opens (`004ec760`), the Steam
    // release in every frame (`0050aa10`), where it also turns the banked experience into skill points.
    // `SpellBook::learn_level_spells` has the spells that a level of the Steam release brings.
    int level_up(data::Character& character) const;
    // The total experience of a level. The Steam release goes by `asked` and shows `shown`.
    struct LevelExperience {
        std::int32_t asked = 0;
        std::int32_t shown = 0;
    };
    LevelExperience experience_of_level(int level) const;
    LevelExperience next_level(const data::Character& character) const {
        return experience_of_level(character.level + 1);
    }

    // What the next point of an attribute costs: points in the Collector's Edition (`004eb110`), one attribute point
    // in the Steam release.
    int price(const data::Character& character, data::Attribute attribute) const;
    // Buys one point of the attribute. Returns false for a player that is dead or cannot pay.
    bool raise(data::Character& character, data::Attribute attribute) const;
    // What the next level of a skill costs: points less the skill experience gained in the Collector's Edition
    // (`004eb250`), one skill point in the Steam release, which opens the skill or adds 100 skill experience
    // (`00453d80`). Nothing for a skill that the player may not learn or raise now (1.5C `004eb830`, Steam `004fdf70`).
    std::optional<int> price_of_skill(const data::Character& character, std::size_t skill) const;
    // Collector's Edition only. That price, also of a skill that the player may not raise now.
    int points_for_next_level(const data::Character& character, std::size_t skill) const;
    // The experience that the skill's next level takes.
    int skill_experience_for_next_level(const data::Character& character, std::size_t skill) const;
    bool raise_skill(data::Character& character, std::size_t skill) const;
    // Adds experience to a skill that the player has, while its level is below `limit` (1.5C `004eb2d0`, Steam
    // `004fdca0`). Returns whether the experience counted.
    bool add_skill_experience(data::Character& character, std::size_t skill, int points, int limit) const;
    // The skill experience for an attack or a missile that hurt a target of `target_level` (1.5C in `00426d60` and
    // `00428ba0`, Steam in `0042b0d0` and `0042d9b0`). `skill` is that of the weapon, or Kung Fu for bare hands.
    void add_attack_experience(data::Character& character, std::size_t skill, int target_level,
                               std::minstd_rand& random) const;

    // Whether the player may learn the skill at all, by its classes.
    bool may_have(const data::Character& character, std::size_t skill) const;

    bool is_steam_version() const { return steam_version_; }
    // Whether an NPC may start the player on a class that goes into either of two slots of `Character::classes`: one
    // of the two has to be empty. The Collector's Edition also asks for the attributes, with the gear, and the skills
    // of the class (`004c9610`). The Steam version asks for nothing more (`004e4870`).
    bool can_take_class(const data::Character& character, std::size_t slot, std::size_t other_slot,
                        std::size_t class_number) const;
    // The item that comes with a class from an NPC, 0 for none: in the Steam version the ability of each of the first
    // four classes (`004e8950`).
    std::int32_t ability_of_class(std::int32_t class_number) const;

private:
    bool steam_version_;
    const data::CharacterRules* rules_;
};

// Steam version: the attribute points that a player puts in, and can take back, for as long as its equipment window is
// open (`004ff860`, `004ff8a0`). Until `spend` the character has them all unspent, and so has a saved game.
class BonusPoints {
public:
    explicit BonusPoints(const data::Character& character) : offered_(character.attribute_points > 0) {}

    // Whether the character had points when the window opened, which decides what the window shows until it closes.
    bool offered() const { return offered_; }
    int put_in(data::Attribute attribute) const { return put_in_[attribute]; }
    int left(const data::Character& character) const;
    // Both do nothing when there is no point to move.
    void put_in_one(const data::Character& character, data::Attribute attribute);
    void take_back_one(data::Attribute attribute);
    // Raises the attributes for good, also those of the dead.
    void spend(data::Character& character) const;

private:
    bool offered_;
    std::array<int, data::attribute_count> put_in_{};
};

} // namespace odl::rules
