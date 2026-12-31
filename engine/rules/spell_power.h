#pragma once

namespace odl::rules {

// What a caster brings to a spell of one school (docs/systems/spells.md, "How a spell scales").
struct SpellPower {
    bool member = false;
    // The caster's own level.
    int level = 1;
    // A member's level in the skill of the school, or a third of a creature's level.
    int skill = 0;
    // What the heraldries of the school add to the multiplier, which starts at 1.
    float heraldries = 0;
    int spellfire = 0;
    // How much more a member's gear asks for than the member has.
    int shortfall = 0;
    // `CombatRules::strength_of_a_creature`, for a creature.
    float strength = 1;
    // Party members only: the level in Drain Life (skill 43 in 1.5C, 41 in Steam), and heraldry 16.
    int drain_life = 0;
    bool healer = false;
};

} // namespace odl::rules
