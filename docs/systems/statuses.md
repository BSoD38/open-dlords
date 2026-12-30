# Statuses, conditions and what else hurts

What can be wrong or right with a creature for a time, how it burns, bleeds and is poisoned,
how it heals, what a fall and the water cost, how a member dies and comes back, and what the
difficulty does to a monster. The spells that give all this are in [spells.md](spells.md),
and what it changes in a blow is in [combat.md](combat.md). Everything here was read from the
code and nothing was tried in the running games.

| Routine | 1.5C | Steam |
|---|---|---|
| Gives a status | `00451d60` | `004667c0` |
| Ends the statuses whose time is over | `00452210` | `00466e10` |
| Gives a condition | `0041dae0` | `00429c70` |
| Counts the conditions down | `00496db0` | `004ac850` |
| Holds a creature | `0041d8d0` | `00428d80` |
| Freezes; turns to stone | `0041a230`, `0042b900` | `00429870`, `00437640` |
| Sets on fire or makes bleed; its harm | `0041a580`, `0041a810` | `00427480`, `004299b0` |
| Poisons; its harm | `00425170`, `00497090` | `004252b0`, `004acb80` |
| Heals by an amount; cures | `00419f20`, `00419c70` | `0041f950`, `004271f0` |
| Heals by itself | `0043d920` | `00447db0` |
| Rests at a fire | `004e8bd0` | `00453c87` |
| Lands from a fall | `0048f860` | `004a6c20` |
| Breathes under water | `00496ac0` | `004ac530` |
| Brings a member back to life | `00419890` | `00426de0` |
| Makes a monster by its record and the difficulty | `00492b60` | `004a8340` |

A creature has two separate sets of these. A **status** is the work of a spell and mostly
good; it has a number from 1 to 31 and a time, and a creature has 16 at the most, a new one
taking the place of that with the least time left. A **condition** is an ailment; it has a
number from 0 to 13 and a value, a time for most.

## The statuses

