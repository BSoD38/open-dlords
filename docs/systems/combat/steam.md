# Combat in the Steam version

The levels decide who hits, there are misses and dodges, and armour takes damage off.

Part of [combat](README.md), which lists the other pages on the subject.

## Who hits

Two numbers are drawn. La and Ld are the levels of the attacker and the target, and
G = (La − Ld) + 10 × ((La − Ld) / 3).

1. **Miss**: 100 − (B + G + 0.2 × (Dexterity + skill + S) / (1 + (La − 1) / 100)) percent, from
   0 to 95. B is 90; with the [difficulty](../statuses.md#the-strength-of-a-creature) q above 1 it
   is 90 − 5 × q for a player and 90 + 5 × q for a creature that strikes one, and with q below
   1 it is 95 and 80. An attack under status 1, 4, 11, 21 or 22 never misses.
2. **Parry**: (Parry + half the skill with the weapon in hand) / (1 + Ld / 10) − G / 5, 0 at the
   least. Only a player that has the skill.
3. **Dodge**: 0.2 × Agility / (1 + (Ld − 1) / 100) − G / 5 + what the gear adds + the heraldries + 5 with
   status 12.

The second number is set against the parry, and then against parry and dodge together. Who is
asleep, held, charmed, of stone or blind does neither. Fear halves the dodge, but not the 5 of status 12.

**The skill** in the miss is the player's level in the skill of the weapon that deals the hit,
and its own level for a weapon that has none. For a weapon for two hands it is the mean of
that and Two-Hand where Two-Hand is the lower. For the second hit of a move it is then the
mean of that and Dual Weapon, or Dual Two-Hand for a weapon for two hands, where that is the
lower; the 10 less of the Collector's Edition are not taken off. For a punch or a kick of Kung
Fu it is Kung Fu, which S has too.

S is the sum of the Collector's Edition but for this:

| What | S in Steam |
|---|---|
| Axe | +2 for a Dwarf, nothing for others |
| Weapon made against the target's type | +10 |
| Attacker blind; afraid | −20; −5 |
| Target asleep, held, charmed or of stone | +20 |
| Target that cannot act or walk yet | As there, 3 at the most |
| Target sneaking | −15, as one that is faint |
| Statuses 1 and 10 | Nothing |
| The weapon's skill | Not in S: it has its own term above |

**Sneaking** is a status there (2), which any attack ends. Such an attack has S + 2 + Sneak and
damage + 100 + 5 × Sneak %, and from behind + Backstab and + 25 + 10 × Backstab %.

## The damage of an attack

1. The roll of the weapon, less when it is worn: r × condition / durability + 1.
2. + Strength / 10 × Q − Q, Q being the quality of the weapon. This is all that Strength does.
   A strike spell puts [its own roll](../spells.md#in-the-steam-release) in place of these two.
3. The damage in percent: the style, sneaking, the heraldries, the gear, status 12 of the attacker
   (+35) and status 3 of either (+100).
4. Kung Fu as in the Collector's Edition; twice for a weapon made against the type.
5. **Critical**: twice the damage, with 3 % and a seventh of the Dexterity. An attacker with status
   5 does three quarters instead.
6. A creature's damage on a player × q above 1.
7. **The shield**: blocked whole with 10 × (its condition / 10 + 1) %, a tenth of the condition in
   percent; else with p = 40 + 10 × its rating %, 100 at the most; else p / 2 + random below p / 2
   percent comes off, and the rest goes on to the armour. A creature that counters the attack
   (below) takes nothing of it.
8. **Armour**: T / (1 + Ld / 10) / (1 + Q / 10) − G percent, from 0 to 75, with T the armour and
   the skill for its kind, less 5 % for each point of the weapon's accuracy and 1 % for each
   level of Kung Fu in a punch or a kick, 75 % at the most, and Q the quality of the pieces. Of the
   statuses 9 adds 15 % to that, 12 adds 5, vines 10, and 10 takes 25 off.
   When nothing came off, 1 less half the time.

The damage of spells and of what burns goes through the armour as well.

**The armour of a player** (`004fae80`). T is the rating of the armour, the belt, the bracers
and the shield that it wears, each less with its condition (`0041e920`): 1 + rating × what is
left of it, the rating at the most and 0 when nothing is. What the gear adds comes on top. **The
shield need not be raised for that.** T is taken times f (`0041e5a0`), from 0.25 to 1.5: 0.9,
and for each piece whose skill n is one of the five of armour, 11 for cloth to 15 for plate,
0.02 × (n − 10) × e more. With x the sum of the player's level in each of the five, divided by 1
+ how far that skill is from n and cut to a whole number, less the quality of the piece, e is x
when that is not above 0, else half of x and 5 at the most. Q is the mean quality of the pieces
(`0041e520`), less the difficulty rounded when that is above 1, from 1 to 10. What the gear adds
to the parry adds to the dodge.

A missile does (1 + La / 10) times its roll, and a shield always stops it. Where the target is a
player and the creature that shot is of a higher level, the player's level stands for La. The
term of S is less by one for each 3,072 that the target is beyond the range of the item that
flies, and 1,024 a level of a player's skill.

## What a hit may add in Steam

The weapon's effects are those of the Collector's Edition. Of the skills, k being the level
and c the chance of the weapon's own effect:

| Skill | Chance, % | Does |
|---|---|---|
| Bleeding Wound | c + 3 × k + 5, 50 at the most | Bleeds |
| Dragonfire | 3 × k + 5, 50 at the most | Burns, in place of bleeding |
| Stun | c + 3 × k + 5, 50 at the most | Stuns for up to 5 seconds |
| Terror | c + 3 × k + 5 | Fear for 8 to 15 seconds |
| Entangle | c + 2 × k + 8 | Vines, 5 seconds or more |
| Twisted Master | 2 × k + 8, 50 at the most | A creature fights for the player, 15 seconds |
| Seduction | 2 × k + 8, 50 at the most | Charms, and draws the others' hate, 10 seconds |
| Phantasm | 3 × k + 5, 50 at the most | The player is faint for 3 seconds |
| Whirlwind | 3 × k + 5, 50 at the most | The player is fast for 5 seconds |
| Cripple | 2 × k + 5 or 3 × k + 5 | One of seven at random: bleeding, fear, stun, weak, slow, blind, a killing blow |
| Divine Mend | 10 + k × the damage | Gives back up to a third of the damage |
| Lethal Strike, Hawkeye | 2 × k + 8, 35 at the most | The killing blow of the Collector's Edition |

What holds a player lasts 8 seconds at the most, half as long for each hold within the last
20 seconds, and does nothing after three ([more](../statuses.md#the-conditions)).

A missile has the terms of S of an attack. Status 3 of its target adds random below 100 percent to
the damage, that of who shot nothing, and status 12 of who shot adds to S alone. It never hurts a
player when the creature that shot fights for one.

## Other rules in Steam

- **Stagger** comes no sooner than 100 ms after the last damage, and n is 20 × the damage / the
  most hit points: nothing below 2, light at 2 for 300 ms, medium at 3 for 600 ms, at 4 medium
  for 700 ms or heavy for 1,300 one time in two each, and heavy from 5 on. Iron Will takes a
  twentieth of the damage off for each level first, and a random number below the level + 2
  (`00427b00`). The same body types are knocked down. One that casts a spell does not stagger
  and the spell is not lost: damage delays it by up to 30 % of its time, then 20, then
  10. A creature steps back one time in three, by the rule of the Collector's Edition, when the
  damage comes within those 100 ms or is no more than a twentieth of its most hit points, and a
  big creature takes no notice of the same small damage (`00427eb0`).
- **Armour** wears from level 5 on, every time that a hit of 2 or more reaches it. The piece is the
  one that the Collector's Edition picks, and it loses its durability by the rule of a shield
  below. For that n is its rating as its condition leaves it, with the player's level in the skill
  of the piece less its grade for one of cloth to plate, and one random number below 3 more and
  another less, 1 at the least. It then gives less with its condition. At 0 it stays and does
  nothing.
- **Weapons wear** with a damage of 2 or more: those of a player from level 5 on, and those of a
  creature at any level. The weapon loses a random number from 0 to m, m being a random number below
  n or half the damage, whichever is less. n is the rating of the shield that blocked the attack, as
  its condition leaves it. Else it is half the armour of a creature that is struck, and of a player
  the n of the piece that the attack wears, or 0 below level 5. It is 2 at the least. The roll of a
  worn one is less, as [above](#the-damage-of-an-attack). At 0 it stays, and rolls 0. What a body
  holds is whole again.
- **A shield** wears at any level (`00428f40`), by its rating n as its condition leaves it. For a
  player with s levels in Shield n is n × (2 + (s − the grade of the shield) / 10), s at the most;
  it is 1 at the least. Nothing comes of damage that is not above a random number up to n. Then n
  random numbers come off, below 2, 3, 3, 4, 4 and so on. When less than 2 is left, it wears one
  time in two, as of 2. It loses a random number below what is left, and does not break.
- The push is the same, by the damage before armour takes its share: an attack of which
  nothing is left pushes too.
- **A creature** raises its shield by the same rule. It counters an attack that its shield
  blocked one time in two, and one that missed or that it parried or dodged one time in three.
- **The guard** of a player is up for as long as the block button is held. Its count runs out
  after one to two seconds as in the Collector's Edition, but the button asks for it again in
  every frame that it is held, so that it goes up again at once, and by itself after a
  stagger. The action button takes it down and swings (`0044bf70`), and it is up again when
  the wait after the swing is over. Behind it a player goes forward and sideways at 0.75 of
  its speed and back at 0.9, and back comes before sideways there. The steps are asked for
  faster than they are: 1.675 times forward, 1.5 times sideways and 1.35 times back
  (`0045bb60`). A player jumps behind its guard, which stays up in the air (`004064b0`; its
  mode is not that of a guard, as it is in the Collector's Edition), and a dodge or a roll
  goes on under it. No key holds it up: the command of the block button turns a mode of point
  and click on and off there, and the right button of the mouse alone blocks.
- **Whom a player has to fight** is looked for within 32,768 units and three sixteenths of a
  turn to either side.
- **A creature shoots and throws** as in the Collector's Edition, with the same times for the
  same body types, and its missile flies and ends the same way. Three things differ. The
  routine that starts the attack hands the bow or the throw the hand that it chose, where
  the Collector's Edition has them read the weapon in the first hand whatever was chosen.
  An item leaves a hand only when it is ammunition or a weapon to throw; else nothing
  flies and the hand keeps what it shows. And a creature is also free to shoot in state
  0x12, which was not followed further.

## The numbers in Steam's equipment window

[The window](../ui/pages-steam.md#the-equipment-window) shows six numbers (`004ff950`). Each counts what is
worn, by the record of the item and by its rolled bonuses, and [the
heraldries](../character-growth.md#the-heraldries) (`004f4d20`). Of [the fight itself](#who-hits) they
leave out what the target, the difficulty and the statuses add, but for the statuses of the armour.

- **Strike**: 80 + Dexterity + the strike bonuses, held from 5 to 100. The skill with the weapon
  does not count.
- **Damage** (`004fe260`) is that of the weapon in the main hand, or of the fist, and beside it
  that of a second weapon. It is that of the melee weapons also with the ranged one in hand. The
  lowest roll is count + base + b and the highest count × sides + base + b, with b the rolled
  bonus of that weapon. The b of all that is no weapon adds to the main hand. To each of the two
  comes its share of the damage bonuses in percent, cut to a whole number towards 0. Strength, the
  grade and the condition do not count.
- **Critical**: 3 + a seventh of the Dexterity, cut to hundredths, + the critical bonuses / 100.
  No heraldry adds to it.
- **Speed**: 100 × (724 / the time between two attacks) − 100 + that of the heraldries. **The
  division is one of whole numbers**, so that it is −100, 0, 100 or 200 before the heraldries.
  724 ms is the time at an Agility of 12, and the least time is 200.
- **Parry and dodge**: [as in the fight](#who-hits) for an attacker of the same level, with the
  skill of the melee weapon in the main hand.
- **Protection**: [the share of the armour](#the-damage-of-an-attack) for an attacker of the same
  level whose weapon has no accuracy, cut to tenths.
