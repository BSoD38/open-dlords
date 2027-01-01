# Statuses, conditions, healing and death

Status effects, fire, bleeding, poison, healing, falling, drowning and dying, and how the difficulty changes
monsters. The spells that cause them are in [spells](spells.md), and their effect on an attack is in [combat](combat/README.md).

**Source:** the code of both versions; nothing was tried in the running games.

| Routine | 1.5C | Steam |
|---|---|---|
| Gives a status | `00451d60` | `004667c0` |
| Ends the statuses whose time is over | `00452210` | `00466e10` |
| Gives a condition | `0041dae0` | `00429c70` |
| Counts the conditions down | `00496db0` | `004ac850` |
| Holds a creature | `0041d8d0` | `00428d80` |
| Freezes; turns to stone | `0041a230`, `0042b900` | `00429870`, `00437640` |
| Sets on fire or makes bleed; its damage | `0041a580`, `0041a810` | `00427480`, `004299b0` |
| Poisons; its damage | `00425170`, `00497090` | `004252b0`, `004acb80` |
| Heals by an amount; cures | `00419f20`, `00419c70` | `0041f950`, `004271f0` |
| Heals by itself | `0043d920` | `00447db0` |
| Rests at a fire | `004e8bd0` | `00453c87` |
| Lands from a fall | `0048f860` | `004a6c20` |
| Breathes under water | `00496ac0` | `004ac530` |
| Brings a player back to life | `00419890` | `00426de0` |
| Sets up a spawned monster by its record and the difficulty | `00492b60` | `004a8340` |

A creature has two separate sets of these. A **status** is the work of a spell and mostly
good; it has a number from 1 to 31 and a time, and a creature has 16 at the most, a new one
taking the place of that with the least time left. A **condition** is a harmful status
effect; it has a number from 0 to 13 and a value, a time for most.

## The statuses

