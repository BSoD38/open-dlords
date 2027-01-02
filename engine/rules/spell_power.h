#pragma once

namespace odl::rules {

// What a caster brings to a spell of one school (docs/systems/spells.md, "How a spell scales").
struct SpellPower {
    bool is_player = false;
    // The caster's own level.
    int level = 1;
    // A player's level in the skill of the school, or a third of a creature's level.
    int skill = 0;
    // What the heraldries of the school add to the multiplier, which starts at 1.
    float heraldries = 0;
    int spellfire = 0;
    // How much more a player's gear asks for than the player has.
    int shortfall = 0;
    // `CombatRules::roll_creature_strength`, for a creature.
    float strength = 1;
    // Player characters only: the level in Drain Life (skill 43 in 1.5C, 41 in Steam), and heraldry 16.
    int drain_life = 0;
    bool healer = false;
};

} // namespace odl::rules
