# Combat in this engine

This page lists what is built so far, and what does not work as in the game yet.

Part of [combat](README.md), which lists the other pages on the subject.

**The rules.**

- `odl::rules::collectors::chance_to_hit` is [the chance to hit](README.md#the-chance-to-hit).
- `odl::rules::CombatRules` has the rules of an attack for either version: what a creature and a player bring to it, how
  it ends, and how a player holds the guard up (`odl::rules::Guard`).
- `odl::rules::next_move` has [the moves of each body type](moves.md). The moves are written into the code and are not
  read from the game's files, because the game has them in its program only.

**Attacks.**

- `odl::simulation::ActingCreature` makes a creature start its moves, with their hits, sweeps and combos.
- `odl::simulation::PlayerCharacter` does the same for the player character, on the left mouse button or the key of
  `attack` in the settings. The moves depend on the weapon stance (`odl::rules::weapon_stance`) and on where the player
  steps. The finisher follows the rule of each version (`odl::rules::PlayerAttacker`).
- `game/controls` tells whether a button has been held since a double click, which Steam asks for.
- `odl::simulation::Simulation` lands the attacks. A creature's attacks land on the player character. Each hit of the
  player lands on the creature that it meets or that its sweep reached. The simulation tells the script of that creature
  about the hit and provokes the creature.
- When the creature dies, the player earns experience ([what a kill is
  worth](../character-growth.md#what-a-kill-is-worth)). A hit that does damage also earns skill experience
  (`odl::rules::Growth`).
- `odl::rules::CombatRules::attacker` is the player as the attacker of one hit, with the weapon and the skill that deal
  it.

**Being attacked.**

- The player holds the guard up with the right mouse button or the key of `block`. The simulation says whether an attack
  comes at that guard and whether there is somebody to fight ahead (`odl::simulation::Simulation::foe_ahead`).
- A creature or player who is hurt staggers by `odl::rules::CombatRules::hit_reaction`, by the rule of each version.
- The simulation says whose [blood](../effects/launching.md#hits-and-what-they-do) shows, where a hit that does no
  damage throws its sparks, and which weapons and claws show an effect of their own (`odl::rules::hit_effect_of`). The
  scenes launch all of these.

What counts so far:

- **The Collector's Edition**: the strike, the parry and the armour of attacker and target, the accuracy of the weapon,
  the roll of its damage, the Strength of a player, and the 1 less of a creature's attack on a player.
- **Steam**: the levels, the miss and the dodge, the quality of the weapon with the Strength, a player's critical hit,
  the damage of a creature on a player, and what armour takes off. A creature is spawned with the attributes, the hit
  points and the wait of Steam.
- **The combat skills**, by the rule of each version: the skill of the weapon which deals the hit, the skills for two
  weapons and for a weapon for two hands on the second hit of a move, Kung Fu in a punch and a kick, Parry against an
  attack and a missile, and Iron Will when a player staggers. For a player who holds two weapons, the weapon in the
  second hand deals the second hit of a move. In Steam that weapon wears from it.
- **What a player wears** (`odl::rules::CombatRules::player_fighter`): the ratings of the armour, and what the gear adds
  to the armour, the strike, the damage, the wait and the parry. In Steam, what the gear adds to the parry adds to the
  dodge, and the rating of the shield, the armour skills and the quality of the pieces count too.
- The [bonuses of a find](../../formats/tables/item-table.md#item-instances) add to the same numbers and to the
  attributes, except for the numbers named under "Not as in the game".
- In the Collector's Edition, a piece that asks for more than its wearer has takes [its
  shortfall](../character-growth.md#what-the-attributes-give) off the strike and the parry and adds to the wait.
- **The guard of a player**, by the rule of each version, and the player's stance of a fight. A shield with a rating
  blocks every attack that comes at the raised guard from within an eighth of a turn of where the player faces.
- **The guard of a creature** (`odl::simulation::ActingCreature::raises_shield`), and its counter to an attack that it
  avoids.
- **The wear of shields** (`odl::rules::CombatRules::condition_after`), of the player and of creatures, by the rule of
  each version. A shield that breaks is no longer drawn. In Steam, a worn shield lets its share of the damage through
  and counts as less armour. The [grade](../treasure.md#quality-and-bonuses-of-found-items) of the weapon and of the pieces counts
  there.
- **The wear of a player's armour** (`odl::rules::CombatRules::wear_armour`), by the rule of each version.
- **The wear of weapons** in Steam: the player's weapon (`odl::rules::CombatRules::wear_weapon`) and the weapons of
  creatures (`odl::simulation::Actor::wear_weapon`). A worn weapon rolls less damage.
- **The push** (`odl::rules::push_of` and `odl::simulation::Push`), of a player and of creatures, dead or alive. It
  wears off as in the game at 30 frames a second, whatever the frame rate is. The first of a move's two hits pushes
  less (`odl::rules::Move::has_reduced_push`), for a player as for a creature.
- **The second weapon of a creature** (`odl::level::second_weapon_of`): it is drawn, and the creature attacks with it
  one time in three by [this rule](missiles.md#which-weapon-a-creature-holds). The attack then deals damage, pushes and
  shows its effect with that item.
- **The light of claws** (`odl::rules::claw_light_of`): which attack lights which claw, the try that it takes, when both
  go out, and the [emitter](../effects/carried-emitters.md#what-this-engine-does) on each hand meanwhile.
- **The attack of a leap**: a creature [in the air from its leap](../creature-behaviour.md#leaping) starts the move that
  its body type has for that, as soon as it is near enough and free to attack.
- **The bows and the weapons to throw of creatures.** A creature carries its ranged weapon put away
  (`odl::level::ranged_weapon_of`, `put_away_of`). It takes the weapon in its hand by [this
  rule](missiles.md#which-weapon-a-creature-holds) (`odl::simulation::ActingCreature`). It shoots or throws in the time
  of its body type (`odl::rules::shot_of`) when it has a clear line.
- **The missiles of creatures.** `odl::simulation::Simulation` makes the missile fly, stop at the world and land on the
  player character, by the roll of each version (`odl::rules::CombatRules::resolve_missile`), with the push of items 324
  and 356. The scenes draw the arrow in the hand and the missile in the air.
- **The bow and the weapon to throw of the player character.** An attack with either of them in the hand shoots or
  throws in [these times](missiles.md#how-a-player-shoots-and-throws) (`odl::rules::player_shot`,
  `odl::rules::CombatRules::shot_delay`). The shot goes at the enemy ahead or at the target, by the rule of each
  version, or where the player looks. It uses nothing up (`odl::rules::missile_in_hand`).
- The missile of the player lands on the first creature in its way by the roll of a missile, with the range and the aim
  of the player's skill. A missile that misses flies on past that creature and sinks. The missile of a creature lands
  on another creature in the same way. A weapon that was thrown lies for 5 seconds and cannot be picked up.
- **The weapons that shoot magic** (`odl::rules::weapon_cast`), of players and of creatures: the attack launches
  [the missiles of the weapon](../effects/launching.md#weapons-and-items). They do the damage of a spell and not the
  damage of an attack.
- **The statuses and conditions** of players and creatures (`odl::rules::StatusRules::weigh`), and [what a hit may
  add](damage.md#extra-effects-of-a-hit) (`hit`), from attacks and from missiles.
- **[Immunities](immunities.md#what-this-engine-does)** (`odl::rules::attack_exception`): the NPCs that a strike or a
  missile cannot hurt, the one item that hurts two of them, and what monster 611 takes in the Collector's Edition.
- **A weapon made against the type of its target** (`odl::data::ItemRecord::effective_against`): its strike on a
  creature of such a type gets [what the game gives it](README.md#an-attack) in each version
  (`odl::rules::CombatRules::empower`), from a player or from another creature. A missile gets nothing, as in the game.
- **[Area damage](damage.md#area-damage)**, for [spells](../spells.md#what-this-engine-does), traps and an item that
  blows up as it is picked up, with the shields and the resistances of both versions (`odl::rules::Spells`).

Not as in the game:

- **Skills.** Only the skills named above count, the armour skills in Steam and the skill of a missile for its aim and
  its range. Sneak, Backstab, Critical Strike, Inflict Wounds, Crushing Blow and the rest add nothing to an attack. In
  the Collector's Edition, the skill of a weapon to throw adds nothing to the strike of its missile.
- A target that is busy with its own attack, or that staggers, adds nothing to an attack.
- Heraldries count for the resistances only.
- What gear adds to the critical hits, the power and the influence counts for nothing.
- A player who swims starts no attack until the swimming stops.
- Only the [effect 13](damage.md#extra-effects-of-a-hit) of a weapon gives a killing blow.
- A push goes along the ground only, also in the air. A creature is not pushed off a ledge: it stops where there is no
  floor within a step. The first creature of a level is pushed like any other, and monster 744 is not pushed when it
  dies.
- A player who shoots shows no arrow in the hand, and a player who throws keeps the weapon in sight.
- The magic weapon of a creature never runs out of charges.
- The things that fall beside a creature's body are whole. The game leaves them as worn as they were.
- A worn weapon also does less with the damage that a spell on it gives. Steam asks for the condition of the weapon only
  when no spell gives damage (`0042b0d0`).
- The guard of Steam stays up without a break. The game takes it down and puts it up again every second or two.
- A creature that has no shield with a rating holds none up. In the game some body types block without such a shield,
  but none of those body types would raise it by itself.
- The bare hands of body types 136, 140 and 141 count as a Kung Fu of 1 in the game and as no Kung Fu here.
- A claw is lit on a hand that already has an emitter from a cast or a status. The game lights none there.
- An attack or a sweep of a creature meets the player character. It meets another creature only [when the two are
  foes](../creature-behaviour.md#what-this-engine-does).
- **Missiles.**
  - A missile starts 0.75 of the creature's height up, not in its hand.
  - It meets a cylinder round a creature or player, not the triangles of a model.
  - Items 324 and 356 push the player only.
  - A missile does not stay in the target that it hits.
  - A missile that is in the air is not saved with the game.
  - A missile is always aimed at 0.75 of its target's height.
  - A prop stops a missile as the world does.
  - A missile is gone after 10 seconds in the air.
- Body type 40 throws in one attack, at its first try.
- A creature that dies with a shot under way does not let the shot go. What the game does here is [not
  known](README.md#open-points).
- Some of what decides [which weapon a creature holds](missiles.md#which-weapon-a-creature-holds) is left out: the count
  of its arrows, item flag `0x20000`, the flag of the creature and the rule of item 365. No bow and no weapon to throw
  in the game's files has that item flag.
- For a clear line, other creatures within 384 units of the line count, but the world and the props count only when they
  are on the line itself.
- The arrow in a creature's left hand is drawn beside what that hand holds. The game shows the arrow in its place.
- In Steam, a missile wears a shield and armour by the rule of an attack. The numbers that the game's routine for a
  missile passes on were not compared with those of an attack.