The times are those of the Steam release where it differs. Those of the Collector's Edition
are with [the spells](spells.md#statuses).

| Status | From | What it does | Steam |
|---|---|---|---|
| 1 | Rune Strike | Strike +2 | One blow |
| 2 | Nobody | Nothing | Sneaking, until the next attack |
| 3 | Berserk | Harm +100 %, dealt and taken | 60 seconds |
| 4 | Bloodlust | Harm +50 %, dealt and taken, unless 3 | One blow |
| 5 | Weaken | [Less harm](combat.md#a-blow) | |
| 6 | Nobody | Nothing | Divine Aura, 20 seconds |
| 7 | Rune Speed | Waits half as long after an attack or a spell | 15 seconds; the leader also moves 35 % faster |
| 8 | Slow Monsters | Its waits and holds run at half speed, and its rows of blows break off three times in four. It walks as fast as ever | 15 seconds, and it walks at half speed |
| 9 | Rune Armor | Armour +5 | |
| 10 | Soften | Strikes at half | |
| 11 | Nobody | Nothing | One blow, of Crystal |
| 12 | Rune Warrior | Strike, parry and armour +5, harm +35 %, waits a quarter less, resistances +30; no frost, and fire does no harm | |
| 13 | A [fountain](event-instructions.md#pools-and-fires) | Immune to fire for 60 seconds, but for the fire that kills | |
| 14 | Breath of Air | Breath stays full | 120 seconds |
| 15 | Nobody | Nothing | Vengeance, 15 seconds |
| 16 | Sanctuary | Resists magic, fire, ice and petrification by 90 or more | 20 seconds |
| 17 | Shadowlord | Faint: [harder to hit](combat.md#a-blow) | Phantasm too, 3 seconds |
| 18 | Nobody | Unseen: harder still | |
| 19 | Hate | Other monsters turn on it, one time in two | Seduction too, 10 seconds |
| 20 | Mystic Vision | Read by the map and by what the leader can reach; not followed | |
| 21, 22 | Freezing Touch, Burning Hands | Blows freeze, or burn | One blow |
| 23 | Coming back to life | Nothing hurts it, for 3 seconds | |
| 24, 25, 26 | The Wards | Resists fire, ice or petrification by 90 or more | 20 seconds |
| 27 | Rune Shield | Blocks as a shield does | |
| 28 | Spitting Shield | The same, and hurts who strikes it | 20 seconds |
| 29 | Anti-Magic Shield | The same against spells | 20 seconds |
| 30 | Levitation, Shadowlord | Falls less than half as fast | |
| 31 | Nobody | Nothing | Flash, 10 seconds: a cast takes 500 ms |

Being hurt ends none of them. Death ends them all, and so does Divine Cure.

Two of the Steam release's own:

- **Divine Aura** has 15 points, and 15 more for each level of the skill above the spell's. Harm
  is taken from them first, before resistance and armour.
- **Vengeance** gives a third of the harm, random below a sixth and 1 more back to whoever
  did it.

## The conditions

| Condition | Value | Ends | What it does |
|---|---|---|---|
| 0 Asleep | Time | With the hold, or half a second after harm | Held |
| 1 Afraid | Time | Counted down | Strike −2, half the parry; a monster attacks one time in twenty |
| 2 Silenced | Time | Counted down | [Casts nothing](spells.md#what-a-cast-takes) |
| 3 Paralysed | Time | With the hold | Held |
| 4 Blind | Time | A cure; in Steam also counted down | Strike −10, no parry |
| 5 Insane | Time | A cure | A monster turns on others one time in two. Nothing was found for a member |
| 6 Poisoned | Level, 1 to 16 | [Below](#poison) | Loses hit points |
| 7 Ill | Time | Counted down | Coughs, and can neither strike, shoot, throw nor cast |
| 8 Charmed | Time | Counted down, or half a second after harm | A monster fights for the party |
| 9 Diseased | Bits | A cure | Does not heal by itself, and by half from anything else |
| 10 Cursed | Bits | A cure | Nothing, and nobody gives it |
| 11 Possessed | Who owns it, + 1 | With the creature | What is summoned belongs to its caster |
| 12 Frozen | Time | With the hold, or by any fire | Held |
| 13 In vines | Time | With the hold, or by any fire | Held; armour +10 |

A new fear or sleep adds to the one that is there. **A hold** stops the creature for the
time and takes a cast from it. It is one timer for all four, which status 8 runs at half
speed, so who is slow is held twice as long.

**Freezing** asks for the resistance to ice twice: it shortens the time, and random below 100
has to be below 150 less the resistance.

**Stone** is no condition but a state, like death. Random below 125 has to be below 100 less
the resistance to petrification, by [the contest of levels](combat.md#harm-round-a-point).
It does not end by itself. A [pool](event-instructions.md#pools-and-fires) cures it, and
coming back to life.

A cure takes a whole group, by its number: 1 blind, 2 insane, 3 poisoned, 4 ill, 5 ill and
diseased, 6 silenced, 7 afraid and charmed, 8 possessed, 9 cursed, 10 the four holds. None works
on the dead or on stone.

## Fire and wounds

One slot for each creature holds what burns or bleeds: a time, a strength and a size. A
second fire keeps the larger of each.

- It does 1 + random below the strength, and then the strength is nine tenths of what it was,
  1 at the least. So a fire of strength S does about 5 × S in all, most of it in the first ten
  seconds.
- A fire does it every second and up to half a second more, a wound twice as often.
- Fire is resisted as fire, and a wound as petrification. The resistance shortens the time
  and lessens the harm.
- A wound from a blow has half its harm h as the strength and lasts
  250 × (h / 2 + 6) ms, 5 seconds at the most.
- Fire ends frost and vines.
- The [fire that kills](event-instructions.md#pools-and-fires) starts one of strength 32 for 8
  seconds that nothing resists, after 32 of harm at once.

## Poison

A poison has a level L, and a stronger one takes the place of a weaker. It costs **one hit point
at a time**, the first at once and then every T × (1 + R / 50), with R the resistance to
poison. T is a minute for L = 1 and three fifths of the one before for each level above:

| L | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 10 | 12 | 16 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Seconds | 60 | 36 | 21.6 | 13 | 7.8 | 4.7 | 2.8 | 1.7 | 0.6 | 0.2 | 0.03 |

The level that takes hold is at most x + 1, x being what the resistance leaves of the
poison's own. Every 150 seconds it falls by one when random below 100 × (L + 1) is below R.
Whoever has no resistance keeps it until it is cured. It kills.

## Healing by itself

**In the Collector's Edition** a member gets one hit point every 10 − 0.05 × Vitality
seconds, 0.05 at the least, in a fight as out of one. An item that heals every g seconds makes
that t × g / (t + g). Nobody who is poisoned or diseased heals.

The clock behind it **runs on while nothing is missing**, and is never emptied. After a
minute of good health the first wound closes at once by up to a minute's worth.

**In the Steam release** it is (Vitality + level) / 10 a second, five times as fast in camp,
times what the gear adds. It stops for 5 seconds after a blow given or taken and during a
cast, and starts anew then.

There is no hunger in either release, and no mana in the Collector's Edition: its code
empties the number in every frame.

## Resting

**In the Collector's Edition** a member uses a fireplace, a campfire or a firestone with
the whole party within 4,096 of it. It sits down and the time runs 120 times as fast, for 24
hours of the clock (a minute), until the player ends it or somebody is struck. Everything
goes on at that pace: healing, poison, statuses and charges. There is no healing beside that.
In a network game an encounter comes one time in three each hour. The code means to refuse
the same fire for an hour, and forgets all fires when the rest ends.

**In the Steam release** the leader sits for as long as it misses hit points or mana. Time
does not run faster; this is the camp that heals five times as fast. Moving or being struck
ends it.

## Falls

Neither release counts a fall below 4,096, into water or on a ladder. The height is from
the highest point.

- **Collector's Edition**: d = the height − 3,072, less 1,024 for The Acrobat and 512 a level of
  Athletics. From 512 on it costs d / 1,024 dice of d / 1,024 + 1 sides, and (the rest of d /
  1,024) / 512. A fall of 8,192 costs 5d6, one of 16,384 costs 13d14.
- **Steam**: a share of the hit points that the member has. R is 3,072, or 4,608 for The
  Acrobat, + 512 a level of Athletics, and d = the height − R. From 1,024 on it costs a tenth
  of them, m, and s + 1 to s more, s being half of d / (3 × R) × the rest. A fall of 4 × R costs
  between half and all.

No cost was found for a creature that falls. A door that closes on somebody does 1d5 + 1 or
3d6 + 12 at most every half second.

## Under water

A member can hold its breath for Vitality + 10 points and 10 a level of Athletics, 60 at the
most; in the Steam release 10 × (the level + 1), with no most. Four go every 4 seconds with the
head under. At 0 the water does q + 1 to 2 × q every 4 seconds, q being a tenth of the most hit
points. Breath is full again at once above it. The head is 192 under the top of the member, and
as much lower as half its height times its look over 256 (248 in the Steam release). Every four
seconds with breath left it [sends up bubbles](effect-launching.md#the-rest), so none come in the
first four.

## Death and coming back

At 0 hit points a member is dead; nothing lies between. Death ends the statuses, illness and
the holds, and leaves the other conditions.

**The player brings a member back with a key**, [REVIVE](../formats/configuration.md)
(`004ad620`, Steam `004c7516`), where it lies. An item that revives gives a charge for it: in
the Collector's Edition one of kind 122, item 600 worn, or one of kind 716. Without one **an
attribute is lost for good**: a point of one drawn at random, Vitality twice as likely as the
others and Honor never, and rather from one that is high. A member who is of stone can come
back that way too. The spell and the items used on it take no attribute.

It has all its hit points then, no condition is left, it is held for a second and nothing
hurts it for three.

## The strength of a creature

Neither release makes monsters stronger with the party's level. What counts is the
difficulty's factor f, and in a random encounter
[its strength](random-encounters.md#how-many): f grows by a tenth of random below
that + 1 for each creature.

**In the Collector's Edition** f is [0.65, 1 or 1.75](../formats/configuration.md). It changes a
monster once, when it is made:

| What | Change | At 1.75 | At 0.65 |
|---|---|---|---|
| Hit points | + half of (f − 1), up to 32,500 | +37.5 % | None |
| Attack, parry, armour | + 10 × (f − 1) | +8 | −3, and −4 from a value of 4 to 7 |
| Wait after an attack | − half of (f − 1) | −37.5 % | +17.5 % |
| Experience | + a quarter of (f − 1) | +18.75 % | None |
| Speed | + a quarter of (f − 1) | +18.75 % | None |

Harm, resistances and level stay. Each of these is the value, half a point and the change
added up, with the fraction cut off (`005af0cc`). So attack, parry and armour below 0 rise
by 1 at any difficulty, the normal one too.

Both games make their Direct3D device without the flag that keeps the precision of the
processor (behaviour flags `0x44`), so each step of this arithmetic is rounded to a 32-bit
float, on the thread that made the device, which is taken for the one that makes the
monsters. That is where the 4 at 0.65 comes from: 0.65 as a float is a little under 0.65.

**In the Steam release** f is 0.65, 1.25, 2 or 3: the normal difficulty counts as 1.25. From
there up it is drawn anew at each use (`0047a790`), + 0.25 one time in ten and + 0.25 one
time in twenty: once for all that changes a monster when it is made (`004a8340`), once for a
blow and once for what armour takes off it. What a random encounter adds counts only when
the monster is made.

| What | Change |
|---|---|
| Hit points | × f, above 1 |
| Attack, parry, armour | + 10 × (f − 1) |
| Wait after an attack | / f |
| Experience, speed | As above; at 0.65 the speed is × 0.8 |
| **The harm that it does to a member** | × f above 1, for a blow, a missile and a spell |
| [Who hits whom](combat.md#who-hits) | 5 × f percent for the monster and against the member |

On the easiest a blow does up to 1 less against a member below level 4, and a spell up to a
quarter and 1 less.

A monster whose record has the flag `0x100000` is made as the record says in both releases.
The last two rows of the Steam release go for it as for any other.

## Oddities of the original

- Collector's Edition: healing saves up while a member is well.
- Collector's Edition: blindness and insanity are given for some seconds and never end by
  themselves. The Steam release ends blindness.
- Collector's Edition: Slow does not slow a walk, and doubles sleep, frost and vines.
- Both: illness looks like a cough and stops every attack and every spell.
- Both: a wound is resisted as petrification.
- Both: nobody is ever cursed, and the kinds of disease are not told apart.
- Collector's Edition: easy leaves a monster its hit points, and hard adds 37.5 % and not 75.
- Steam: Divine Aura takes the milliseconds of a slowness, a fire or a frost for harm, so one
  of them uses it up.
- Steam: below one point a second the clock of the healing gives more than it should.

## Open points

- What the screen shows of a member who is blind, ill or insane, and of Mystic Vision.
- Which creature notices one that is faint or unseen, and from how far.
- Whether anybody but the leader rests in the Steam release.
- What healers and shrines do, which was not read.

## What the code here does

[Holding the breath and drowning](#under-water), by the rules of each release
(`Simulation::breathe`, `PartyMember::breathe`). The window with the hit points shows the breath
once some is spent. Not as in the game: Breath of Air does not keep it full, items 9998 and 9999,
which lengthen it, add nothing, and creatures do not drown. What a member has spent goes with it
to another level and is [saved](../formats/engine-saves.md#the-character-of-a-member).

[The strength of a creature](#the-strength-of-a-creature), by the option `monster_difficulty`
of [`settings.json`](../formats/configuration.md#what-the-code-here-does):
`rules::Fights::strength_of_a_creature` gives f, and a creature is made by it once, with
what its [encounter](random-encounters.md#each-creature) adds, which a saved game keeps. The
arithmetic is in 32-bit floats and in the games' order. Not as in the game: no spell does
harm yet, and the quality of [what a monster drops](treasure.md#what-the-code-here-does)
goes by the normal difficulty.

Nothing else yet.