The times are those of the Steam release where it differs. Those of the Collector's Edition
are with [the spells](spells.md#statuses).

| Status | From | What it does | Steam |
|---|---|---|---|
| 1 | Rune Strike | Strike +2 | [One hit](#one-hit) |
| 2 | Nobody | Nothing | Sneaking, until the next attack |
| 3 | Berserk | Damage +100 %, dealt and taken | 60 seconds |
| 4 | Bloodlust | Damage +50 %, dealt and taken, unless 3 | [One hit](#one-hit), which heals the player that strikes it |
| 5 | Weaken | [Less damage](combat/README.md#an-attack) | |
| 6 | Nobody | Nothing | Divine Aura, 20 seconds |
| 7 | Rune Speed | Waits half as long after an attack, and a player casts in half the time | 15 seconds; waits 35 % less after an attack, and the player moves 35 % faster |
| 8 | Slow Monsters | Its waits and holds run at half speed, and its combos break off three times in four. It walks as fast as ever | 15 seconds, and it walks at half speed |
| 9 | Rune Armor | Armour +5 | Armour +15 % |
| 10 | Soften | Whoever strikes it strikes [at half](combat/README.md#an-attack) | Armour −25 % |
| 11 | Nobody | Nothing | [One hit](#one-hit), of Crystal |
| 12 | Rune Warrior | Strike, parry and armour +5, damage +35 %, waits a quarter less, resistances +30; no frost, and fire does no damage | Armour +5 %, and dodge +5 in place of the parry |
| 13 | A [fountain](event-instructions.md#pools-and-fires) | Immune to fire for 60 seconds, but for the fire that kills | |
| 14 | Breath of Air | Breath stays full | 120 seconds |
| 15 | Nobody | Nothing | Vengeance, 15 seconds; no frost, and fire does no damage |
| 16 | Sanctuary | Resists magic, fire, ice and petrification by 90 or more | 20 seconds |
| 17 | Shadowlord | Faint: [harder to hit](combat/README.md#an-attack) | Phantasm too, 3 seconds |
| 18 | Nobody | Unseen: harder still | |
| 19 | Hate | Other monsters turn on it, one time in two | Seduction too, 10 seconds |
| 20 | Mystic Vision | Read by the map and by what the player can reach; not followed | |
| 21, 22 | Freezing Touch, Burning Hands | Attacks freeze, or burn, and [take time off](#one-hit) the status | [One hit](#one-hit) |
| 23 | Coming back to life | Nothing hurts it, for 3 seconds | |
| 24, 25, 26 | The Wards | Resists fire, ice or petrification by 90 or more | 20 seconds |
| 27 | Rune Shield | Blocks as a shield does | |
| 28 | Spitting Shield | The same, and hurts who strikes it | 20 seconds |
| 29 | Anti-Magic Shield | The same against spells | 20 seconds |
| 30 | Levitation, Shadowlord | Falls less than half as fast | |
| 31 | Nobody | Nothing | Flash, 10 seconds: a cast takes 500 ms |

Being hurt ends none of them. Death ends them all, and so does Divine Cure. A status that a creature
has already is given its new time, a shorter one too. In the Steam release a cast and an attack end
2 and 18 (`00433a50`, `004389d0`), and the time of 2 is not counted down.

### One hit

A hit that does damage takes 2.5 seconds off status 21, and half the time of its burn off status 22:
3 seconds at the most, 2.5 in the Collector's Edition. In the Steam release 1 and 4 lose 2.5 seconds
as well, and 11 what 22 loses. There an attack under one of the five [never
misses](combat/steam.md#who-hits), and a roll goes in the place of [that of the
weapon](combat/steam.md#the-damage-of-an-attack), grown as that of the spell. The first that the creature
has counts:

| Status | Spell | Roll | Adds, if the weapon adds nothing |
|---|---|---|---|
| 22 | 40 | 1d9 + 9 | [Effect 5](combat/damage.md#what-a-hit-may-add), and a burn |
| 21 | 39 | 1d6 + 6 | Frost |
| 11 | 82 | 1d7 + 8 | Effect 4, and a burn that is resisted as magic |
| 1 | 29 | 1d6 + 7 | Effect 1 |
| 4 | 46 | 1d6 + 6 | Effect 9 |

Under 4 a player gets back 1 + 2 × q + random below q + 1 hit points, q being a fifth of the
damage (`004214e0`).

How 21 and 22 scale, with the notation of [the spells](spells.md#how-a-spell-scales): frost for scaled(5,
step 2, level 1) seconds, and in either release a burn that is scaled(10, step 10, level 2) tenths of a
second longer, 5 seconds at the most, and stronger by scaled(2, step 10, level 2). No missile has any of
this.

Two of the Steam release's own:

- **Divine Aura** has 15 points, and 15 more for each level of the skill above the spell's.
  Damage is taken from them first, before resistance and armour. The status ends with the last
  point.
- **Vengeance** gives a third of the damage, random below a sixth and 1 more back to whoever did
  it, after resistance and armour. What it gives back has no source, so nothing gives it back
  again.

**Spitting Shield** does 3 + random below 4 to one whose attack it blocks, 6 + random below 7 in the
Steam release, where it grows as a spell of level 5 does, and pushes it. The three shields work
while the guard is up. They stand for the shield that is worn, with a rating of 5 in the Steam
release, and do not wear.

## The conditions

| Condition | Value | Ends | What it does |
|---|---|---|---|
| 0 Asleep | Time | With the hold, or at once by damage | Held |
| 1 Afraid | Time | Counted down | [Strikes worse](combat/README.md#an-attack); a monster holds back, and runs away in Steam |
| 2 Silenced | Time | Counted down | [Casts nothing](spells.md#what-a-cast-takes) |
| 3 Paralysed | Time | With the hold | Held |
| 4 Blind | Time | A cure; in Steam also counted down | [Strikes worse](combat/README.md#an-attack), no parry |
| 5 Insane | Time | A cure | A monster turns on others one time in two. A player loses its target; nothing else was found for it |
| 6 Poisoned | Level, 1 to 16 | [Below](#poison) | Loses hit points |
| 7 Ill | Time | Counted down | Coughs, and can neither strike, shoot, throw nor cast. It walks |
| 8 Charmed | Time | Counted down, or at once by damage | A monster has no target and does not attack. Nothing was found for a player |
| 9 Diseased | Bits | A cure | Does not heal by itself, and less from anything else |
| 10 Cursed | Bits | A cure | Nothing, and nobody gives it |
| 11 Possessed | Who owns it, + 1 | With the creature; in Steam also counted down | It fights for the player that owns it |
| 12 Frozen | Time | With the hold, or by any fire | Held |
| 13 In vines | Time | With the hold, or by any fire | Held; armour +10 |

What a spell gives adds to the time that is there. A hit keeps the longer of the two. A new illness i
on top of one of j seconds makes it the longer of j and i + j / 4.

**A hold** stops the creature for the time, and takes a cast from it and its guard down. It
keeps two timers, one for acting and one for walking, and sets each to the longer of what is left and
the new time: the time of a sleep adds up and its hold does not. **When the timer for acting is over all
four end together**, whatever time they have left. Status 8 runs that timer at half speed and not the
other, so who is slow is held twice as long, but walks after the plain time. Illness raises the timer
for acting alone.

Every hold starts the pose of its kind anew. **A player gets up before the end** of a paralysis,
with action 145 once less than a second of the timer for walking is left, and of a stun, with action
152 at 1.4 seconds, unless a stagger has taken the pose from it (`00496db0`, Steam `004ac850`).

**Frost and vines stop the animations** of the body for as long as the condition is there. Death lets them
go on, though the frost stays (`0041d9e0`, `0041ba50`, Steam `00427eb0`).

**A player that is ill** holds action 69 over its body until the illness runs out, is cured or the
player dies, which lets go of it over 0.35 seconds (`00496db0`, `00419c70`, `0041ba50`). The sound
of a cough comes every 1 to 3 seconds, at random.

**Damage ends sleep and charm** at once and leaves half a second of the hold at the most, unless
the creature is paralysed, frozen or in vines as well (`0041ba50`, Steam `00427eb0`). Poison does
not wake.

**A creature that is afraid** decides what to do next one time in twenty for each frame, and holds back
or steps aside until then (`00429b80`, Steam `00426570`). In the Steam release a fear from a spell
makes it run for the time of that spell, and ends its hold (`00436b30`); one from a hit does not.

**Possession** in the Steam release (`00437400`) is for a creature that nobody owns: random below
100 has to be below 5 × (17 + the player's level − its own), less the resistance to petrification by
the contest of levels. It has a time of its own, condition 15 there. Such a creature takes creatures
for its targets and its attacks and missiles do nothing to players. What a player summons is owned
without an end.

**A hold on a player in the Steam release** lasts 8 seconds at the most, half as long for each one
before it, and there is none after three; the count is forgotten 20 seconds after the last. The
vines of spells and weapons and the stun of a weapon share one count, frost has its own (`0041ff80`,
`00429870`). Sleep and what else holds go without.

**Freezing** asks for the resistance to ice twice: it shortens the time, and random below 100
may not be above 150 less the resistance. It ends any fire or wound.

**Stone** is no condition but a state, like death. Random below 125 has to be below 100 less the
resistance to petrification, by [the contest of levels](combat/damage.md#area-damage). It holds the body
for an hour in the pose of a sleeper, action 157 (`0042b900`, Steam `00437640`), and does not end by
itself. A [pool](event-instructions.md#pools-and-fires) cures it, and coming back to life.

**Disease** leaves a quarter of any healing and random below half of it.

A cure takes a whole group, by its number: 1 blind, 2 insane, 3 poisoned, 4 ill, 5 ill and
diseased, 6 silenced, 7 afraid and charmed, 8 possessed, 9 cursed, 10 the four holds. None works
on the dead or on stone. Group 10 leaves the timers of the hold: spell 97 empties them itself, and
spell 85 takes its time off both and cures when one is empty.

## Fire and wounds

One slot for each creature holds what burns or bleeds: a time, a strength and a size. A
second fire keeps the larger of each.

- It does 1 + random below the strength, and then the strength is nine tenths of what it was,
  1 at the least. So a fire of strength S does about 5 × S in all, most of it in the first ten
  seconds.
- A fire does it every second and up to half a second more, a wound twice as often. The first comes
  after half of that second to three quarters of it.
- It ends early when its size is gone: the size grows for the first two thirds of the time and
  shrinks in the last, by a third of the time × itself a second. A fire ends too when it is too small to
  reach any vertex of the body.
- Fire is resisted as fire, and a wound as petrification. The resistance shortens the time
  and lessens the damage.
- A wound from a hit has half its damage h as the strength and lasts 250 × (h / 2 + 6) ms,
  5 seconds at the most. Its time is not resisted.
- Fire ends frost and vines at once and leaves a second of the hold at the most. A wound does not.
- Statuses 12 and, in the Steam release, 15 put flames without a strength in the slot: sprites 131 and
  119 at the feet, with 0.65 of the radius of the creature as the size (`00451d20`, Steam `00466770`).
- The [fire that kills](event-instructions.md#pools-and-fires) starts one of strength 32 for 8
  seconds that nothing resists, after 32 of damage at once.

## Poison

A poison has a level L, and a stronger one takes the place of a weaker. It costs **one hit point
at a time**, the first at once and then every T × (1 + R / 50), with R the resistance to
poison. T is a minute for L = 1 and three fifths of the one before for each level above:

| L | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 10 | 12 | 16 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Seconds | 60 | 36 | 21.6 | 13 | 7.8 | 4.7 | 2.8 | 1.7 | 0.6 | 0.2 | 0.03 |

The level that takes hold is at most x + 1, x being what the resistance leaves of the
poison's own, the worse of two draws unless it comes from a hit. A weaker one does not add to it, but
costs a point at once. Every 150 seconds, by a clock that all creatures share, it falls by one when
random below 100 × (L + 1) is below R. Whoever has no resistance keeps it until it is cured. It kills.

## Healing by itself

**In the Collector's Edition** a player gets one hit point every 10 − 0.05 × Vitality seconds,
0.05 at the least, in a fight as out of one. An item that heals every g seconds makes that t ×
g / (t + g). Nobody who is poisoned or diseased heals.

The clock behind it **runs on while nothing is missing**, and only the loading of a segment empties
it. After a minute of good health the first wound closes at once by up to a minute's worth.

**In the Steam release** it is (Vitality + level) / 10 a second, five times as fast in camp,
times what the gear adds: the sum of [its numbers](../formats/tables/item-table.md#regeneration). It stops
during a cast and for 5 seconds after an attack or a missile that meets somebody, even one that
misses, and after a cast begun at a foe, whether the player or its foe did it (`03412360`). It starts
anew then.

**No other damage stops it.** Drowning, burning, bleeding, falls, and the pools and fires of the events
take hit points through `00427eb0`, which leaves that time alone. A player of level 1 with a Vitality
of 20 has 60 hit points and heals about 8 of them in the 4 seconds between two losses of 7 to 12 to the
water, so it hardly drowns. Poison and disease do stop it, as in the Collector's
Edition.

In both releases it goes on where [an event has stopped
healing](event-instructions.md#the-text-and-the-end), and not for a player of stone.

There is no hunger in either release, and no mana in the Collector's Edition: its code
empties the number in every frame.

## Resting

**In the Collector's Edition** a player uses a fireplace, a campfire or a firestone with
every player within 4,096 of it. It sits down and the time runs 120 times as fast, for 24
hours of the clock (a minute), until the player ends it or somebody is struck. Everything
goes on at that pace: healing, poison, statuses and charges. There is no healing beside that.
In a network game an encounter comes one time in three each hour. The code means to refuse
the same fire for an hour, and forgets all fires when the rest ends.

**In the Steam release** the player sits for as long as it misses hit points or mana. Time
does not run faster; this is the camp that heals five times as fast. Moving or being struck
ends it.

## Falls

Neither release counts a fall below 4,096, into water or on a ladder. The height is from
the highest point.

- **Collector's Edition**: d = the height − 3,072, less 1,024 for The Acrobat and 512 a level of
  Athletics. From 512 on it costs d / 1,024 dice of d / 1,024 + 1 sides, and (the rest of d /
  1,024) / 512. A fall of 8,192 costs 5d6, one of 16,384 costs 13d14.
- **Steam**: a share of the hit points that the player has. R is 3,072, or 4,608 for The
  Acrobat, + 512 a level of Athletics, and d = the height − R. From 1,024 on it costs a tenth of
  them, m, and s + 1 to s more, s being half of d / (3 × R) × the rest. A fall of 4 × R costs
  between half and all.

Who is hurt by it is down for 1.5 seconds, 1.4 in the Steam release, as after a heavy hit.
Levitation takes the cost away (`00490760`), and so does being put elsewhere on the way down.

No cost was found for a creature that falls. A door that closes on somebody does 1d5 + 1 or
3d6 + 12 at most every half second.

## Under water

A player can hold its breath for Vitality + 10 points and 10 a level of Athletics, 60 at the most;
in the Steam release 10 × (the level + 1), with no most. Four go every 4 seconds with the head
under. At 0 the water does q + 1 to 2 × q every 4 seconds, q being a tenth of the most hit points.
Breath is full again at once above it. The head is 192 under the top of the player, and as much
lower as half its height times [the lean of its body](player-movement.md#in-water) over 256 (248 in
the Steam release). It leans only under water, so at the surface its head is out. Every four seconds
with breath left it [sends up bubbles](effects/launching.md#the-rest), so none come in the first
four.

## Death and coming back

At 0 hit points a player is dead; nothing lies between. Death ends the statuses, illness, charm and
the holds but for frost, and the spell on the weapon. It leaves the other conditions.

**The player brings a dead character back with a key**, [REVIVE](../formats/configuration.md)
(`004ad620`, Steam `004c7516`), where it lies. An item that revives gives a charge for it: in
the Collector's Edition one of kind 122, item 600 worn, or one of kind 716. Without one **an
attribute is lost for good**: a point of one drawn at random, Vitality twice as likely as the
others and Honor never, and rather from one that is high. A player who is of stone can come
back that way too. The spell and the items used on it take no attribute.

It has all its hit points then, no condition is left, it is held for a second and nothing
hurts it for three.

## The strength of a creature

Neither release makes monsters stronger with the player's level. What counts is the
difficulty's factor f, and in a random encounter [its
strength](random-encounters.md#how-many): f grows by a tenth of random below that + 1 for
each creature.

**In the Collector's Edition** f is [0.65, 1 or 1.75](../formats/configuration.md). It changes a
monster once, when it is spawned:

| What | Change | At 1.75 | At 0.65 |
|---|---|---|---|
| Hit points | + half of (f − 1), up to 32,500 | +37.5 % | None |
| Attack, parry, armour | + 10 × (f − 1) | +8 | −3, and −4 from a value of 4 to 7 |
| Wait after an attack | − half of (f − 1) | −37.5 % | +17.5 % |
| Experience | + a quarter of (f − 1) | +18.75 % | None |
| Speed | + a quarter of (f − 1) | +18.75 % | None |

Damage, resistances and level stay. Each of these is the value, half a point and the
change added up, with the fraction cut off (`005af0cc`). So attack, parry and armour below
0 rise by 1 at any difficulty, the normal one too.

Both games make their Direct3D device without the flag that keeps the precision of the
processor (behaviour flags `0x44`), so each step of this arithmetic is rounded to a 32-bit
float, on the thread that made the device, which is taken for the one that spawns the
monsters. That is where the 4 at 0.65 comes from: 0.65 as a float is a little under 0.65.

**In the Steam release** f is 0.65, 1.25, 2 or 3: the normal difficulty counts as 1.25. From
there up it is drawn anew at each use (`0047a790`), + 0.25 one time in ten and + 0.25 one time
in twenty: once for all that changes a monster when it is spawned (`004a8340`), once for an
attack and once for what armour takes off it. What a random encounter adds counts only when the
monster is spawned.

| What | Change |
|---|---|
| Hit points | × f, above 1 |
| Attack, parry, armour | + 10 × (f − 1) |
| Wait after an attack | / f |
| Experience, speed | As above; at 0.65 the speed is × 0.8 |
| **The damage that it does to a player** | × f above 1, for an attack, a missile and a spell |
| [Who hits whom](combat/steam.md#who-hits) | 5 × f percent for the monster and against the player |

On the easiest an attack does up to 1 less against a player below level 4, and a spell up
to a quarter and 1 less.

A monster whose record has the flag `0x100000` is spawned as the record says in both releases.
The last two rows of the Steam release go for it as for any other.

## Oddities of the original

- Collector's Edition: healing saves up while a player is well.
- Collector's Edition: blindness and insanity are given for some seconds and never end by
  themselves. The Steam release ends blindness.
- Collector's Edition: Slow does not slow a walk, and doubles sleep, frost and vines.
- Collector's Edition: Soften helps whom it is cast on. It halves the strike of the attacker of the
  softened creature (`00427eee`), and nothing else reads it.
- Both: a slowed sleeper walks before it wakes.
- Both: the sleeper who is ill sleeps for as long as the illness lasts, by the timer that both share.
- Both: a charmed creature counts as held for one that strikes it.
- Both: illness looks like a cough and stops every attack and every spell.
- Both: a wound is resisted as petrification.
- Both: nobody is ever cursed, and the kinds of disease are not told apart.
- Collector's Edition: easy leaves a monster its hit points, and hard adds 37.5 % and not 75.
- Steam: Divine Aura takes the milliseconds of a slowness, a fire or a frost for damage, so
  one of them uses it up.
- Steam: below one point a second the clock of the healing gives more than it should, and above
  that less, since what is over at each point is lost.
- Steam: a player heals on while it drowns, burns or bleeds.

## Open points

- What the screen shows of a player who is blind, ill or insane, and of Mystic Vision.
- Whether anybody but the player rests in the Steam release.
- What healers and shrines do, which was not read.

## Who sees and picks whom

What the choice of a target makes of the statuses (`004957e0`, `00494f20`, Steam `004ab0f0`,
`004aa800`):

- One that is unseen is never picked. In the Collector's Edition a target is given up when it becomes
  unseen or faint.
- One that is faint is noticed from 10,240 units less far, 5,120 less by a creature that looks for one of
  its own side.
- One that is hated is an enemy to other monsters one time in two.
- One that is insane looks for its target among the creatures one time in two, and one that is possessed
  always. Neither tells others of its target.

## What the code here does

[Holding the breath and drowning](#under-water), by the rules of each release
(`Simulation::breathe`, `PlayerCharacter::breathe`). A game of Steam shows the breath that is spent [on
the player frame](ui/player-frame.md#the-breath-meter-of-steam), as the game does, or in a plain line where the
settings ask for another part for the vitals. A game of the Collector's Edition shows none, as in
the game. In either, [the custom breath meter](ui/player-frame.md#the-custom-breath-meter) shows it to who asks
for it. Breath of Air keeps it full. Not as in the game: items 9998 and 9999, which lengthen it,
add nothing, and creatures do not drown. What a player has spent goes with it to another level and
is [saved](../formats/engine-saves.md#the-character-of-a-player).

[Healing by itself](#healing-by-itself), by the rules of each release
(`rules::CombatRules::natural_healing`, `Simulation::heal_the_player_naturally`). The fix
`damage_stops_healing` of [`settings.json`](../formats/configuration.md#what-the-code-here-does) has any
damage but poison stop it for 5 seconds in the Steam release, as an attack does. It is off unless the
player turns it on, and changes nothing in the Collector's Edition. Not as in the game: another level of
the same segment empties the clock too.

[What a fall costs a player](#falls), by the rules of each release (`rules::CombatRules::fall_damage`,
`PlayerCharacter::land_after`).

[The strength of a creature](#the-strength-of-a-creature), by the option `monster_difficulty`
of [`settings.json`](../formats/configuration.md#what-the-code-here-does):
`rules::CombatRules::strength_of_a_creature` gives f, and a creature is spawned with it once,
with what its [encounter](random-encounters.md#each-creature) adds, which a saved game keeps.
The arithmetic is in 32-bit floats and in the games' order.

[The statuses](#the-statuses), [the conditions](#the-conditions), [fire and
wounds](#fire-and-wounds) and [poison](#poison), as rules for either release (`rules::StatusRules`)
over the state of one creature (`data::StatusEffects`): giving and ending them, what a time does,
what they change in an attack, a missile, a wait and a walk, what [a hit may
add](combat/damage.md#what-a-hit-may-add), and what shows of them. `odl::simulation::Simulation` applies
them to the player character and to the creatures, in `engine/simulation/status_effects.cpp`:
attacks, missiles, [spells](spells.md#what-the-code-here-does), time and the cures among the
[items](inventory.md#what-the-code-here-does). What insanity, charm and hate change in [whom a
creature goes for](creature-behaviour.md#among-creatures) comes with them. They are
[saved](../formats/engine-saves.md#the-character-of-a-player). A player that changes level loses its
statuses in the Collector's Edition (`004922f0`) and keeps its conditions; the Steam release copies
both back (`0056c4e0`). Not as in the game:

- The clock of 150 seconds by which poison weakens is each creature's own.
- The timer for acting is that of the holds and of illness alone, and does not run together with the
  wait after an attack or a stagger.
- A creature with script 50 burns like any other. In the game its fires are not resisted.
- The Collector's Edition empties the statuses when it loads a saved game too. Here they are still there.
- The flames, the frost and the stone of a body do not show on it, and one that fades with a status is
  drawn as solid as ever. The effects and the emitters of a status show.
- A player does not rest and cannot be brought back.
