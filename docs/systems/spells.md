# Spells

What it takes to cast a spell, what a spell does and how that grows with the caster. The
spells themselves, their levels and what they are made of are in
[../formats/character-tables.md](../formats/character-tables.md#spells). When a spell leaves
the hand and what is seen of it is in [effect-launching.md](effect-launching.md), and what a
status or a condition does is in [statuses.md](statuses.md). Everything here was read from
the code and nothing was tried in the running games.

| Routine | 1.5C | Steam |
|---|---|---|
| Applies a spell | `0041f7a0` | `00430270` |
| A value that grows, a roll that grows | `0041c680`, `0041c980` | `00420ab0`, `00421110` |
| Collects the doses of a stream, does their harm | `0041f1d0`, `0041e8c0` | `00421ed0`, `0042f9d0` |
| Casts an attack spell | `00422e30` | `00433a50` |
| Casts another spell, uses an item | `00424070` | `00435460` |
| Charges come back; mana comes back | `004386c0` | `00444e80` |
| Mixes reagents | `004dc9e0`, `004dc8d0` | none |
| Learns a spell | none | `0052cb50` |
| Summons | `00421410`, `00465740` | `00424670`, `0047bb20` |
| Boons for the party | `0041e400` | `00421b00` |
| A creature picks a spell | `004194a0` | `00426d28` |
| Brings a member back to life | `00419890` | `00426de0` |

"XdY + Z" is the sum of X rolls from 1 to Y, and Z. Distances are in world units. A spell's
number means the same spell in both releases for the most part, but some have another name or
do something else in the Steam release.

Nothing fails by chance: no roll decides whether a cast works, and there is no save against a
spell but the [resistance](combat.md#harm-round-a-point).

## In the Collector's Edition

### What a cast takes

There is no mana and nothing to learn. A spell is an item in the pack, and whoever carries
it can cast it: no skill, attribute or level is asked for. Who is below the level of the
spell casts [a weak one](#how-a-spell-grows).

| School | Item | What a cast takes |
|---|---|---|
| Arcane | A page | One charge. Each further page of a spell adds one to what it can hold |
| Celestial | A crystal | 100 charges of the 100 that it holds, or 200 for the Crystal of Life. A second crystal adds 100 |
| Nether | A mixture | The item itself |
| Rune | A rune | Charges of rune stones, of up to eight kinds |

**Charges come back by themselves**, one each time the item's own number of seconds has gone
by. That is 180 to 2,160 seconds for a page and for a whole crystal. It goes faster by a tenth
for each level of Scribe (pages) or Channel (crystals and stones), and by
[heraldries](character-growth.md#the-heraldries). No attribute counts. The Stargazer Crystal
fills every other crystal at once.

**Mixing** asks for exactly the reagents of one recipe, in any order, and makes as many as
there are reagents for. It cannot fail and asks for no skill. In the Collector's Edition Alchemy
counts when a reagent is picked up (`0044be20`; Steam's `0045ed20` does not ask for it): with
c = 5 × the skill, one more is found as long as random below c + the reagent's value stays below
a limit, which starts at c and halves each time. Cheap reagents come in greater number.

**Who can cast:**

- Not who is ill. That goes for any attack.
- Asleep, paralysed, frozen or in vines: only Unpetrify (85) and Divine Cure (97). Dead: only
  Resurrection (91).
- Silenced: scrolls, potions and rings alone. A scroll or ring with an attack spell is spent
  and nothing comes of it.
- A creature needs as much in its pool of the school as the level of the spell, and pays it.

### How long it takes

The caster is busy until the time is over, and the spell leaves at a point inside it.

- **An attack spell** takes the use time of the item, 1 to 8 seconds, less 100 ms for each
  level that the skill is above the spell's. Rune Speed halves it. It is a quarter at the
  least. A creature takes the time of the spell's record and its own wait.
- **Any other spell** takes the use time of the item, whatever the skill.

**It is lost, with its charge,** when the caster [reels](combat.md#the-flinch), is held or
dies before the spell has left.

### How a spell grows

d is the skill of the school less the level of the spell. Gear that asks for more than its
wearer has halves a d above 0 and then takes off half of what is missing. A creature has a
third of its level in place of the skill, and never a d below 0.

m starts at 1 and grows by the heraldries of the school, and by 0.1 + 0.05 × Spellfire, 1 at
the most.

- **A value** with a base and a step: m × (base + d × step / 10). Below 0 it loses a tenth of
  the base a level, down to a tenth.
- **A roll**: d tenths of its highest result, times m, are added to it. Below 0 as many are
  taken off, first from what is added, then from the dice.

So the heraldries and Spellfire add nothing to the harm of a spell at its own level.

### Harm in an area

Everybody within the radius is rolled for apart, whole within three quarters of it and then
straight down to 0. The caster is spared, and members are by members.

| Spell | Harm | Radius: base, step, most | Type | More |
|---|---|---|---|---|
| 2 Magic Missile | 2d4 + 4 | 1536, 512, 3072 | Magic | |
| 16 Fire Burst | 2d4 + 2, twice | 1536, 512, 3072 | Magic | |
| 3 Fireball | 2d6 + 6 | 2048, 1024, 4096 | Fire | Burns |
| 33 Iceball | 3d6 + 12 | 2048, 1024, 4096 | Ice | Freezes |
| 15 Nether Blast | 3d3 + 3 | 1780, 768, 3072 | Magic | Burns |
| 88 Dispel Evil | 5d5 + 5 | 4096, 3072, 6048 | Magic | Types 2, 3, 4, 6 and 7 alone |
| 32 Blast Nova | 4d6 + 20 | 10240, 4096, 16384 | Magic | |
| 31 Ice Nova | 4d8 + 28 | 10240, 4096, 16384 | Ice | Freezes |
| 30 Fire Nova | 4d10 + 36 | 10240, 4096, 16384 | Fire | Burns |
| 79 Cataclysm | 6d8 + 38 | 10240, 4096, 16384 | None | Round the target, or the caster |

Two strike one target: 14 Dispel Undead, 4d4 + 8 and only against types 2, 4 and 7, and 13
Pain Sting, 1d5 + 3, which also paralyses for a time that grows with the harm.

A fire that the harm h starts has the strength h / 2 and lasts 50 × (5 × h / 2 + 50) ms; a
frost lasts 50 × (5 × h + 50) ms. Both last 5 seconds at the most.

### Conditions

The first six work round the caster, whole within three quarters of the radius (Silence nine
tenths) and falling to its edge, with no highest radius. The resistance to petrification
[shortens them](combat.md#harm-round-a-point).

| Spell | Radius: base, step | Seconds | What |
|---|---|---|---|
| 11 Fear | 4096, 4096 | 3d10 + 30 | Afraid |
| 51 Sleep | 4096, 4096 | 2d10 + 10 | Asleep |
| 84 Silence | 4096, 4096 | 3d5 + 15 | Silenced |
| 12 Slow Monsters | 4096, 4096 | 3d10 + 30 | Status 8 |
| 44 Weaken | 3072, 3072 | 2d10 + 10 | Status 5 |
| 49 Soften | 3072, 3072 | 2d10 + 10 | Status 10 |
| 80 Pacify | One | 1d10 + 10 | Charmed |
| 77 Freeze | One | 2d10 + 20 | Frozen, by the resistance to ice |
| 34 Gripping Vines | One | 4d5 + 20, on a member 3d5 + 15 | In vines |

A member's spell spares members and a creature's spares creatures, unless the caster is
possessed or insane. That of a summoned creature spares members.

### Statuses

Set on the caster or the one aimed at, with no resistance. The seconds are a value that
grows, with a step as large as the base unless it says otherwise. A status that is there
already takes the new time, a shorter one too.

| Spell | Status | Seconds |
|---|---|---|
| 39 Freezing Touch; 40 Burning Hands | 21; 22 | 7 |
| 27 Rune Armor; 106 Rune Shield | 9; 27 | 60 |
| 28 Sanctuary; 29 Rune Strike; 105 Rune Speed | 16; 1; 7 | 60 |
| 116 Rune Warrior; 118 Spitting Shield; 120 Anti-Magic Shield | 12; 28; 29 | 30 |
| 46 Bloodlust; 53 Berserk; 67 Hate | 4; 3; 19 | 60; 30; 60 |
| 87, 98, 101 Wards of Fire, Ice and Petrification | 24, 25, 26 | 60 |
| 92 Levitation; 94 Breath of Air | 30; 14 | 60 |
| 81 Mystic Vision | 20 | 60, step 300 |
| 140 Shadowlord | 30 and 17 | 30, step 60; a creature 10 |

**Boons** give every member within a radius of 8,192, step 16,384, and 2,048 more, a status for
60 seconds: 110 status 1, 111 status 9, 113 status 7 and 114 status 27. 117 Boon Blades
enchants the weapon in hand of each.

**Spells for a weapon** (7 Blade of Baal, 96 Divine Strike, 107 and 117) enchant the melee
weapon in hand for 60 seconds, with a [strike effect](combat.md#what-a-hit-may-add) of their
own.

5 Time Warp takes the clock 60 seconds on.

### Healing

The Healer adds a fifth and random below 2 to an amount.

| Spell | What it does |
|---|---|
| 4 Heal | 5d5 + 15 |
| 90 Radiant Heal | One roll of 5d5 + 15 for every member in the radius of a boon |
| 86 Restoration | All hit points |
| 97 Divine Cure | All hit points, ends every status and the holds, poison, fear, charm, silence and illness. Nothing at all when 1d1 + 9, grown, is below 10 |
| 85 Unpetrify | 3d10 + 30 seconds off sleep, paralysis, frost and vines. Not stone |
| 95 Purify | 1d6 + 4 off the level of poison, 3d5 + 15 off illness |
| 91 Resurrection | [Brings back to life](statuses.md#death-and-coming-back) |

Items heal and cure by [a way of their own](../formats/item-table.md#use-effects).

### Streams, beams and clouds

These give a dose and not a roll. The doses are added up for each caster, target and spell,
and every 400 ms the whole part n of them does harm, the first at once: 1d(n − n / 2) + n / 2 up
to 6, and above that (n / 6)d6 + the rest of n / 6 + n / 6. That roll grows with the skill;
those of 18 to 21 grow with the creature's level, by a tenth for each 5 above the fifth.

| Counted | Spell: dose |
|---|---|
| By the second | 1 Shrieking Star: 4 within 1,792. 19 Banshee Scream: 12 within 5,120. 24 Gazer Beam: 4. 36 Lightning Bolt: 15. 37 Locust Swarm: 5. 38 Poisonous Cloud: 2. 65 Drain Life: 20. 71 Zap: 10. 72 Whirlwind: 7. 83 Solar Ray: 6. 134: 7. 136 Wraithdrain: 8. 138 Nether Beam: 7 |
| By the whole breath | 9 Dragon Breath: 18. 18 Fire Breath: 36. 20 Poison Breath: 6. 21 Queen Breath: 12. 43 Blasting Wind: 7. 129 Nether Stream: 12. 8 and 10: 0, they make ill |
| By the second and each sprite that touches | 35 Ice Shards: 12. 70 Shooting Sparks: 7. 73 Flamethrower: 28. 119 Shards of Stone: 48 |

20, 21 and 38 poison and make ill, 35 freezes, 129 and 138 paralyse, 9, 18, 73 and 129 burn,
43 pushes. 65 gives the caster what it takes. 19 hurts only members and types 0, 1, 8, 9 and 11.

### Summoning

n is a value that grows, of a first number and random below a second, with a step. The
monster's own number in a group is the most. A caster who has more than 8 already gets one,
and none with 12; the same goes for more than 14 and for 17 of all casters together. They come
2,048 ahead, in the [order of an encounter](random-encounters.md#the-cells).

| Spell | Monster | Number | Seconds | Loyal for |
|---|---|---|---|---|
| 6 Rats | 444 | 2 + below 3, step 5 | 120 | |
| 17 Undead | 727 | 2 + below 3, step 5 | 240 | |
| 47 Wolves | 728 | 1 + below 2, step 5 | 180 | |
| 50 Beast | 729 | 1 | 300 | |
| 55 Haunt | 730 | 1 | 360 | 300 |
| 58 Guardian | 732 | 1 | 420 | |
| 61 Giant | 731 | 1 | 480 | 420 |
| 64 Fiend | 733 | 1 | 540 | 360 |
| 66 Deathlord | 734 | 1 | 600 | 480 |
| 69 Evil | 735 | 1 | 420 | 300 |
| 99 Blessed Spirit | 736 | 1 | 300 | |
| 103 Divine Intervention | 737 | 1 | 300 | |
| 130 Snakes | 540 | 3 + below 3, step 6 | 120 | |
| 131 Bats | 387 | 3 + below 4, step 7 | 120 | |
| 132 | 464 | 1 + below 2 | 120 | |
| 133 Harrowbark | 710 | 1 | 240 | |
| 139 | 461 | 2 + below 2, step 2 | 180 | |
| 141 | 802 | 1 | 360 | 300 |

Each level above adds 60 × m seconds to the stay and 75 × m to the loyalty. Once that is
over the creature has one chance in ten to break free every 10 seconds that it has no target.

### A creature's choice

At random among the up to 16 spells of its record: those that its pool pays for, whose
purpose has a target, and that have a clear way to it if they ask for one.

## In the Steam release

### Learning, mana and cooldowns

- **Learning.** A page or crystal goes into the member's book when it has the skill of the
  school and the level that the spell asks for. Else it stays an item.
- **Mana.** c is the item's cost, L the member's level and s the spell's level. A cast costs
  0.7 × c + 0.5, and a tenth more for each level that L is above s, rounded. The skill does not
  enter. The most mana is with [the levels](character-growth.md#the-steam-release).
- **Cooldown.** The item's own time, for each spell apart. Nothing shortens it.
- **A reagent**, for a Nether spell: one of the kind that the spell asks for, used up with its
  own chance in percent × 0.9 for each level of Alchemy, 20 at the most.
- A ring or staff with a spell must hold a charge and never loses one.
- **A scroll** is used up; with Scribe the chance is (16 − the skill) × 5 %.

What a cast took comes back when it has no target, or no fit weapon for the spells that ask
for one.

**Mana comes back** at (Intellect + L) / 5 a second: five times as fast in camp, a fifth for
5 seconds after a blow given or taken, a twentieth faster a level of Channel, and faster with
[some heraldries](character-growth.md#the-heraldries). None comes during a cast.

### A cast that is struck

Harm that would make its caster reel puts the cast off and does not break it: by 500 × the harm
/ the most hit points in percent of its whole time, up to 30, 20 and 10 % for the first three
and nothing after that. A hold, frost, vines and death still break it, and what it took is
gone. The use time is never shortened by the skill; Flash makes it 500 ms at the most.

### How a spell grows in Steam

d is never below 0, and a member's gear does not count. The multiplier m counts at the
spell's own level too: a roll gains m − 1 of its highest result, and d tenths of that. Only the
harm, the healing and what the summoned get grow; times and most radii do not.

### What spells do in Steam

A target that a Dispel is not meant for takes a quarter and random below half, and is not
spared.

| Spell | Harm | Radius | Type | More |
|---|---|---|---|---|
| 2 Magic Missile | 2d4 + 6 | 1024 | Magic | |
| 16 Missile Barrage | 2d4 + 10, twice | 1024 | Magic | |
| 41 Frost Missile | 4d3 + 8 | 1024 | Ice | Slow |
| 42 Icebolt | 4d3 + 12 | One | Ice | |
| 3 Fireball | 4d3 + 20 | 2560 | Fire | Burns |
| 33 Iceball | 3d5 + 33 | 2048 | Ice | Freezes |
| 30 Fire Nova | 4d4 + 20 | 11520 | Fire | Burns |
| 31 Ice Nova | 4d3 + 12 | 7680 | Ice | Freezes |
| 32 Blast Nova | 4d5 + 44 | 11520 | Magic | Paralyses 2 seconds |
| 77 Freeze | 6d6 + 74 | One | Ice | Freezes |
| 79 Cataclysm | 4d10 + 60 | 11520 | None | Five blasts |
| 14 Dispel Undead | 4d4 + 8; round it 2d4 + 2 | One; 1536 | Magic | |
| 88 Dispel Evil | 7d6 + 30 | 7680 | Magic | |
| 13 Pain Sting | 2d5 + 8 | One | Magic | Paralyses 2 seconds |
| 15 Nether Blast | 2d3 + 18 | 1536 | Magic | Burns |
| 112 Rune Blast | 4d3 + 6 | 3840 | Petrification | Slow |
| 109 Rune Charge | 1d4 + 2 | 3840 | Petrification | Paralyses |
| 115 Blood Rune | 4d5 + 34 | One | Magic | Gives back a fifth or more |

- **Healing.** 4 Heal 4d3 + 22, 86 Greater Heal 4d5 + 60, 90 Radiant Heal 4d4 + 32, 100
  Regeneration half of all hit points. 97 Divine Cure always works. 85 Unbind ends the holds, 95
  Unpoison poison, illness and blindness.
- **Conditions**, in seconds: 11 Fear 10, 12 Slow 15, 34 Vines 10, 122 Stun 10, 51 Sleep
  1d3 + 12, 84 Silence 2d2 + 8, 80 Pacify 20, and 45 Poison of level 4.
- **63 Possession** makes a creature fight for the caster for 30 seconds, with a chance of
  5 × (17 + the caster's level − its level) percent less its resistance (`00437400`).
- **Statuses** have times of their own, in [the table](statuses.md#the-statuses). New are 125
  Vengeance, 143 Flash, 144 Divine Aura and 145 Sneak; 142 is Charge.
- **Strikes** (29, 39, 40, 46 and 82) are one blow. In place of the weapon's roll it does 8, 7,
  10, 7 or 9 and random below 6, 6, 9, 6 or 7, grown by the skill.
- **Streams** do their harm once a second: n / 2 rolls of 1 or 2, + the rest + 1. Doses that differ:
  37: 6, 43: 8, 35: 28, 36: 24, 38: 4, 65: 36, 70: 20, 71: 12, 72: 24, 73: 38, 83: 10.
- **Summoned creatures** come in the same numbers without growth and stay 180 seconds, or 120
  for 130 to 132, 240 for 133, and 60 for 99 and 102; each level adds 6 × m. None breaks free. They are
  stronger the higher the skill is.

## Oddities of the original

- Collector's Edition: 33 spells do nothing. There are items for 41, 42, 45, 48,
  52, 54, 56, 57, 59, 60, 62, 63, 68, 74 to 76, 78, 82, 89, 93, 100, 102, 104, 108, 109, 112, 115,
  121 to 124, 126 and 127, and a cast takes their charge.
- Collector's Edition: Unpetrify does not cure stone, and Purify takes a few milliseconds off
  an illness.
- Collector's Edition: Divine Cure does nothing for a member below its level, and ends the
  good statuses of the one it cures.
- Collector's Edition: Fire Burst is not fire.
- Collector's Edition: the harm of 35, 70, 73 and 119 hangs on how many sprites touch in a
  frame.
- Steam: the clock of the mana takes off n × the rate where n / the rate is due. At less than one
  point a second a member gets more than it should: 1.7 a second for a rate of 0.6.
- Steam: 134 has no radius and does nothing. Boon Blades lasts 20 seconds and is shown with
  30.
- Steam: faster charges for the Shadow Lord's gift are asked for in a branch that the item
  never reaches.

## Open points

- How often the spells that are counted by the sprite touch, and so their real harm.
- Whether a stream can be held on one target for its whole life.
- What the Steam release does when Charge arrives, beyond its blast.
- What strength does to a creature that the Steam release summons, beyond that it joins the
  [difficulty](statuses.md#the-strength-of-a-creature).

## What the code here does

`odl::data::SpellTable` holds the spells, the reagents and the stones, and
`odl::rules::steam::mana_cost` is the cost above. The numbers of the tables on this page are
constants in the code of the game, so nothing imports them. No spell can be cast yet.
