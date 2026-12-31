# What a creature does by itself

What a creature of a level or of the overworld does, up to the first hit. A monster wanders
about, a character does what its script has it do, and both stand and walk by the actions of
[creature-animation.md](creature-animation.md). Some are dormant until [something wakes
them](#waking), and one that [notices](#noticing) a member of the party [goes after
them](#going-after-somebody). Where a monster is placed and what it is drawn as is in
[monsters-and-items.md](monsters-and-items.md).

Read from `dlords.exe` 1.5C; addresses are of that file. The Steam executable has the same
speeds, the same reach when it wanders and the same tests of a waypoint's flags (`004f2110`,
`004b1d43`), notices by the same ranges and angles (`004ab0f0`), and has the same rules for
who can be spoken to (`004aa4a0`) and for one that has got up (`004ad3b0`). It adds two
exceptions to whom a creature notices, about allies and about members that are unseen, which
were not followed. The rest of it was not compared.

## Who does anything

The main loop (`0049b520`) goes through the creatures. A member of the party gets a routine
of its own (`0049a4a0`), any other creature `00497f80`, by the
[mode](#the-modes-of-a-creature) it is in:

- **Dormant**, state 13: a creature placed with [spawn flag](monsters-and-items.md#a-monster)
  `0x01`, and one that hides. It stands until something [wakes](#waking) it. More than half
  of the monsters that the levels place are dormant: 143 in each release, of which eight
  hide.
- State 17: it is passed over. Only a script puts a character in it.
- Otherwise it is awake: 111 creatures of the Collector's Edition and 113 of the Steam
  release, 93 and 94 of them characters with a script.

A creature whose record has a speed of 0 stays where it is, 19 of those that are awake.

While a member talks with a character, `00497f80` counts a creature's timers and statuses
and does nothing more for it (`00497230`, Steam `004acd20`): it neither notices, nor moves,
nor strikes. The main loop takes it for a talk when the member's activity is `0x21` (10 in
the Steam release) or the mode of the talk is not 0. Two kinds of character go on: one that
no member is [linked](npc-scripts.md#who-is-greeted) to, and one with `bflag` 1 set. The
scripts run all the same. What a creature that is held shows was not read.

The overworld shows 92 monsters in each release. Of these 23 are dormant, and the other 69
are all characters with a script, seven of them with a speed of 0.

The small movements of somebody waiting, looking around and shifting the weight (actions 32
to 39), are those of the player's own character (`00490760`). No monster has them.

Ten monsters of one level are **statues**: a creature of body type 35 with the instance number 99
starts in action 81, and one with 98 in action 83, in the pose at once (`0049c220`).

## The modes of a creature

A creature keeps its condition and its mode apart. The offsets here count from the start of
the creature (`0319fca0`, 1,224 bytes each), whose first field points to its monster record.

**The condition** (i16 at `+0x388`) is 0 for a creature that is well, 2 for one turned to
stone and 3 for a dead one: one whose hit points are at 0 or less (`0041ba50`), or a monster
placed dead (`0049c220`). A hit that turns to stone rolls against the resistance to
petrification, sets 2 and holds the creature for an hour (`0042b900`). Nothing was found
that stores 1. The tests for "under 3" ask for a creature that is not dead, and those for 0
for one that is alive and well.

**The mode** (i16 at `+0x134`, and a second one at `+0x136`) says what the creature is
doing. Each of the two has a step of its own (`+0x138`, `+0x13a`) and a timer in
milliseconds (`+0x13c`, `+0x140`).

| Mode | The creature |
|---|---|
| 0 | Is free. Its routine makes that 1 in the frame where it gets to walk |
| 1 | Goes about by itself: it wanders, follows its route or goes after somebody |
| −1 | Stays where it is |
| 5 | Has its shield up (`00424d70`) |
| 7 | Is dead |
| 8, 9 | Stays where it is, as below |
| 12 | Is held, or was just struck (`0041d8d0`). When the timer has run out it is free again, or stays where it is if it has flag `0x20` |
| 13 | Is dormant |
| 16 | Is a party member with [the screen of a lock or a trap](scene-logic.md#the-screen-of-a-lock-or-a-trap) open (`0053c350`, called from `0053c3a0`) |
| 17 | Is passed over |

`setmode` of a script (`004c8f70`, Steam `004e4280`) takes −1, 0, 8, 9 and 17, and only for a
creature in one of those modes or in mode 1. **For 8 and 9** it sets both modes, clears flag
`0x20`, sets the steps and the timers to 0, and starts action 0 if the mode changed. The
creature then stands where it is, since only mode 1 walks (`00497f80`), and turns the way
its script's `facedir` says. Nothing tells 8 from 9: the Collector's Edition fetches a
number of the monster's record for each (`004c8f30`, fields 0x84 and 0x86) and drops it, and
the Steam release does not fetch it. No script of either release asks for one of the two: they
ask for 0, −1 and, twice, 17. What sets the two apart from −1 is the flag: a creature
in mode 8 or 9 that was held is free afterwards.

## Waking

What wakes the 143 dormant creatures of the levels and the 23 of the overworld:

| Levels | Overworld | Wake by |
|---|---|---|
| 113 | 8 | An [event](scene-logic.md#events) |
| 6 | | Somebody who comes near: they hide in the ground |
| 11 | 1 | Being spoken to: they are mimics, chests until then |
| 3 | 14 | Their script, which waits for a flag of the world or for somebody near |
| 10 | | Nothing that was found. All have a script, and five one that goes by dialogue and items |

**An event** wakes up to four creatures that it names (instruction 37, `004575d0`). Each that
is dormant is awake at once, with a member of the party picked at random for its target. The
triggers of the game name 121 creatures. A party that enters
every area, operates every switch, opens every chest and kills what comes wakes 114. The
other seven wait for a flag that only a character sets, in the course of a conversation.

**One that hides** is under the ground and unseen. It comes out once a member of the party is
within 4,096 world units of it, or 8,192 on the overworld, seen from above. Spawn flag `0x20`
leaves that out: such a one waits for an event. It rises by 768 units a second from as deep
as it is high and 512 more, faces the member and goes after them once it is out, a second
later at the earliest.

**Its script** runs while a character is dormant as well. `setmode` does not wake it, but
action 78, getting up, does: when it has ended (`00449fb0`) the character is awake a tenth of
a second later, and stays where it is if the last `setmode` asked for −1. The code has two
exceptions: a mimic (script 139) goes about at once, and the character of script 93 stays
where it is.

- Three characters of the levels lie or sit until a flag of their segment is set. Events set
  two of these flags, and an attack to the third character sets its own.
- On the overworld 13 walking trees stand rooted like any other tree (action 77). The eldest
  gets up once somebody is within 4,096 units. The others and one more character wait for
  flags that conversations set.
- A mimic lies in wait in the form of a chest. Its script does nothing until somebody
  [speaks to it](npc-scripts.md#who-can-be-spoken-to), which is what using the chest comes
  to. It then turns on them and gets up.

A creature that is hurt wakes as well, and so does one that a spell makes an ally. Neither
was followed.

## Noticing

A creature that is awake, in mode 0 and out for a fight looks for a target again and again
(`004957e0`). A monster always is. A character minds nobody until something **provokes**
it: its script (`attack`, `findtarget(-2)`), or an attack, unless its script lets [none
strike it](npc-scripts.md#who-is-told-of-an-attack).

- It notices whoever is in front of it, up to 101 degrees to either side, within 49,152 world
  units, in a clear line. Distances are between the middles of the two.
- Behind it, it notices somebody within 4,096 units, in a clear line too.
- One it has already it keeps, in sight or not, within 49,152 units.
- One with flag `0x8000` in its record **hunts**: it goes for the nearest member of the party
  however far away, seen or not. A number in its record can leave some members out, which was
  not followed.

A line is clear (`0044e3a0`) when it meets no solid of the level, doors among them, either
from middle to middle or from near the top of the one to near the top of the other, at 0.85
of their heights. Props do not count. On the overworld only the ground is in the way, and
only the line between the middles counts.

### Among creatures

By the same rule a creature goes for another one that fights for a member, and one time in two for
one with the [status](statuses.md#the-statuses) Hate (`004957e0`, Steam `004ab0f0`). It takes the
nearest of all, and leaves the target that it has only for one that is nearer by more than 256
units. Characters with the scripts 46, 76, 78, 100 and 103 are spared, but not by one with script
104. A few never go for each other (`00497710`, Steam `004ace10`): body types 38 and 57, and
monsters 600 and 695.

One that is [charmed](statuses.md#the-conditions) goes for nobody. One that is insane chooses one
time in two as if it were on the side of the party.

**Whom an attack hits** (`00417e90`, Steam `0041dc40`) does not depend on the target: it is the
one in reach, up to 50 degrees to either side, with the lowest sum of the distance and twice the
angle. Spared are those of the same body type, and of the pairs 38 and 57, and 20 and 31, unless
they are hated. A [sweep](combat.md#the-moves-of-each-body-type) spares the same body type alone
(`004181f0`, Steam `0041e000`), and a missile meets whoever is in its way.

One that is struck keeps its target, and takes the one who struck it when it has none
(`0041ba50`, Steam `00427eb0`). Only the attack of a member tells a script and provokes a
character. The experience goes to the members who have hurt the creature, whoever kills it.

### On the side of the party

A creature that a member has [summoned](spells.md#summoning), or possesses, never goes for a member.
Its targets (`00494f20`, Steam `004aa800`) are the monsters within 10,240 units and up to 146
degrees to either side, or within 4,096 behind it: none that is on the same side, no bystander (flag
`0x800000` of the record) and no character that nobody has provoked. In the Collector's Edition its
attacks and missiles hurt a member who is in the way, in the Steam release they do not (`0042b0d0`,
`0042d9b0`). The member can hurt it as well, but does not get it as the foe ahead (`00494910`, Steam
`004a9e60`).

An oddity of the Steam release: with no other foe about, it keeps the target that it has, even one that
has just been possessed and stands on its own side.

Without a target it goes to its member (`00495e70`, Steam `004ab840`), up to 1,536 units and the
radii of the two, and runs from 6,144. One that is possessed does not follow. The Blessed Spirit,
monster 736, takes no target and always follows. What a monster has summoned is on no side: it is a
monster like any other, for a time.

## Going after somebody

A creature with a target goes to it by the [same way](#the-way-there) that it goes anywhere,
and thinks again once a second. If it has no way to a target more than 24,576 units off, it
forgets them; if they are nearer, it looks for a way again half a second later. A character
that its script sends somewhere goes there first, unless it is provoked.

**Pace.** From 4,096 units away it runs. Within 1,536 it walks, and does not run again for four
seconds; one that has nobody to go after any more walks again by the same rule. A character that its
script has sent somewhere does not start to run because its target is far away, not even when it is
provoked and goes after them; it runs when its script says so alone (`00497f80`, Steam `004b1470`).
As a creature walks up to its target it changes to its combat walk: its movement is of kind 17, for
which the game asks for state 63, the advance of a fight, animation 46 (`00497f80`, Steam
`004b2f90`). A body type without that animation walks. One that never runs, by flag `0x08` of its
record, does so within 4,096 units, 14 large body types within 8,192, and walks when it is farther
away. A run is 1.75 times the walking speed of the creature's record, and 3 times for a borloth,
body type 73.

**How near.** It stops where it could strike (`0053ae90`): the distance seen from above is
less than its radius and 0.75 of the other's, each taken as 512 at least, and the reach of
its weapon, less 1,024; and the heights of the two are no farther apart than that reach. The
Steam release takes 960 off, not 1,024 (`0056dd80`), so a creature stops and attacks from 64
units farther there. The
reach is a field of the weapon, for one that shoots or is thrown the range (`0053ad20`), and
[which of its weapons a creature holds](combat.md#which-weapon-a-creature-holds) is settled
just before. It
also has to have a clear line. A character that is not provoked stops within 2,560 units.

**Standing**, whatever it stands for, it turns to its target. One that stays where it is does
so too: the ten statues of one level turn with whoever they were woken for. A creature that
is out for a fight stands in animation 9, the [stance of a
fight](creature-animation.md#the-idle-animation).

## Steps aside and back

**Holding back.** A creature that has started an attack does not close in on its target while
it waits for the next. The routine that decides what it does (`00429dc0`, Steam `00435ac0`)
clears the flag that has it go to its target, `0x8000` of the flags at `+0x10`, and sets it
again when it picks going there, and that routine runs only for a creature that is free to act.
So the creature stands where its attack left it and turns with its target.

**A step.** Every half second of that wait the game thinks of a step (`00429b80`, Steam
`00426570`), for a creature whose target is alive, that is on no step and is not
[charmed](statuses.md#the-conditions). n is 1,
1 more when its target is swinging or shooting, and 2 more when that target has this very
creature for its own. When random below n + 1 is 0 it takes no step, and if its target is then
farther than 6,000 units away it closes in again. Else it stops closing in, but for body type 9, and

- one time in four it steps back, when random below 100 is below the chance at 0x120 of [its
  record](../formats/data-tables.md#what-a-creature-does-in-a-fight);
- the other three it steps aside, when random below 100 is below the chance at 0x11F, to
  either side one time in two.

A step goes 1,024 units: aside, at a quarter of a turn to the line to its target, and back,
straight away from the target (`00493bf0`). The game drops a step whose way is blocked or that
ends where there is no floor. The creature keeps facing its target as it goes, at 1.25 times its
walking speed aside and at its walking speed back. It plays action 3 for the step to its heading
− 256, action 4 for + 256 and action 5 back (`00497f80`). The step is over within 64 units of
its end, and after one back the creature stands for half a second. A step that something stops
is over, and the creature thinks of the next half a second later. Raising its shield ends a
step as well.

A creature that [steps back](combat.md#stagger) takes the same step back.

**On its way** a creature steps by a rule of the routine that moves it (`00497f80`): with
between 384 and 1,280 units left to go, a target that is alive and no step, it takes the angle
from the line to its target to the way to its next point. Up to 128 units of angle it walks on,
up to 384 it steps aside to that side, and beyond that it steps back, and it asks again half a
second later.

A creature that is [afraid](statuses.md#the-conditions) gets to decide what it does one time
in twenty alone, and thinks of a step the other times.

## Leaping

A creature whose [record](../formats/data-tables.md#what-a-creature-does-in-a-fight) has a
chance to leap, 20, 25 or 35 in the game's table, leaps at its target on its way there
(`00497f80`, Steam `004b1470`). Every quarter of a second it rolls random below 100 against that
chance, while all of this holds:

- it has a target, farther than 2,048 units and nearer than 6,000;
- it walks or runs, and is not in its combat walk, and does not step aside or back, or [run
  off](#stealing);
- it has more than 32 units to go, and no script has sent it somewhere;
- it is not in the air, and has not just landed.

**In the air** it goes on towards where it was going, at 4 times its walking speed, and a
borloth at 7 times. Its height over where it left the ground is 3,200 × t − K × t³ after t
seconds (`005419f0`, Steam `00575b10`), with K = 10,923 in the Collector's Edition and 8,192 in
the Steam release: over flat ground 0.54 seconds and 667 units at the top, or 0.625 seconds and
770 units. So a leap covers some 2.2 times the distance that the creature walks in a second, or
2.5 times. It plays action 6 as it leaves and action 8 as it lands, the second only when no
attack of its own keeps it busy, and it waits for nothing after it lands. A leap ends as well
when the body bumps into a creature or a prop, and the creature [falls](#falling) from there.

**Its attack.** In the air it picks nothing but an attack: the first time that it is free to
strike and near enough, it starts [the move that its body type has for a
leap](combat.md#the-moves-of-each-body-type), and it casts no spell.

The rise is 2,560 and not 3,200 whenever the player who leads does not hold the key that walks
forward: the routine of a jump reads the keys of that player for a creature as well. The leap
then lasts 0.48 seconds and tops at 477 units in the Collector's Edition.

Not settled: whether the two distances are seen from above, and what stops a creature from
taking a step in the air.

## Falling

A creature with no floor under it falls (`005419f0`, Steam `00575b10`): one that a
[hit](combat.md#the-push) pushed over a ledge, that bumped into something in a leap, that can no
longer fly, or that was [stored](monsters-and-items.md#setting-an-object-down) or spawned over
the floor. One that stands still or is dormant falls as well (`00497f80`, `00542dd0`). After t
seconds it has come down C × 4/3 × t³ units, and at least 4 units in each frame:

| While it falls | Collector's Edition | Steam |
|---|---|---|
| `C` | 12,288 | 8,192 in a level, 2,048 on the overworld |
| `C` while a hit still pushes it | 2,048 | 2,048 |
| `C` while [a hold](statuses.md#the-conditions) keeps it still | 12,288 | 4,096, and 2,048 in water |

With [status 30](statuses.md#the-statuses) `C` is 5,324.8. In water a creature sinks 500 units a
second. The dead and the petrified fall as well. In the air it is set down on whatever is no more
than 384 units over its feet, half of what it steps over on foot.

A fall damages no creature, however deep it is, and has no animation: the actions of a fall and of
a landing are the [member's](party-movement.md#jumps-and-falls).

## Flying

Three [flags](../formats/data-tables.md#the-flags-of-a-creature) of its record make a flyer. With
`0x100` it is in the air from the start. With `0x20000` it both walks and flies. `0x40000` has it keep
its height while it has a target, and every flyer of the game's table has that one.

**Taking off and landing** (`00497f80`, Steam `004b1470`). Once every 15 seconds a creature with
`0x20000` and a chance to fly rolls random below 100 against that
[chance](../formats/data-tables.md#what-a-creature-does-in-a-fight), in
[mode](#the-modes-of-a-creature) 0 or 1 alone: not a dormant one, nor one whose script has it stay
(`0048ed70`). On the ground it takes off when the roll is below the chance. In the air it lands when
the roll is above it and its feet are no more than its flying height and 1,024 units over the
ground. The script instruction [`fly`](npc-scripts.md#the-npc-itself) switches between the two at
once.

**Height.** A flyer keeps the [flying height](../formats/data-tables.md) of its record over the ground
under it. Below that it rises 2,048 units a second, whether it is on its way or not, and it is never
lower than half of it. Above that it sinks 1,024 a second, but only a kind with a speed of 0 does.
Any other comes down by its way alone: it goes in a straight line to the next point, and takes the
height of that point when it is the lower one. Its steps in flight are no higher than 64 units.

**Its actions.** A creature with `0x20000` plays action 88 in the air when it moves and animation
152 when it does not, also in a fight, and has [attacks for the
air](combat.md#the-moves-of-each-body-type). One that only flies has its flight in the animations of
its walk.

[A hold](statuses.md#the-conditions) brings a flyer down, and so do petrification and death: it falls.

## Swimming

A creature with flag `0x800` in its record stays in the water, and one with `0x2000` goes into it and
out of it (`0048f570`, `005419f0`, Steam `004a99b0`, `00575b10`). It swims once 0.75 of its height is
under water:

- At the surface it rises 1,500 units a second until 0.8 of its height is under.
- Wholly under water it goes in a straight line to where it is going, up and down as well. It sinks
  500 units a second while it does not move.
- The naga queen, body type 37, stays at the surface with her feet 256 units under it, and the slimes,
  body types 29 and 50, with 4 units. They rise 2,000 units a second.

## Staying with another creature

A creature can follow somebody (`00495e70`): the member of the party that it sides with, or
another creature. It has a field for whom, creature `+0x3c0`, and one of two flags at `+0x10`
says that the field counts: `0x2000000` for one that [its
script](npc-scripts.md#instructions) has follow somebody, by `pcally` with a kind of creature,
and `0x8000000` for one that was summoned, which counts only when a member summoned it.

It follows while it has no target, its mode is not −1 and its script does not send it
somewhere. Each time that it thinks about where to go, it goes to a place on its own side of
the one it follows: 1,536 units and the radii of the two away from them, on the line between
the two. Where the straight way there is blocked it goes to where the other stands.

**Pace** (`00497f80`). From 6,144 units away it runs. Nearer than that it walks again, as one
without a target does by the [rule of a target](#going-after-somebody), and does not run for
four seconds.

A creature that a script has follow another forgets it once that one is gone, and then notices
the party as if it had seen a member. A summoned one keeps its field.

## Stealing

Nine records of the monster table have a chance to steal, [field
0x11D](../formats/data-tables.md#what-a-creature-does-in-a-fight). A thief tries before it
picks anything else (`00429dc0`, `0042ac30`; Steam `00435ac0`, `004369b0`), unless it was
[summoned](spells.md#summoning), when it is free to strike and at the start of a combo:
random below 100 is below its chance, its target is within 1,664 units, and the search of an
attack finds somebody within that reach. It then plays action 166, and its hand is there
after 0.75 seconds, after 0.4 for body type 22. It waits a second and the delay of its
record before it does anything else, half a second longer than after an attack. A stagger, a
hold or its death in between drops the theft.

**What it gets** (`0042ad90`, Steam `00436b90`). The one that it finds within 1,664 units has to
be a member of the party that is alive and well. With c = 5 × (the thief's level + 10) − the
member's level, 90 at the most, the theft works when random below 100 is no more than c, and
nothing happens when it does not. The thief is after g = 10 × the member's level, 10 at least,
and random below half of g more, and gets no more than the member has. The member reads
text 5192, "%s STEALS GOLD", with the name of the thief.

The thief then carries a pile of gold, in the last of its ten slots that is empty, which
[falls when it dies](treasure.md#what-the-dead-leave) like anything it carries. The item goes by
g, and how much is in it is rolled anew from the range of that item, so it is not what was
taken. With no slot empty the gold is gone.

| Gold up to | 10 | 25 | 50 | 75 | 100 | 150 | 300 | 400 | 500 | 1,000 | more |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Item | 81 | 110 | 227 | 724 | 725 | 727 | 726 | 728 | 729 | 720 | 731 |

Item 720 is a scroll, in both releases: the pile for 501 to 1,000 is item 730.

**Running off.** A thief with no slot empty runs off, and one that got its pile does when
random below 100 is below 75 − 2 × its level, 20 at the least. For 60 seconds it has no target,
picks nothing to do and runs; its first way goes 480 units straight back from where it faces,
and after that it wanders. One with NPC number 0 or 157 is taken out of the level, gold and
all, once no member is within 8,192 units of it (`004965c0`), which the game shows as a fade.
An attack aimed at one with NPC number 0 ends its flight before the attack is rolled
(`00426d60`). When the 60 seconds are over, in the Collector's Edition it may have a target
again and still runs wherever it goes; in the Steam release it walks again and has a member
picked at random for its target.

Not settled: how fast it fades (`0048f250`), and whether a missile or a spell ends its flight.

## Wandering

A creature that is awake, has no target and was not sent anywhere picks a place to go to
(`00495e70`), again and again: it looks once a second, and picks the next when it is within
1024 world units of the last. So it hardly ever stands.

The place is a [waypoint](../formats/level.md#waypoints-nvs-and-l2n) of its level
(`004d5dc0`):

1. It starts from the nearest waypoint (`004d6a00`): of the three nearest, adding up the
   distances along the three axes, the first in a clear line, or the nearest if none is.
2. From there it follows links at random (`004d5c10`), never to a waypoint it has passed or
   could have taken before. It ends where no link is left, or once the way is longer than
   18,432 world units.

It goes by the waypoints' flags:

| Flag | Meaning |
|---|---|
| `0x01` | At a door that is shut. No wandering creature starts there or goes there |
| `0x02` | In lava. Only a creature that starts from such a waypoint uses it. The loader sets it for one whose leaf of the `.bsp` is lava as well (`0050fba0`), which [no level has](../formats/level.md#leaf) |
| `0x04` | In water, set by the loader and never in a file. A creature whose record has flag `0x800` uses these alone, one with `0x2000` all, and any other none of them |
| `0x08` | Kept to on [the way somewhere](#the-way-there). The loader takes it from a waypoint in water in level 2 of segment 47 (`0050fba0`) |
| `0x10`, `0x20` | Not picked by a wandering creature, but used on the way to somewhere, where the first is kept to as `0x08` is. The loader sets the second where the first is |

A fourth number of a waypoint, 0 in every file, would keep out what is wider than it.

On the overworld, which has no waypoints, it picks a [place in the
open](#on-the-overworld).

## The way there

A route goes over the links, the shortest by distance (`004d6b80`, `004d5690`), with the
same rules but for the last. The creature goes straight to the next waypoint, and on to the
one after when it is within its own radius and 512 world units of it, and at least within
384. Where a door is shut on its way it waits up to 5 seconds. It never opens one: doors move
by the events of the level alone, and the few that any creature sets off are in places where
none walks by itself. It goes around the [creatures and props](#collisions) that stand in
between, and the game slides it along walls.

It leaves the links where it can (`004d6b80`). With a clear line to where it is going it goes
straight there, and it passes over the first waypoint of its route when it can go straight to
the second. A waypoint with flag `0x08` or `0x10` is **kept to**: a creature whose route
starts there goes there first, and one on its way there goes on until it has come there,
whatever it has a clear line to. The Steam release tests the two flags in the same two
places (`004f2830`).

Flag `0x08` is on 50 waypoints of the files, 49 of them in `NAGA_CHAMBER_FINAL26`. That is
level 2 of segment 47, where the loader takes the flag from every waypoint in water (Steam
`005320a0`), and all 49 are in water. So one waypoint of the game is kept to by it: id 30 of
`KHADSCHAMBER34`, on the way between two others.

The routine that moves it (`00497f80`) goes by these rules:

- It walks 28 world units a second for each unit of its record's
  [speed](../formats/data-tables.md#d6monsdat), and runs 1.75 times as fast, body type 73 three
  times. It runs when its script says so or [after somebody](#going-after-somebody), and
  never when its record has flag `0x08`.
- It has arrived within 32 world units. It stands a quarter of a second later.
- It turns towards its way as it walks (`00493560`), up to 1536 units of angle a second,
  where 1024 are a full turn. The speed grows from nothing to that in the first second of a
  turn, and starts anew when it turns the other way. While it faces 45 degrees or more away
  from its way it turns without a step.
- Body types 36 and 51 turn up to 512 units a second, 25 and 45 up to 768, and 16 up to 1024.
- It is set down on the floor as it goes, by the routine that [sets down any
  object](monsters-and-items.md#setting-an-object-down). That one raises it by 768 world
  units first, so it steps onto whatever is no higher. It is drawn rising by 2048 world
  units a second.

## Collisions

A creature is an upright cylinder of 0.7 times the radius of its
[record](../formats/data-tables.md#d6monsdat), and as high as that says. Two creatures
collide where their cylinders meet (`004681c0`). One with flag `0x20` in its record collides
with nothing.

**Props** are solid in the levels and on the overworld (`00542dd0`, `004d1a50`): a kind with
[flag `0x800`](../formats/data-tables.md#d6propdat) as an upright cylinder of its radius,
which is taken times 0.7 as well, any other by the triangles of its model (`004684a0`), but
for the meshes and models named `NOCOLL_`. The Steam release [widens the trees of the
overworld](terrain-drawing.md#a-prop) by their scale. Nothing collides with a kind with flag
`0x80000`, nor with a prop once it shows its [second
model](prop-animation.md#the-second-model), as a broken crate does.
What reaches no more than a step of 768 units over the creature's feet does not stop it. So a
creature walks over a bridge and on the floors of a house, which are props on the overworld.

The game searches a way around what stands in between (`004d53c0`). Without one the
creature waits half a second and looks again, and one that has walked against the same thing
for half a second gives up its goal (`00496700`).

The game moves two cylinders that overlap apart at once, each away from the middle of the
other (`004681c0`). Here a creature that stands inside the cylinder of a prop, as a goblin of
the overworld waits in a bush, walks out of it whichever way it goes. One that overlaps
another creature only steps away from it.

## Hurt

A creature starts with the hit points that its record of [the monster
table](../formats/data-tables.md) has rolled (`00492b60`). A roll of 32,500 or more counts as
32,000 and up to 499: such a creature is as good as unkillable. A
[door](party-movement.md#doors) and [the attacks of the
member](combat.md#what-the-code-here-does) that the player leads take some away here.

One that is hurt [staggers](combat.md#stagger) (`0041ba50`, `0041b760`), which is action 11,
and stands still for as long as it staggers. The attack that it had on its way does not
land. A few body types are knocked down instead, which is action 76. The hit
[pushes](combat.md#the-push) it as well, even one that kills it.

One without hit points dies, with action 12, and lets go of what it holds over its body. It is
gone five seconds later in the Collector's Edition, and in the Steam release 15 seconds after
[nothing is left on its body](treasure.md#what-the-dead-leave). Nothing collides
with a dead one. The script instruction `vulnerable` with an operand other than 0 has a
character lose none (`004cd452`), the other way round from its name, and so has [an
instruction of an event](event-instructions.md#what-cannot-be-hurt).

## On the overworld

A wandering creature there goes to a place 32 to 63 cells of 1024 world units away along
both axes, to either side (`00495e70`). It is kept 8,192 units within the 4 × 4 blocks that
the game holds at a time. A creature outside them stays where it is (`004944b0`).

**Water** stops it (`00497f80`, `004644d0`): a creature whose way leads to where the middle
of its body is under water waits two seconds in front of it. One with flag `0x800` in its
record does so where the water ends, and one with `0x2000` goes through both.

No creature of the game's list wanders: every script sends its character somewhere or holds
it in place. Of the 69 characters 25 walk to and fro between places that their scripts give
as positions, the farthest 228,000 world units from where it is placed, which is 1.7 blocks.
Four animals take a few steps, and the others stay. None of the routes touches water. Five
characters walk inside houses, up to 11,000 units over the ground.

## Characters

A character has a [script](npc-scripts.md), which starts when the character is made and
goes on after each `delay`. It also goes on when somebody [comes near or goes
away](npc-scripts.md#who-is-greeted). What bears on where the character goes:

- `setmode` sets the [mode](#the-modes-of-a-creature) (`004c8f70`). In mode 0 the character
  wanders like a monster. In modes −1, 8 and 9 it stays where it is.
- `destnav` and `setdest` send it somewhere. It goes there and stays, whatever its mode is.
  Clearing the destination sets it free again.
- `facedir` has it turn that way while it stands, and −1 leaves it as it is.
- `run` has it run, and `playanim` do an action.
- `attack`, `fightfoe` and `findtarget` give it a target, `passive` and `ignore` take it
  away.

The level that `destnav` names is a number in the segment, counted from 1, and −1 is the
overworld, where `setdest` gives a position. Every script names the level that its character
is in, and a waypoint that the level has, but for one waypoint of one character.

Those who keep a shop are sent from one post to another: the script waits, asks `atdest`,
draws a number and names the next waypoint.

## What the code here does

- `odl::simulation::Paths` has the waypoints and the solids of a level: the nearest waypoint,
  where a wandering creature goes, a route, and whether one creature sees another. For the
  overworld it is made of two functions, one that gives the ground under a creature and one
  that says what is under water, and every route is a straight line.
- `odl::simulation::Obstacles` has what creatures collide with: each other, the props and the
  doors, each where it is at the moment.
- `odl::simulation::Walk` turns and moves a creature along a route, and [around what is in
  the way](#a-way-around).
- `odl::simulation::CharacterScript` runs a character's script. It knows the instructions
  above, the flags of the character, of the member and of the world, and the timers. It
  greets the member, hears them speak and [talks with
  them](npc-scripts.md#what-the-code-here-does).
- `odl::simulation::SceneEvents` runs the [scene
  logic](scene-logic.md#what-the-code-here-does) of a segment, whose events wake creatures.
- `odl::simulation::ActingCreature` puts them together: it wakes, notices, goes after its target,
  takes its bow or its blade by how far the target is, holds back and steps aside or back while it
  waits after an attack, and says which action starts when. It does none of this while a character
  [talks with the member](#who-does-anything), and keeps the action it was in. It [leaps](#leaping)
  by `odl::rules::Leap`, [stays with](#staying-with-another-creature) the member or the creature
  that its script names or a spell gave it, and [steals](#stealing) and runs off;
  `odl::simulation::Simulation::rob` settles a theft by `odl::rules::theft`, takes the gold of the
  member that the player leads and gives the thief its pile. The thief carries it in `Actor::holds`
  for as long as it lives, and [leaves it with its treasure](treasure.md#what-the-dead-leave) when
  it dies.
- `ActingCreature` also has a creature [fall](#falling), [fly](#flying) and [swim](#swimming), in the
  levels and on the overworld alike. `Walk::floats` moves one that flies or swims through the open
  space of a level, off its floors, and the [search](#a-way-around) and the waypoints serve it as they
  do on foot. The step of a body in the air, `odl::simulation::climbed`, is the one of the
  [member](party-movement.md#jumps-and-falls). Whether a creature that both walks and flies is in the
  air goes into a saved game.
- `odl::simulation::Simulation` chooses the target of each creature among the member and the
  [other creatures](#among-creatures), in `engine/simulation/sides.cpp`. While nobody is on the side
  of the party, charmed, insane, hated or the target of another creature, that is always the
  member.
- `odl::simulation::Actor` is a creature with that and the animations it plays, and
  `odl::simulation::Simulation` has all those of a level or of the overworld, with the props,
  the doors and the scene logic.
- `odl::terrain::Land` has the ground and the water of the whole overworld, each block read
  when something on it is first asked for.
- `placed_creatures` tells which monsters are dormant, and with which action each starts,
  and `odl::terrain::placed_creatures_of` does so for the overworld.
- `odl::level::solid_triangles` gives the triangles of a prop that creatures collide with,
  and `surface_at` the highest surface among them at a point.

The [game](party-movement.md#the-game-program) has the creatures of a level and of the
overworld do all this, and so does the [viewer](../viewer.md#levels), with the camera for the
one member of the party. On the overworld:

- All 69 characters act from the start, wherever the camera is, so each is where its script
  has brought it by the time the camera comes there. The game moves only those of the blocks
  that it holds. With nine of them in view all of it takes about 0.08 ms a frame.
- The floor under a creature is the ground, or the highest surface of a prop that is no more
  than a step of 768 units over its feet. While the props of its block are not loaded, a
  creature over the ground keeps its height, and goes through where they will be.
- The [shade](terrain-drawing.md#the-light-on-a-prop) that lights one is interpolated
  between the points of the grid. The game takes that of a corner of the creature's cell,
  so the light on one that walks jumps from cell to cell.

Not as in the game:

- The way around is found by a [search of its own](#a-way-around), so it is not the game's to
  the step.
- The cylinder of a round prop ends at the top of its model, where that is lower than its
  record says and the prop is higher than a creature. In the game some reach through the
  floors above them.
- In the game a creature stands on the highest thing anywhere under its body, and is lifted
  by any triangle of a prop that is no steeper than 45 degrees (`004684d0`). Here it stands
  on what is under its middle, and steps over what is no higher than 768 units or half its
  radius. The second matters for the dragons, which climb out of their nests that way, and
  for one creature of a level.
- A creature goes straight to a place only where the floor goes there too; the game asks for
  a clear line alone, and leaves the rest to its collisions.
- Some links cut a corner or cross a gap that neither the `.bsp` nor a prop has a floor for.
  There a creature keeps to the line between the two waypoints.
- Water takes flag `0x08` from a waypoint of any level. In the game it does so in one level
  alone, the only one that has the flag on a waypoint in water.
- A creature without a way to where its script sends it stays, and looks again each second.
- A creature forgets somebody it has no way to only when it does not notice them just then.
  In the game it would forget them and notice them again, over and over.
- A dead creature is gone at once after its five seconds. The game fades it, and five body types
  go after a tenth of a second.
- A creature steps aside or back while it waits after an attack alone. The steps that the game
  has it take on its way are left out: the way around is this engine's own, and they would go
  by its corners. A step is dropped where the straight line to its end cannot be walked.
- Where a prop that moves is, creatures learn ten times a second, and as often they look
  whether anything is between them and the member of the party.
- A leap always rises at 3,200, whatever keys the player holds.
- A fall goes by the `C` of the Collector's Edition in both versions, as the member's does, and also
  for a creature that is held. Status 30 does not slow it. A creature does nothing else while it falls.
- A creature that falls out of a level is put back where it left the floor. One that an attack
  pushes to where there is no floor at all, however deep, stops at the edge.
- A flyer lower than half its flying height rises to it and is not put there at once. One that stands
  still sinks to its height, whatever its speed is.
- Each creature counts the 15 seconds between two rolls to take off or land by itself, from when it is
  spawned. In the game one clock serves all of them.
- A swimmer that stops next to its target goes on up or down to the target's height, at its own speed.
- Water stops no creature that walks in a level.
- A thief steals from the member that the player leads alone, and nobody is told: there is no
  line of text for it yet. Its pile holds what the item's range gives when [the dead are
  searched](treasure.md#what-the-dead-leave). One that runs off is gone at once when the party
  is far, without a fade. A missile of the member that meets it ends its flight as an attack
  does, which was not read for the game. It gets item 720 for 501 to 1,000 pieces of gold, as
  in the game. It has room for ten piles whatever it wears: in the game what it wears takes up
  its ten slots too, and a thief with no slot empty runs off without the gold.
- A creature that follows another one forgets it when that one is dead or gone. It follows in
  mode 0 alone; the game
  rules out mode −1, and what it does in the other modes was not read.

It does not do:

- Strike another monster by mistake: an attack or a sweep meets another creature only when one of
  the two is on the side of the party, insane or hated, or is the target of the other. A monster
  that the missile of another one hits does not turn on it.
- Wandering on the overworld, which nothing there needs. A creature free to wander stands.
- Using the switches of the overworld.
- Draw a creature that swims any differently from one that walks.

### A way around

Four times a second a creature looks 3072 units ahead. When something is in its way it has a
search made: the shortest way over a grid of 49 × 49 cells of 256 units with the creature in
the middle (A\*), of which it takes the first straight part. The search tries that way step
by step, by the floor, the walls, the water, the props and the other creatures there, and
looks for another when it leads nowhere. Ways to one side cost a little more, so two that
meet do not step to the same side.

A search runs on a thread of its own, with its own copy of where the creatures are; the
copies share the props. It takes 0.1 to 0.4 ms on average, and a few up to 13. The creature
takes the way it finds a tenth of a second after asking, however fast the thread was, so the
same start always gives the same movement. Until then it goes on as it was.

Each step is checked against the props and creatures at once, on the thread that moves them,
as the step needs the answer. That and the walk itself take about 0.75 µs for a creature of a
level and 2 µs for one of the overworld. A creature that is stopped for half a second gives
up, stands, and tries again after a second.
