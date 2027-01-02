# Statuses, conditions, healing and death

This page covers status effects, fire, bleeding, poison, healing, falling, drowning and dying, and how the difficulty
changes monsters. [Spells](spells.md) describes the spells that cause these effects, and [combat](combat/README.md) how
they change an attack.

**Source:** the code of both versions. Nothing was tried in the running games.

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

A creature has two separate sets of status effects:

- A **status** comes from a spell and is mostly good. It has a number from 1 to 31 and a time. A creature has 16
  statuses at the most. A new status takes the place of the status with the least time left.
- A **condition** is a harmful status effect. It has a number from 0 to 13 and a value, which is a time for most
  conditions.

## The statuses

Where Steam differs, the table gives the times of Steam. The times of the Collector's Edition are with [the
spells](spells.md#statuses).

| Status | From | What it does | Steam |
|---|---|---|---|
| 1 | Rune Strike | Strike +2 | [One hit](#statuses-that-change-a-hit) |
| 2 | Nobody | Nothing | Sneaking, until the next attack |
| 3 | Berserk | Damage +100 %, dealt and taken | 60 seconds |
| 4 | Bloodlust | Damage +50 %, dealt and taken, unless status 3 is on | [One hit](#statuses-that-change-a-hit), which heals the player that hits with it |
| 5 | Weaken | [Less damage](combat/README.md#an-attack) | |
| 6 | Nobody | Nothing | Divine Aura, 20 seconds |
| 7 | Rune Speed | Waits half as long after an attack, and a player casts in half the time | 15 seconds; waits 35 % less after an attack, and the player moves 35 % faster |
| 8 | Slow Monsters | Its waits and holds run at half speed, and its combos break off three times in four. It walks as fast as ever | 15 seconds, and it walks at half speed |
| 9 | Rune Armor | Armour +5 | Armour +15 % |
| 10 | Soften | Whoever attacks the creature attacks [at half](combat/README.md#an-attack) | Armour −25 % |
| 11 | Nobody | Nothing | [One hit](#statuses-that-change-a-hit), of Crystal |
| 12 | Rune Warrior | Strike, parry and armour +5, damage +35 %, waits a quarter less, resistances +30; no frost, and fire does no damage | Armour +5 %, and dodge +5 in place of the parry |
| 13 | A [fountain](event-instructions.md#pools-and-fires) | Immune to fire for 60 seconds, but for the fire that kills | |
| 14 | Breath of Air | Breath stays full | 120 seconds |
| 15 | Nobody | Nothing | Vengeance, 15 seconds; no frost, and fire does no damage |
| 16 | Sanctuary | Resists magic, fire, ice and petrification by 90 or more | 20 seconds |
| 17 | Shadowlord | Faint: [harder to hit](combat/README.md#an-attack) | Phantasm too, 3 seconds |
| 18 | Nobody | Unseen: harder still | |
| 19 | Hate | Other monsters turn on it, one time in two | Seduction too, 10 seconds |
| 20 | Mystic Vision | The map and what the player can reach depend on it; how is not known | |
| 21, 22 | Freezing Touch, Burning Hands | Attacks freeze, or burn, and each one [takes time off](#statuses-that-change-a-hit) the status | [One hit](#statuses-that-change-a-hit) |
| 23 | Coming back to life | Nothing hurts it, for 3 seconds | |
| 24, 25, 26 | The Wards | Resists fire, ice or petrification by 90 or more | 20 seconds |
| 27 | Rune Shield | Blocks as a shield does | |
| 28 | Spitting Shield | The same, and hurts whoever hits it | 20 seconds |
| 29 | Anti-Magic Shield | The same against spells | 20 seconds |
| 30 | Levitation, Shadowlord | A [fall without a jump](player-movement.md#jumps-and-falls) is less than half as fast, and a third as fast in Steam | |
| 31 | Nobody | Nothing | Flash, 10 seconds: a cast takes 500 ms |

Being hurt ends none of the statuses. Death ends them all, and so does Divine Cure. When a creature gets a status that
it already has, the status takes the new time, even if that time is shorter. In Steam a cast, an attack or [the use of
an item](inventory.md#using-an-item) ends statuses 2 and 18 (`00433a50`, `004389d0`, `00435460`), and the time of status
2 is not counted down.

### Statuses that change a hit

A hit that does damage takes time off these statuses:

- Status 21 loses 2.5 seconds.
- Status 22 loses half the time of its burn, 3 seconds at the most, 2.5 in the Collector's Edition.
- In Steam, statuses 1 and 4 lose 2.5 seconds too, and status 11 loses as much as status 22.

In Steam, an attack under one of these five statuses [never misses](combat/steam.md#the-chance-to-hit). A roll of the status also
replaces [the roll of the weapon](combat/steam.md#the-damage-of-an-attack). This roll grows as the roll of the spell
does. Only the first status in this table that the creature has counts:

| Status | Spell | Roll | Adds, if the weapon adds nothing |
|---|---|---|---|
| 22 | 40 | 1d9 + 9 | [Effect 5](combat/damage.md#extra-effects-of-a-hit), and a burn |
| 21 | 39 | 1d6 + 6 | Frost |
| 11 | 82 | 1d7 + 8 | Effect 4, and a burn that is resisted as magic |
| 1 | 29 | 1d6 + 7 | Effect 1 |
| 4 | 46 | 1d6 + 6 | Effect 9 |

Under status 4, a player gets back 1 + 2 × q + random below q + 1 hit points, where q is a fifth of the damage
(`004214e0`).

Statuses 21 and 22 scale like this, with the notation of [the spells](spells.md#how-a-spell-scales):

- Status 21 freezes for scaled(5, step 2, level 1) seconds.
- The burn of status 22, in either version, is scaled(10, step 10, level 2) tenths of a second longer, 5 seconds at the
  most, and stronger by scaled(2, step 10, level 2).

No missile has any of this.

Two statuses exist only in Steam:

- **Divine Aura** has 15 points, and 15 more for each level of the skill above the level of the spell. Damage is taken
  from these points first, before resistance and armour. The status ends when the last point is gone.
- **Vengeance** gives part of the damage back to whoever did it: a third of the damage, plus random below a sixth of it,
  plus 1. This happens after resistance and armour. The damage that is given back has no source, so it is never given
  back again.

**Spitting Shield** does 3 + random below 4 damage to a creature whose attack it blocks, and pushes that creature. In
Steam it does 6 + random below 7, and this grows as a spell of level 5 does.

The three shields work while the guard is up. They take the place of the shield that is worn, with a rating of 5 in
Steam, and do not wear.

## The conditions

| Condition | Value | Ends | What it does |
|---|---|---|---|
| 0 Asleep | Time | With the hold, or at once by damage | Held |
| 1 Afraid | Time | Counted down | [Strikes worse](combat/README.md#an-attack); a monster holds back, and runs away in Steam |
| 2 Silenced | Time | Counted down | [Casts nothing](spells.md#what-a-cast-takes) |
| 3 Paralysed | Time | With the hold | Held |
| 4 Blind | Time | A cure; in Steam also counted down | [Strikes worse](combat/README.md#an-attack), no parry |
| 5 Insane | Time | A cure | A monster turns on others one time in two. A player loses its target; no other effect on a player is known |
| 6 Poisoned | Level, 1 to 16 | [Below](#poison) | Loses hit points |
| 7 Ill | Time | Counted down | Coughs, and can neither strike, shoot, throw nor cast. It walks |
| 8 Charmed | Time | Counted down, or at once by damage | A monster has no target and does not attack. No effect on a player is known |
| 9 Diseased | Bits | A cure | Does not heal by itself, and less from anything else |
| 10 Cursed | Bits | A cure | Does nothing, and nothing gives it |
| 11 Possessed | The number of its owner, + 1 | Lasts as long as the creature; in Steam also counted down | It fights for the player that owns it |
| 12 Frozen | Time | With the hold, or by any fire | Held |
| 13 In vines | Time | With the hold, or by any fire | Held; armour +10 |

When a spell gives a condition, its time is added to the time that is left. A hit keeps the longer of the two times. A
new illness of i seconds on top of an illness of j seconds makes the illness last for the longer of j and i + j / 4.

**A hold** (sleep, paralysis, frost or vines) stops the creature for its time, breaks off a cast and takes the guard
down. The game keeps two timers for holds, one for acting and one for walking. A new hold sets each timer to the longer
of the time that is left and the new time. So the time of a sleep adds up, but its hold does not.

**When the timer for acting is over, all four holds end together**, whatever time they have left. Status 8 runs the
timer for acting at half speed, but not the timer for walking. So a slowed creature is held twice as long, but walks
after the normal time. Illness raises only the timer for acting.

Every hold starts the pose of its kind again from the beginning. **A player gets up before the end** of two kinds of
hold, unless a stagger has taken the pose from the player (`00496db0`, Steam `004ac850`):

- from a paralysis with action 145, once less than a second of the timer for walking is left,
- from a stun with action 152, at 1.4 seconds.

**Frost and vines stop the animations** of the body for as long as the condition lasts. When the creature dies, the
animations go on again, although the frost stays (`0041d9e0`, `0041ba50`, Steam `00427eb0`).

**A player who is ill** plays action 69 on top of its other animation until the illness runs out, is cured or the player
dies. The game then lets go of the action over 0.35 seconds (`00496db0`, `00419c70`, `0041ba50`). The sound of a cough
comes every 1 to 3 seconds, at random.

**Damage ends sleep and charm** at once and leaves half a second of the hold at the most. The hold is not shortened if
the creature is paralysed, frozen or in vines as well (`0041ba50`, Steam `00427eb0`). Poison does not wake a creature.

**A creature that is afraid** has a chance of one in twenty in each frame to decide what to do next. Until then it holds
back or steps aside (`00429b80`, Steam `00426570`). In Steam, fear from a spell makes the creature run for the time of
the spell, and ends its hold (`00436b30`). Fear from a hit does not.

**Possession** in Steam (`00437400`) only works on a creature that nobody owns. Random below 100 has to be below
5 × (17 + the player's level − the creature's level), less the resistance to petrification by the contest of levels.
Possession has a time of its own, which is condition 15 in Steam. A possessed creature picks other creatures as its
targets, and its attacks and missiles do nothing to players. A creature that a player summons is owned with no end.

**A hold on a player in Steam** lasts 8 seconds at the most. It lasts half as long for each hold before it, and after
three holds there is no more. The count is forgotten 20 seconds after the last hold. The vines of spells and weapons and
the stun of a weapon share one count, and frost has its own (`0041ff80`, `00429870`). Sleep and the other holds have no
count.

**Freezing** checks the resistance to ice twice. The resistance shortens the time, and random below 100 may not be above
150 less the resistance. Freezing ends any fire or wound.

**Stone** is not a condition but a state, like death. Random below 125 has to be below 100 less the resistance to
petrification, by [the contest of levels](combat/damage.md#area-damage). Stone holds the body for an hour in the pose of
a sleeper, action 157 (`0042b900`, Steam `00437640`), and does not end by itself. A
[pool](event-instructions.md#pools-and-fires) cures it, and so does coming back to life.

**Disease** leaves a quarter of any healing, plus random below half of that quarter.

A cure removes a whole group of conditions. The groups have these numbers:

| Group | Cures |
|---|---|
| 1 | blind |
| 2 | insane |
| 3 | poisoned |
| 4 | ill |
| 5 | ill and diseased |
| 6 | silenced |
| 7 | afraid and charmed |
| 8 | possessed |
| 9 | cursed |
| 10 | the four holds |

No cure works on a dead creature or a creature of stone. Group 10 does not change the two timers of the hold. Spell 97
empties the timers itself. Spell 85 takes its time off both timers and cures when one of them is empty.

## Fire and wounds

Each creature has one slot for a fire or a wound. The slot holds a time, a strength and a size. When a second fire is
added, the slot keeps the larger of each.

- Each time the fire does damage, it does 1 + random below the strength. The strength then drops to nine tenths of what
  it was, 1 at the least. So a fire of strength S does about 5 × S in all, most of it in the first ten seconds.
- A fire does damage every second and up to half a second more. A wound does it twice as often. The first damage comes
  after half to three quarters of that time.
- A fire or wound ends early when its size is gone. The size grows for the first two thirds of the time. In the last
  third it shrinks, each second by a third of the time × the size. A fire also ends when it is too small to reach any
  vertex of the body.
- A creature resists fire with its resistance to fire, and a wound with its resistance to petrification. The resistance
  shortens the time and lessens the damage.
- A wound from a hit has a strength of h, which is half the damage of the hit. It lasts 250 × (h / 2 + 6) ms, 5 seconds
  at the most. The resistance does not shorten this time.
- Fire ends frost and vines at once and leaves a second of the hold at the most. A wound does not.
- Status 12 and, in Steam, status 15 put flames without a strength in the slot: sprites 131 and 119 at the feet, with a
  size of 0.65 of the radius of the creature (`00451d20`, Steam `00466770`).
- The [fire that kills](event-instructions.md#pools-and-fires) does 32 damage at once. Then it starts a fire of strength
  32 for 8 seconds that nothing resists.

## Poison

A poison has a level L. A stronger poison takes the place of a weaker one. Poison takes **one hit point at a time**. The
first goes at once, and then one every T × (1 + R / 50), where R is the resistance to poison. T is a minute for L = 1.
Each level above has three fifths of the T of the level below:

| L | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 10 | 12 | 16 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Seconds | 60 | 36 | 21.6 | 13 | 7.8 | 4.7 | 2.8 | 1.7 | 0.6 | 0.2 | 0.03 |

The level that takes hold is at most x + 1, where x is what the resistance leaves of the level of the poison. Unless the
poison comes from a hit, the game draws x twice and takes the smaller value. A weaker poison does not add to a stronger
one, but it takes a hit point at once.

Every 150 seconds, by a clock that all creatures share, the level falls by one if random below 100 × (L + 1) is below R.
A creature with no resistance stays poisoned until it is cured. Poison can kill.

## Healing by itself

**In the Collector's Edition** a player gets one hit point back every t = 10 − 0.05 × Vitality seconds, 0.05 at the
least, both in and out of a fight. An item that heals every g seconds changes that time to t × g / (t + g). A player who
is poisoned or diseased does not heal.

The healing clock **keeps running while no hit points are missing**, and only loading a segment empties it. So after a
minute of good health, the first wound closes at once by up to a minute's worth of healing.

**In Steam** a player heals (Vitality + level) / 10 hit points a second, five times as fast in camp. This is multiplied
by what the gear adds: the sum of [its numbers](../formats/tables/item-table.md#regeneration). Healing stops during a
cast. It also stops for 5 seconds after an attack or a missile that meets somebody, even if it misses, and after a cast
that was begun at an enemy. This is so whether the player or its enemy did it (`03412360`). The clock then starts again
from the beginning.

**No other damage stops the healing.** Drowning, burning, bleeding, falls, and the pools and fires of the events take
hit points through `00427eb0`, which does not touch the healing clock. For example, a player of level 1 with a Vitality
of 20 has 60 hit points. In the 4 seconds between two losses of 7 to 12 hit points to the water, the player heals about
8, so the player hardly drowns. Poison and disease do stop the healing, as in the Collector's Edition.

In both versions a player still heals by itself where [an event has stopped
healing](event-instructions.md#showing-a-text-and-ending-the-game). A player of stone does not.

Neither version has hunger. The Collector's Edition has no mana: its code sets the number to empty in every frame.

## Resting

**In the Collector's Edition** a player rests by using a fireplace, a campfire or a firestone. Every player within 4,096
of it rests too. The player sits down, and time runs 120 times as fast for 24 hours of the game clock (a minute). The
rest ends sooner if the player ends it, or if one of those who rest comes to fight: the rest empties [the timer that
`incombat` reads](npc-scripts.md#differences-between-the-versions) of each of them as it begins, and ends once any of
these timers runs (`004e8bd0`). So a strike that meets one of them ends it, whether it hurts or not, and other damage
does not.

Everything goes on at that faster pace: healing, poison, statuses and charges. Resting gives no other healing. In a
network game an encounter comes one time in three each hour. The code means to refuse the same fire for an hour, but it
forgets all fires when the rest ends.

**In Steam** the player sits for as long as it is missing hit points or mana. Time does not run faster. This is the camp
that heals five times as fast. Moving or being hit ends it.

## Falls

Neither version counts a fall of less than 4,096, a fall into water or a fall on a ladder. The height is measured from
the highest point of the fall.

- **Collector's Edition**: d = the height − 3,072, less 1,024 for The Acrobat and less 512 for each level of Athletics.
  From a d of 512 on, the fall costs d / 1,024 dice of d / 1,024 + 1 sides, plus (the rest of d / 1,024) / 512. A fall
  of 8,192 costs 5d6, and a fall of 16,384 costs 13d14.
- **Steam**: the fall costs a share of the hit points that the player has. R is 3,072, or 4,608 for The Acrobat, plus
  512 for each level of Athletics, and d = the height − R. From a d of 1,024 on, the fall costs a
  tenth of the hit points, and then between s + 1 and 2 × s more. s is half of d / (3 × R) × the rest of the hit points.
  A fall of 4 × R costs between half and all.

A player who is hurt by a fall is down for 1.5 seconds, 1.4 in Steam, as after a heavy hit. Levitation takes the cost
away (`00490760`). So does being put somewhere else on the way down.

It is not known whether a fall costs a creature anything. A door that closes on somebody does 1d5 + 1 or 3d6 + 12
damage, at most every half second.

## Under water

A player has a number of breath points:

- In the Collector's Edition, Vitality + 10, and 10 more for each level of Athletics, 60 at the most.
- In Steam, 10 × (the level + 1), with no upper limit.

While the head is under water, the player loses four points every 4 seconds. At 0 the water does q + 1 to 2 × q damage
every 4 seconds, where q is a tenth of the most hit points. Breath is full again at once when the head is above water.

The head is 192 below the top of the player. It is lower still by half the player's height times [the lean of the
body](player-movement.md#in-water) over 256 (248 in Steam). The body only leans under water, so at the surface the head
is out.

Every four seconds while it has breath left, the player [sends up bubbles](effects/launching.md#other-causes). So no bubbles
come in the first four seconds.

## Death and coming back

A player is dead at 0 hit points. There is no state in between. Death ends the statuses, illness, charm, the holds
except frost, and the spell on the weapon. The other conditions stay.

**The player brings a dead character back with a key**, [REVIVE](../formats/configuration.md) (`004ad620`, Steam
`004c7516`). The character comes back where it lies. An item that revives gives a charge for this. In the Collector's
Edition this is an item of kind 122, item 600 when worn, or an item of kind 716.

Without a charge, **an attribute is lost for good**. The game takes one point from an attribute that it draws at random.
Vitality is twice as likely as the others, Honor is never drawn, and a high attribute is more likely. A player of stone
can come back this way too. The spell and the items that are used on a dead player take no attribute.

The character then has all its hit points and no conditions. It is held for a second, and nothing hurts it for three
seconds.

## Difficulty and monster strength

Neither version makes monsters stronger as the player's level goes up. What counts is the factor f of the difficulty. In
a random encounter, [the strength of the encounter](random-encounters.md#how-many) counts too: for each creature, f
grows by a tenth of random below that strength + 1.

**In the Collector's Edition** f is [0.65, 1 or 1.75](../formats/configuration.md). f changes a monster once, when the
monster is spawned:

| What | Change | At 1.75 | At 0.65 |
|---|---|---|---|
| Hit points | + half of (f − 1), up to 32,500 | +37.5 % | None |
| Attack, parry, armour | + 10 × (f − 1) | +8 | −3, and −4 from a value of 4 to 7 |
| Wait after an attack | − half of (f − 1) | −37.5 % | +17.5 % |
| Experience | + a quarter of (f − 1) | +18.75 % | None |
| Speed | + a quarter of (f − 1) | +18.75 % | None |

Damage, resistances and level do not change. To get each new value, the game adds up the old value, half a point and the
change, and cuts off the fraction (`005af0cc`). So an attack, parry or armour value below 0 rises by 1 at any
difficulty, the normal difficulty too.

Both games make their Direct3D device without the flag that keeps the precision of the processor (behaviour flags
`0x44`). So on the thread that made the device, each step of this arithmetic is rounded to a 32-bit float. That thread
is assumed to be the one that spawns the monsters. This is where the 4 at 0.65 comes from: 0.65 as a float is a little
under 0.65.

**In Steam** f is 0.65, 1.25, 2 or 3. The normal difficulty counts as 1.25. From 1.25 up, f is drawn again at each use
(`0047a790`): + 0.25 one time in ten and + 0.25 one time in twenty. It is drawn:

- once for everything that changes a monster when it is spawned (`004a8340`),
- once for an attack,
- once for what armour takes off the attack.

What a random encounter adds counts only when the monster is spawned.

| What | Change |
|---|---|
| Hit points | × f, above 1 |
| Attack, parry, armour | + 10 × (f − 1) |
| Wait after an attack | / f |
| Experience, speed | As above; at 0.65 the speed is × 0.8 |
| **The damage that it does to a player** | × f above 1, for an attack, a missile and a spell |
| [Who hits whom](combat/steam.md#the-chance-to-hit) | 5 × f percent for the monster and against the player |

On the easiest difficulty, an attack against a player below level 4 does up to 1 less damage, and a spell does up to a
quarter and 1 less.

In both versions, a monster whose record has the flag `0x100000` is spawned as the record says. The last two rows of the
Steam table apply to it as to any other monster.

## Oddities of the original

- Collector's Edition: healing saves up while a player is in good health.
- Collector's Edition: blindness and insanity are given for some seconds and never end by
  themselves. The Steam version ends blindness.
- Collector's Edition: Slow does not slow a walk, and doubles sleep, frost and vines.
- Collector's Edition: Soften helps the creature that it is cast on. It halves the strike of whoever attacks the
  softened creature (`00427eee`), and nothing else reads it.
- Both: a slowed creature that sleeps can walk before it wakes.
- Both: a creature that is asleep and ill sleeps for as long as the illness lasts, because both use the same timer.
- Both: for an attacker, a charmed creature counts as held.
- Both: illness looks like a cough and stops every attack and every spell.
- Both: a wound is resisted as petrification.
- Both: nobody is ever cursed, and the kinds of disease are not told apart.
- Collector's Edition: easy leaves a monster its hit points, and hard adds 37.5 % and not 75.
- Steam: Divine Aura treats the milliseconds of a slowness, a fire or a frost as damage, so one of these uses the aura
  up.
- Steam: below one hit point a second the healing clock gives more than it should, and above one a second less. The
  reason is that the time left over at each point is lost.
- Steam: a player keeps healing while it drowns, burns or bleeds.

## Open points

- What the screen shows of a player who is blind, ill or insane, and of Mystic Vision.
- Whether anybody but the player rests in the Steam version.
- What healers and shrines do.

## How statuses change targeting

Some statuses and conditions change how a target is picked (`004957e0`, `00494f20`, Steam `004ab0f0`, `004aa800`):

- An unseen creature or player is never picked. In the Collector's Edition a creature also gives up its target when the
  target becomes unseen or faint.
- A faint creature or player is only noticed from closer: 10,240 units less, or 5,120 less for a creature that looks for
  somebody of its own side.
- A hated creature is an enemy to other monsters one time in two.
- An insane creature looks for its target among the creatures one time in two, and a possessed creature always does.
  Neither of them tells others about its target.

## What this engine does

**Breath and drowning.** [Holding the breath and drowning](#under-water) works by the rules of the version that the
player sets for [the group `survival`](rulesets.md) (`rules::CombatRules::max_breath`, `PlayerCharacter::breathe`).

- A Steam game shows the spent breath [on the player frame](ui/player-frame.md#the-breath-meter-of-steam), as the game
  does, or in a plain line where the settings ask for another part for the vitals.
- A Collector's Edition game shows none, as in the game.
- In either game, [the custom breath meter](ui/player-frame.md#the-custom-breath-meter) shows the breath to players who
  ask for it.
- Breath of Air keeps the breath full.
- The breath that a player has spent goes with the player to another level and is
  [saved](../formats/engine-saves.md#the-character-of-a-player).

Not as in the game: items 9998 and 9999, which lengthen the breath, add nothing, and creatures do not drown.

**Healing.** [Healing by itself](#healing-by-itself) works by the rules of the version that the player sets for [the
group `healing`](rulesets.md) (`rules::CombatRules::natural_healing`, `Simulation::regenerate_player`). Another
version's rules start with an empty healing clock. The fix `damage_stops_healing` of
[`settings.json`](../formats/configuration.md#what-this-engine-does) makes any damage except poison stop the healing
for 5 seconds under the rules of Steam, as an attack does. The fix is off unless the player turns it on, and changes
nothing under the rules of the Collector's Edition. Not as in the game: another level of the same segment empties the
healing clock too.

**Falls.** [What a fall costs a player](#falls) works by the rules of the version that the player sets for [the group
`survival`](rulesets.md) (`rules::CombatRules::fall_damage`, `PlayerCharacter::land_after`).

**Difficulty.** [The strength of a creature](#difficulty-and-monster-strength) follows the option `monster_difficulty` of
[`settings.json`](../formats/configuration.md#what-this-engine-does). `rules::CombatRules::roll_creature_strength`
gives f, and a creature is spawned with it once, together with what its [encounter](random-encounters.md#each-creature)
adds, which a saved game keeps. The arithmetic is in 32-bit floats and in the order of the games.

**Statuses, conditions, fire and poison.** [The statuses](#the-statuses), [the conditions](#the-conditions), [fire and
wounds](#fire-and-wounds) and [poison](#poison) are built as rules for either version (`rules::StatusRules`) over the
state of one creature (`data::StatusEffects`). The rules cover:

- giving and ending them,
- what passing time does,
- what they change in an attack, a missile, a wait and a walk,
- what [a hit may add](combat/damage.md#extra-effects-of-a-hit),
- what shows of them.

`odl::simulation::Simulation` applies them to the player character and to the creatures, in
`engine/simulation/status_effects.cpp`: for attacks, missiles, [spells](spells.md#what-this-engine-does), time and the
cures among the [items](inventory.md#what-this-engine-does). This includes what insanity, charm and hate change in
[whom a creature goes for](creature-behaviour.md#creatures-fighting-each-other). Statuses and conditions are
[saved](../formats/engine-saves.md#the-character-of-a-player).

A player who changes level loses the statuses in the Collector's Edition (`004922f0`) and keeps the conditions. Steam
copies both back (`0056c4e0`).

Not as in the game:

- Each creature has its own 150-second clock by which poison weakens.
- The timer for acting is only used by the holds and by illness. It does not run together with the wait after an attack
  or a stagger.
- A creature with script 50 burns like any other. In the game its fires are not resisted.
- The Collector's Edition also empties the statuses when it loads a saved game. Here the statuses are still there.
- The flames, the frost and the stone of a body do not show on it. A body that should fade with a status is drawn as
  solid as ever. The effects and the emitters of a status show.
- A player does not rest and cannot be brought back.
