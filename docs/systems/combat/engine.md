# Combat in this engine

What is built so far, and what does not work as in the game yet.

Part of [combat](README.md), which lists the other pages on the subject.

`odl::rules::collectors::chance_to_hit` is [the chance to hit](README.md#the-chance-to-hit). `odl::rules::CombatRules` has the
rules of an attack for either release: what a creature and a player bring to it, how it ends,
and how a player holds its guard up (`odl::rules::Guard`). `odl::rules::next_move` has [the
moves of each body type](moves.md), which are code and not read from the
game's files, since the game has them in its program alone. `odl::simulation::ActingCreature`
has a creature start them, with their hits, sweeps and combos, and
`odl::simulation::PlayerCharacter` the player character, on the left button of the mouse or the key
of `attack` in the settings: the moves of its weapon stance (`odl::rules::weapon_stance`) and of
where it steps, with the finisher by the rule of each release (`odl::rules::PlayerAttacker`).
`game/controls` tells a button that is held since a double click, which the Steam release asks
for. `odl::simulation::Simulation` lands them: a creature's on that player, and each hit of the
player's on the creature that it meets or that its sweep reached, whose script it tells, which
it provokes and which earns the player experience when it dies ([what a kill is
worth](../character-growth.md#what-a-kill-is-worth)), with the skill experience of a hit that does
damage (`odl::rules::Growth`). `odl::rules::CombatRules::attacker` is the player as the attacker
of one hit, with the weapon and the skill that deal it. The player holds its guard up on the
right button of the mouse or the key of `block`, and the simulation says whether an attack comes
at that guard and whether somebody to fight is ahead (`odl::simulation::Simulation::foe_ahead`).
Who is hurt staggers by `odl::rules::CombatRules::hit_reaction`, in each release by its own
rule, and the simulation says whose [blood](../effects/launching.md#hits-and-what-they-do) shows,
where a hit that does no damage throws its sparks and which weapons and claws show an effect of
their own (`odl::rules::hit_effect_of`), all of which the scenes launch.

What counts so far:

- **The Collector's Edition**: the strike, the parry and the armour of the two, the accuracy
  of the weapon, the roll of its damage, the Strength of a player, and the 1 less of a
  creature's attack on a player.
- **The Steam release**: the levels, the miss and the dodge, the quality of the weapon with
  the Strength, a player's critical hit, the damage of a creature on a player, and what
  armour takes off. A creature is spawned with the attributes, the hit points and the wait of
  that release.
- **The skills of a fight**, by the rule of each release: that of the weapon which deals the
  hit, those for two weapons and for a weapon for two hands on the second hit of a move, Kung
  Fu in a punch and a kick, Parry against an attack and a missile, and Iron Will when a player
  staggers. The second hit of a move is dealt with the weapon in the second hand of a player
  that holds two, which wears of it in the Steam release.
- **What a player wears** (`odl::rules::CombatRules::player_fighter`): the ratings of its armour and what
  its gear adds to the armour, the strike, the damage, the wait and to the parry, which is the dodge
  in the Steam release; there the rating of its shield, its skills of armour and the quality of the
  pieces as well. The [bonuses of a find](../../formats/tables/item-table.md#item-instances) add to the same
  numbers and to the attributes, but for those named below. In the Collector's Edition a piece that
  asks for more than its wearer has takes [its
  shortfall](../character-growth.md#what-the-attributes-give) off the strike and the parry and adds to
  the wait.
- **The guard of a player**, by the rule of each release, and its stance of a fight. A shield
  with a rating blocks every attack that comes at the raised guard from within an eighth of a
  turn of where the player faces.
- **The guard of a creature** (`odl::simulation::ActingCreature::raises_shield`), and its counter
  to an attack that it avoids.
- **The wear of shields** (`odl::rules::CombatRules::condition_after`), of the player and of
  creatures, by the rule of each release. One that breaks is no longer drawn, and one of the Steam
  release that is worn lets its share through and is less armour. The
  [grade](../treasure.md#how-a-find-is-made) of the weapon and of the pieces counts there.
- **The wear of a player's armour** (`odl::rules::CombatRules::wear_armour`), by the rule of each
  release, and in the Steam release that of its weapon (`odl::rules::CombatRules::wear_weapon`) and
  of the weapons of creatures (`odl::simulation::Actor::wear_weapon`), which then roll less damage.
- **The push** (`odl::rules::push_of` and `odl::simulation::Push`), of a player and of
  creatures, dead or alive. It wears off as in the game at 30 frames a second, whatever the
  frame rate is. The first of a move's two hits pushes less (`odl::rules::Move::pushes_less`),
  a player's as a creature's.
- **The second weapon of a creature** (`odl::level::second_weapon_of`): it is drawn, the
  creature strikes with it one time in three by [this
  rule](missiles.md#which-weapon-a-creature-holds), and the attack is then dealt, pushes and shows
  its effect with that item.
- **The light of claws** (`odl::rules::claw_light_of`): which attack lights which claw, the try
  that it takes, when both go out, and the [emitter](../effects/carried-emitters.md#what-the-code-here-does)
  on each hand meanwhile.
- **The attack of a leap**: a creature [in the air from its
  leap](../creature-behaviour.md#leaping) starts the move that its body type has for that, as soon
  as it is near enough and free to strike.
- **The bows and the weapons to throw of creatures.** A creature carries its ranged weapon
  put away (`odl::level::ranged_weapon_of`, `put_away_of`), takes it in its hand by [this
  rule](missiles.md#which-weapon-a-creature-holds) (`odl::simulation::ActingCreature`), and shoots or
  throws in the time of its body type (`odl::rules::shot_of`) when it has a clear line.
  `odl::simulation::Simulation` has the missile fly, stop at the world and land on the player
  character, by the roll of each release (`odl::rules::CombatRules::resolve_missile`), with
  the push of items 324 and 356. The scenes draw the arrow in the hand and the missile in the
  air.
- **The bow and the weapon to throw of the player character.** An attack with either in the
  hand shoots or throws in [these times](missiles.md#how-a-player-shoots-and-throws) (`odl::rules::shot_of_a_player`,
  `odl::rules::CombatRules::shot_delay`), at the foe ahead or the target by the rule of each release
  or where the player looks, and uses nothing up (`odl::rules::missile_in_hand`). The missile
  lands on the first creature in its way by the roll of a missile, with the range and the aim
  of the player's skill, and one that misses flies on past that creature and sinks. The
  missile of a creature lands the same way on another creature. A weapon that was thrown lies
  for 5 seconds and cannot be picked up.
- **The weapons that shoot magic** (`odl::rules::cast_of_a_weapon`), of players and of creatures:
  the attack launches [the missiles of the weapon](../effects/launching.md#weapons-and-items), which do
  the damage of a spell and not that of an attack.
- **The statuses and conditions** of the two (`odl::rules::StatusRules::weigh`), and [what a hit
  may add](damage.md#what-a-hit-may-add) (`hit`), of attacks and of missiles.
- **[Area damage](damage.md#area-damage)**, for [spells](../spells.md#what-the-code-here-does), traps and an
  item that blows up as it is picked up, with the shields and the resistances of both releases
  (`odl::rules::Spells`).

Not as in the game:

- Of the skills only those named above count, those of armour in the Steam release and that of a
  missile for its aim and its range: Sneak, Backstab, Critical Strike, Inflict Wounds, Crushing Blow
  and the rest add nothing to an attack, and neither does a target that is busy with its own attack
  or staggers. Heraldries count for the resistances alone. In the Collector's Edition the skill of a
  weapon to throw adds nothing to the strike of its missile. What gear adds to the critical hits,
  the power and the influence counts for nothing.
- A player that swims starts no attack until it stops. Only the [effect 13](damage.md#what-a-hit-may-add) of a
  weapon gives a killing blow.
- A push goes along the ground alone, also in the air. A creature is not pushed off a ledge: it
  stops where there is no floor within a step. The first creature of a level pushes like any
  other, and monster 744 is not pushed when it dies.
- A player that shoots shows no arrow in its hand, and one that throws keeps its weapon in sight.
- The magic weapon of a creature never runs out of charges.
- What a creature had that falls beside its body is whole, where the game leaves it as worn as it was.
- A worn weapon also does less with the damage that a spell on it gives, where the Steam release
  asks for its condition only when no spell does (`0042b0d0`).
- The guard of the Steam release stays up without a break, where the game takes it down and
  puts it up again every second or two.
- A creature that has no shield with a rating holds none up. The game has some body types block with
  none, but none of those would raise it by itself.
- The four NPCs that the game lets nobody hurt, or only with one item, can be hurt like
  any other.
- The bare hands of body types 136, 140 and 141 count as a Kung Fu of 1 in the game and as none here.
- A claw is lit on a hand that a cast or a status has put an emitter on already, where the game lights none.
- An attack or a sweep of a creature meets the player character, and another creature only [when
  the two are foes](../creature-behaviour.md#what-the-code-here-does).
- A missile starts 0.75 of the creature's height up, not in its hand, and meets a cylinder round
  whom it meets, not the triangles of a model. Items 324 and 356 push the player alone. A missile
  does not stay in whom it hits, and makes no sound. One that is in the air is not saved with the
  game.
- Body type 40 throws in one attack, at its first try. A creature that dies with a shot under
  way does not let it go, which the game was [not read](README.md#open-points) to settle.
- Of what settles [which weapon a creature holds](missiles.md#which-weapon-a-creature-holds), the count of
  its arrows, item flag `0x20000`, the flag of the creature and the rule of item 365 are left
  out. No bow and no weapon to throw in the game's files has that item flag.
- A clear line minds other creatures within 384 units, but the world and the props on the line
  alone. A missile is always aimed at 0.75 of its target's height, a prop stops it as the
  world does, and it is gone after 10 seconds in the air. The arrow in a creature's left hand
  is drawn beside what that hand holds, where the game shows it in its place.
- In the Steam release a missile wears a shield and armour by the rule of an attack; the
  numbers that the game's routine for a missile hands over were not compared with those of an
  attack.
