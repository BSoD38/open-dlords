# Spells

This page says what it takes to cast a spell, what each spell does, and how a spell grows stronger with the caster. The
list of spells with their levels and ingredients is in [the character
tables](../formats/tables/character-tables.md#spells). How a spell looks is in [launching
effects](effects/launching.md), and what a status or a condition does is in [statuses](statuses.md).

**Source:** the code of both versions; nothing was tried in the running games.

| Routine | 1.5C | Steam |
|---|---|---|
| Applies a spell | `0041f7a0` | `00430270` |
| A value that grows, a roll that grows | `0041c680`, `0041c980` | `00420ab0`, `00421110` |
| Adds up the damage of a stream and deals it in ticks | `0041f1d0`, `0041e8c0` | `00421ed0`, `0042f9d0` |
| Casts an attack spell | `00422e30` | `00433a50` |
| Launches what each spell launches | `00421550` | `00431e40` |
| Casts another spell, uses an item | `00424070` | `00435460` |
| Charges come back; mana comes back | `004386c0` | `00444e80` |
| Mixes reagents | `004dc9e0`, `004dc8d0` | none |
| Learns a spell, learns those of a new level | none | `0052cb50`, `004fd460` |
| Fires a magic weapon | `0042bd10` | `00437a40` |
| Summons | `00421410`, `00465740` | `00424670`, `0047bb20` |
| Boons for the player | `0041e400` | `00421b00` |
| A creature decides what to do; picks a spell | `00429dc0`, `004194a0` | `00435ac0`, `00426b00` |
| Counts the creatures that one has summoned | `00429ad0` | `004264c0` |
| Finds who needs healing | `00495390` | `004aac80` |
| Gives creatures some of their magic back | `00497f80`, `0049b520` | `004b1470`, `004b4580` |
| Damage stops a cast, or puts it off | `0041b760` | `00427b00` |
| Brings a player back to life | `00419890` | `00426de0` |

"XdY + Z" is the sum of X rolls from 1 to Y, and Z. Distances are in world units. For the most part, a spell's number
means the same spell in both versions. Some spells have another name or do something else in Steam.

