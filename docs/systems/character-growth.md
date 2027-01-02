# Character growth

This page explains what a player character starts with, what the character earns, and what attributes, skills, classes
and heraldries do. The two versions work very differently:

- **Collector's Edition:** a kill brings points, and the player spends them directly on attributes and skills. An
  attribute or a skill gets more expensive as it rises. The level is only worked out from the points, and gives a few
  extra points.
- **Steam:** a kill brings experience, and experience brings levels. Each level gives a fixed number of points for
  attributes and skills. Hit points and mana depend on the level and the class.

Both versions share out a kill in the same way, and have the same races, heraldries and awards. The numbers come from
[the character tables](../formats/tables/character-tables.md). What they do in a fight is described in
[combat](combat/README.md) and [spells](spells.md).

**Source:** the code of both versions. Nothing was tried in the running games.

| Routine | 1.5C | Steam |
|---|---|---|
| Shares the worth of a kill | `0041b0f0` | `004208a0` |
| Pays what was earned | `0049b4b0` | `004ad750` |
| Works the level out | `004eaee0` | `004fd310` |
| The total for a level, as the screens show it | `004eaf20` | `004fd3b0` |
| Gives what a level brings | `004ec760` | `0050aa10` |
| Price of an attribute | `004eb110` | 1 point |
| Price of a skill | `004eb250`, `004eb210`, `004eb180` | `004fdc40`, `004fdbf0` |
| Experience of a skill | `004eb2d0` | `004fdca0` |
| Works the sheet out again | `004eb090` | `004fdae0` |
| What the gear adds | `004defe0` | `004fae80` |
| Makes a new character | `004da510`, `004d7f10` | `004f6620`, `004f3db0` |
| Heraldries to choose from | `004d8840` | `004f4a10` |

"Random below `n`" is an integer from 0 to `n − 1`. Unless a rule says otherwise, the game cuts every quotient and
product to a whole number towards zero. The attributes are 0 Strength, 1 Intellect, 2 Dexterity, 3 Agility, 4 Vitality
and 5 Honor.

## What a kill is worth

Both versions share out the worth of a kill in the same way:

1. A creature remembers which player characters have damaged it. The game counts the players that the living ones among
   these characters belong to.
2. The worth of the creature (field 0x9C of [its record](../formats/tables/data-tables.md)) is divided by the number of
   those players.
3. A player's share is divided by the number of that player's living characters. **Each of these characters gets the
   result, whether the character struck the creature or not.** What the divisions leave over is lost.

So in a single-player game, the worth is divided by the number of living player characters. A player character that
damaged the creature and is alive also counts one more kill. The share is paid in the next turn of the game's loop. A
character who is dead by then gets nothing.

