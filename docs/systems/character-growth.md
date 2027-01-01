# How a character grows

What a player character starts with, what it earns, and what its attributes, skills, classes
and heraldries are worth. The two releases are two different games here, so each has its own
part:

- **In the Collector's Edition the player spends what a kill brings.** The points that the
  character earns go straight into attributes and skills, each with a price that grows. A
  level is worked out beside that and shown, and all it does for the player is to add a
  bonus of points.
- **In the Steam release a player levels up.** A kill brings experience, a level brings a
  fixed number of points for attributes and for skills, and hit points and mana go by the
  level and the class.

Who shares in a kill, the races, the heraldries and the awards are the same in both. The
tables of the executables are described in
[../formats/character-tables.md](../formats/character-tables.md); what the numbers do in a
fight is in [combat.md](combat.md) and [spells.md](spells.md). Everything here was read from
the code and nothing was tried in the running games.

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

"Random below `n`" is an integer from 0 to `n − 1`. Every quotient and product is cut to a
whole number towards zero unless it says otherwise. The attributes are 0 Strength,
1 Intellect, 2 Dexterity, 3 Agility, 4 Vitality and 5 Honor.

## What a kill is worth

Both releases share it out in the same way:

1. A creature keeps who of the player has damaged it. The living among them count, by the
   player each belongs to.
2. The worth of the creature, field 0x9C of [its record](../formats/data-tables.md), is
   divided by the number of those players.
3. That share is divided by the number of living characters of the player, and **each of
   them gets it, whether it struck or not**. What the divisions leave over is lost.

So in a game alone the worth is divided by the living player characters. A player that
damaged the creature and lives counts one more kill. The share is paid in the next turn of
the game's loop; who is dead by then gets nothing.