Nothing fails by chance: no roll decides whether a cast works, and there is no save against a spell. Only the
[resistance](combat/damage.md#area-damage) protects.

## In the Collector's Edition

### What a cast takes

There is no mana and nothing to learn. A spell is an item in the pack, and whoever carries the item can cast the spell.
No skill, attribute or level is required. A caster below the level of the spell casts [a weak one](#how-a-spell-scales).

| School | Item | What a cast takes |
|---|---|---|
| Arcane | A page | One charge. Each further page of a spell adds one to what it can hold |
| Celestial | A crystal | 100 charges of the 100 that it holds, or 200 for the Crystal of Life. A second crystal adds 100 |
| Nether | A mixture | One of the stack. When the last is gone, the empty mixture stays in the pack |
| Rune | A rune | Charges of rune stones, of up to eight kinds |

**Charges come back by themselves.** One charge comes back each time the item's own number of seconds has gone by. That
is 180 to 2,160 seconds for a page and for a whole crystal.

- Charges come back faster by a tenth for each level of Scribe (pages) or Channel (crystals and stones).
- [Heraldries](character-growth.md#the-heraldries) also speed them up. No attribute counts.
- The time towards the next charge runs on while the item is full, so the first charge after a cast can come back at
  once.

The Stargazer Crystal takes 100 of its own charges and fills every other crystal, and keeps its user busy for 2.75
seconds.

**Scrolls, potions and worn items with a spell.** A scroll and a potion are used up. A ring, a trinket, a gauntlet or a
weapon with a spell (`invoke` 2) loses a charge, and gets one back every `recharge_seconds`. The item does not have to
be worn. The Shadow Lord's gift (938) gets its charge back a tenth faster for each level of that skill (44).

**A magic weapon** loses a charge for each shot, in both versions. Its charge type names the spell that flies: 4 Dragon
Breath (9), 5 Smoke Breath (8), 6 Lightning Bolt (36), 7 Magic Missile (2), 8 Ice Shards (35), 9 Nether Stream (129)
and 12 Drain Life (65). Types 10 and 11 fire Nether Blast (15): type 10 five times an eighth of a second apart, and type
11 three times a quarter apart.

**Mixing** needs exactly the reagents of one recipe, in any order, and makes as many as there are reagents for. Mixing
cannot fail and requires no skill.

In the Collector's Edition, Alchemy counts when the player picks up a reagent (`0044be20`; Steam's `0045ed20` does not
ask for it). With c = 5 × the skill, the player finds one more reagent as long as random below c + the reagent's value
stays below a limit. The limit starts at c and halves each time. Cheap reagents therefore come in greater number.

**Who can cast:**

- A caster who is ill cannot cast. That goes for any attack.
- A caster who is asleep, paralysed, frozen or in vines can only cast Unpetrify (85) and Divine Cure (97). A dead caster
  can only cast Resurrection (91).
- A spell for a weapon (use effect 5) needs a melee weapon with a blade in the hand. Without one nothing is taken.
- No spell requires a target. 14, 34, 67, 77 and 80 go to the creature that the player aims at, or else to the nearest
  enemy ahead (`00422df0`). With neither, they hit nobody, and the charge is still lost.
- A silenced caster can only use scrolls, potions and rings. A scroll or ring with an attack spell is used up without
  any effect. The caster still plays the action, and it takes as long as usual.
- A breath leaves even when the caster is silenced: 8 to 10, 18, 20, 21, 26, 128, 129, 135 and 137, and for a creature
  35, 37, 119 and 134 too.
- A creature needs at least as much in its pool of the school as the level of the spell, and pays that amount.

### How long it takes

The caster cannot attack or cast again until the time is over. A missile leaves at a point within that time, 0.2 to 2.7
seconds after the start, depending on the action and the body type. A spell [without a
missile](effects/launching.md#spells) works as the cast starts.

- **An attack spell** takes the use time of the item, 1 to 8 seconds. Each level that the skill is above the spell's
  level takes off 100 ms × m, with [the m of the school](#how-a-spell-scales). Rune Speed halves the time. The time is
  never less than a quarter of the use time.
- **Any other spell** takes the use time of the item, whatever the skill. Some have a minimum time: 2.75 seconds for
  Heal, Restoration, Radiant Heal, Divine Cure, Unpetrify and Purify, and 3.3 for a stream from both hands.
- **A creature** takes the time of the spell's record and its own delay. Body type 83 takes half of that, and 67 and 116
  take a second more. A third of the creature's level shortens the time as a skill does, except for spells of its own
  school.
- **A breath** takes 2.2 to 3.9 seconds, depending on the spell and the body type, whatever the item, the record and the
  skill say.
- No cast is over sooner than a tenth of a second after the point where its missile leaves. A cast with action 49 takes
  2.1 seconds at the least, one with action 50 3.3 seconds.

**A cast is lost, with its charge,** when the caster [staggers](combat/damage.md#stagger), is held or dies before the
missile has left. A spell without a missile has worked by then.

### How a spell scales

d is the skill of the school less the level of the spell.

- If the gear asks for more than its wearer has, a d above 0 is halved, and then half of what is missing is taken off.
- A creature has a third of its level in place of the skill, and never a d below 0.

The multiplier m starts at 1. It grows by the heraldries of the school, and by 0.1 + 0.05 × Spellfire, 1 at the most.
The spell then grows in one of two ways:

- **A value** with a base and a step is m × (base + d × step / 10). With a d below 0, the value loses a tenth of its
  base for each level, down to a tenth of the base.
- **A roll** gets d tenths of its highest result, times m, added to it. With a d below 0, that much is taken off
  instead: first from the fixed part of the roll, then from the dice.

So the heraldries and Spellfire add nothing to the damage of a spell at its own level.

### Damage in an area

The game rolls the damage separately for everybody within the radius. The damage is full within three quarters of the
radius, and from there it falls evenly to 0 at the edge. The distance is the distance between the centres + 512, less
twice the radius of the target's cylinder.

The caster is spared, and players spare each other. A Dispel spares every player and the types that it does not name.
Whoever is hurt is [pushed](combat/damage.md#knockback) away from the caster, or from the centre when nobody cast the
spell.

| Spell | Damage | Radius: base, step, most | Type | More |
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

Two spells strike only one target:

- 14 Dispel Undead does 4d4 + 8, and only against types 2, 4 and 7.
- 13 Pain Sting does 1d5 + 3, in full within 1,024 of its point and falling to 0 at 1,536. When it takes L hit points,
  Pain Sting also paralyses for (1dL + L + 10) × 100 ms, a roll that grows.

**Fire and frost.** h is the damage that starts them, after the resistance.

- A fire has the strength h / 2, 2 at the least, and lasts 250 × (h / 2 + 10) ms.
- A frost lasts 250 × (h + 10) ms, and the frost of a stream 250 × (h / 2 + 10).
- Both last 5 seconds at the most, and the target's resistance shortens that time once more.
- A frost also fails when random below 100 is above what the resistance to ice leaves of 150.
- Status 12 keeps both off.

### Conditions

The first six work on everybody around the caster. They last their full time within three quarters of the radius (nine
tenths for Silence), and less towards the edge. Their radius has no upper limit. The resistance to petrification
[shortens them](combat/damage.md#area-damage).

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
| 34 Gripping Vines | One | 4d5 + 20, on a player 3d5 + 15 | In vines |

The first six never work on the caster. Those of a player work on creatures, and those of a creature work on players.
When the caster is possessed, which a summoned creature always is, they work on the caster's own side instead. When the
caster is insane they work on both sides. Without a caster they work on everybody.

### Statuses

These spells give a status to the caster or to the target. Nothing resists them. The seconds are a value that grows,
with a step as large as the base unless the table says otherwise. A status that is already there takes the new time,
even a shorter one.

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

**Boons** give a status for 60 seconds to every player within a radius of 8,192, step 16,384, and 2,048 more: 110 gives
status 1, 111 status 9, 113 status 7 and 114 status 27. 117 Boon Blades enchants the weapon in hand of each player.

**Spells for a weapon** enchant the melee weapon in hand with a [strike effect](combat/damage.md#extra-effects-of-a-hit) of
their own. The seconds of the first three are a value that grows, of 60 with a step of 60.

| Spell | Seconds | Strike | Damage | Strike effect | Shown on who is struck |
|---|---|---|---|---|---|
| 7 Blade of Baal | At least 60 | + 10 | + 50 % | 1 | 95 |
| 96 Divine Strike | | + 20 | + 35 % | 10 | 115 |
| 107 | | + 5 | + 20 % | 9 | 30 |
| 117 Boon Blades | 60 | + 5 | + 20 % | 9 | 30 |

5 Time Warp takes the clock 60 seconds on.

### Healing

The heraldry The Healer adds a fifth, and random below 2, to every amount that is healed.

| Spell | What it does |
|---|---|
| 4 Heal | 5d5 + 15 |
| 90 Radiant Heal | One roll of 5d5 + 15 for every player in the radius of a party-wide spell |
| 86 Restoration | 1d1 + all hit points, a roll that grows: less for a player below the level of the spell |
| 97 Divine Cure | All hit points, ends every status and the holds, poison, fear, charm, silence and illness. Nothing at all when 1d1 + 9, grown and with what the Healer adds, is below 10 |
| 85 Unpetrify | 3d10 + 30 seconds off sleep, paralysis, frost and vines. Not stone. When that ends one, all four end |
| 95 Purify | 1d6 + 4 off the level of poison, 3d5 + 15 off illness |
| 91 Resurrection | [Brings back to life](statuses.md#death-and-coming-back) |

Items heal and cure in [a way of their own](../formats/tables/item-table.md#use-effects).

### Streams, beams and clouds

These spells do damage over time and not in one roll. The game adds up the damage for each caster, target and spell.
Every 400 ms it deals the damage, rounded to a whole number n; the first time it does so at once. The roll is:

- up to an n of 6: 1d(n − n / 2) + n / 2,
- above 6: (n / 6)d6 + the rest of n / 6 + n / 6.

What the rounding leaves counts for the next time. 200 ms after the last touch, what is left does its damage.

The roll grows with the skill, but not for 9, 24, 73, 129, 134, 136 and 138. The rolls of 18 to 21 grow with the
caster's level, by a tenth for each 5 levels above the fifth. The damage counts as that of a spell on one target, so
shields and resistance count each time.

| Counted | Spell: damage |
|---|---|
| By the second | 1 Shrieking Star: 4 within 1,792. 19 Banshee Scream: 12 within 5,120. 24 Gazer Beam: 4. 36 Lightning Bolt: 15. 37 Locust Swarm: 5. 38 Poisonous Cloud: 2. 65 Drain Life: 20. 71 Zap: 10. 72 Whirlwind: 7. 83 Solar Ray: 6. 134: 7. 136 Wraithdrain: 8. 138 Nether Beam: 7 |
| By the whole breath | 9 Dragon Breath: 18. 18 Fire Breath: 36. 20 Poison Breath: 6. 21 Queen Breath: 12. 43 Blasting Wind: 7. 129 Nether Stream: 12. 8 and 10: 0, they make ill |
| By the frame, for each sprite that touches | 35 Ice Shards: 12. 70 Shooting Sparks: 7. 73 Flamethrower: 28. 119 Shards of Stone: 48 |

[Whom an effect touches, and when](effects/kinds.md#when-an-effect-applies-its-spell), depends on the kind of the effect. A
beam, a cloud and an effect that goes about give the damage of a second times the length of the frame, every frame. A
stream gives damage with each sprite that lands on a creature, and a sprite does that once:

- **Damage by the whole breath** is that damage times the time between two sprites, by the time for which the stream
  sends them. So a creature that every sprite lands on takes the whole damage.
- **Any other damage** is multiplied by the length of the frame in which the sprite lands, so the damage depends on the
  frame rate. With 40 sprites a second, a creature that all of them land on takes two thirds of the damage a second at
  60 frames a second, and twice that at 30. Shards of Stone sends 67 sprites a second.

The damage of 1 and 19 is full up to a certain distance, and from there falls evenly to 0 at the radius:

- For 1 it falls from 0.8 of the radius. The radius of 1 grows by 1,792 a step, to 3,584 at the most.
- For 19 it falls from 2,560.
- In Steam, 1 and 37 fall from 1,843 to 0 at 2,304, 19 falls as here, and 72 falls from 1,638 to 0 at 2,048.

A stream is not held on one target. It is aimed at whomever [the caster fights at that
moment](effects/beams.md#where-beams-and-streams-start-and-end), and its sprites land on whoever is in their way.

Some of these spells do more than damage:

- 20, 21 and 38 poison and make ill, 35 freezes, 129 paralyses, 9, 18, 73 and 129 burn, and 43 pushes.
- 65 gives the caster what it takes, and 136 gives random below that.
- 19 hurts only players and types 0, 1, 8, 9 and 11.
- 8, 10, 20, 21, 37, 38 and 134 are gas, which no shield stops.

An illness lasts 1d3 + 3 seconds, and the paralysis (1d5 + 1) / 2 seconds. The level of the poison is
a value minus 1, and that value starts at 2. The two times and this value grow with the caster's level as above.

### Summoning

The number of creatures that come, n, is a value that grows: a first number and random below a second, with a step. The
table below gives these numbers. Below 1 nobody comes, so a player below the level of a spell for one creature gets
none.

The number has limits:

- At most as many come as a roll of the monster's own number in a group, but one comes in any case.
- A caster who already has more than 8 gets one, and none with 12.
- The same goes for more than 14 and for 18 of all players together (`00463900`).
- Once 17 are there, whoever summoned them, no more come (`004637e0`).

The creatures come at a spot half the caster's height + 1,536 ahead of the caster (`00465740`). The game takes the first
of these directions that has room: 64 units of angle to a side, 128, straight ahead, 192 and 256. Nobody comes when the
spot is in water or where [no encounter](random-encounters.md) may be.

The creatures stand round the spot in the [order of an encounter](random-encounters.md#the-cells) (`00463fd0`), in cells
of 1,280. The ones after the first need a clear line to the spot. Each creature faces as its caster does, shows effect
65 and is held for a second.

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

Each level that the caster is above the spell adds 60 × m seconds to the stay and 75 × m to the loyalty, and each level
below takes a tenth off. Once the loyalty is over, the creature has one chance in ten to break free every 10 seconds
that it has no target. A creature that has broken free belongs to nobody and goes for the player, but still leaves at
the end of its stay.

When a creature casts one of these spells, a third of its level counts, never less than the level of the spell. Then
only the number grows, and the summoned creatures never break free.

**The end** (`00497340`, Steam `004b1110`). A summoned creature whose time is over fades in half a second, and so does
one that dies. It leaves no body and no treasure, and nobody gains experience by it.

The creatures that a player has summoned [go with the player and fight for the
player](creature-behaviour.md#summoned-and-possessed-creatures).

### A creature's choice

A creature with a target chooses what to do whenever it is ready to attack. It tries these in turn and does the first
that comes up:

1. steal,
2. its first spell for close quarters,
3. its second spell for close quarters,
4. one of its up to 16 other spells,
5. raise its shield,
6. strike.

The [record](../formats/tables/data-tables.md#monsters-d6monsdat) has the chance of each in percent. Both versions do so, except
for the last point below.

- **A spell for close quarters** is cast on a target within the spell's own range, or at any distance up to 32,768 for a
  range of 0. When the creature's pool does not pay for the spell, the creature does nothing in that tick.
- **The other spells** are for a target at a certain distance:

  | Who | Distance to the target |
  |---|---|
  | Most creatures | 3,072 to 32,768 units |
  | Body types 37, 52, 69, 74, 83 and 124 | from 2,048 |
  | Body type 67 | 1,536 to 5,192 |

  Record 744 casts at any distance, but nearer than 2,048 only one time in two. Record 736 only ever casts Heal, on the
  living player that has lost the most hit points, and strikes when no player has lost any.
- **The pick.** The creature draws a spell as many times as it has spells. A spell counts only when:
  - the creature's pool pays for it,
  - it has a clear line, if the spell asks for one,
  - its purpose has somebody to go to: the enemy, or for a spell that heals the one who needs healing most.

  Once the creature has a spell in hand, it stops one time in three before each further draw, and takes what it draws
  one time in three.
- **A clear line** has no wall on the line to the target, and nobody but the target and player characters within 512
  units of the line.
- **Who needs healing** most is whoever has the highest most / left + 100 / left, by the hit points, within 8,192 units
  and in sight. Those within 101 degrees to either side of where the creature looks come first, and the creature counts
  itself. Creatures heal creatures, and a creature that a player has summoned heals the player.
- **Summoning.** A creature above level 12 has at most two summoned creatures of its own at a time, any other creature
  one.
- **Steam alone:** once a creature has cast 31, 33, 34, 35, 39, 51, 77 or 122, it picks none of the eight for 20
  seconds.

**A creature's magic comes back** by one point for each school every 15 seconds, up to what its record gives it. One
clock runs for all creatures.

## In Steam

### Learning, mana and cooldowns

- **Learning.** A page, crystal, mixture or rune goes into the player's book when the player has the skill of the school
  and the level that the spell asks for, and does not know the spell yet. The game asks this when the player picks the
  item up, gets the kit, or clicks the item in the pack. Otherwise the item stays an item, and a click casts nothing.
  The abilities of a class always go into the book.
- **The book** is the places 140 to 339 of the pack: 40 for each school, in the order Arcane, Celestial, Nether and
  Rune, and 40 for abilities.
- **A quick slot** takes a spell from the book only, and not a page, a mixture or a rune of the pack, learned or not
  (`004f97e0`). So nothing casts from a page that is not learned.
- **A new level** teaches every spell of the first class's school up to that level (`004fd460`): Rune for a Fighter,
  Arcane for a Mage, Celestial for an Adept and Nether for a Rogue.
- **Mana.** c is the item's cost, L the player's level and s the spell's level. A cast costs 0.7 × c + 0.5, and a tenth
  more for each level that L is above s, rounded. The skill does not count. The most mana is with [the
  levels](character-growth.md#the-steam-version).
- **Cooldown.** The cooldown is the item's own time, and runs for each spell apart. Nothing shortens it.
- **A reagent.** A Nether spell needs one reagent of the kind that the spell asks for. The reagent is used up with its
  own chance in percent × 0.9 for each level of Alchemy, 20 at the most.
- A ring or staff with a spell must be worn and hold a charge, and never loses one.
- **A scroll** is used up; with Scribe the chance is (16 − the skill) × 5 %. A potion is always used up.
- The ability of a class costs no mana, whatever its record says (954 names 25).

**What the caster lacks** is found out after the cast has taken its cost, and before the cast begins:

- 7, 96 and 107 want a melee weapon with a blade in the main hand.
- 11, 12, 14, 34, 45, 63, 67, 77, 80, 84, 115 and 122 want a target, which is the one that the player aims at or else
  the enemy ahead (`00422460`). 45, 115 and 122 want the target within touch.

When something is lacking, the mana, the reagent and the cooldown come back. A scroll does not.

**Who can cast:**

- A caster who is ill, held or dead cannot cast. `00435460` has the exceptions for 85, 97 and 91 as well, but
  `00433a50`, which every spell goes through, asks whether the caster is free and undoes them.
- A silenced caster cannot cast any spell of the book. A scroll, a ring or an ability is spent for nothing, except for
  129, 142, 143 and 145. A potion works.
- Sneak (145) cannot begin for 5 seconds after a hit dealt or taken. Its cooldown stands still while the player sneaks.

**Mana comes back** at (Intellect + L) / 5 a second. The rate changes like this:

- five times as fast in camp,
- a fifth as fast for 5 seconds after [an attack or a cast at a foe](statuses.md#healing-by-itself), dealt or taken,
- a twentieth faster for each level of Channel,
- faster with [some heraldries](character-growth.md#the-heraldries).

No mana comes back during a cast.

### How long it takes in Steam

A cast takes the use time of the item, or for a creature the time of the spell's record plus the creature's own delay.
The skill never shortens it; Flash makes it 500 ms at the most. The spell leaves at the end of that time, and the action
is slowed down or sped up to fit. The caster is ready a tenth of a second later.

- **A breath** takes the time that it has in the Collector's Edition. The breath of a creature also leaves as early as
  it does there, and spell 9 leaves at 0.65 seconds from a player as well.
- **At the start** of the cast, these spells without a missile work: 5, 27, 29, 39, 40, 46, 53, 82, 92, 105, 111, 113,
  114, 117, 140 and 142 to 145. The others work at the end of the cast.
- **A potion**, a player's Rune Charge (109) and the abilities Charge, Flash and Sneak (142, 143 and 145) work at the
  start and take no action and no time.
- Actions 49 and 50 have the same least times.

### Damage during a cast

A cast with a countdown is not broken by damage but delayed. Each hit delays it by (500 × the damage / the most hit
points) percent of its whole time. The delay is at most 30 % for the first hit, 20 % for the second and 10 % for the
third, and nothing after that. The caster does not stagger meanwhile.

A hold, frost, vines and death still break the cast, and what the cast took is gone. Until the countdown is over the
caster begins no other cast (`00433a50`) and uses no item (`00435460`). A weapon that shoots magic still shoots
(`00437a40`).

- **The countdown** runs for 1 to 3, 6, 8 to 10, 13, 15, 17 to 21, 24, 33, 38, 41, 47, 50, 51, 55, 58, 61, 64, 66, 69,
  72, 79, 80, 90, 91, 99, 102, 103, 129 to 134, 138, 139 and 141. The missiles of a creature do not wait for the
  countdown: damage delays only its spells without a missile.
- **Every cast** that launches something, also one without a countdown, and every shot of a [weapon that shoots
  magic](effects/launching.md#weapons-and-items) keeps the caster from staggering for one second, and from casting
  again and using an item (`00433a50`, `00435460`). Only 111, 113, 114, 117 and 140 do not.

### How a spell scales in Steam

d is never below 0, and a player's gear does not count. The multiplier m counts at the spell's own level too: a roll
gains m − 1 of its highest result, and then d tenths of the raised result. Only the damage, the healing and what the
summoned creatures get grow; times and most radii do not.

### What spells do in Steam

A target that a Dispel is not meant for is not spared. It takes a quarter + 1 + random below half + 1. Dispel Undead
spares a player that it is aimed at.

Only 2, 16, 41, 109 and 112 fall off with the distance, from three quarters of the radius on. The others hit everybody
whole, up to 2,048 beyond the radius.

What a creature does to a player is multiplied by the [difficulty](statuses.md#difficulty-and-monster-strength), or on easy
loses random below a quarter + 2. Armour then takes its part [as of an attack](combat/steam.md#the-damage-of-an-attack).
A creature that is possessed or was summoned by a player spares players.

A frost lasts 8 seconds. On a player, each other frost in the last 20 seconds halves the time, and after three the frost
fails. Vines and Stun do the same, each with a count of its own.

| Spell | Damage | Radius | Type | More |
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

- **Healing.** 4 Heal 4d3 + 22, 86 Greater Heal 4d5 + 60, 90 Radiant Heal 4d4 + 32, 100 Regeneration half of all hit
  points. 97 Divine Cure always works, and ends blindness too. 85 Unbind ends the holds, 95 Unpoison ends poison,
  illness and blindness.
- **Conditions**, in seconds:
  - 11 Fear 10, 12 Slow 15, 34 Vines 10, 122 Stun 10 and 80 Pacify 20, on one target.
  - 51 Sleep 1d3 + 12, 44 Weaken 61 and 49 Soften 61, within 3,840 of the caster.
  - 84 Silence 2d2 + 8, within 2,560 of the target.
  - 45 is a poison of level 4, which grows.
  - Weaken and Soften of a player spare a possessed creature, and those of a creature work on a possessed or insane one.
- **63 Possession** makes a creature fight for the caster for 30 seconds, with a chance of 5 × (17 + the caster's level
  − its level) percent less its resistance (`00437400`).
- **Statuses** have times of their own, in [the table](statuses.md#the-statuses). New are 125 Vengeance, 143 Flash, 144
  Divine Aura and 145 Sneak.
- **142 Charge** (`00406ba0`) has the player run at the target, 24,576 units a second and straight, whatever the
  player's own keys say. The run ends within 256 units of where the two bodies touch. The target is then the one that
  the player fights, and the player is free to act. Nobody is damaged by the run.
- **Strikes** (29, 39, 40, 46 and 82) are one hit. In place of the weapon's roll a strike does 8, 7, 10, 7 or 9 and
  random below 6, 6, 9, 6 or 7. That number grows, as a whole, by the multiplier and the skill (`00420e60`). So does the
  damage of the Spitting Shield.
- **Spells for a weapon** do not grow: 7 lasts 60 seconds, 96 and 107 last 30, and 117 lasts 20. 107 and 117 give + 10
  strike and + 25 % damage.
- **Streams** do their damage once a second: n / 2 rolls of 1 or 2, + the rest + 1.
  - The damage differs for these: 37: 6, 43: 8, 35: 28, 36: 24, 38: 4, 65: 36, 70: 20, 71: 12, 72: 24, 73: 38, 83: 10.
  - 1 and 37 reach 2,304 and 72 reaches 2,048. Their damage is whole within four fifths of that and falls with the
    distance beyond.
  - 73 grows, and 83 is fire.
  - What is left of the damage comes 500 ms after the last touch.
- **Summoned creatures** come in the same numbers, without growth. They stay 180 seconds, or 120 for 130 to 132, 240 for
  133, and 60 for 99 and 102; each level adds 6 × m. None breaks free. 102 summons one of monster 802. Each level adds m
  tenths to the [difficulty's factor](statuses.md#difficulty-and-monster-strength) of the creature, and half as much for one
  that a creature summons (`00424670`).

## Oddities of the original

- Collector's Edition: 33 spells do nothing. There are items for 41, 42, 45, 48,
  52, 54, 56, 57, 59, 60, 62, 63, 68, 74 to 76, 78, 82, 89, 93, 100, 102, 104, 108, 109, 112, 115,
  121 to 124, 126 and 127, and a cast takes their charge.
- Collector's Edition: Unpetrify does not cure stone, and Purify takes a few milliseconds off
  an illness.
- Collector's Edition: Divine Cure does nothing for a player below its level, and ends the
  good statuses of the one it cures.
- Collector's Edition: Fire Burst is not fire.
- Collector's Edition: a creature that picks Unpetrify, Purify or Divine Cure casts it at its enemy.
- A creature can draw a spell for its enemy and then one that heals, find nobody who needs it, and do
  nothing.
- Steam: the four later blasts of Cataclysm wait for the countdown too. When a player's cast is delayed for long enough,
  they all come at once.
- The fire or frost of a stream also counts for every stream that does its damage after it in the same frame, whoever
  cast it. After Ice Shards, and in Steam after Solar Ray, no stream of the frame pushes.
- Collector's Edition: the damage of 35, 70, 73 and 119 depends on the frame rate, since a sprite gives its damage times
  the length of the frame that the sprite lands in.
- Steam: the clock of the mana takes off n × the rate where it should take off n / the rate. At less than one point a
  second a player gets more mana than it should: 1.7 a second for a rate of 0.6.
- Steam: 134 has no radius and does nothing. Boon Blades lasts 20 seconds and is shown with
  30.
- Steam: faster charges for the Shadow Lord's gift are asked for in a branch that the item
  never reaches.
- Steam: a player whose Charge is stopped by something in the way runs on the spot, until the target is gone or the
  player casts again.

## What this engine does

`odl::data::SpellTable` holds the spells, the reagents and the stones, and
`odl::rules::steam::mana_cost` is the cost above. The numbers of the tables on this page are
constants in the code of the game, so nothing imports them.

`odl::rules::SpellBook` has what a player can cast (`entries`) and why it cannot, takes the cost
(`cast`), lets charges, mana and cooldowns come back (`pass_time`), mixes and learns. `recipe_from`
says what the reagents that a player picked make, and `mix` makes as many as asked. `power` gives
what the player brings to the growth of a spell. A spell that is learned is an item of
`Character::carried` with `learned` set. Charges are counted as `Carried::spent`, the ones that are
gone, so that another page or crystal adds a full one.

`engine/rules/casting.h` has the rules of a cast for both versions:

- `cast_of` gives what is launched and when, with the times by action and body type,
- `invoked_cast_of` gives the same for the other spells of the Collector's Edition,
- `cast_of_a_weapon` does it for a weapon that shoots magic,
- `next_spell` gives what a creature casts.

`odl::rules::Spells` tells what a spell is, whom it can meet, and what it does to one target after
the distance, a shield and the resistance. `odl::rules::StreamDamageTicker` adds up the damage of a
stream and deals it in ticks.

`odl::rules::summoning` gives what a [spell summons](#summoning) in either version, and
`odl::simulation::Simulation::summon` puts the creatures round their caster. How long each creature stays and whom it
belongs to is [saved](../formats/engine-saves.md#what-became-of-a-segment).

`odl::simulation::Simulation` has the player character and the creatures cast, in `engine/simulation/spells.cpp`:

- `cast` for an item of the player,
- `choose_a_spell` for a creature that is ready to attack,
- `work` for what a spell does where it arrives.

`odl::simulation::Casting` is a cast under way. A hold and death end it, and in the Collector's Edition a stagger does
too. In Steam damage delays it. `odl::simulation::SpellFlights` has the missiles, the beams, the streams and the clouds
fly, by the rules of [their effects](effects/engine.md), and says whom each meets. A game of Steam has [the
spellbook](ui/loot-and-spells.md#the-spells-here). The [plain window of the spells](../playing.md#the-windows) is a
stand-in, as the others are.

Not as in the game:

- Time Warp (5) takes its cost and does nothing, because the time of the day stands still in play. Resurrection (91)
  does nothing, because nobody can be brought back.
- A Charge (142) that something stops is over at once.
- A creature whose pool does not pay for its spell for close quarters goes on to strike in the same tick, where the
  game's creature waits for the next tick.
- There is one player character, so a party-wide spell goes to that one and to the creatures on its side.
- The trap of a chest does not go off in play. Its missile is there, but there is no [screen of a
  trap](scene-logic.md#the-screen-of-a-lock-or-a-trap) yet at which a player could fail.
- A spell that is under way or in the air is not saved with the game, and ends when the player goes to another level.