The [difficulty](statuses.md#difficulty-and-monster-strength) raises the worth of a creature. At the hardest setting of the
Collector's Edition, it adds 18.75 %.

A treasure of kind 4 and the script function [`expbonus`](npc-scripts.md) are not shared out: every living player
character gets the whole number.

## The Collector's Edition

### Points and levels

What a player earns is added to two numbers: the total, which only grows, and the points to spend. The character page
shows both numbers, the level, and how much is missing to the next level.

The step from level 1 to level 2 is 2,000 of the total. Each step after that is twice as long as the step before, but
1,022,000 at the most. There is no highest level.

| Level | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 |
|---|---|---|---|---|---|---|---|---|---|---|
| Total | 2,000 | 6,000 | 14,000 | 30,000 | 62,000 | 126,000 | 254,000 | 510,000 | 1,022,000 | 2,044,000 |

A player who goes from level L to the next level gets 2,500 × L points to spend, and nothing else: no hit points, no
attribute and no skill. The game works the level out **only when the character page opens**. So a player who does not
open the page keeps the old level and does not get the points. The game uses this stored level for the strength of a
[random encounter](random-encounters.md), for a theft, and wherever it compares two levels.

### The price of an attribute

    1000 × 2 ^ (0.1 × (A − 10 − 4 × affinity))

where A is the present value of the attribute, gear included. The affinity is the affinity of the race, plus the
affinity for a woman if the character is a woman. The price doubles every 10 points, and a point of affinity is worth 4
points of the attribute. A human man pays 1,000 for the 11th point and 2,000 for the 21st. An attribute has no highest
value. A player character who is not well cannot buy.

### The price of a skill

The price of raising a skill from level L to the next is worked out like this:

1. L is raised for the skills that this skill builds on. For each skill in that chain, add the level that is required of
   it, less 1.
2. The cost is 1000 × F × the skill's own factor × (2 × 0.9^k)^L. Some classes of the player learn the skill well, and
   each has a factor of 0.5 or 0.75. F is the product of these factors, and k is the number of these classes.
3. Each point of Intellect over 10 takes 0.5 % off the cost, and each point below 10 adds 0.5 %.
4. The skill experience that the player has for the skill is taken off.

So each level of a skill costs twice as much as the level before if no class of the player learns the skill well. With
one class that learns it well, the factor is 1.8, and with two such classes it is 1.62.

Some skills belong to classes. Only a player of one of these classes can start such a skill at level 0, and the skill
that it builds on must have the required level. Above level 0, the skill that it builds on must be higher than the
present level of the skill.

**Skill experience** goes towards a skill that the player already has, up to a limit level. When the skill experience
reaches the price, the skill rises and the rest is kept.

| Deed | Skill experience | Up to level |
|---|---|---|
| A melee hit or missile that does damage | 1 + random below 5, in the skill of the weapon, or Kung Fu | The target's level + 2 |
| A theft that works | 1 + random below 5, in Steal | The victim's level + 2 |
| A trap of level t disarmed | t + 5 + random below t + 5, in Disarm Trap and again in Inspect | t + 2 |

Prices are in the thousands, so skill experience adds very little: a level that costs 1,000 takes some 330 hits.

A trainer raises an attribute or a skill by 1 for gold, or gives a heraldry (`004c8900`). An attribute has two numbers:
the one in use, and the one kept without the gear. The trainer raises only the number in use.

### Making a character

- Nine figures to choose from: a man or a woman of the humans and of the elves, and an Urgoth, a Dwarf, a Wylvan, a Zaur
  and a Thrall. The eighth race, Grendol, has a row in every table but is never offered. A woman has Strength −2,
  Intellect +2, Agility +1 and Vitality −1.
- The player chooses one of the first four classes, has 10,000 points to spend, and starts with no skill.
- The player chooses one of the first five [heraldries](#the-heraldries).
- The character gets [a kit](#the-kit): the kit that everyone gets, and the kit of the class.

#### The kit

Every new character is given clothes, a belt, three potions that heal and one against poison. The making of a player
calls the routine for this with a flag of 0 (`0050a0c0`). When the player is done with the screen, the same routine
gives the kit of the first class: a weapon for each class, and with the weapon armour and a shield, spells, crystals or
what a thief needs. The Fighter takes off the doublet of everyone's kit and puts on a better one.

When the game gives an item that is armour, a weapon, a shield or a belt, the character puts it on (`00509fe0`). The
routine sets the bit of the item that says "worn", and takes nothing off to make room. A melee weapon goes to the hand.
A weapon to shoot or to throw goes to the place for those weapons.

The kit names an amount for each item. The amount goes into the count of the item. For a spell, a rune or a crystal, the
count is its charges. For a stackable item (flag `0x10`), the count is how many of the item there are. The windows count
any other item as one (`004dd550`, `004e3480`, `004e55c0`). The thief's kit gives its weapon to throw with an amount of
50, but that weapon is not stackable, so it is one weapon.

### What the attributes give

| Number | Is |
|---|---|
| Most hit points | 20 + 2 × Vitality |
| Strike | Dexterity |
| Parry | (Agility + Dexterity) × 0.25 − 5 |
| Attack interval, ms | 800 − (5 × a + 200 × (a − 11) / a) with a the Agility from 12 to 99, and 200 at the least |
| Damage, % | Strength − 25, not below 0 |
| Influence | Honor × 0.5 |

The attack interval is 724 ms at an Agility of 12, 610 at 20, 455 at 40 and 200 from the nineties up.

There is no mana: spells take [charges](spells.md#in-the-collectors-edition). The game also keeps and saves a number for
the weight that a player can carry (1500 × Strength / 32) and a number for the player's load. No rule reads them.

A player can wear **gear that asks for more than the player has**. For each piece of such gear, the shortfall p is the
sum of:

- the missing Strength,
- the missing skill levels,
- 5 or 10 for each skill below the required skill that the player does not have at all.

Each piece of such gear takes p off strike and parry, and adds 25 × p ms to the attack interval. It also takes (p + 1) /
2 off the player's magic.

### The skills

Apart from strike and spells, the skills do this:

| Skill | Does |
|---|---|
| Athletics | Breath: 10 seconds more a level, 60 at the most. Steps back and aside 10 % faster and 10 % more a level, 50 % at the most. Falls: 512 units less a level. [Its moves](player-movement.md#hops-flips-and-rolls): the hops aside from level 1, the roll ahead from 2, the rolls aside from 3 and the flip backwards from 4 |
| Scout | Shows creatures on the map within (4096 × Scout + 4096) / 6 |
| Bargain | [Prices](#prices) |
| Repair | Mends 10 points of durability a level. One use of a level comes back every 3,600 / (10 × Repair) seconds |
| Identify | Certain when the skill, less the item's level and less the player's fatigue, is 0 or more. At −1 the chance is one in two and at −2 one in four, both only for a rested player. [A try that fails](inventory.md#identifying) makes the player as tired as the item's level, and 5 × (Identify + 1) of that tiredness goes in an hour |
| Iron Will | [Staggers less](combat/damage.md#stagger) |
| Sneak | Hides with 10 × Sneak %, from 5 to 95. A creature takes into account the skill less a third of its own level |
| Steal | 5 × (2 × Steal − level) %, 50 at the most |
| Alchemy | More pieces when reagents are picked up |
| Scribe, Channel | [Charges](spells.md#in-the-collectors-edition) come back a tenth faster a level |

### Prices

A discount lowers the price of what the player buys and raises the price of what the player sells (`004db960`). The
discount is the sum of these, 50 % at the most:

- 5 %,
- 0.5 % for each point of Honor,
- 2 % for each level of Bargain,
- 15 % with The Merchant,
- 10 % with item 253 in the bag.

Without Bargain, The Merchant and item 253, Honor alone gives nothing.

## The Steam version

### Experience and levels

Honor raises what a player earns: the amount is multiplied by 1 + (Honor − 20) / 100, from 1 to 1.5. The result goes to
the total, and also to a bank that buys skill points.

The step from level 1 to level 2 is 1,000. Each step after that is the step before times 1.5. From level 6 on, this
factor falls by 0.02 a level, to 1 at the least. No step is longer than 1,022,000, and there is no highest level.

**The screens show other numbers than the ones the game uses.** The bar and the line for the next level use a factor of
1.6. So from level 3 on, the player gets a level before the bar is full:

| Level | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 15 | 20 | 30 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Asked | 1,000 | 2,500 | 4,750 | 8,125 | 13,187 | 20,780 | 32,017 | 48,423 | 72,047 | 423,616 | 1,773,796 | 10,410,008 |
| Shown | 1,000 | 2,600 | 5,160 | 9,256 | 15,809 | 26,293 | 42,857 | 68,696 | 108,488 | 872,291 | 4,652,776 | 14,872,776 |

The game works the level out in every frame. Each new level brings:

- **3 points for attributes and 3 for skills**,
- the spells that the player's first class learns at that level,
- full hit points and mana.

The game also turns the bank into skill points in every frame, one point for each 1,000 × level that the bank holds.

### Attributes and skills

An attribute always costs 1 point, and has no highest value. The affinities of the races are still in the file, but
nothing reads them.

A level of a skill costs skill experience: 100 × the present level of the skill, and 100 for the first level. The
general skills cost half as much again. The skills of the thief also do, unless the first or second class is Rogue. A
fifth of the Intellect comes off the cost in percent, 20 % at the most.

A skill point opens a skill or gives 100 skill experience. It does so only while the skill is below the player's level.
Using a skill gives skill experience too, and counts for much more than in the Collector's Edition:

| Deed | Skill experience | Up to level |
|---|---|---|
| A melee hit or missile that damages a target less than 10 levels below | 1 + random below 4 | The player's level + 1 |
| A spell of level s on such a target | s / 2 + 2 + random below s + 4, in its school | The player's level + 1 |
| A theft that works | 1 + random below 4 | The victim's level + 2 |
| A trap of level t disarmed | t + 5 + random below t + 5, in Disarm Trap and again in Inspect | t + 2 |
| A lock or a trap of level t [forced open](scene-logic.md#the-steam-version) | t + 2 + random below t + 2, in Bash | t + 2 |
| A repair | 5 + random below 5 × the `level` of the kit, in Repair | The player's level + 1 |

A class has a list of the skills that its players may have, and any of the player's classes will do. The five general
skills, Parry, Inspect and Disarm Trap are for every player: a point opens them at any time, whatever the classes
(`00453d80`). No class has Identify, though the fatigue of Identify is still counted down.

### Making a character in Steam

The figures, the races and their attributes are those of the Collector's Edition.

- **Points for attributes** are random: 3 + random below 4, rolled twice, and one time in twenty a third such roll. So
  the player gets 6 to 12 points, seldom up to 18. Only the button NEW HERO rolls
  them again, and it drops all choices.
- The skills that the player may have start at 1 (`004fe0b0`). The general skills do not, and the skills of the thief
  start at 1 only for a Rogue. There are no points for skills.
- The player chooses one of the first five heraldries and gets a kit as above (`0052d040`), with more items in the kit
  of a class. The kit names a place for each item (`0052cf40`):
  - Armour, a weapon, a shield and a belt are put on there, in place of what was there.
  - A potion or a spell goes to a quick slot.
  - A place of −1 means that the character only carries the item.

  The Rogue gets a dagger for each hand.

### What the attributes give in Steam

| Number | Is |
|---|---|
| Most hit points | 10 + 2 × Vitality + k × level + the late growth of Vitality |
| Most mana | m × Intellect − 2 + (a + 2) × level + b + the late growth of Intellect |
| Strike, parry, attack interval, influence | As in the Collector's Edition |

The **late growth** is a sum over each level from 6 to the player's own level. Each of these levels adds half of the
attribute times (that level − 1) / 5. Hit points and mana both stop at 65,535.

| | k | a | b | m |
|---|---|---|---|---|
| First class Fighter | 10 | 5 | 30 | 1 |
| Mage | 8 | 10 | 40 | 2 |
| Adept | 9 | 10 | 40 | 2 |
| Rogue | 9 | 5 | 30 | 1 |
| Second class Fighter | 10, but 9 for a Mage | | + 5 for a Mage or an Adept, else + 10 | |
| Second class Mage | | + 5 | + 20 for a Mage or an Adept, else + 15 | + 1 |
| Second class Adept | 9 for a Mage | + 5 | as for Mage | + 1 |
| Second class Rogue | 9 for a Mage | | as for Fighter | |

A third, fourth or fifth class adds nothing to these numbers, and neither does a class other than the first four. In
Steam, Strength no longer adds to the damage in percent: [what Strength adds](combat/steam.md#the-damage-of-an-attack)
is counted in the attack. There is no penalty for gear that asks for more than the player has.

### Other rules in Steam

- **Prices**: the discount is 15 % with The Merchant, 10 % with item 253, half a percent for each point of Honor over
  20, and 5 % + 2 % a level of Bargain, 50 % at the most. Honor works alone here (`005090e0`).
- **Athletics**: 10 seconds of breath for each level, plus 10 more, with no limit. The player runs ahead 2.5 % faster a
  level, and with The Acrobat's tenth 35 % at the most. The rolls aside take level 2, the roll ahead level 3 and the
  flip backwards level 5. A jump to the side takes no level.
- **Scout** sees secrets at 1152 + 128 a level, from 1,024 to 2,560, and creatures on the map at 4096 × (Scout + 1).
- **Repair**: a kit mends 5 × (Repair + 5 × the kit's `level`) (`00509890`).
- **A trainer** raises both numbers of an attribute.

## The classes

A player has up to five classes. Each has its slot, and the scripts of the NPCs say which:

| Slot | Class |
|---|---|
| 0 | The class that the character was made with |
| 1 | Another of the first four classes |
| 2 and 3 | Two classes of the second tier |
| 4 | One class of the third tier |

A slot holds the number of a class, 0 for none, or a number below 0: the class whose quest is open.

In the Collector's Edition, each class requires six attributes and some skills ([the
table](../formats/tables/character-tables.md#classes)). A script checks these requirements with
[`checkclass`](npc-scripts.md#expression-functions). A class gives no bonus to any number. It only makes skills cheaper,
and allows the player to start the skills that belong to classes. In Steam, `checkclass` only checks that there is a
free slot for a class, and the scripts ask for a level of 10 or 20 instead. A class whose quest is open counts for
nothing yet: not for the price of a skill (`004eb180`), and not for the hit points in Steam (`004fd890`).

### How an NPC gives a class

Every class but the first comes from an NPC, and takes a quest. Sir Nil-Galand of the Hall of Weapons (script 64) gives
the Knight, class 5, in this way in both versions:

1. The NPC offers the topic of the class to a member of its guild, as long as slot 2 or slot 3 is empty and neither
   holds the Knight.
2. In Steam, the NPC turns away a player below level 10, which it reads with `pclevel`. A class of the third tier takes
   level 20.
3. `checkclass(2)(3)(5)` says whether the player may take the class, by the rules above.
4. The NPC asks whether the player takes up the quest. On a yes, `questclass` opens the quest for the class in slot 2,
   or in slot 3 if slot 2 is taken, and the quest value of the class becomes 1.
5. The death of the monster of that quest [makes the value 2](event-instructions.md#quests).
6. When the player speaks to the NPC again, the NPC makes the value 3 and `setclass` gives the class: the slot that held
   the open quest now holds the class.

The game shows and plays nothing when a quest for a class opens or when the class is given (`004caed0`, Steam
`004e8950`): the player has what the NPC says. The pages of the character show a class whose quest is open in grey. In
Steam, each of the first four classes also brings its ability, items 952 to 955, and the player is told of it as of any
other item. After a class of the third tier, the script gives a heraldry.

The player needs no trade and no training on the way to any class.

### Which NPC gives which class

The NPCs go in pairs, and both NPCs of a pair open the quests and give the classes of the second and third tier.
Staroxia is alone and asks for no level in Steam.

The first NPC of a pair also takes players into its guild. A player whose first class is not the class of the guild
gets that class in slot 1: the quest for it opens when the player joins, and the class is given when the initiation is
done. The second NPC of the pair gives the Fighter and the Rogue, and either NPC gives the Mage and the Adept. Slot 1
takes one class, so only the first such guild gives its class.

The number of the script is behind the name of the NPC, and the number of the class behind its name.

| NPCs | Slot | Collector's Edition | Steam |
|---|---|---|---|
| Staroxia (1) | 4 | Shadow Lord (34) | as in the Collector's Edition |
| Grunmeir (14), Sir Nil-Galand (64) | 1 | Fighter (1) | as in the Collector's Edition |
| | 2 or 3 | Knight (5), Marauder (6) | Knight (5), Battlemage (8), Paladin (10), Hunter (11) |
| | 4 | Lord (20), Deathlord (21) | Lord (20), Deathlord (21), Crusader (25), Rangerlord (26) |
| Aleister (16), Rianne The Wiccan (66) | 1 | Mage (2) | as in the Collector's Edition |
| | 2 or 3 | Sorcerer (7), Battlemage (8) | Sorcerer (7), Battlemage (8), Trickster (12), Warlock (23) |
| | 4 | Wizard (22), Warlock (23) | Deathlord (21), Wizard (22), Necromancer (39), Illusionist (40) |
| Seer Paulus (17), Orlan Drey (65) | 1 | Adept (3) | as in the Collector's Edition |
| | 2 or 3 | Celestial (9), Paladin (10) | Celestial (9), Paladin (10), Warlock (23), Druid (35) |
| | 4 | Stargazer (24), Crusader (25) | Stargazer (24), Crusader (25), Cabalist (27), Necromancer (39) |
| Deliah Irons (60), Mundruff (90) | 1 | Rogue (4) | as in the Collector's Edition |
| | 2 or 3 | Hunter (11), Trickster (12) | Hunter (11), Trickster (12), Druid (35), Nightblade (36) |
| | 4 | Rangerlord (26), Cabalist (27) | Rangerlord (26), Cabalist (27), Illusionist (40), Assassin (41) |
| Yoshi Tamaka (56), Master Ahn-Po (61) | 2 or 3 | Samurai (13), Imperial (14), Shugenja (15), Monk (16), Budoka (17) | Samurai (13), Shugenja (15), Monk (16), Budoka (17) |
| | 4 | Hatamoto (28), Warlord (29), Kenjasai (30), Shaolei Master (31), Ninjalord (32) | Warlord (28), Kenjasai (30), Dragonlord (31), Ninjalord (32) |
| Elvithra Malvolin (58), Lady Chana (62) | 2 or 3 | Valkyrie (18), Enchantress (19) | Valkyrie (18), Enchantress (19), Bladewitch (38) |
| | 4 | War Witch (33) | War Witch (33), War Angel (42) |

Three numbers are another class in Steam: 28 is the Warlord, 29 the Warmonger and 31 the Dragonlord. In Steam, which
classes of the second tier an NPC offers also depends on the player's first two classes: Sir Nil-Galand offers the
Battlemage to a Mage.

## The heraldries

There are 40 heraldries, stored as one bit each, and a player may have any number of them. A heraldry counts only while
its owner is alive and well. Both versions have the same heraldries, with the same effects except where the table says
so.

| Heraldry | Does |
|---|---|
| 0 The Lady & the Lion | Strike +2 |
| 1 The Magician | Arcane magic +10 % |
| 2 The Astrologer | Celestial magic +10 % |
| 3 The Acrobat | Attacks 10 % faster, steps back and aside a tenth faster (Steam: goes ahead a tenth faster), falls 1,024 units less (Steam 1,536) |
| 4 The Fool of Fortune | Up to a quarter more gold, and better [treasure](treasure.md) |
| 5 The Dragon | Fire resistance +10 |
| 6 The Warrior | Damage +10 % |
| 7 The Warder | Rune magic +10 % |
| 8 The Hierophant | Crystals and runes a tenth faster (Steam: mana) |
| 9 The Night Walker | Strike +2, parry +2 |
| 10 The Alchemist | Potions heal a tenth more; poison resistance +10 |
| 11 The Merchant | Prices 15 % better, influence +15 |
| 12 The Tiger | Strike +2, parry +2, attacks 10 % faster |
| 13 The Protector | A tenth less damage |
| 14 The Justiciar | Against the undead: strike +5, damage +25 % |
| 15 The Conjurer | Nether magic +10 % |
| 16 The Healer | Healing spells a fifth stronger |
| 17 The Thief | Locks, traps and inspecting +10 |
| 18 The Master | One time in ten twice the damage |
| 19 The Angel | A hit that would kill leaves 1 hit point, if there was more than 1 |
| 20 The Defender | A fifth less damage; Rune magic +15 %; magic resistance +10 |
| 21 The Conqueror | Strike +3, fear on a hit +25 % (Steam 20 %) |
| 22 The Raven | Nether magic +15 %, damage +10 %, attacks 10 % faster |
| 23 The Wizard | Arcane and Nether magic +15 %; fire and ice resistance +10 |
| 24 The Watcher | Celestial magic +15 %, parry +4, petrification resistance +10 |
| 25 The Avenger | Strike +4, damage +20 %, attacks 20 % faster |
| 26 The Hunter | With a bow: strike +5, damage +25 %, 25 % faster |
| 27 The Jester | Nether magic +15 %, locks and traps +10, poison resistance +10 |
| 28 The Eagle | Strike +4, attacks 20 % faster, critical +5 % |
| 29 The Guardian | With a pole weapon: strike +4, damage +20 %, 20 % faster |
| 30 The Sun & the Moon | Arcane and Nether magic +15 %, bare hands +2 |
| 31 The Four Winds | Parry +5, attacks 20 % faster, critical +5 %, all resistances +10 |
| 32 The Serpent | Critical +5 %, bare hands +2, attacks 10 % faster, poison resistance +10 |
| 33 The Vixen | All magic +10 %, all resistances +10, strike +2, damage +10 %, attacks 10 % faster, fear +10 % |
| 34 The Scribe | Pages a tenth faster (Steam: mana) |
| 35 The Noble | Strike +2, damage +10 %, parry +2 |
| 36 The Knave of Stars | Celestial magic +5 %, crystals and runes a twentieth faster (Steam: mana) |
| 37 The Knave of Wands | Arcane magic +5 %, pages a twentieth faster (Steam: mana) |
| 38 The Knave of Swords | Strike +1, damage +5 %, parry +1 |
| 39 The Knave of Cups | Locks and traps +5 |

**How a player gets a heraldry.** The first five are offered when the character is made. The script function
[`heraldry(n)`](npc-scripts.md) opens the screen with an offer of rank n. The offer always has The Merchant. Which
others it has depends on how far the player's quests have come: quest value 22, for one, adds The Lady & the Lion, The
Warrior and The Night Walker. Rank 2 can add four more: The Justiciar, The Conjurer, The Healer and The Thief. The
heraldries from number 18 on come only by name: from a script's `setpcdata`, an event or a trainer.

**The awards.** A player gets an award for each of [the relics of Talendor](scene-logic.md#the-relics-of-talendor)
that is put on its pedestal. Each of the first four awards gives 25,000 × its number in points, and +3 on every
attribute. The fifth award and any after it give nothing. In the Collector's Edition, these points are points to spend
and do not count towards the level. In Steam, they go to the bank.

## What this engine does

`odl::data::CharacterRules` holds the races, the skills and the classes. The functions of `engine/rules` work out the
experience of a level, the prices, the hit points, the mana and the attack interval. There is a set of functions for
each version: `odl::rules::collectors` and `odl::rules::steam`.

`odl::data::Character` is a player character, and [a saved game has
it](../formats/engine-saves.md#the-character-of-a-player). `odl::rules::new_character` makes a character as either
version does, with its kit. Its points are unspent, but for those that the player of Steam has put in on [the screen of a
new character](ui/new-character.md#what-this-engine-does). The character wears what the game would put on. In Steam, the
spells, potions and scrolls of the kit are on [the quick slots](ui/quick-slots.md).

The game program starts with a human man, a Fighter with The Lady & the Lion. He is drawn as [the body
type](../formats/tables/body-table.md#the-body-types) of his race and sex (`004d7e90`, Steam `004f3d30`):

- 30 and 32 for a man and a woman of the humans,
- 65 and 66 for a man and a woman of the elves,
- 49 for a Dwarf,
- 64 for a Wylvan,
- 33 for an Urgoth,
- 76 for a Zaur,
- 75 for a Thrall.

`odl::rules::Growth` handles how the player grows, by the rules of the version:

- It pays a kill and a treasure, with Honor in Steam.
- It works the level out and gives what a level brings.
- It tells the price of an attribute and of a skill, and whether the player may buy it.
- It gives the skill experience of a melee hit or a missile of the player that does damage.
- It gives [the award of a relic](scene-logic.md#what-this-engine-does).
- It tells whether [an NPC may start the player on a class](#how-an-npc-gives-a-class), and which ability comes with a
  class in Steam. The [scripts of the NPCs](npc-scripts.md#what-this-engine-does) open the quest and give the class.

The game program works the level out as each original does: in every frame in Steam, and when the character page opens
in the Collector's Edition. The player [is told of](inventory.md#what-this-engine-does) the experience of each frame.
In Steam, the player is also told of each new level, its points and the spells that it brings.

**C** opens the character page. In the Collector's Edition it is [the page of the
game](ui/pages-collectors.md#the-character-page). In Steam, **C** opens [the equipment
window](ui/pages-steam.md#the-equipment-window), and **V** opens [the window of the
skills](ui/pages-steam.md#the-class-and-skill-window). In the equipment window, `odl::rules::BonusPoints` holds the
points that the player puts into the attributes until the window closes. In the Collector's Edition, gear that asks for
more than the player has costs strike, parry and time [in the fight](combat/engine.md).

What the player character wears is [drawn on the character](monsters-and-items.md#what-a-player-wears-and-holds) and
[protects the character](combat/engine.md). The character's attacks depend on the weapon in the hand.

Differences from the game:

- Skill experience comes from attacks, from missiles, from a trap that is disarmed and from a repair. It does not come
  from a spell or a theft.
- There is no trainer.
- Most skills do nothing yet. [The fight](combat/engine.md) says which skills count in a fight, and the skills also
  decide [what a player may put on](inventory.md).

## Oddities of the original

- Collector's Edition: the player does not get a level until the character page is opened.
- Collector's Edition: a class asks for skills that few characters can start. The Hatamoto wants Light Dual Weapons,
  which only three other classes may take up.
- Collector's Edition: the code can sell attributes, skills and heraldries back (`004eb170`, `004eb290`, `004eb2b0`),
  but no button leads there.
- Both: script 64 can take a player into the guild of the fighters and script 60 can end the initiation of a thief, but
  nothing in either script leads there.
- Both: the character sheet counts The Tiger's parry twice, but the fight counts it once.
- Both: the kit of the thief names an amount of 50 for its weapon to throw, and the record of that weapon a quantity of
  100. The item is not stackable and [nothing uses it up](combat/missiles.md#how-a-player-shoots-and-throws). So the
  numbers are in the count of the item, and the windows count it as one weapon. The 50 on the card of that weapon is a
  different number: it is the weapon's range of 12,800 units, which the card divides by 256 (`004e00d0`).
- Steam: the level bar uses numbers that the game does not use.

## Open points

- Whether the level in the Collector's Edition really lags until the page is opened, and whether the level in Steam
  really comes before the bar is full. Both still have to be seen in the running games.
- How much skill experience breaking a lock open gives in Steam (`0045374b`).
- Where else Steam reads the classes after the second.
