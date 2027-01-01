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

"XdY + Z" is the sum of X rolls from 1 to Y, and Z. Distances are in world units. A spell's
number means the same spell in both releases for the most part, but some have another name or
do something else in the Steam release.

Nothing fails by chance: no roll decides whether a cast works, and there is no save against a
spell but the [resistance](combat.md#area-damage).

## In the Collector's Edition

### What a cast takes

There is no mana and nothing to learn. A spell is an item in the pack, and whoever carries
it can cast it: no skill, attribute or level is asked for. Who is below the level of the
spell casts [a weak one](#how-a-spell-scales).

| School | Item | What a cast takes |
|---|---|---|
| Arcane | A page | One charge. Each further page of a spell adds one to what it can hold |
| Celestial | A crystal | 100 charges of the 100 that it holds, or 200 for the Crystal of Life. A second crystal adds 100 |
| Nether | A mixture | One of the stack. When the last is gone, the empty mixture stays in the pack |
| Rune | A rune | Charges of rune stones, of up to eight kinds |

**Charges come back by themselves**, one each time the item's own number of seconds has gone
by. That is 180 to 2,160 seconds for a page and for a whole crystal. It goes faster by a tenth
for each level of Scribe (pages) or Channel (crystals and stones), and by
[heraldries](character-growth.md#the-heraldries). No attribute counts. The time towards the next
charge runs on while the item is full, so the first charge after a cast can come back at once. The
Stargazer Crystal takes 100 of its own charges and fills every other crystal, and keeps its user busy
for 2.75 seconds.

**Scrolls, potions and worn items with a spell.** A scroll and a potion are used up. A ring, a
trinket, a gauntlet or a weapon with a spell (`invoke` 2) loses a charge, and gets one back every
`recharge_seconds`. The cast does not ask whether it is worn. The Shadow Lord's gift (938) gets it back a
tenth faster for each level of that skill (44).

**A magic weapon** loses a charge for each shot, in both releases. Its charge type names the spell that
flies: 4 Dragon Breath (9), 5 Smoke Breath (8), 6 Lightning Bolt (36), 7 Magic Missile (2), 8 Ice
Shards (35), 9 Nether Stream (129), 12 Drain Life (65), and Nether Blast (15) for 10, five times an
eighth of a second apart, and for 11, three times a quarter apart.

**Mixing** asks for exactly the reagents of one recipe, in any order, and makes as many as
there are reagents for. It cannot fail and asks for no skill. In the Collector's Edition Alchemy
counts when a reagent is picked up (`0044be20`; Steam's `0045ed20` does not ask for it): with
c = 5 × the skill, one more is found as long as random below c + the reagent's value stays below
a limit, which starts at c and halves each time. Cheap reagents come in greater number.

**Who can cast:**

- Not who is ill. That goes for any attack.
- Asleep, paralysed, frozen or in vines: only Unpetrify (85) and Divine Cure (97). Dead: only
  Resurrection (91).
- A spell for a weapon (use effect 5) asks for a melee weapon with a blade in the hand. Without one
  nothing is taken.
- No spell asks for a target. 14, 34, 67, 77 and 80 go to the creature that the player aims at, else
  to the nearest enemy ahead (`00422df0`); with neither they are cast at nobody, and the charge is
  gone.
- Silenced: scrolls, potions and rings alone. A scroll or ring with an attack spell is spent
  and nothing comes of it. A silenced caster still goes through the motions and takes the time. A
  breath leaves all the same: 8 to 10, 18, 20, 21, 26, 128, 129, 135 and 137, and of a creature 35,
  37, 119 and 134 too.
- A creature needs as much in its pool of the school as the level of the spell, and pays it.

### How long it takes

The caster neither attacks nor casts again until the time is over. A missile leaves at a point inside
it, 0.2 to 2.7 seconds after the start by the action and the body type. A spell
[without a missile](effect-launching.md#spells) works as the cast starts.

- **An attack spell** takes the use time of the item, 1 to 8 seconds, less 100 ms × m for each
  level that the skill is above the spell's, with [the m of the school](#how-a-spell-scales). Rune
  Speed halves it. It is a quarter at the least.
- **Any other spell** takes the use time of the item, whatever the skill, but Heal, Restoration,
  Radiant Heal, Divine Cure, Unpetrify and Purify 2.75 seconds at the least and a stream from both
  hands 3.3.
- **A creature** takes the time of the spell's record and the delay of its own, half of that for body
  type 83 and a second more for 67 and 116. A third of its level shortens it as a skill does,
  except for spells of its own school.
- **A breath** takes 2.2 to 3.9 seconds by the spell and the body type, whatever the item, the record
  and the skill say.
- No cast is over sooner than a tenth of a second after the point where its missile leaves. One with
  action 49 takes 2.1 seconds at the least, one with action 50 3.3.

**It is lost, with its charge,** when the caster [staggers](combat.md#stagger), is held or
dies before the missile has left. A spell without a missile has worked by then.

### How a spell scales

d is the skill of the school less the level of the spell. Gear that asks for more than its
wearer has halves a d above 0 and then takes off half of what is missing. A creature has a
third of its level in place of the skill, and never a d below 0.

m starts at 1 and grows by the heraldries of the school, and by 0.1 + 0.05 × Spellfire, 1 at
the most.

- **A value** with a base and a step: m × (base + d × step / 10). Below 0 it loses a tenth of
  the base a level, down to a tenth.
- **A roll**: d tenths of its highest result, times m, are added to it. Below 0 as many are
  taken off, first from what is added, then from the dice.

So the heraldries and Spellfire add nothing to the damage of a spell at its own level.

### Damage in an area

Everybody within the radius is rolled for apart, whole within three quarters of it and then
straight down to 0. The distance is that between the centres + 512, less twice the radius of the
target's cylinder. The caster is spared, and players spare each other. A Dispel spares every
player and the types that it does not name. What is hurt is [pushed](combat.md#the-push) away
from the caster, or from the centre when nobody cast it.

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

Two strike one target: 14 Dispel Undead, 4d4 + 8 and only against types 2, 4 and 7, and 13
Pain Sting, 1d5 + 3, whole within 1,024 of its point and down to 0 at 1,536. After L hit points lost
Pain Sting also paralyses for (1dL + L + 10) × 100 ms, a roll that grows.

A fire that the damage h starts, after the resistance, has the strength h / 2, 2 at the least, and
lasts 250 × (h / 2 + 10) ms. A frost lasts 250 × (h + 10) ms, and that of a stream 250 × (h / 2 +
10). Both last 5 seconds at the most, and the target resists that time once more. A frost also fails
when random below 100 is above what the resistance to ice leaves of 150. Status 12 keeps both off.

### Conditions

The first six work round the caster, whole within three quarters of the radius (Silence nine
tenths) and falling to its edge, with no highest radius. The resistance to petrification
[shortens them](combat.md#area-damage).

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

The first six never work on the caster. A player's work on creatures and a creature's on players.
When the caster is possessed, which a summoned creature always is, they work on its own side
instead, and when it is insane on both. Without a caster they work on everybody.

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

**Boons** give every player within a radius of 8,192, step 16,384, and 2,048 more, a status for
60 seconds: 110 status 1, 111 status 9, 113 status 7 and 114 status 27. 117 Boon Blades
enchants the weapon in hand of each.

**Spells for a weapon** enchant the melee weapon in hand, with a
[strike effect](combat.md#what-a-hit-may-add) of their own. The seconds of the first three are a value
that grows, of 60 with a step of 60.

| Spell | Seconds | Strike | Damage | Strike effect | Shown on who is struck |
|---|---|---|---|---|---|
| 7 Blade of Baal | At least 60 | + 10 | + 50 % | 1 | 95 |
| 96 Divine Strike | | + 20 | + 35 % | 10 | 115 |
| 107 | | + 5 | + 20 % | 9 | 30 |
| 117 Boon Blades | 60 | + 5 | + 20 % | 9 | 30 |

5 Time Warp takes the clock 60 seconds on.

### Healing

The Healer adds a fifth and random below 2 to an amount.

| Spell | What it does |
|---|---|
| 4 Heal | 5d5 + 15 |
| 90 Radiant Heal | One roll of 5d5 + 15 for every player in the radius of a party-wide spell |
| 86 Restoration | 1d1 + all hit points, a roll that grows: less for a player below its level |
| 97 Divine Cure | All hit points, ends every status and the holds, poison, fear, charm, silence and illness. Nothing at all when 1d1 + 9, grown and with what the Healer adds, is below 10 |
| 85 Unpetrify | 3d10 + 30 seconds off sleep, paralysis, frost and vines. Not stone. When that ends one, all four end |
| 95 Purify | 1d6 + 4 off the level of poison, 3d5 + 15 off illness |
| 91 Resurrection | [Brings back to life](statuses.md#death-and-coming-back) |

Items heal and cure by [a way of their own](../formats/item-table.md#use-effects).

### Streams, beams and clouds

These do damage over time and not a roll at once. It is added up for each caster, target and spell,
and every 400 ms it is dealt, rounded to a whole n, the first at once: 1d(n − n / 2) + n / 2 up to
6, and above that (n / 6)d6 + the rest of n / 6 + n / 6. What the rounding leaves counts for the
next. 200 ms after the last touch the rest does its damage. The roll grows with the skill, but not
for 9, 24, 73, 129, 134, 136 and 138; those of 18 to 21 grow with the caster's level, by a tenth for
each 5 above the fifth. The damage is that of a spell on one target, so shields and resistance count
each time.

| Counted | Spell: damage |
|---|---|
| By the second | 1 Shrieking Star: 4 within 1,792. 19 Banshee Scream: 12 within 5,120. 24 Gazer Beam: 4. 36 Lightning Bolt: 15. 37 Locust Swarm: 5. 38 Poisonous Cloud: 2. 65 Drain Life: 20. 71 Zap: 10. 72 Whirlwind: 7. 83 Solar Ray: 6. 134: 7. 136 Wraithdrain: 8. 138 Nether Beam: 7 |
| By the whole breath | 9 Dragon Breath: 18. 18 Fire Breath: 36. 20 Poison Breath: 6. 21 Queen Breath: 12. 43 Blasting Wind: 7. 129 Nether Stream: 12. 8 and 10: 0, they make ill |
| By the frame, for each sprite that touches | 35 Ice Shards: 12. 70 Shooting Sparks: 7. 73 Flamethrower: 28. 119 Shards of Stone: 48 |

[Whom an effect touches, and when](effect-drawing.md#how-an-effect-gives-its-spell), goes by its
kind. A beam, a cloud and an effect that goes about give the damage of a second times the length
of the frame, every frame. A stream gives damage with each sprite that lands on a creature, and
a sprite does that once:

- **Damage by the whole breath** is that damage times the time between two sprites, by the
  time that the stream sends them. So a creature that every sprite lands on takes the whole
  of it.
- **Any other damage** is multiplied by the length of the frame in which the sprite lands, so
  the damage depends on the frame rate. With 40 sprites a second a creature that all of them
  land on takes two thirds of the damage a second at 60 frames a second, and twice that at 30.
  Shards of Stone sends 67 a second.

The damage of 1 and 19 is whole within a distance and falls in a straight line to 0 at the
radius: from 0.8 of the radius for 1, which grows by 1,792 a step to 3,584 at the most, and from
2,560 for 19. In the Steam release 1 and 37 fall from 1,843 to 0 at 2,304, 19 as here, and 72
from 1,638 to 0 at 2,048.

A stream is not held on one target. It is aimed at whomever [the caster fights at that
moment](effect-drawing.md#where-a-beam-or-a-stream-is), and its sprites land on whoever is in
their way.

20, 21 and 38 poison and make ill, 35 freezes, 129 paralyses, 9, 18, 73 and 129 burn, 43 pushes.
65 gives the caster what it takes, and 136 random below that. 19 hurts only players and types 0,
1, 8, 9 and 11. 8, 10, 20, 21, 37, 38 and 134 are gas, which no shield stops.

An illness lasts 1d3 + 3 seconds and the paralysis (1d5 + 1) / 2. Both, and the 2 of which the level
of the poison is 1 less, grow by the caster's level as above.

### Summoning

n is a value that grows, of a first number and random below a second, with a step. Below 1
nobody comes, so a player below the level of a spell for one creature gets none. A roll of the
monster's own number in a group is the most, but one comes in any case. A caster who has more
than 8 already gets one, and none with 12; the same goes for more than 14 and for 18 of all
players together (`00463900`). Once 17 are there, whoever summoned them, no more come
(`004637e0`).

They come at a spot half the caster's height + 1,536 ahead (`00465740`): the first with room of
those 64 units of angle to a side, 128, straight ahead, 192 and 256. Nobody comes when it is in
water or where [no encounter](random-encounters.md) may be. They stand round it in the [order of
an encounter](random-encounters.md#the-cells) (`00463fd0`), in cells of 1,280, the ones after the
first in a clear line of it. Each faces as its caster does, shows effect 65 and is held for a
second.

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

Each level above adds 60 × m seconds to the stay and 75 × m to the loyalty, and each level below
takes a tenth off. Once the loyalty is over the creature has one chance in ten to break free every
10 seconds that it has no target. It then belongs to nobody and goes for the player, but still
leaves at the end of its stay.

A creature that casts one of these counts a third of its level, never less than the spell's.
Nothing but the number grows then, and what comes never breaks free.

**The end** (`00497340`, Steam `004b1110`). One whose time is over fades in half a second, and so
does one that dies. It leaves no body and no treasure, and nobody gains experience by it.

What a player has summoned [goes with it and fights for
it](creature-behaviour.md#on-the-side-of-the-player).

### A creature's choice

Whenever it is ready to attack, a creature with a target tries these in turn and does the first that
comes up: to steal, its first spell for close quarters, its second, one of its up to 16 others, to raise
its shield, and to strike. The [record](../formats/data-tables.md#d6monsdat) has the chance of each in
percent. Both releases do so, but for the last point below.

- **A spell for close quarters** is cast on a target within its own range, or at any distance up to
  32,768 for a range of 0. When the pool does not pay for it the creature does nothing in that tick.
- **The others** are for a target between 3,072 and 32,768 units away: from 2,048 for body types 37,
  52, 69, 74, 83 and 124, and between 1,536 and 5,192 for body type 67. Record 744 casts at any
  distance, but nearer than 2,048 one time in two. Record 736 only ever casts Heal, on the living
  player that has lost the most hit points, and strikes when none has lost any.
- **The pick.** It draws as many times as it has spells. A spell counts that its pool pays for, that
  has a clear line if it asks for one, and whose purpose has somebody to go to: the enemy, or for a
  spell that heals who needs it most. With a spell in hand it stops one time in three before each
  further draw, and takes what it draws one time in three.
- **A clear line** has no wall on the line to the target, and nobody but the target and player
  characters within 512 units of the line.
- **Who needs healing** the most has the highest most / left + 100 / left, by the hit points, within
  8,192 units and in sight. Those within 101 degrees to either side of where the creature looks come
  first, and it counts itself. Creatures heal creatures, and one that a player has summoned heals
  the player.
- **Summoning.** One above level 12 has at most two of its own at a time, any other one.
- **Steam alone:** once it has cast 31, 33, 34, 35, 39, 51, 77 or 122 it picks none of the eight for 20
  seconds.

**Its magic comes back** by one point for each school every 15 seconds, up to what its record gives it.
One clock runs for all creatures.

## In the Steam release

### Learning, mana and cooldowns

- **Learning.** A page, crystal, mixture or rune goes into the player's book when it has the skill
  of the school and the level that the spell asks for, and does not know the spell. That is asked
  when it picks the item up, when it gets its kit, and when the player clicks the item in the pack.
  Else it stays an item, and a click casts nothing. The abilities of a class always go into the
  book. The book is the places 140 to 339 of the pack: 40 for each school, in the order Arcane,
  Celestial, Nether and Rune, and 40 for abilities.
- **A quick slot** takes a spell from the book alone, and not a page, a mixture or a rune of the
  pack, learned or not (`004f97e0`). So nothing casts from a page that is not learned.
- **A new level** teaches every spell of the first class's school up to that level (`004fd460`): Rune for a
  Fighter, Arcane for a Mage, Celestial for an Adept and Nether for a Rogue.
- **Mana.** c is the item's cost, L the player's level and s the spell's level. A cast costs
  0.7 × c + 0.5, and a tenth more for each level that L is above s, rounded. The skill does not
  enter. The most mana is with [the levels](character-growth.md#the-steam-release).
- **Cooldown.** The item's own time, for each spell apart. Nothing shortens it.
- **A reagent**, for a Nether spell: one of the kind that the spell asks for, used up with its
  own chance in percent × 0.9 for each level of Alchemy, 20 at the most.
- A ring or staff with a spell must be worn and hold a charge, and never loses one.
- **A scroll** is used up; with Scribe the chance is (16 − the skill) × 5 %. A potion always is.
- The ability of a class costs no mana, whatever its record says (954 names 25).

**What the caster lacks** is found out after the cast has taken its cost, and before it begins:

- 7, 96 and 107 want a melee weapon with a blade in the main hand.
- 11, 12, 14, 34, 45, 63, 67, 77, 80, 84, 115 and 122 want a target, the one that the player aims at
  or else the enemy ahead (`00422460`). 45, 115 and 122 want it within touch.

Mana, reagent and cooldown come back then. A scroll does not.

**Who can cast:**

- Not who is ill, held or dead. The exceptions for 85, 97 and 91 are in `00435460` as well, but
  `00433a50`, which every spell goes through, asks whether the caster is free and undoes them.
- Silenced: no spell of the book. A scroll, a ring or an ability is spent for nothing, but for 129,
  142, 143 and 145. A potion works.
- Sneak (145) cannot begin for 5 seconds after a hit dealt or taken. Its cooldown stands still while
  the player sneaks.

**Mana comes back** at (Intellect + L) / 5 a second: five times as fast in camp, a fifth for
5 seconds after [an attack or a cast at a foe](statuses.md#healing-by-itself), dealt or taken, a twentieth faster a level of Channel, and faster with
[some heraldries](character-growth.md#the-heraldries). None comes during a cast.

### How long it takes in Steam

The use time of the item, or the time of the creature's record and its delay. The skill never shortens
it; Flash makes it 500 ms at the most. The spell leaves at the end of that time, and the
action is slowed down or sped up to fit. The caster is ready a tenth of a second later.

- **A breath** takes the time that it has in the Collector's Edition. That of a creature leaves as
  early as there too, and spell 9 leaves at 0.65 seconds from a player as well.
- **At the start** of the cast work the spells without a missile 5, 27, 29, 39, 40, 46, 53, 82, 92, 105,
  111, 113, 114, 117, 140 and 142 to 145. The others work at its end.
- **A potion**, a player's Rune Charge (109) and the abilities Charge, Flash and Sneak (142, 143 and
  145) work at the start and take no action and no time.
- Actions 49 and 50 have the same least times.

### A cast that is struck

A cast with a countdown is put off by damage and not broken: by 500 × the damage / the most hit
points in percent of its whole time, up to 30, 20 and 10 % for the first three and nothing after
that. Its caster does not stagger meanwhile. A hold, frost, vines and death still break it, and what
it took is gone. Until the countdown is over the caster begins no other cast (`00433a50`) and uses
no item (`00435460`). A weapon that shoots magic still shoots (`00437a40`).

- **The countdown** runs for 1 to 3, 6, 8 to 10, 13, 15, 17 to 21, 24, 33, 38, 41, 47, 50, 51, 55,
  58, 61, 64, 66, 69, 72, 79, 80, 90, 91, 99, 102, 103, 129 to 134, 138, 139 and 141. The missiles
  of a creature do not wait for it: damage puts off only its spells without a missile.
- **Every cast** that launches something, one without a countdown too, and every shot of a [weapon
  that shoots magic](effect-launching.md#weapons-and-items) keeps the caster from staggering and
  from casting again for one second. Only 111, 113, 114, 117 and 140 do not.

### How a spell scales in Steam

d is never below 0, and a player's gear does not count. The multiplier m counts at the spell's
own level too: a roll gains m − 1 of its highest result, and d tenths of that. Only the damage,
the healing and what the summoned get grow; times and most radii do not.

### What spells do in Steam

A target that a Dispel is not meant for takes a quarter + 1 + random below half + 1, and is not
spared. Dispel Undead spares a player that it is aimed at.

Only 2, 16, 41, 109 and 112 fall off, from three quarters of the radius on. The others hit everybody
whole, up to 2,048 beyond the radius. What a creature does to a player is multiplied by the
[difficulty](statuses.md#the-strength-of-a-creature), or on easy loses random below a quarter + 2.
Armour then takes its part [as of an attack](combat.md#the-damage-of-an-attack). A creature that is
possessed or was summoned by a player spares players.

A frost lasts 8 seconds. On a player it is half as long after each other in the last 20 seconds, and
fails after three. Vines and Stun do the same, with a count of their own.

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

- **Healing.** 4 Heal 4d3 + 22, 86 Greater Heal 4d5 + 60, 90 Radiant Heal 4d4 + 32, 100
  Regeneration half of all hit points. 97 Divine Cure always works, and ends blindness too. 85
  Unbind ends the holds, 95 Unpoison poison, illness and blindness.
- **Conditions**, in seconds: 11 Fear 10, 12 Slow 15, 34 Vines 10, 122 Stun 10 and 80 Pacify 20 on
  one target; 51 Sleep 1d3 + 12, 44 Weaken 61 and 49 Soften 61 within 3,840 of the caster; 84
  Silence 2d2 + 8 within 2,560 of the target. 45 is a poison of level 4, which grows. Weaken and
  Soften of a player spare a possessed creature, and those of a creature work on a possessed or
  insane one.
- **63 Possession** makes a creature fight for the caster for 30 seconds, with a chance of
  5 × (17 + the caster's level − its level) percent less its resistance (`00437400`).
- **Statuses** have times of their own, in [the table](statuses.md#the-statuses). New are 125
  Vengeance, 143 Flash, 144 Divine Aura and 145 Sneak.
- **142 Charge** (`00406ba0`) has the player run at the target, 24,576 units a second and straight
  through whatever its own keys say. It ends within 256 units of where the two bodies touch: the
  target is then the one that the player fights, and the player is free to act. Nobody is damaged by
  it.
- **Strikes** (29, 39, 40, 46 and 82) are one hit. In place of the weapon's roll it does 8, 7,
  10, 7 or 9 and random below 6, 6, 9, 6 or 7, grown by the skill.
- **Spells for a weapon** do not grow: 7 lasts 60 seconds, 96 and 107 last 30, and 117 lasts 20. 107 and 117
  give + 10 strike and + 25 % damage.
- **Streams** do their damage once a second: n / 2 rolls of 1 or 2, + the rest + 1. Damage that
  differs: 37: 6, 43: 8, 35: 28, 36: 24, 38: 4, 65: 36, 70: 20, 71: 12, 72: 24, 73: 38, 83: 10. 1
  and 37 reach 2,304 and 72 reaches 2,048, whole within four fifths and by the distance beyond. 73
  grows, 83 is fire, and the rest comes 500 ms after the last touch.
- **Summoned creatures** come in the same numbers without growth and stay 180 seconds, or 120
  for 130 to 132, 240 for 133, and 60 for 99 and 102; each level adds 6 × m. None breaks free.
  102 summons one of monster 802. Each level adds m tenths to the [difficulty's
  factor](statuses.md#the-strength-of-a-creature) of the creature, and half as much for one that
  a creature summons (`00424670`).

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
- Steam: the four later blasts of Cataclysm wait for the countdown too. When a player's cast is
  put off for long enough they all come at once.
- The fire or frost of a stream also counts for every stream that does its damage after it in the
  same frame, whoever cast it. After Ice Shards, and in the Steam release after Solar Ray, no stream
  of the frame pushes.
- Collector's Edition: the damage of 35, 70, 73 and 119 depends on the frame rate, since a
  sprite gives its damage times the length of the frame that it lands in.
- Steam: the clock of the mana takes off n × the rate where n / the rate is due. At less than one
  point a second a player gets more than it should: 1.7 a second for a rate of 0.6.
- Steam: 134 has no radius and does nothing. Boon Blades lasts 20 seconds and is shown with
  30.
- Steam: faster charges for the Shadow Lord's gift are asked for in a branch that the item
  never reaches.
- Steam: a player whose Charge is stopped by something in its way runs on the spot, until the target
  is gone or the player casts again.

## What the code here does

`odl::data::SpellTable` holds the spells, the reagents and the stones, and
`odl::rules::steam::mana_cost` is the cost above. The numbers of the tables on this page are
constants in the code of the game, so nothing imports them.

`odl::rules::SpellBook` has what a player can cast (`entries`) and why it cannot, takes the cost
(`cast`), lets charges, mana and cooldowns come back (`pass_time`), mixes and learns. `recipe_from`
says what the reagents that a player picked make, and `mix` makes as many as asked. `power` gives
what the player brings to the growth of a spell. A spell that is learned is an item of
`Character::carried` with `learned` set. Charges are counted as `Carried::spent`, the ones that are
gone, so that another page or crystal adds a full one.

`engine/rules/casting.h` has the rules of a cast for both releases: `cast_of` gives what is launched and
when, with the times by action and body type, `invoked_cast_of` the same for the other spells of the
Collector's Edition, `cast_of_a_weapon` for a weapon that shoots magic, and `next_spell` what a creature
casts.

`odl::rules::Spells` tells what a spell is, whom it can meet, and what it does to one target after
the distance, a shield and the resistance. `odl::rules::StreamDamageTicker` adds up the damage of a
stream and deals it in ticks.

`odl::rules::summoning` gives what a [spell summons](#summoning) in either release, and
`odl::simulation::Simulation::summon` puts it round its caster. How long each stays and whom it
belongs to is [saved](../formats/engine-saves.md#what-became-of-a-segment).

`odl::simulation::Simulation` has the player character and the creatures cast, in
`engine/simulation/spells.cpp`: `cast` for an item of the player, `choose_a_spell` for a creature
that is ready to attack, and `work` for what a spell does where it arrives.
`odl::simulation::Casting` is a cast under way, which a hold, death and in the Collector's Edition a
stagger end, and which damage puts off in the Steam release. `odl::simulation::SpellFlights` has the
missiles, the beams, the streams and the clouds fly, by the rules of [their
effects](effect-drawing.md#what-the-code-here-does), and says whom each meets. The [window of the
spells](player-movement.md#the-windows) is a stand-in, as the others are.

Not as in the game:

- Time Warp (5) takes its cost and does nothing, because the time of the day stands still
  in play. Resurrection (91) does nothing, because nobody can be brought back.
- A Charge (142) that something stops is over at once.
- A creature whose pool does not pay for its spell for close quarters goes on to strike in the same tick,
  where the game's waits for the next.
- There is one player character, so a party-wide spell goes to that one and to the creatures on its
  side.
- The trap of a chest does not go off in play. Its missile is there, but no
  [screen of a trap](scene-logic.md#the-screen-of-a-lock-or-a-trap) yet at which a player could fail.
- A spell that is under way or in the air is not saved with the game, and ends when the player goes
  to another level.
