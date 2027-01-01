# Creature behaviour

This page is about what creatures do on their own before a fight begins. Monsters wander about, NPCs follow their
scripts, and some creatures lie dormant until [something wakes them](#waking). A creature that [notices](#noticing) the
player [goes after them](#going-after-somebody).

[Creature animation](creature-animation.md) describes how creatures move their bodies, and [monsters and
items](monsters-and-items.md) describes where they are placed.

**Source:** the code of the Collector's Edition (1.5C). The addresses on this page are from that code.

These parts of Steam were compared and are the same:

- the speeds;
- how far a creature wanders;
- the tests of a waypoint's flags (`004f2110`, `004b1d43`);
- the ranges and angles of noticing (`004ab0f0`);
- who can be spoken to (`004aa4a0`);
- the rules for a creature that has got up (`004ad3b0`).

Steam also has two exceptions for allies and unseen players, which were not studied. The rest was not compared.

## Which creatures are active

The main loop of the game goes through the creatures (`0049b520`). A player character is handled by a routine of its own
(`0049a4a0`). Any other creature is handled by a second routine (`00497f80`), which goes by the
[mode](#the-modes-of-a-creature) the creature is in:

- **Dormant**, state 13: a creature that hides, or one placed with
  [spawn flag](monsters-and-items.md#a-monster) `0x01`. It stands until something [wakes](#waking) it. More than half of
  the monsters that the levels place are dormant: 143 in each version, of which eight hide.
- State 17: the game skips the creature. Only a script puts an NPC in this state.
- Otherwise the creature is awake. That is 111 creatures of the Collector's Edition and 113 of Steam. 93 and 94 of them
  are NPCs with a script.

A creature with a speed of 0 in its record never moves. That is 19 of the creatures that are awake.

While a player talks with an NPC, the other creatures stand still: they do not notice anybody, move or attack. Only
their timers and statuses go on (`00497f80`, `00497230`; Steam `004acd20`).

The main loop counts it as a talk when the player's activity is `0x21` (10 in Steam) or the mode of the talk is not 0.
Two kinds of NPC carry on during a talk:

- an NPC that no player is [linked](npc-scripts.md#who-is-greeted) to;
- an NPC with `bflag` 1 set.

The scripts run all the same.

In the Collector's Edition a talk is also a page, and [less of a creature goes
on](ui/message-box.md#what-creatures-still-do-while-paused) behind a page. Of the two kinds of NPC above, only those with `bflag`
1 carry on there. When it is only the mode of the talk that makes it a talk, nobody carries on.

The overworld shows 92 monsters in each version. 23 of them are dormant. The other 69 are all NPCs with a script, and
seven of those have a speed of 0.

Only the player's own character makes the small movements of somebody who is waiting, such as looking around and
shifting the weight. These are actions 32 to 39 (`00490760`). No monster has them.

Ten monsters of one level are **statues**. A creature of body type 35 with the instance number 99 starts in action 81,
and one with 98 starts in action 83. It is in the pose at once (`0049c220`).

## The modes of a creature

The game stores the condition of a creature and its mode separately. The offsets here count from the start of the
creature (`0319fca0`, 1,224 bytes each). The first field of a creature points to its monster record.

**The condition** (i16 at `+0x388`) has these values:

- 0: the creature is well.
- 2: the creature is turned to stone. A hit that turns to stone rolls against the resistance to petrification, sets 2
  and holds the creature for an hour (`0042b900`).
- 3: the creature is dead. Its hit points are at 0 or less (`0041ba50`), or it is a monster placed dead (`0049c220`).

It is not known whether anything stores 1. A test for "under 3" therefore asks for a creature that is not dead, and a
test for 0 asks for one that is alive and well.

**The mode** (i16 at `+0x134`, with a second mode at `+0x136`) says what the creature is doing. Each of the two modes
has its own step (`+0x138`, `+0x13a`) and its own timer in milliseconds (`+0x13c`, `+0x140`).

| Mode | The creature |
|---|---|
| 0 | Is free. Its routine changes the mode to 1 in the frame in which the creature starts to walk |
| 1 | Goes about by itself: it wanders, follows its route or goes after somebody |
| −1 | Stays where it is |
| 5 | Has its shield up (`00424d70`) |
| 7 | Is dead |
| 8, 9 | Stays where it is, as described below |
| 12 | Is held, or was just struck (`0041d8d0`). When the timer has run out the creature is free again, or stays where it is if it has flag `0x20` |
| 13 | Is dormant |
| 16 | Is a player character with [the screen of a lock or a trap](scene-logic.md#the-screen-of-a-lock-or-a-trap) open (`0053c350`, called from `0053c3a0`). It plays action 57 and stays where it is |
| 17 | Is passed over |

The script instruction `setmode` takes the values −1, 0, 8, 9 and 17. It works only on a creature that is already in one
of those modes or in mode 1 (`004c8f70`, Steam `004e4280`).

**For 8 and 9** `setmode` does this:

- sets both modes;
- clears flag `0x20`;
- sets the steps and the timers to 0;
- starts action 0 if the mode changed.

The creature then stands where it is, because only mode 1 walks (`00497f80`). It turns the way its script's `facedir`
says.

Nothing tells mode 8 and mode 9 apart. The Collector's Edition fetches a number from the monster's record for each
(`004c8f30`, fields 0x84 and 0x86) and then drops it, and Steam does not fetch it at all. No script of either version
asks for mode 8 or 9: the scripts ask for 0, −1 and, twice, 17. What sets modes 8 and 9 apart from −1 is the flag. A
creature in mode 8 or 9 that was held is free afterwards.

## Waking

This table shows what wakes the 143 dormant creatures of the levels and the 23 of the overworld.

| Levels | Overworld | Wake by |
|---|---|---|
| 113 | 8 | An [event](scene-logic.md#events) |
| 6 | | Somebody who comes near. These creatures hide in the ground |
| 11 | 1 | Being spoken to. These are mimics, which look like chests until then |
| 3 | 14 | Their script, which waits for a flag of the world or for somebody to come near |
| 10 | | Not known. All have a script, and five have a script that goes by dialogue and items |

**An event** can name up to four creatures to wake (instruction 37, `004575d0`). Each of them that is dormant wakes at
once and gets a player character, picked at random, as its target.

The triggers of the game name 121 creatures. Suppose a group of players enters every area, operates every switch, opens
every chest and kills whatever comes: that wakes 114 of them. The other seven wait for a flag that only an NPC sets,
during a conversation.

**A creature that hides** is under the ground and cannot be seen. It comes out once a player character is within 4,096
world units of it, seen from above, or within 8,192 on the overworld. A creature with spawn flag `0x20` does not do this
and waits for an event instead.

To come out, a creature starts as deep as it is high plus 512 units, and rises by 768 units a second. It faces the
player, and goes after them once it is out, a second later at the earliest.

**A dormant NPC's script** runs as well. `setmode` does not wake the NPC, but action 78, getting up, does. When the
action has ended (`00449fb0`), the NPC is awake a tenth of a second later. It stays where it is if the last `setmode`
asked for −1. The code has two exceptions: a mimic (script 139) goes about at once, and the NPC of script 93 stays where
it is.

- Three NPCs of the levels lie or sit until a flag of their segment is set. Events set two of these flags, and an attack
  on the third character sets its own flag.
- On the overworld 13 walking trees stand rooted like any other tree (action 77). The eldest gets up once somebody is
  within 4,096 units. The other trees and one more NPC wait for flags that conversations set.
- A mimic lies in wait in the form of a chest. Its script does nothing until somebody [speaks to
  it](npc-scripts.md#who-can-be-spoken-to), and that is what using the chest does. The mimic then turns on the player
  and gets up.

A creature that is hurt wakes as well, and so does a creature that a spell makes an ally. How these two work is not
known.

## Noticing

A creature looks for a target again and again while it is awake, in mode 0 and out for a fight (`004957e0`). A monster
is always out for a fight. An NPC minds nobody until something **provokes** it: either its script (`attack`,
`findtarget(-2)`) or an attack on it. An attack does not provoke an NPC whose script lets [nobody strike
it](npc-scripts.md#who-is-told-of-an-attack).

- A creature notices anybody in front of it, up to 101 degrees to either side, within 49,152 world units and in a clear
  line. Distances are measured between the middles of the two.
- Behind it, a creature notices somebody within 4,096 units, also only in a clear line.
- A creature keeps the target it already has while that target is within 49,152 units, even out of sight.
- A creature with flag `0x8000` in its record **hunts**: it goes for the nearest player character, however far away and
  whether it has seen them or not. A number in its record can leave some players out. How that works is not known.

A line is clear when it meets no solid of the level, and doors count as solids (`0044e3a0`). It is enough for one of two
lines between the two creatures to be clear:

- from middle to middle;
- from near the top of one to near the top of the other, at 0.85 of their heights.

Props do not count. On the overworld only the ground is in the way, and only the line between the middles counts.

### Creatures fighting each other

A creature also goes for other creatures by the same rule:

- A creature goes for another creature that fights for a player.
- One time in two it goes for a creature with the [status](statuses.md#the-statuses) Hate (`004957e0`, Steam
  `004ab0f0`).

A creature takes the nearest of all possible targets. It leaves the target it has only for one that is nearer by more
than 256 units.

Characters with the scripts 46, 76, 78, 100 and 103 are spared, but not by a creature with script 104. A few creatures
never go for each other: body types 38 and 57, and monsters 600 and 695 (`00497710`, Steam `004ace10`).

A [charmed](statuses.md#the-conditions) creature goes for nobody. One time in two, an insane creature chooses its target
as if it were on the side of the player.

**Whom an attack hits** does not depend on the target. The attack hits the creature in reach, up to 50 degrees to either
side, that has the lowest sum of the distance and twice the angle (`00417e90`, Steam `0041dc40`).

- An attack spares creatures of the attacker's body type, and also the pairs of body types 38 and 57, and 20 and 31,
  unless they are hated.
- A [sweep](combat/moves.md) spares only the attacker's body type (`004181f0`, Steam `0041e000`).
- A missile hits whoever is in its way.

A creature that is struck keeps its target. If it has no target, it takes the attacker as its target (`0041ba50`, Steam
`00427eb0`). Only an attack by a player tells a script and provokes an NPC. The experience goes to the players who have
hurt the creature, whoever kills it.

### Summoned and possessed creatures

A creature that a player has [summoned](spells.md#summoning), or that a player possesses, never goes for a player. Its
targets are the monsters within 10,240 units and up to 146 degrees to either side, or within 4,096 behind it
(`00494f20`, Steam `004aa800`). It does not target:

- a creature that is on the same side;
- a bystander (flag `0x800000` of the record);
- an NPC that nobody has provoked.

In the Collector's Edition its attacks and missiles hurt a player who is in the way. In Steam they do not (`0042b0d0`,
`0042d9b0`). The player can hurt such a creature as well, but does not get it as the foe ahead (`00494910`, Steam
`004a9e60`).

An oddity of Steam: when there is no other foe about, such a creature keeps the target it has, even if that target has
just been possessed and is now on its own side.

Without a target, such a creature goes to its player, up to a distance of 1,536 units plus the radii of the two
(`00495e70`, Steam `004ab840`). From 6,144 units away it runs.

- A possessed creature does not follow.
- The Blessed Spirit, monster 736, takes no target and always follows.
- A creature that a monster has summoned is on no side. It is a monster like any other, for a time.

## Going after somebody

A creature goes to its target by the [same way](#finding-a-route) that it goes anywhere, and thinks again once a second.
If it has no way to a target that is more than 24,576 units off, it forgets the target. If the target is nearer, it
looks for a way again half a second later. An NPC that its script sends somewhere goes there first, unless it is
provoked.

**Pace.** A creature runs when its target is 4,096 units away or more. Within 1,536 units it walks, and it does not run
again for four seconds. A creature that no longer has anybody to go after goes back to walking by the same rule.

An NPC that its script has sent somewhere does not start to run because its target is far away, not even when it is
provoked and goes after the target. It runs only when its script says so (`00497f80`, Steam `004b1470`).

As a creature walks up to its target, it changes to its combat walk. The movement is then of kind 17, and for that kind
the game asks for state 63, the advance of a fight, animation 46 (`00497f80`, Steam `004b2f90`). A body type without
that animation walks normally.

A creature that never runs, by flag `0x08` of its record, changes to its combat walk only within 4,096 units of its
target, and 14 large body types within 8,192. When it is farther away, it walks normally.

A run is 1.75 times the walking speed in the creature's record, and 3 times for a borloth, body type 73.

**How near.** A creature stops where it could strike (`0053ae90`). Both of these have to hold:

- The distance seen from above is less than its radius, plus 0.75 of the target's radius, plus the reach of its weapon,
  minus 1,024. Each radius counts as 512 at least.
- The heights of the two are no farther apart than the reach of the weapon.

Steam subtracts 960, not 1,024 (`0056dd80`), so a creature there stops and attacks from 64 units farther away.

The reach is a field of the weapon. For a weapon that shoots or is thrown it is the range (`0053ad20`). [Which of its
weapons a creature holds](combat/missiles.md#which-weapon-a-creature-holds) is settled just before. The creature also
needs a clear line. An NPC that is not provoked stops within 2,560 units.

**Standing.** A creature that stands, for whatever reason, turns to its target. This includes creatures that stay where
they are: the ten statues of one level turn with whoever they were woken for. A creature that is out for a fight stands
in animation 9, the [stance of a fight](creature-animation.md#the-idle-animation).

## Holding back and stepping aside

**Holding back.** A creature that has started an attack does not close in on its target while it waits for the next
attack.

The routine that decides what a creature does clears the flag that makes the creature go to its target, `0x8000` of the
flags at `+0x10`. It sets the flag again when it picks going there (`00429dc0`, Steam `00435ac0`). That routine runs
only for a creature that is free to act. So the creature stands where its attack left it and turns with its target.

**A step.** Every half second of that wait, the game thinks of a step aside or back (`00429b80`, Steam `00426570`). It
does so for a creature whose target is alive, that is not already on a step and is not
[charmed](statuses.md#the-conditions).

The game takes a number n:

- n is 1;
- add 1 when the target is swinging or shooting;
- add 2 when the target has this very creature as its own target.

When a random number below n + 1 is 0, the creature takes no step, and if its target is then farther than 6,000 units
away, it closes in again. Otherwise it stops closing in (except for body type 9), and

- one time in four it steps back, if a random number below 100 is below the chance at 0x120 of [its
  record](../formats/tables/data-tables.md#what-a-creature-does-in-a-fight);
- the other three times in four it steps aside, if a random number below 100 is below the chance at 0x11F. It goes to
  either side one time in two.

A step goes 1,024 units. A step aside goes at a quarter of a turn to the line to the target. A step back goes straight
away from the target (`00493bf0`). The game drops a step whose way is blocked, or that ends where there is no floor.

The creature keeps facing its target as it steps. It moves at 1.25 times its walking speed when stepping aside and at
its walking speed when stepping back (`00497f80`). For the step to its heading − 256 it plays action 3, for the step to
+ 256 action 4, and for the step back action 5.

The step is over within 64 units of its end. After a step back the creature stands for half a second. When something
stops a step, the step is over, and the creature thinks of the next one half a second later. Raising its shield ends a
step as well.

A creature that [steps back](combat/damage.md#stagger) takes the same step back.

**On its way** a creature also takes steps, by a rule of the routine that moves it (`00497f80`). This happens when it
has between 384 and 1,280 units left to go, its target is alive and it is not already on a step. It takes the angle
between the line to its target and the way to its next point:

- up to 128 units of angle, it walks on;
- up to 384, it steps aside to that side;
- beyond that, it steps back.

It asks again half a second later.

A creature that is [afraid](statuses.md#the-conditions) gets to decide what it does only one time in twenty. The other
times it thinks of a step.

## Leaping

Some creatures have a chance to leap in their
[record](../formats/tables/data-tables.md#what-a-creature-does-in-a-fight): 20, 25 or 35 in the game's table. Such a
creature leaps at its target on its way there (`00497f80`, Steam `004b1470`). Every quarter of a second the game rolls a
random number below 100 against the chance, as long as all of this holds:

- it has a target, farther than 2,048 units and nearer than 6,000;
- it walks or runs, but is not in its combat walk, not stepping aside or back, and not [running off](#stealing);
- it has more than 32 units to go, and no script has sent it somewhere;
- it is not in the air, and has not just landed.

**In the air** the creature goes on towards where it was going, at 4 times its walking speed, and a borloth at 7 times.
Its height above the place where it left the ground after t seconds is 3,200 × t − K × t³ (`005419f0`, Steam
`00575b10`). K is 10,923 in the Collector's Edition and 8,192 in Steam. Over flat ground this gives:

- Collector's Edition: 0.54 seconds in the air, and 667 units at the top;
- Steam: 0.625 seconds, and 770 units.

So a leap covers some 2.2 times the distance that the creature walks in a second, or 2.5 times.

The creature plays action 6 as it leaves the ground and action 8 as it lands. It plays action 8 only when no attack of
its own keeps it busy, and it does not wait for anything after it lands. A leap also ends when the body bumps into a
creature or a prop, and the creature [falls](#falling) from there.

**Its attack.** In the air the creature chooses only attacks, never a spell. The first time that it is free to strike
and near enough, it starts [the move that its body type has for a leap](combat/moves.md).

The rise is 2,560 instead of 3,200 whenever the player does not hold the key that walks forward, because the routine of
a jump reads the keys of that player for a creature as well. The leap then lasts 0.48 seconds and reaches 477 units at
the top in the Collector's Edition.

Not settled: whether the two distances are seen from above, and what stops a creature from
taking a step in the air.

## Falling

A creature with no floor under it falls (`005419f0`, Steam `00575b10`). This happens to a creature that:

- a [hit](combat/damage.md#knockback) pushed over a ledge;
- bumped into something during a leap;
- can no longer fly;
- was [stored](monsters-and-items.md#setting-an-object-down) or spawned above the floor.

A creature that stands still or is dormant falls as well (`00497f80`, `00542dd0`).

After t seconds a creature has come down C × 4/3 × t³ units, and at least 4 units in each frame.

| While it falls | Collector's Edition | Steam |
|---|---|---|
| `C` | 12,288 | 8,192 in a level, 2,048 on the overworld |
| `C` while a hit still pushes it | 2,048 | 2,048 |
| `C` while [a hold](statuses.md#the-conditions) keeps it still | 12,288 | 4,096, and 2,048 in water |

With [status 30](statuses.md#the-statuses) `C` is 5,324.8. In water a creature sinks 500 units a second. Dead and
petrified creatures fall as well. A falling creature is set down on whatever is no more than 384 units above its feet,
which is half of what it steps over on foot.

A fall does no damage to a creature, however far it falls, and has no animation. The actions for falling and landing
belong to the [player](player-movement.md#jumps-and-falls).

## Flying

Three [flags](../formats/tables/data-tables.md#the-flags-of-a-creature) in a creature's record make it a flyer:

- `0x100`: the creature is in the air from the start.
- `0x20000`: the creature both walks and flies.
- `0x40000`: the creature keeps its height while it has a target. Every flyer of the game's table has this flag.

**Taking off and landing.** A creature with flag `0x20000` and a chance to fly rolls a random number below 100 against
that [chance](../formats/tables/data-tables.md#what-a-creature-does-in-a-fight) once every 15 seconds (`00497f80`, Steam
`004b1470`). It does so only in [mode](#the-modes-of-a-creature) 0 or 1, so not while it is dormant, and not while its
script has it stay (`0048ed70`).

- On the ground it takes off when the roll is below the chance.
- In the air it lands when the roll is above the chance and its feet are no more than its flying height plus 1,024 units
  above the ground.

The script instruction [`fly`](npc-scripts.md#the-npc-itself) switches between walking and flying at once.

**Height.** A flyer keeps the [flying height](../formats/tables/data-tables.md) of its record above the ground under it.

- Below that height it rises 2,048 units a second, whether it is on its way or not. It is never lower than half its
  flying height.
- Above that height it sinks 1,024 units a second, but only a kind with a speed of 0 does. Any other kind comes down
  only by moving: it goes in a straight line to the next point, and takes the height of that point when that is lower.

Its steps in flight are no higher than 64 units.

**Its actions.** In the air, a creature with flag `0x20000` plays action 88 when it moves and animation 152 when it does
not, also in a fight. It has [attacks for the air](combat/moves.md). A creature that only flies has its flight in its
walk animations.

A [hold](statuses.md#the-conditions), petrification and death bring a flyer down: it falls.

## Swimming

A creature with flag `0x800` in its record stays in the water. A creature with flag `0x2000` goes into the water and out
of it (`0048f570`, `005419f0`, Steam `004a99b0`, `00575b10`). A creature swims once 0.75 of its height is under water:

- At the surface it rises 1,500 units a second until 0.8 of its height is under water.
- Wholly under water it goes in a straight line to where it is going, up and down included. While it does not move, it
  sinks 500 units a second.
- The naga queen, body type 37, stays at the surface with her feet 256 units under it. The slimes, body types 29 and 50,
  stay with 4 units under it. The naga queen and the slimes rise 2,000 units a second.

## Staying with another creature

A creature can follow somebody (`00495e70`): the player character that it sides with, or another creature. The field
creature `+0x3c0` says whom it follows. One of two flags at `+0x10` says that the field counts:

- `0x2000000`: [its script](npc-scripts.md#instructions) has the creature follow somebody, by `pcally` with a kind of
  creature.
- `0x8000000`: the creature was summoned. The flag counts only when a player summoned it.

The creature follows while it has no target, its mode is not −1 and its script does not send it somewhere. Each time it
thinks about where to go, it picks a place on its own side of the one it follows, on the line between the two. The place
is 1,536 units plus the radii of the two away from the one it follows. If the straight way to that place is blocked, it
goes to where the other one stands.

**Pace.** From 6,144 units away the creature runs (`00497f80`). When it is nearer than that, it walks again, by the same
[rule as with a target](#going-after-somebody), and does not run for four seconds.

A creature that follows another by its script forgets that creature once it is gone. It then notices the player as if it
had just seen them. A summoned creature keeps its field.

## Stealing

Nine records of the monster table give the creature a chance to steal, [field
0x11D](../formats/tables/data-tables.md#what-a-creature-does-in-a-fight).

A thief tries to steal before it picks anything else to do (`00429dc0`, `0042ac30`; Steam `00435ac0`, `004369b0`),
unless it was [summoned](spells.md#summoning). It does so when it is free to strike and at the start of a combo, if all
of this holds:

- a random number below 100 is below its chance;
- its target is within 1,664 units;
- the search that an attack makes finds somebody within that reach.

The thief then plays action 166. Its hand is there after 0.75 seconds, or after 0.4 seconds for body type 22. The thief
then waits a second plus the delay in its record before it does anything else, which is half a second longer than after
an attack. If it is staggered, held or killed in between, the theft is dropped.

**What it gets** (`0042ad90`, Steam `00436b90`). The creature that the thief finds within 1,664 units has to be a player
character that is alive and well. The game takes c = 5 × (the thief's level + 10) − the player's level, 90 at the most.
The theft works when a random number below 100 is no more than c. Otherwise nothing happens.

The thief is after g = 10 × the player's level (at least 10), plus a random number below half of g. It gets no more than
the player has. The player reads text 5192, "%s STEALS GOLD", with the name of the thief.

The thief then carries a pile of gold in the last empty one of its ten slots. Like anything it carries, the pile [falls
when the thief dies](treasure.md#what-the-dead-leave). Which item the pile is depends on g, as in the table below. How
much gold is in it is rolled anew from the range of that item, so it is not the amount that was taken. If the thief has
no empty slot, the gold is gone.

| Gold up to | 10 | 25 | 50 | 75 | 100 | 150 | 300 | 400 | 500 | 1,000 | more |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Item | 81 | 110 | 227 | 724 | 725 | 727 | 726 | 728 | 729 | 720 | 731 |

Item 720 is a scroll, in both versions: the pile for 501 to 1,000 is item 730.

**Running off.** A thief with no empty slot runs off. A thief that got its pile runs off when a random number below 100
is below 75 − 2 × its level, with 20 as the lowest chance.

A thief that runs off has no target, picks nothing to do and runs for 60 seconds. Its first way goes 480 units straight
back from where it faces, and after that it wanders. A thief with NPC number 0 or 157 is taken out of the level, gold
and all, once no player is within 8,192 units of it (`004965c0`). The game shows this as a fade. An attack aimed at a
thief with NPC number 0 ends its flight before the attack is rolled (`00426d60`).

When the 60 seconds are over:

- In the Collector's Edition the thief may have a target again, but it still runs wherever it goes.
- In Steam it walks again, and a player picked at random becomes its target.

Not settled: how fast it fades (`0048f250`), and whether a missile or a spell ends its flight.

## Wandering

A creature that is awake, has no target and was not sent anywhere keeps picking places to go to (`00495e70`). It looks
once a second, and picks the next place when it is within 1024 world units of the last one. So it hardly ever stands.

The place is a [waypoint](../formats/level.md#waypoints-nvs-and-l2n) of its level
(`004d5dc0`):

1. The search starts from the nearest waypoint (`004d6a00`). Of the three nearest, judged by adding up the distances
   along the three axes, it takes the first that is in a clear line. If none is, it takes the nearest.
2. From there it follows links at random (`004d5c10`). It never goes to a waypoint that it has passed or could have
   taken before. It ends where no link is left, or once the way is longer than 18,432 world units.

The choice depends on the flags of the waypoints:

| Flag | Meaning |
|---|---|
| `0x01` | At a door that is shut. No wandering creature starts there or goes there |
| `0x02` | In lava. Only a creature that starts from such a waypoint uses it. The loader also sets the flag for a waypoint whose leaf of the `.bsp` is lava (`0050fba0`), which [no level has](../formats/level.md#leaf) |
| `0x04` | In water. The loader sets the flag; no file has it. A creature with flag `0x800` in its record uses only these waypoints, a creature with `0x2000` uses all waypoints, and any other creature uses none of these |
| `0x08` | Kept to on [the way somewhere](#finding-a-route). The loader removes it from a waypoint in water in level 2 of segment 47 (`0050fba0`) |
| `0x10`, `0x20` | A wandering creature does not pick such a waypoint, but uses it on the way somewhere. There `0x10` is kept to like `0x08`. The loader sets `0x20` wherever `0x10` is |

A waypoint also has a fourth number, which is 0 in every file. It would keep out creatures that are wider than the
number.

The overworld has no waypoints. A creature there picks a [place in the open](#on-the-overworld).

## Finding a route

A route follows the links between waypoints, by the shortest distance (`004d6b80`, `004d5690`). The flag rules are the
same as for wandering, except the last one, about `0x10` and `0x20`.

- The creature goes straight to the next waypoint. It goes on to the one after when it is within its own radius plus 512
  world units of it, and at least within 384.
- Where a door is shut on its way, the creature waits up to 5 seconds. It never opens a door. Doors move only by the
  events of the level, and the few events that any creature sets off are in places where no creature walks by itself.
- The creature goes around the [creatures and props](#collisions) that stand in between, and the game slides it along
  walls.

The creature leaves the links where it can (`004d6b80`). With a clear line to where it is going, it goes straight there.
It skips the first waypoint of its route when it can go straight to the second.

A waypoint with flag `0x08` or `0x10` is **kept to**. A creature whose route starts there goes there first. A creature
on its way there goes on until it has arrived, whatever it has a clear line to. Steam tests the two flags in the same
two places (`004f2830`).

In the files, 50 waypoints have flag `0x08`. 49 of them are in `NAGA_CHAMBER_FINAL26`, which is level 2 of segment 47.
There the loader removes the flag from every waypoint in water (Steam `005320a0`), and all 49 are in water. So only one
waypoint of the game is kept to because of this flag: id 30 of `KHADSCHAMBER34`, on the way between two others.

The routine that moves a creature goes by these rules (`00497f80`):

- A creature walks 28 world units a second for each unit of the
  [speed](../formats/tables/data-tables.md#monsters-d6monsdat) in its record. It runs 1.75 times as fast, and body type 73 three
  times as fast. It runs when its script says so or when it [goes after somebody](#going-after-somebody), and never when
  its record has flag `0x08`.
- It has arrived once it is within 32 world units. It stands still a quarter of a second later.
- It turns towards its way as it walks (`00493560`), by up to 1536 units of angle a second, where 1024 units are a full
  turn. The turning speed grows from nothing to that in the first second of a turn, and starts from nothing again when
  the creature turns the other way. While it faces 45 degrees or more away from its way, it turns without a step.
- Body types 36 and 51 turn by up to 512 units a second, 25 and 45 by up to 768, and 16 by up to 1024.
- The creature is set down on the floor as it goes, by the routine that [sets down any
  object](monsters-and-items.md#setting-an-object-down). That routine first raises it by 768 world units, so it steps
  onto whatever is no higher than that. The game draws it rising by 2048 world units a second.

## Collisions

For collisions a creature is an upright cylinder. Its radius is 0.7 times the radius in its
[record](../formats/tables/data-tables.md#monsters-d6monsdat), and its height is the height there. Two creatures collide where
their cylinders meet (`004681c0`). A creature with flag `0x20` in its record collides with nothing.

**Props** are solid in the levels and on the overworld (`00542dd0`, `004d1a50`). How a prop collides depends on its
kind:

- A kind with [flag `0x800`](../formats/tables/data-tables.md#props-d6propdat) is an upright cylinder of its radius, also
  taken times 0.7.
- Any other kind collides by the triangles of its model (`004684a0`), except for the meshes and models named `NOCOLL_`.

Steam [widens the trees of the overworld](terrain-drawing.md#a-prop) by their scale. Nothing collides with a kind with
flag `0x80000`, nor with a prop once it shows its [second model](prop-animation.md#the-second-model), as a broken crate
does.

A prop that reaches no more than a step of 768 units above the creature's feet does not stop the creature. So a creature
walks over a bridge and on the floors of a house, which are props on the overworld.

The game searches for a way around whatever stands in between (`004d53c0`). If there is none, the creature waits half a
second and looks again. A creature that has walked against the same thing for half a second gives up its goal
(`00496700`).

The game moves two overlapping cylinders apart at once, each away from the middle of the other (`004681c0`). This engine
does it differently: a creature that stands inside the cylinder of a prop, as a goblin of the overworld waits in a bush,
walks out of it whichever way it goes. A creature that overlaps another creature can only step away from it.

## Damage and death

A creature starts with the hit points that were rolled from its record in [the monster
table](../formats/tables/data-tables.md) (`00492b60`). A roll of 32,500 or more counts as 32,000 plus up to 499, which
makes the creature as good as unkillable. In this engine, a [door](player-movement.md#doors) and [the attacks of the
player](combat/engine.md) take hit points away.

A creature that is hurt [staggers](combat/damage.md#stagger), which is action 11 (`0041ba50`, `0041b760`). It stands
still for as long as it staggers, and an attack that it had on its way does not land. A few body types are knocked down
instead, which is action 76. The hit also [pushes](combat/damage.md#knockback) the creature, even a hit that kills it.

A creature without hit points dies, with action 12, and lets go of any animation it holds over its body. In the
Collector's Edition it is gone five seconds later. In Steam it is gone 15 seconds after [nothing is left on its
body](treasure.md#what-the-dead-leave). Nothing collides with a dead creature.

The script instruction `vulnerable` with an operand other than 0 makes an NPC lose no hit points (`004cd452`), which is
the opposite of what its name suggests. [An instruction of an event](event-instructions.md#making-a-creature-invulnerable) does the
same.

## On the overworld

A wandering creature on the overworld goes to a place that is 32 to 63 cells of 1024 world units away along both axes,
to either side (`00495e70`). The place is kept 8,192 units inside the 4 × 4 blocks that the game holds at a time. A
creature outside those blocks stays where it is (`004944b0`).

**Water** stops a creature (`00497f80`, `004644d0`). A creature whose way leads to where the middle of its body would be
under water waits two seconds in front of the water. A creature with flag `0x800` in its record waits like this where
the water ends, and a creature with flag `0x2000` goes through both.

No creature of the game's list wanders: every script sends its NPC somewhere or holds it in place.

- Of the 69 characters, 25 walk to and fro between places that their scripts give as positions. The farthest of these
  places is 228,000 world units from where the character is placed, which is 1.7 blocks.
- Four animals take a few steps.
- The others stay where they are.

None of the routes touches water. Five NPCs walk inside houses, up to 11,000 units above the ground.

## How NPCs move

An NPC has a [script](npc-scripts.md). The script starts when the NPC is made and goes on after each `delay`. It also
goes on when somebody [comes near or goes away](npc-scripts.md#who-is-greeted). These instructions affect where the NPC
goes:

- `setmode` sets the [mode](#the-modes-of-a-creature) (`004c8f70`). In mode 0 the NPC
  wanders like a monster. In modes −1, 8 and 9 it stays where it is.
- `destnav` and `setdest` send the NPC somewhere. It goes there and stays, whatever its mode is. Clearing the
  destination sets it free again.
- `facedir` makes the NPC turn that way while it stands, and −1 leaves its direction as it is.
- `run` makes the NPC run, and `playanim` makes it do an action.
- `attack`, `fightfoe` and `findtarget` give it a target. `passive` and `ignore` take the target away.

`destnav` names a level by its number in the segment, counted from 1. The value −1 means the overworld, where `setdest`
gives a position. Every script names the level that its NPC is in, and a waypoint that the level has, except for one
waypoint of one NPC.

The scripts of shopkeepers send them from one post to another: the script waits, asks `atdest`, draws a number and names
the next waypoint.

## What this engine does

- `odl::simulation::Paths` has the waypoints and the solids of a level. It finds the nearest waypoint, where a wandering
  creature goes and a route, and it tells whether one creature sees another. For the overworld it is made of two
  functions, one that gives the ground under a creature and one that says what is under water, and every route is a
  straight line.
- `odl::simulation::Obstacles` has what creatures collide with: each other, the props and the
  doors, each where it is at the moment.
- `odl::simulation::Walk` turns and moves a creature along a route, and [around what is in
  the way](#going-around-obstacles).
- `odl::simulation::NpcScript` runs an NPC's script. It knows the instructions above, the flags of the NPC, of the
  player and of the world, and the timers. It greets the player, hears them speak and [talks with
  them](npc-scripts.md#what-this-engine-does).
- `odl::simulation::SceneEvents` runs the [scene
  logic](scene-logic.md#what-this-engine-does) of a segment, whose events wake creatures.
- `odl::simulation::ActingCreature` puts these together:
  - It wakes, notices and goes after its target, takes its bow or its blade depending on how far away the target is,
    holds back and steps aside or back while it waits after an attack, and says which action starts when.
  - It does none of this while an NPC [talks with the player](#which-creatures-are-active), and the creature keeps the action it
    was in.
  - It [leaps](#leaping) by `odl::rules::Leap`, [stays with](#staying-with-another-creature) the player or the creature
    that its script names or a spell gave it, and [steals](#stealing) and runs off.
  - `odl::simulation::Simulation::rob` settles a theft by `odl::rules::theft`, takes the gold of the player character
    and gives the thief its pile. The thief carries the pile in `Actor::holds` for as long as it lives, and [leaves it
    with its treasure](treasure.md#what-the-dead-leave) when it dies.
- `ActingCreature` also makes a creature [fall](#falling), [fly](#flying) and [swim](#swimming), in the levels and on
  the overworld alike. `Walk::floats` moves a flying or swimming creature through the open space of a level, off its
  floors. The [search](#going-around-obstacles) and the waypoints work for it as they do on foot. The step of a body in the air,
  `odl::simulation::climbed`, is the same one that the [player](player-movement.md#jumps-and-falls) uses. A saved game
  records whether a creature that both walks and flies is in the air.
- `odl::simulation::Simulation` chooses the target of each creature among the player and the [other
  creatures](#creatures-fighting-each-other), in `engine/simulation/sides.cpp`. As long as no creature is on the side of the player,
  charmed, insane, hated or the target of another creature, the target is always the player.
- `odl::simulation::Actor` is such a creature together with the animations it plays. `odl::simulation::Simulation` has
  all the actors of a level or of the overworld, with the props, the doors and the scene logic.
- `odl::terrain::Land` has the ground and the water of the whole overworld. It reads each block when something on it is
  first asked for.
- `placed_creatures` tells which monsters are dormant, and with which action each starts,
  and `odl::terrain::placed_creatures_of` does so for the overworld.
- `odl::level::solid_triangles` gives the triangles of a prop that creatures collide with,
  and `surface_at` the highest surface among them at a point.

In the [game](../playing.md) the creatures of a level and of the overworld do all this. They do in the
[viewer](../viewer/levels.md) too, where the camera stands in for the one player character. On the overworld:

- All 69 characters act from the start, wherever the camera is. So each is where its script has brought it by the time
  the camera gets there. The original game moves only those in the blocks that it holds. With nine of them in view, all
  of it takes about 0.08 ms a frame.
- The floor under a creature is the ground, or the highest surface of a prop that is no more than a step of 768 units
  above its feet. While the props of its block are not loaded, a creature above the ground keeps its height, and goes
  through where the props will be.
- The [shade](terrain-drawing.md#the-light-on-a-prop) that lights a creature is interpolated between the points of the
  grid. The original game takes the shade of one corner of the creature's cell, so the light on a walking creature jumps
  from cell to cell.

Not as in the game:

- This engine finds the way around with a [search of its own](#going-around-obstacles), so it is not the game's to the step.
- The cylinder of a round prop ends at the top of its model when that is lower than its record says and the prop is
  taller than a creature. In the game some of these cylinders reach through the floors above them.
- In the game a creature stands on the highest thing anywhere under its body, and any triangle of a prop that is no
  steeper than 45 degrees lifts it (`004684d0`). In this engine a creature stands on what is under its middle, and steps
  over anything no higher than 768 units or half its radius. The half radius matters for the dragons, which climb out of
  their nests that way, and for one creature of a level.
- In this engine a creature goes straight to a place only if the floor also goes there. The game only asks for a clear
  line, and leaves the rest to its collisions.
- Some links between waypoints cut a corner or cross a gap where neither the `.bsp` nor a prop has a floor. There a
  creature keeps to the line between the two waypoints.
- In this engine water removes flag `0x08` from a waypoint of any level. The game does so in only one level, which is
  the only level that has the flag on a waypoint in water.
- A creature that has no way to where its script sends it stays where it is, and looks again every second.
- A creature forgets somebody it has no way to only if it does not notice them at that moment. The game would forget
  them and notice them again, over and over.
- A dead creature disappears at once after its five seconds. The game fades it out, and five body types disappear after
  a tenth of a second.
- A creature steps aside or back only while it waits after an attack. The steps that the game has it take on its way are
  left out: the way around is this engine's own, and such steps would go by its corners. A step is dropped when the
  straight line to its end cannot be walked.
- Creatures learn where a moving prop is ten times a second. They also check ten times a second whether anything is
  between them and the player character.
- A leap always rises at 3,200, whatever keys the player holds.
- A fall uses the `C` of the Collector's Edition in both versions, as the player's fall does, and also for a creature
  that is held. Status 30 does not slow it. A creature does nothing else while it falls.
- A creature that falls out of a level is put back where it left the floor. A creature that an attack pushes to where
  there is no floor at all, however deep, stops at the edge.
- A flyer that is lower than half its flying height rises to that height over time; it is not put there at once. A flyer
  that stands still sinks to its flying height, whatever its speed is.
- Each creature counts the 15 seconds between two rolls to take off or land by itself, starting when it is spawned. The
  game uses one clock for all of them.
- A swimmer that stops next to its target carries on up or down to the target's height, at its own speed.
- Water stops no creature that walks in a level.
- A thief steals only from the player character. Its pile holds what the item's range gives when [the dead are
  searched](treasure.md#what-the-dead-leave).
- A thief that runs off is gone at once when the player is far away, without a fade.
- A missile of the player that hits a running thief ends its flight, as an attack does. What the game does here is not
  known.
- A thief gets item 720 for 501 to 1,000 pieces of gold, as in the game.
- A thief has room for ten piles whatever it wears. In the game, what it wears takes up its ten slots too, and a thief
  with no empty slot runs off without the gold.
- A creature that follows another creature forgets it when that one is dead or gone. It follows only in mode 0. The game
  rules out mode −1, and what it does in the other modes is not known.

It does not do:

- Strike another monster by mistake. An attack or a sweep hits another creature only when one of the two is on the side
  of the player, insane or hated, or is the target of the other. A monster hit by another monster's missile does not
  turn on it.
- Wandering on the overworld, which nothing there needs. A creature that is free to wander stands.
- Using the switches of the overworld.
- Draw a creature that swims any differently from one that walks.

### Going around obstacles

Four times a second a creature looks 3072 units ahead. When something is in its way, it has a search made (A\*). The
search finds the shortest way over a grid of 49 × 49 cells of 256 units with the creature in the middle, and the
creature takes the first straight part of that way.

The search tries the way step by step, against the floor, the walls, the water, the props and the other creatures there.
If the way leads nowhere, it looks for another one. Ways to one side cost a little more, so two creatures that meet do
not step to the same side.

A search runs on a thread of its own, with its own copy of where the creatures are. The copies share the props. A search
takes 0.1 to 0.4 ms on average, and a few take up to 13 ms. The creature takes the way it finds a tenth of a second
after asking, however fast the thread was, so the same start always gives the same movement. Until then it carries on as
before.

Each step is also checked against the props and creatures at once, on the thread that moves them, because the step needs
the answer. That check and the walk itself take about 0.75 µs for a creature of a level and 2 µs for one of the
overworld. A creature that is stopped for half a second gives up, stands, and tries again after a second.