The [difficulty](statuses.md#the-strength-of-a-creature) raises the worth, by 18.75 % at
the Collector's Edition's hardest setting.

A treasure of kind 4 and the script function [`expbonus`](npc-scripts.md) are not shared:
every living player gets the whole number.

## The Collector's Edition

### Points and levels

What a player earns is added to two numbers: the total, which only grows, and the points to
spend. The character page shows both, with the level and what is missing to the next one.

The step from level 1 to 2 is 2,000 of the total, and each step after that is twice the one
before, 1,022,000 at the most. There is no highest level.

| Level | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 |
|---|---|---|---|---|---|---|---|---|---|---|
| Total | 2,000 | 6,000 | 14,000 | 30,000 | 62,000 | 126,000 | 254,000 | 510,000 | 1,022,000 | 2,044,000 |

A player that goes from level L to the next gets 2,500 × L points to spend, and nothing
else: no hit points, no attribute, no skill. The level is worked out **only when the
character page opens**, so a player whose page stays shut keeps its old level and has not
got the points. The game reads the level that is kept: for the strength of a [random
encounter](random-encounters.md), for a theft, and wherever two levels are set against
each other.

### The price of an attribute

    1000 × 2 ^ (0.1 × (A − 10 − 4 × affinity))

where A is the value now, gear included, and the affinity is the race's, with the woman's on
top. The price doubles every 10 points, and a point of affinity is worth 4 points of the
attribute. A human man pays 1,000 for the 11th point and 2,000 for the 21st. There is no
highest value. A player that is not well cannot buy.

### The price of a skill

From level L to the next:

1. L is raised by the skills that this one builds on: for each in the chain, the level that
   is asked for less 1.
2. The cost is 1000 × F × the skill's own factor × (2 × 0.9^k)^L. F is the product of the
   factors of those classes of the player that learn the skill well, 0.5 or 0.75 each, and k
   is how many they are.
3. Each point of Intellect over 10 takes 0.5 % off, and each below adds as much.
4. The skill experience that the player has is taken off.

So a skill that no class of the player learns well costs twice as much with each level, one
that a class does learn well 1.8 times, and with two such classes 1.62 times.

At level 0, a skill that belongs to classes can be started only by one of them, and the
skill that it builds on must have the level that is asked for. Above 0, the skill that it
builds on must be higher than the skill is now.

**Skill experience** adds to a skill that the player already has, up to a limit; when it
reaches the price the skill rises and the rest is kept.

| Deed | Skill experience | Up to level |
|---|---|---|
| A melee hit or missile that does damage | 1 + random below 5, in the skill of the weapon, or Kung Fu | The target's level + 2 |
| A theft that works | 1 + random below 5, in Steal | The victim's level + 2 |
| A trap of level t disarmed | t + 5 + random below t + 5, in Disarm Trap and again in Inspect | t + 2 |

With prices in the thousands that is a trickle: some 330 hits for a level that costs 1,000.

A trainer (`004c8900`) raises an attribute or a skill by 1 for gold, or gives a heraldry. It
raises only the number of the attribute that is in use, not the one kept without the gear.

### Making a character

- Nine figures: a man or a woman of the humans and of the elves, and an Urgoth, a Dwarf, a
  Wylvan, a Zaur and a Thrall. The eighth race, Grendol, has a row in every table and is
  never offered. A woman has Strength −2, Intellect +2, Agility +1 and Vitality −1.
- One of the first four classes, 10,000 points to spend, and no skill.
- One of the first five [heraldries](#the-heraldries).
- [A kit](#the-kit): that of everyone and that of the class.

#### The kit

Every new character is given clothes, a belt, three potions that heal and one against
poison (`0050a0c0` with a flag of 0, which the making of a player calls). When the player
is done with the screen the same routine gives the kit of the first class: a weapon for
each, and with it armour and a shield, spells, crystals or what a thief needs. The Fighter
takes the doublet of everyone's kit off for a better one.

The routine that gives an item (`00509fe0`) puts it on if it is armour, a weapon, a shield or
a belt: it sets the bit of the item that says worn, and takes nothing off for it. A melee
weapon goes to the hand, one to shoot or to throw with to the place of those. The amount that
the kit names goes into the count of the item, and is the charges of a spell, a rune or a
crystal. It is how many there are of an item that is stackable (flag `0x10`). The windows
count any other item as one (`004dd550`, `004e3480`, `004e55c0`), so the weapon to throw of
the thief's kit, which is not stackable and is given with an amount of 50, is one weapon.

### What the attributes give

| Number | Is |
|---|---|
| Most hit points | 20 + 2 × Vitality |
| Strike | Dexterity |
| Parry | (Agility + Dexterity) × 0.25 − 5 |
| Attack interval, ms | 800 − (5 × a + 200 × (a − 11) / a) with a the Agility from 12 to 99, and 200 at the least |
| Damage, % | Strength − 25, not below 0 |
| Influence | Honor × 0.5 |

The attack interval is 724 ms at an Agility of 12, 610 at 20, 455 at 40 and 200 from the
nineties up.

There is no mana: spells take [charges](spells.md#in-the-collectors-edition). A number for
the weight that a player can carry (1500 × Strength / 32) and one for its load are kept and
saved, and no rule reads them.

**Gear that asks for more than its wearer has** is worn all the same. The shortfall p is the
Strength that is missing, plus the skill level that is missing, plus 5 or 10 for each skill
below it that the player does not have at all. Each such thing takes p off strike and parry,
adds 25 × p ms to the attack interval, and (p + 1) / 2 comes off the player's magic.

### The skills

What each is read for, besides the strike and the spells:

| Skill | Does |
|---|---|
| Athletics | Breath: 10 seconds more a level, 60 at the most. Steps back and aside 10 % faster and 10 % more a level, 50 % at the most. Falls: 512 units less a level. [Its moves](player-movement.md#the-moves-of-athletics): the hops aside from level 1, the roll ahead from 2, the rolls aside from 3 and the flip backwards from 4 |
| Scout | Shows creatures on the map within (4096 × Scout + 4096) / 6 |
| Bargain | [Prices](#prices) |
| Repair | Mends 10 points of durability a level, one of which comes back every 3,600 / (10 × Repair) seconds |
| Identify | Certain when the skill less the item's level and less the player's fatigue is 0 or more. At −1 the chance is one in two, at −2 one in four, both only for a rested player. [A try that fails](inventory.md#identifying) makes the player as tired as the item's level, and 5 × (Identify + 1) of that go in an hour |
| Iron Will | [Staggers less](combat.md#stagger) |
| Sneak | Hides with 10 × Sneak %, from 5 to 95. A creature minds the skill less a third of its own level |
| Steal | 5 × (2 × Steal − level) %, 50 at the most |
| Alchemy | More pieces when reagents are picked up |
| Scribe, Channel | [Charges](spells.md#in-the-collectors-edition) come back a tenth faster a level |

### Prices

A share is taken off what is bought and added to what is sold (`004db960`): 5 %, 0.5 % for
each point of Honor and 2 % for each level of Bargain, 15 % with The Merchant and 10 % with
item 253 in the bag, 50 % at the most. With none of the last three, Honor alone gives
nothing.

## The Steam release

### Experience and levels

Honor pays: what a player earns is multiplied by 1 + (Honor − 20) / 100, from 1 to 1.5. The
result goes to the total, and to a bank that buys skill points.

The step from level 1 to 2 is 1,000. Each step after it is the one before times 1.5; from
level 6 on that factor falls by 0.02 a level, to 1 at the least. No step is longer than
1,022,000, and there is no highest level.

**The screens show other numbers than the game goes by.** The bar and the line for the next
level start from a factor of 1.6, so from level 3 on a level comes before the bar is full:

| Level | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 15 | 20 | 30 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Asked | 1,000 | 2,500 | 4,750 | 8,125 | 13,187 | 20,780 | 32,017 | 48,423 | 72,047 | 423,616 | 1,773,796 | 10,410,008 |
| Shown | 1,000 | 2,600 | 5,160 | 9,256 | 15,809 | 26,293 | 42,857 | 68,696 | 108,488 | 872,291 | 4,652,776 | 14,872,776 |

The level is worked out in every frame. Each one brings:

- **3 points for attributes and 3 for skills**;
- the spells that the player's first class learns at that level;
- full hit points and mana.

Beside that, the bank is turned into skill points in every frame, one for each 1,000 × level
that it holds.

### Attributes and skills

An attribute costs 1 point, always, and has no highest value. The affinities of the races are
still in the file and nothing reads them.

A level of a skill costs skill experience: 100 × the level that it has, 100 for the first.
Half as much again is asked for the general skills, and for those of the thief unless the
first or second class is Rogue. A fifth of the Intellect comes off in percent, 20 at the
most.

A skill point opens a skill or gives 100 skill experience, and does so only while the skill
is below the player's level. Use gives skill experience too, and counts for much more than
in the Collector's Edition:

| Deed | Skill experience | Up to level |
|---|---|---|
| A melee hit or missile that damages a target less than 10 levels below | 1 + random below 4 | The player's level + 1 |
| A spell of level s on such a target | s / 2 + 2 + random below s + 4, in its school | The player's level + 1 |
| A theft that works | 1 + random below 4 | The victim's level + 2 |
| A trap of level t disarmed | t + 5 + random below t + 5, in Disarm Trap and again in Inspect | t + 2 |
| A lock or a trap of level t [forced open](scene-logic.md#the-steam-release) | t + 2 + random below t + 2, in Bash | t + 2 |
| A repair | 5 + random below 5 × the `level` of the kit, in Repair | The player's level + 1 |

A class has a list of the skills that its players may have, and any class of the player will
do. The five general skills, Parry, Inspect and Disarm Trap are for every player: a point opens
them at any time, whatever the classes (`00453d80`). No class has Identify, though its fatigue
is still counted down.

### Making a character in Steam

The figures, the races and their attributes are those of the Collector's Edition.

- **Points for attributes** are drawn: twice 3 + random below 4, and one time in twenty a
  third such roll. So 6 to 12, seldom up to 18, and a button on the screen draws them again.
- The skills that the player may have start at 1 (`004fe0b0`), but not the general ones, and
  those of the thief only for a Rogue. There are no points for skills.
- One heraldry of the first five, and a kit as above (`0052d040`), with more in that of a
  class. The kit names a place for each item (`0052cf40`): armour, a weapon, a shield and a
  belt are put on there, in place of what was there; a potion or a spell goes to a quick
  slot; and −1 has an item carried and no more. The Rogue gets a dagger for each hand.

### What the attributes give in Steam

| Number | Is |
|---|---|
| Most hit points | 10 + 2 × Vitality + k × level + the late growth of Vitality |
| Most mana | m × Intellect − 2 + (a + 2) × level + b + the late growth of Intellect |
| Strike, parry, attack interval, influence | As in the Collector's Edition |

The **late growth** is, for each level from 6 to the player's own, half of the attribute
times (that level − 1) / 5. Both numbers end at 65,535.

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

The third to fifth classes, and any but the first four, add nothing to these. Strength no
longer adds to the damage in percent; [what it adds](combat.md#the-damage-of-an-attack) is
counted in the attack. There is no penalty for gear that asks for more than its wearer has.

### Other rules in Steam

- **Prices** (`005090e0`): 15 % with The Merchant, 10 % with item 253, half a percent for each
  point of Honor over 20, and 5 % + 2 % a level of Bargain; 50 % at the most. Honor works
  alone here.
- **Athletics**: 10 seconds of breath for each level and one more, with no limit; 2.5 % faster
  ahead a level, with The Acrobat's tenth 35 % at the most. The rolls aside take level 2, the
  roll ahead 3 and the flip backwards 5, and a jump to the side none.
- **Scout** sees secrets at 1152 + 128 a level, from 1,024 to 2,560, and creatures on the map
  at 4096 × (Scout + 1).
- **Repair** (`00509890`): a kit mends 5 × (Repair + 5 × its `level`).
- **A trainer** raises both numbers of an attribute.

## The classes

A player has up to five classes, in the order in which it took them. In the Collector's
Edition a class asks for six attributes and for some skills ([the
table](../formats/character-tables.md#classes)), which a script checks with
[`checkclass`](npc-scripts.md), and gives no number of its own: only the cheaper skills and
the right to start those that are for classes. In the Steam release `checkclass` asks for a
free place alone, and the scripts ask for a level of 10 or 20 in its stead.

## The heraldries

40 of them, a bit each, and a player may have any number. A heraldry counts only while its
owner is alive and well. Both releases have the same, with the same effect but where the
table says.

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

**How one is got.** The first five are offered when the character is made. The script function
[`heraldry(n)`](npc-scripts.md) opens the screen with an offer of rank n: The Merchant always,
and others by how far the player's quests have come: quest value 22, for one, adds The Lady &
the Lion, The Warrior and The Night Walker. Rank 2 can add four more, The Justiciar, The
Conjurer, The Healer and The Thief. Those from 18 on come only by name: from a script's
`setpcdata`, an event or a trainer.

**The awards.** A player can take five awards in a scene of their own (`0045d1e0`, message
`004aa5f0`; Steam `004fe1c0`). The first four give 25,000 × their number in points, and +3 on
every attribute; the fifth and any after it nothing. In the Collector's Edition those points
do not count towards the level. In the Steam release they go to the bank.

## What the code here does

`odl::data::CharacterRules` holds the races, the skills and the classes. The experience of a
level, the prices, the hit points, the mana and the attack interval are functions of
`engine/rules`, a set for each release: `odl::rules::collectors` and `odl::rules::steam`.

`odl::data::Character` is a player character, and [a saved game has
it](../formats/engine-saves.md#the-character-of-a-player). `odl::rules::new_character` makes one
as either release does, with its points unspent and with its kit, of which it wears what the
game puts on. In the Steam release the spells, potions and scrolls of the kit are on [the quick
slots](ui-quick-slots.md). The game program starts with a human man, a Fighter with The Lady &
the Lion, who is drawn as [the body type](../formats/body-table.md#the-body-types) of his race
and sex (`004d7e90`, Steam `004f3d30`): 30 and 32 for a man and a woman of the humans, 65 and 66
of the elves, 49 for a Dwarf, 64 for a Wylvan, 33 for an Urgoth, 76 for a Zaur and 75 for a
Thrall.

`odl::rules::Growth` is how the player grows, by the rule of its release. It pays a kill and a
treasure, with Honor in the Steam release; it works the level out and gives what a level brings;
it tells the price of an attribute and of a skill and whether the player may buy it; and it
gives the skill experience of a melee hit or a missile of the player that does damage. The game
program works the level out as each original does: in every frame in the Steam release, and when
the character page opens in the Collector's Edition. The player [is told
of](inventory.md#what-the-code-here-does) the experience of each frame, and in the Steam release of
each new level, its points and the spells that it brings. The page opens with **C**. It is [the page
of the game](ui-pages.md#the-character-page) in the Collector's Edition. In the Steam release **C**
opens [the equipment window](ui-pages.md#the-equipment-window), where `odl::rules::BonusPoints` has the
points that the player puts into its attributes until it closes, and **V** opens [the window of the
skills](ui-pages.md#the-class-and-skill-window). The gear that asks for
more than its wearer has costs the player of the Collector's Edition strike, parry and time [in
the fight](combat.md#what-the-code-here-does).

What it wears is [drawn on it](monsters-and-items.md#what-a-player-wears-and-holds) and
[protects it](combat.md#what-the-code-here-does), and its attacks go by the weapon in its
hand.

Not as in the game:

- Skill experience comes from attacks, from missiles, from a trap that is disarmed and from a
  repair: not from a spell or a theft.
- There is no trainer and no award, and a heraldry is not got in play.
- Most skills do nothing yet. [The fight](combat.md#what-the-code-here-does) says which
  count there, and [what a player may put on](inventory.md) goes by them.

## Oddities of the original

- Collector's Edition: a level waits for the character page to be opened.
- Collector's Edition: a class asks for skills that few can start. The Hatamoto wants Light
  Dual Weapons, which only three other classes may take up.
- Collector's Edition: the code can sell attributes, skills and heraldries back (`004eb170`,
  `004eb290`, `004eb2b0`), and no button leads there.
- Both: the sheet counts The Tiger's parry twice; the fight counts it once.
- Both: the kit of the thief names 50 for its weapon to throw, and the record of that weapon a
  quantity of 100, but the item is not stackable and [nothing uses it
  up](combat.md#how-a-player-shoots-and-throws): the numbers are in the count of the item, and
  the windows count it as one. The 50 that the card of that weapon shows is another number:
  its range of 12,800 units, which the card divides by 256 (`004e00d0`).
- Steam: the bar of the level goes by numbers that the game does not use.

## Open points

- Whether the Collector's Edition's level really lags until the page is opened, and whether
  Steam's level really comes before the bar is full: to be seen in the running games.
- How much skill experience breaking a lock open gives in the Steam release (`0045374b`).
- Which classes past the second the Steam release reads anywhere else.
