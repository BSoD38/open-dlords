# Combat in the Steam version

In the Steam version the levels decide who hits, there are misses and dodges, and armour takes damage off.

Part of [combat](README.md), which lists the other pages on the subject.

## The chance to hit

The game draws two numbers for an attack. The chances use these values: La is the level of the attacker, Ld is the level
of the target, and G = (La − Ld) + 10 × ((La − Ld) / 3).

1. **Miss**: the chance is 100 − (B + G + 0.2 × (Dexterity + skill + S) / (1 + (La − 1) / 100)) percent, from 0 to 95.
   B is 90, but the [difficulty](../statuses.md#difficulty-and-monster-strength) q changes it for a player who attacks a
   creature and for a creature that attacks a player. With q above 1, B is 90 − 5 × q for the player and 90 + 5 × q for
   the creature. With q below 1, B is 95 for the player and 80 for the creature. An attack under status 1, 4, 11, 21 or
   22 never misses.
2. **Parry**: the chance is (Parry + half the skill with the weapon in hand) / (1 + Ld / 10) − G / 5, 0 at the least.
   Only a player who has the Parry skill can parry.
3. **Dodge**: the chance is 0.2 × Agility / (1 + (Ld − 1) / 100) − G / 5 + what the gear adds + the heraldries + 5 with
   status 12.

The first number decides the miss. The game compares the second number with the parry chance, and then with the parry
and dodge chances together. A target that is asleep, held, charmed, of stone or blind can neither parry nor dodge. Fear
halves the dodge, but not the 5 of status 12.

**The skill** in the miss formula is the player's level in the skill of the weapon that deals the hit. For a weapon
without a skill, it is the player's own level. Then:

- For a weapon for two hands, if Two-Hand is lower than the skill, the skill becomes the mean of the two.
- For the second hit of a move, if Dual Weapon is lower than the skill, the skill becomes the mean of the two. For a
  weapon for two hands, Dual Two-Hand is used instead of Dual Weapon. The 10 less of the Collector's Edition is not
  taken off.
- For a punch or a kick of Kung Fu, the skill is Kung Fu. S includes Kung Fu too.

S is the same sum as in the Collector's Edition, with these differences:

| What | S in Steam |
|---|---|
| Axe | +2 for a Dwarf, nothing for others |
| Weapon made against the target's type | +10 |
| Attacker blind; afraid | −20; −5 |
| Target asleep, held, charmed or of stone | +20 |
| Target that cannot act or walk yet | As in the Collector's Edition, 3 at the most |
| Target sneaking | −15, the same as for a faint target |
| Statuses 1 and 10 | Nothing |
| The weapon's skill | Not in S: the miss formula above has its own term for it |

**Sneaking** is a status in Steam (status 2), and any attack ends it. An attack out of sneaking has S + 2 + Sneak and
damage + 100 + 5 × Sneak %. From behind, it also has S + Backstab and damage + 25 + 10 × Backstab %.

## The damage of an attack

The game works out the damage in these steps:

1. Take the roll r of the weapon. A worn weapon does less: r × condition / durability + 1.
2. Add Strength / 10 × Q − Q, where Q is the quality of the weapon. Strength does nothing else. A strike spell replaces
   steps 1 and 2 with [its own roll](../spells.md#in-steam).
3. The damage in percent: the style, sneaking, the heraldries, the gear, status 12 of the attacker
   (+35) and status 3 of either (+100).
4. Kung Fu as in the Collector's Edition; twice for a weapon made against the type.
5. **Critical**: twice the damage, with 3 % and a seventh of the Dexterity. An attacker with status
   5 does three quarters instead.
6. With q above 1, a creature's damage on a player is multiplied by q.
7. **The shield** can block the attack:
   - It blocks the whole attack with a chance of 10 × (its condition / 10 + 1) %, where the condition is in percent.
   - Otherwise it blocks the whole attack with a chance of p = 40 + 10 × its rating %, 100 at the most.
   - Otherwise p / 2 + random below p / 2 percent is taken off, and the rest goes on to the armour.

   A creature that counters the attack (see below) takes no damage from it.
8. **Armour** takes off T / (1 + Ld / 10) / (1 + Q / 10) − G percent, from 0 to 75. T is the armour and the skill for
   its kind, and Q is the quality of the pieces. T is 5 % less for each point of the weapon's accuracy and, in a punch
   or a kick, 1 % less for each level of Kung Fu, 75 % at the most. Status 9 adds 15 % to T, status 12 adds 5, vines add
   10, and status 10 takes 25 off. When the armour takes nothing off, the damage is 1 less half the time.

The damage of spells and of things that burn goes through the armour too.

**The armour of a player** is worked out like this (`004fae80`):

- T is the rating of the armour, the belt, the bracers and the shield that the player wears. **The shield does not have
  to be raised for this.** What the gear adds comes on top.
- A piece in bad condition counts for less: 1 + rating × the part of its condition that is left, the rating at the most,
  and 0 when nothing is left (`0041e920`).
- T is multiplied by a factor f, from 0.25 to 1.5 (`0041e5a0`). f is 0.9, plus 0.02 × (n − 10) × e for each piece whose
  skill n is one of the five armour skills, from 11 for cloth to 15 for plate.
- To get e, first work out x. Take the player's level in each of the five armour skills, divide it by 1 + how far that
  skill is from n, add up the results, cut the sum to a whole number and subtract the quality of the piece. If x is not
  above 0, e is x. Otherwise e is half of x, 5 at the most.
- Q is the mean quality of the pieces (`0041e520`), less the rounded difficulty when that is above 1, from 1 to 10.
- What the gear adds to the parry is added to the dodge.

A missile does (1 + La / 10) times its roll. A raised shield that still has a rating always stops it. When a creature
shoots at a player of a lower level, La is the player's level. The S term is one less for each 3,072 that the target is
beyond the range of the item that flies plus 1,024 for each level of a player's skill.

## Extra effects of a hit in Steam

The weapon's effects are the same as in the Collector's Edition. The skills add effects too. In the table, k is the
level of the skill and c is the chance of the weapon's own effect:

| Skill | Chance, % | Does |
|---|---|---|
| Bleeding Wound | c + 3 × k + 5, 50 at the most | Bleeds |
| Dragonfire | 3 × k + 5, 50 at the most | Burns, in place of bleeding |
| Stun | c + 3 × k + 5, 50 at the most | Stuns for up to 5 seconds |
| Terror | c + 3 × k + 5 | Fear for 8 to 15 seconds |
| Entangle | c + 2 × k + 8 | Vines, 5 seconds or more |
| Twisted Master | 2 × k + 8, 50 at the most | A creature fights for the player, 15 seconds |
| Seduction | 2 × k + 8, 50 at the most | Charms the target and draws the others' hate to it, 10 seconds |
| Phantasm | 3 × k + 5, 50 at the most | The player is faint for 3 seconds |
| Whirlwind | 3 × k + 5, 50 at the most | The player is fast for 5 seconds |
| Cripple | 2 × k + 5 or 3 × k + 5 | One of seven at random: bleeding, fear, stun, weak, slow, blind, a killing blow |
| Divine Mend | 10 + k × the damage | Gives back up to a third of the damage |
| Lethal Strike, Hawkeye | 2 × k + 8, 35 at the most | The killing blow of the Collector's Edition |

A hold on a player lasts 8 seconds at the most. It lasts half as long for each hold within the last 20 seconds, and does
nothing after three ([more](../statuses.md#the-conditions)).

A missile has the same terms of S as an attack, with these points about statuses:

- Status 3 on the target adds random below 100 percent to the damage.
- Status 3 on the shooter adds nothing.
- Status 12 on the shooter adds to S only.

A missile never hurts a player when the creature that shot it fights for a player.

## Other rules in Steam

- **Stagger** does not happen within 100 ms of the last damage. n is 20 × the damage / the most hit points:

  | n | Stagger |
  |---|---|
  | below 2 | none |
  | 2 | light, 300 ms |
  | 3 | medium, 600 ms |
  | 4 | medium for 700 ms or heavy for 1,300 ms, one time in two each |
  | 5 and more | heavy |

  Iron Will first takes a twentieth of the damage off for each level, and also a random number below the level + 2
  (`00427b00`). The same body types are knocked down.
- A creature that is casting a spell does not stagger and does not lose the spell. Damage delays the spell instead: by
  up to 30 % of its time, then 20, then 10.
- A creature steps back one time in three, by the rule of the Collector's Edition, when the damage comes within those
  100 ms or is no more than a twentieth of its most hit points. A big creature ignores the same small damage
  (`00427eb0`).
- **Armour** wears from level 5 on, every time that a hit of 2 or more reaches it. The game picks the piece as the
  Collector's Edition does. The piece loses durability by the rule for shields below. For that rule, n is the piece's
  rating as its condition leaves it. For a piece of cloth to plate, add the player's level in the skill of the piece
  minus the grade of the piece. Then add a random number below 3 and subtract another one, 1 at the least. A worn piece
  protects less, as its condition says. At 0 it stays on and does nothing.
- **Weapons wear** from a damage of 2 or more. A player's weapons wear from level 5 on, and a creature's weapons wear at
  any level. The weapon loses a random number from 0 to m. m is a random number below n, or half the damage, whichever
  is less. n is:
  - the rating of the shield that blocked the attack, as its condition leaves it;
  - otherwise, half the armour of a creature that is hit;
  - otherwise, for a player who is hit, the n of the armour piece that the attack wears, or 0 below level 5.

  n is 2 at the least. A worn weapon rolls less, as [above](#the-damage-of-an-attack). At 0 it stays, and rolls 0.
  Whatever a dead body holds is whole again.
- **A shield** wears at any level (`00428f40`). n is its rating as its condition leaves it, 1 at the least. For a player
  with s levels in Shield, n is n × (2 + (s − the grade of the shield) / 10), s at the most. Then:
  1. Damage that is not above a random number up to n does nothing.
  2. n random numbers are taken off the damage: below 2, 3, 3, 4, 4 and so on.
  3. The shield loses a random number below the damage that is left. When less than 2 is left, the shield wears one time
     in two, as if 2 were left.

  A shield does not break.
- The push is the same as in the Collector's Edition. It uses the damage before armour takes its share, so an attack of
  which nothing is left pushes too.
- **A creature** raises its shield by the same rule. It counters an attack that its shield blocked one time in two. It
  counters an attack that missed, or that it parried or dodged, one time in three.
- **The guard** of a player stays up for as long as the block button is held. Its count runs out after one to two
  seconds as in the Collector's Edition. The held button asks for the guard again in every frame, so the guard goes up
  again at once, and by itself after a stagger. The action button takes the guard down and swings (`0044bf70`). The
  guard goes up again when the wait after the swing is over.
- Behind the guard a player goes forward and sideways at 0.75 of its speed and back at 0.9. Back comes before sideways
  there. The step animations play faster than normal: 1.675 times forward, 1.5 times sideways and 1.35 times back
  (`0045bb60`).
- A player can jump behind the guard, and the guard stays up in the air (`004064b0`). The mode of the player is then not
  that of a guard, as it is in the Collector's Edition. A dodge or a roll also goes on under the guard.
- No key holds the guard up. In Steam the command of the block button turns a point and click mode on and off, and only
  the right mouse button blocks.
- **Whom a player has to fight** is looked for within 32,768 units and three sixteenths of a turn to either side.
- **A creature shoots and throws** as in the Collector's Edition, with the same times for the same body types, and its
  missile flies and ends the same way. Three things differ:
  - The routine that starts the attack passes the hand that it chose on to the bow or the throw. The Collector's Edition
    makes the bow and the throw read the weapon in the first hand, whatever hand was chosen.
  - An item leaves a hand only when it is ammunition or a weapon to throw. Otherwise nothing flies and the hand keeps
    what it shows.
  - A creature is also free to shoot in state 0x12. It is not known what that state is.

## The numbers in Steam's equipment window

[The equipment window](../ui/pages-steam.md#the-equipment-window) shows six numbers (`004ff950`). Each of them counts
what the player wears (the item records and their rolled bonuses) and [the
heraldries](../character-growth.md#the-heraldries) (`004f4d20`). Compared with [the fight itself](#the-chance-to-hit), the
numbers leave out what the target, the difficulty and the statuses add. Only the statuses for armour count.

- **Strike**: 80 + Dexterity + the strike bonuses, held from 5 to 100. The skill with the weapon does not count.
- **Damage** (`004fe260`) shows the damage of the weapon in the main hand, or of the fist, and next to it the damage of
  a second weapon. It shows the melee weapons even when the ranged weapon is in the hand. The lowest roll is count +
  base + b and the highest is count × sides + base + b, where b is the rolled bonus of that weapon. The b of everything
  that is not a weapon is added to the main hand. Each of the two then gets its share of the damage bonuses in percent,
  cut to a whole number towards 0. Strength, the grade and the condition do not count.
- **Critical**: 3 + a seventh of the Dexterity, cut to hundredths, + the critical bonuses / 100.
  No heraldry adds to it.
- **Speed**: 100 × (724 / the time between two attacks) − 100 + the speed from the heraldries. **The game divides whole
  numbers here**, so before the heraldries the result is −100, 0, 100 or 200. 724 ms is the time at an Agility of 12,
  and the shortest time is 200 ms.
- **Parry and dodge**: [as in the fight](#the-chance-to-hit) for an attacker of the same level, with the
  skill of the melee weapon in the main hand.
- **Protection**: [the share of the armour](#the-damage-of-an-attack) for an attacker of the same
  level whose weapon has no accuracy, cut to tenths.
