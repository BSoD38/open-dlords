# The moves of each body type

Every attack that a creature can make, by its body type. It is a table to look things up in.

Part of [combat](README.md), which lists the other pages on the subject.

The routine that starts an attack (`0042cbb0`, Steam `004389d0`) picks the attack of a creature by
its **body type**: its entry in the [body table](../../formats/tables/body-table.md), which is a model with
its animations. Many records of the monster table share one: body type 20 is that of the goblins.
Both releases have the same attacks with the same times for every body type of a monster. An
attack has

- a **style**, which sets the action that plays, [what the attack adds](README.md#an-attack) and which
  attack can follow it;
- one or more **hits**, each with the seconds after the start of the attack at which it lands;
- for some, the seconds for which the creature **cannot walk**, and it starts nothing else
  before they are over;
- for an attack of a combo, the seconds after which the **next** can follow, and for how long.

**The wait.** After an attack a creature waits for [the attack delay](README.md#the-attack-delay), and at least for
as long as it cannot walk and as its attack of a combo takes.

**A sweep** is a hit that meets everybody inside an arc, where a plain hit meets the one in
front (`004181f0`). It has two angles, counted from where the attacker faces as its heading
counts, 1,024 to a turn, and a time. The game looks for who is inside the arc when the attack
starts. Each of them is hit later by the share of that time that the arc has gone when it comes
to them: of a hit after 0.5 seconds with a sweep from 0 to 1,023 in 0.58, one straight ahead is
hit after 0.5 seconds and one right behind after 0.79. An arc whose second angle is the smaller
goes the other way round. The reach is that of the weapon by the rule of a plain hit, without
what the style adds, and the heights and the clear line are asked for alike.

**What a style adds**, besides those of [a player](README.md#an-attack): style 1 and 0x10 S +1; style 9 S +2;
styles 4, 5, 0xf and 0x15 a reach of 256 more; 0xf of body types 25 and 152 also S +2 and damage
+100 %; 0x11 of body type 79 S +4, damage +200 % and a reach of 512 more; 0x3c and 0x3d S +2, damage
+100 % and a reach of 256 more. Of the bare hands, 0x2b has S +2, damage +400 % and a reach of 256
more, 0x2c and 0x2d S +2, +300 % and 768 more, the kicks 0x30, 0x32, 0x34, 0x36, 0x38 and 0x3a +100
%, and the attack of a leap, 0x3b, S +2, +50 to 99 % and 256 more.

**A weapon with claws** (flag `0x8` of the attacks of its item) has an effect that the creature
lights up before it strikes, for thirteen body types (`0042cbb0`, Steam `004389d0`, the same in
both). Each hand has its own, at sockets 0 and 1, and a claw is lit for as long as the creature
carries that effect at its socket (`00529650`, Steam `0054e7b0`). An attack lights the claws
that are out, by its style. With some styles the try that lights one starts no attack: the
creature waits 0.4 seconds and half the delay of its record (field 0x128), 0.3 and half for body
types 69, 72 and 74, its combo stays where it was, and its next try starts that attack with the
claws lit. Every attack that starts has both claws go out 1 second after its first hit, or 0.25
seconds after it for some styles, so a creature that strikes on and on loses a try now and then
alone. Death puts them out as well, and a stagger does not.

| Body types | Socket 0 is lit by style | Socket 1 by style | The try is lost with | Out 0.25 seconds after the hit of | Emitter, with its textures |
|---|---|---|---|---|---|
| 10, 12, 13 | any | none | any |  | 50, with 95 |
| 38, 57 | 0xa, 0xc, 0xe | 0xa, 0xc, 0xd | 0xa, 0xc | 0xb, 0xe | 58, with 110 and 106 |
| 45 | 0xa, 0xc, 0xe | 0xa, 0xc, 0xd | 0xa, 0xc | 0xb, 0xe | 85, with 126 |
| 154 | 0xa, 0xc, 0xe | 0xa, 0xc, 0xd | 0xa, 0xc | 0xb, 0xe | 60, with 30 |
| 69, 72, 74 | 0xa to 0xe, 0x15 to 0x18 | 0xa to 0xe | 0xa, 0xc, 0x15 | 0xb, 0xe, 0x18 | 58, with 110 and 106 |
| 85 | any | any | 0xc, 0x15 | 0xe, 0x18 | 74, with 9, 10 and 11 |
| 156, 157 | any | any | 0xc, 0x15 | 0xe, 0x18 | 85, with 126 |

Body types 10, 12 and 13 wait their whole wait after an attack for a lost try, and their claw
goes out 0.7 seconds after an attack starts, so each of their attacks costs a try first.

The table has the attacks of each body type. A line without a style before it is a first attack,
and one with it is the attack that follows that style in a combo. Where a body type has several
to pick from, each has its chance. Under a condition only the attacks that differ are listed,
all first attacks together or all that follow one style together; the others are as without it.
The times are in seconds. A sweep is written with its two angles and its time after the time of
its hit, and "waits" is the least wait before the next attack.

| Body types | When | After style | Chance | Style | Action | Hits after | Cannot walk for | Next after | For |
|---|---|---|---|---|---|---|---|---|---|
| any other |  |  |  | 0 | 10 | 0.35 |  |  |  |
| 4, 5 |  |  |  | none | none | 0.35 |  |  |  |
| 8 |  |  | 1 in 2 | 0 | 10 | 0.35 |  |  |  |
|  |  |  | 1 in 2 | 1 | 26 | 0.525 |  |  |  |
| 9, 145 |  |  |  | 2 | 27 | 0.1 |  |  |  |
| 10, 12, 13 |  |  |  | 0 | 10 | 0.35 |  |  |  |
|  | with claws |  |  | 3 | 28 | 0.45 |  |  |  |
| 14, 54 to 56 |  |  | 1 in 2 | 0xc | 73 | 0.4 |  | 0.4 | 0.5 |
|  |  |  | 1 in 4 | 0 | 10 | 0.35 |  |  |  |
|  |  |  | 1 in 6 | 4 | 40 | 0.4 |  |  |  |
|  |  |  | 1 in 12 | 1 | 26 | 0.525 |  |  |  |
|  |  | 0xc |  | 0xd | 74 | 0.4 |  | 0.4 | 0.4 |
|  |  | 0xd |  | 0xe | 75 | 0.33 |  |  |  |
| 15, 17, 22, 23, 28 |  |  | 1 in 2 | 0 | 10 | 0.35 |  |  |  |
|  |  |  | 1 in 6 | 1 | 26 | 0.525 |  |  |  |
|  |  |  | 1 in 3 | 4 | 40 | 0.4 |  |  |  |
| 16 |  |  |  | 2 | 27 | 0.35 | 0.9 |  |  |
|  | with claws |  |  | 8 | 67 | 0.3, 0.6 | 1.2 |  |  |
|  | with claws, in a leap |  |  | 9 | 70 | 0.3, 0.6 | 1.2 |  |  |
| 19 |  |  | 1 in 3 | 0xa | 71 | 0.45 |  | 0.6 to 0.7 | 0.2 |
|  |  |  | 2 in 9 | 0 | 10 | 0.5 |  |  |  |
|  |  |  | 4 in 9 | 0xc | 73 | 0.45 |  | 0.55 to 0.65 | 0.2 |
|  |  | 0xa |  | 0xb | 72 | 0.25 |  |  |  |
|  |  | 0xc |  | 0xd | 74 | 0.45 |  | 0.5 to 0.6 | 0.2 |
|  |  | 0xd |  | 0xe | 75 | 0.45 |  |  |  |
| 20 |  |  |  | 0xa | 71 | 0.45 |  | 0.6 to 0.7 | 0.2 |
|  |  | 0xa |  | 0xb | 72 | 0.25 |  |  |  |
| 21 |  |  |  | 2 | 27 | 0.3 | 0.9 |  |  |
| 25, 152 |  |  | 1 in 5 | 0xf | 41 | 0.95 | 1.6 |  |  |
|  |  |  | 4 in 5 | 0xa | 71 | 0.6 | 1.5 | 0.85 | 0.3 |
|  |  | 0xa |  | 0xb | 72 | 0.45 | 1.5 |  |  |
|  | record 416 |  | 1 in 5 | 0xf | 41 | 0.95 | 1.6 |  |  |
|  |  |  | 1 in 10 | 0xa | 71 | 0.6 | 3, waits 3 | 0.85 | 0.3 |
|  |  |  | 7 in 10 | 0xa | 71 | 0.6 | 1.5 | 0.85 | 0.3 |
|  |  | 0xa | 1 in 8 | 0xb | 72 | 0.45 | 3, waits 3 |  |  |
|  |  | 0xa | 7 in 8 | 0xb | 72 | 0.45 | 1.5 |  |  |
| 26 |  |  | 1 in 2 | 0xf | 41 | 0.7 | 1.36 |  |  |
|  |  |  | 1 in 2 | 0x10 | 79 | 0.62 | 1.16 |  |  |
|  | with claws |  |  | 8 | 67 | 0.33, 0.6 | 1 |  |  |
|  | with a bite |  |  | 2 | 27 | 0.3 | 0.9 |  |  |
| 27, 47, 53 |  |  | 1 in 6 | 0xf | 41 | 0.66 | 1 |  |  |
|  |  |  | 1 in 6 | 0x10 | 79 | 0.63 | 1 |  |  |
|  |  |  | 2 in 3 | 0xc | 73 | 0.4 |  | 0.6 to 0.65 | 0.35 |
|  |  | 0xc |  | 0xd | 74 | 0.4 |  | 0.65 to 0.7 | 0.35 |
|  |  | 0xd |  | 0xe | 75 | 0.36 |  |  |  |
| 29, 50 |  |  |  | 2 | 27 | 0.96 | 1.8 |  |  |
| 34, 151 |  |  | 1 in 2 | 2 | 27 | 0.75 | 2 |  |  |
|  |  |  | 1 in 6 | 5 | 64 | 0.45, 0.75 | 1.6 | 1.3 | 0.6 |
|  |  |  | 1 in 6 | 0xa | 71 | 0.33 | 0.6 | 0.5 | 0.3 |
|  |  |  | 1 in 6 | 0xc | 73 | 0.43 | 0.8 | 0.6 to 0.7 | 0.4 |
|  |  | 5 |  | 6 | 65 | 0.42 | 0.6 | 0.5 | 0.4 |
|  |  | 0xa |  | 0xb | 72 | 0.26 | 0.56 |  |  |
|  |  | 0xc |  | 0xd | 74 | 0.26 | 0.6 | 0.33 to 0.43 | 0.3 |
|  |  | 6 |  | 7 | 66 | 0.52 | 1.3 |  |  |
|  |  | 0xd |  | 0xe | 75 | 0.11 | 0.6 |  |  |
|  | with claws |  | 1 in 2 | 8 | 67 | 0.3 | 0.5 |  |  |
|  |  |  | 1 in 6 | 5 | 64 | 0.45, 0.75 | 1.6 | 1.3 | 0.6 |
|  |  |  | 1 in 6 | 0xa | 71 | 0.33 | 0.6 | 0.5 | 0.3 |
|  |  |  | 1 in 6 | 0xc | 73 | 0.43 | 0.8 | 0.6 to 0.7 | 0.4 |
|  | with claws, in a leap |  | 1 in 2 | 9 | 70 | 0.45, 0.75 | 1.6 |  |  |
|  |  |  | 1 in 6 | 5 | 64 | 0.45, 0.75 | 1.6 | 1.3 | 0.6 |
|  |  |  | 1 in 6 | 0xa | 71 | 0.33 | 0.6 | 0.5 | 0.3 |
|  |  |  | 1 in 6 | 0xc | 73 | 0.43 | 0.8 | 0.6 to 0.7 | 0.4 |
| 35 |  |  | 1 in 2 | 0xf | 41 | 1.06 | 1.6 |  |  |
|  |  |  | 1 in 2 | 0x10 | 79 | 0.9 | 1.6 |  |  |
|  | instance 98 |  |  | 0x12 | 84 | 0.5 | 1 |  |  |
|  | instance 99 |  |  | 0x11 | 82 | 0.45 | 1 |  |  |
| 36, 146 |  |  |  | 2 | 27 | 0.46 | 1.8 |  |  |
|  | in flight |  |  | 0x13 | 96 | 0.63 | 1.2 |  |  |
| 37 |  |  | 1 in 2 | 0x11 | 82 | 0.5, 0.76 | 2 |  |  |
|  |  |  | 1 in 4 | 0xa | 71 | 0.56, 0.96 |  | 1.15 | 0.3 |
|  |  |  | 1 in 4 | 0x10 | 79 | 2.3 sweep 1024 to 768 in 0.36, 1.66 | 3.8 |  |  |
|  |  | 0xa |  | 0xb | 72 | 0.56, 0.6 |  |  |  |
| 38, 57 |  |  | 1 in 2 | 0xc | 73 | 0.63 |  | 0.65 to 0.75 | 0.3 |
|  |  |  | 1 in 2 | 0xa | 71 | 0.53 | 1.2 | 0.65 | 0.3 |
|  |  | 0xc |  | 0xe | 75 | 0.23 |  |  |  |
|  |  | 0xa |  | 0xb | 72 | 0.7 | 1.8 |  |  |
|  | weapon of stance 5 |  | 1 in 2 | 0xf | 41 | 1.13 | 2.5 |  |  |
|  |  |  | 1 in 2 | 0x11 | 82 | 0.96 | 2.5 |  |  |
| 39, 153 |  |  |  | 2 | 27 | 0.66 | 1.3 |  |  |
|  | with claws |  | 1 in 2 | 0xf | 41 | 0.63 | 1 |  |  |
|  |  |  | 1 in 2 | 8 | 67 | 0.83 | 1.2 |  |  |
|  | with claws, in a leap |  |  | 9 | 70 | 0.93 | 1.4 |  |  |
| 40 |  |  | 1 in 2 | 0xf | 41 | 0.36 | 0.75 |  |  |
|  |  |  | 1 in 2 | 0x10 | 79 | 0.43 | 1 |  |  |
| 41 |  |  | 1 in 3 | 2 | 27 | 0.43 | 1.6 |  |  |
|  |  |  | 1 in 3 | 0xf | 41 | 0.43 | 1.6 |  |  |
|  |  |  | 1 in 3 | 0x10 | 79 | 0.5 | 1.5 |  |  |
|  | with claws |  |  | 8 | 67 | 0.5, 0.6 | 1 |  |  |
|  | with claws, in a leap |  |  | 9 | 70 | 0.5, 0.6 | 1 |  |  |
| 42, 159 |  |  | 1 in 2 | 0xc | 73 | 0.33 | 0.5 | 0.4 to 0.45 | 0.3 |
|  |  |  | 1 in 2 | 5 | 64 | 0.36 | 0.5 | 0.45 | 0.35 |
|  |  | 0xc |  | 0xd | 74 | 0.33 | 0.4 | 0.35 | 0.2 |
|  |  | 5 |  | 6 | 65 | 0.2 | 0.5 | 0.4 | 0.3 |
|  |  | 0xd |  | 0xe | 75 | 0.16 | 0.33 |  |  |
|  |  | 6 |  | 7 | 66 | 0.83, 1.5 | 1.73 |  |  |
|  | with claws, in a leap |  |  | 9 | 70 | 0.83, 1.5 | 1.73 |  |  |
|  | with a bite |  |  | 2 | 27 | 0.6 | 1 |  |  |
| 43 |  |  | 1 in 3 | 8 | 67 | 0.13, 0.5 | 1.5 |  |  |
|  |  |  | 1 in 3 | 0x10 | 79 | 0.5 sweep 0 to 1023 in 0.58, 1.08, 1.08 sweep 0 to 1023 in 0.58 | 3 |  |  |
|  |  |  | 1 in 3 | 0x11 | 82 | 0.33, 0.43 sweep 0 to 1023 in 0.83, 1.26, 1.26 sweep 0 to 1023 in 0.83 | 4 |  |  |
|  | with a bite |  | 1 in 2 | 2 | 27 | 0.23, 0.4 | 1.5 |  |  |
|  |  |  | 1 in 2 | 0xf | 41 | 0.4, 0.53 | 1.5 |  |  |
| 44 |  |  | 1 in 3 | 2 | 27 | 0.53 | 1 |  |  |
|  |  |  | 2 in 9 | 5 | 64 | 0.5 | 1.65 | 1.15 | 0.3 |
|  |  |  | 2 in 9 | 8 | 67 | 0.26, 0.5 | 1.5 |  |  |
|  |  |  | 2 in 9 | 0xc | 73 | 0.56 | 1.35 | 0.85 | 0.3 |
|  |  | 5 |  | 6 | 65 | 0.63 | 1.7 | 1.2 | 0.3 |
|  |  | 0xc |  | 0xd | 74 | 0.26, 1 | 1.7 | 1.2 | 0.3 |
|  |  | 6 |  | 7 | 66 | 0.56, 0.66 | 1.7 |  |  |
|  |  | 0xd |  | 0xe | 75 | 0.33 | 1 |  |  |
|  | in a leap |  |  | 9 | 70 | 0.26, 0.5 | 1.5 |  |  |
|  | weapon 365 |  | 1 in 2 | 0x10 | 79 | 0.76 | 1.6 |  |  |
|  |  |  | 1 in 2 | 0xf | 41 | 0.5 | 1.5 |  |  |
| 45, 154 |  |  | 1 in 3 | 0xa | 71 | 0.45 |  | 0.5 | 0.4 |
|  |  |  | 2 in 3 | 0xc | 73 | 0.36 |  | 0.5 | 0.4 |
|  |  | 0xa |  | 0xb | 72 | 0.53 |  |  |  |
|  |  | 0xc |  | 0xd | 74 | 0.3 |  | 0.4 | 0.4 |
|  |  | 0xd |  | 0xe | 75 | 0.53 |  |  |  |
| 46, 147, 148 |  |  | 1 in 2 | 0x15 | 101 | 0.26 | 1 | 0.45 | 0.3 |
|  |  |  | 1 in 2 | 0x1b | 106 | 0.3 | 1.06 | 0.5 | 0.3 |
|  |  | 0x15 |  | 0x16 | 102 | 0.3 | 0.93 | 0.4 | 0.3 |
|  |  | 0x1b |  | 0x1c | 107 | 0.2 | 1.36 | 0.8 | 0.3 |
|  |  | 0x16 |  | 0x17 | 103 | 0.23, 0.36 | 1.13 | 0.6 | 0.3 |
|  |  | 0x1c |  | 0x1d | 108 | 0.13 | 0.86 | 0.3 | 0.3 |
|  |  | 0x17 |  | 0x18 | 104 | 0.26 | 1.2 |  |  |
|  |  | 0x1d |  | 0x1e | 109 | 0.13 | 1.3 |  |  |
| 48 |  |  | 1 in 7 | 0x10 | 79 | 0.43 | 2.3 |  |  |
|  |  |  | 3 in 7 | 0xc | 73 | 0.56 |  | 0.7 | 0.3 |
|  |  |  | 3 in 7 | 5 | 64 | 0.6 |  | 1 | 0.4 |
|  |  | 0xc |  | 0xd | 74 | 0.83 |  | 1.4 | 0.3 |
|  |  | 5 |  | 6 | 65 | 0.4 |  | 0.6 | 0.3 |
|  |  | 0xd |  | 0xe | 75 | 0.66 |  | 1.1 | 0.3 |
|  |  | 6 |  | 7 | 66 | 0.93 |  | 1.4 | 0.3 |
|  |  | 0xe |  | 0x3d | 124 | 1.13 | 2.3 |  |  |
|  |  | 7 |  | 0x3c | 123 | 1.06 | 2.2 |  |  |
|  | weapon of stance 0 |  | 1 in 7 | 0x10 | 79 | 0.43 | 2.3 |  |  |
|  |  |  | 3 in 7 | 0x1b | 106 | 0.5 |  | 0.6 | 0.3 |
|  |  |  | 3 in 7 | 0x15 | 101 | 0.33 |  | 0.6 | 0.3 |
|  |  | 0x1b |  | 0x1c | 107 | 0.43 |  | 0.65 | 0.3 |
|  |  | 0x15 |  | 0x16 | 102 | 0.23 |  | 0.35 | 0.3 |
|  |  | 0x1c |  | 0x1d | 108 | 0.33 |  | 0.8 | 0.3 |
|  |  | 0x16 |  | 0x17 | 103 | 0.7 |  | 0.9 | 0.3 |
|  |  | 0x1d |  | 0x20 | 122 | 0.73 | 1.6 |  |  |
|  |  | 0x17 |  | 0x1a | 121 | 1.16 | 2.5 |  |  |
| 51 |  |  | 1 in 2 | 0xc | 73 | 0.16 | 1.4 | 0.9 | 0.3 |
|  |  |  | 1 in 2 | 5 | 64 | 0.4 | 1.45 | 0.95 | 0.3 |
|  |  | 0xc |  | 0xd | 74 | 0.4 | 1.5 | 1 | 0.3 |
|  |  | 5 |  | 6 | 65 | 0.16 | 1.35 | 0.83 | 0.3 |
|  |  | 0xd |  | 0xe | 75 | 0.4 | 1.45 |  |  |
|  |  | 6 |  | 7 | 66 | 0.13 | 0.7 |  |  |
| 52 |  |  |  | 0xc | 73 | 0.5 |  | 0.6 | 0.3 |
|  |  | 0xc |  | 0xd | 74 | 0.56 |  | 0.8 | 0.3 |
|  |  | 0xd |  | 0xe | 75 | 0.63 |  |  |  |
| 58 |  |  |  | 2 | 27 | 0.66 | 1.3 |  |  |
| 59 |  |  | 1 in 3 | 2 | 27 | 0.36 | 1.2 |  |  |
|  |  |  | 1 in 3 | 0xf | 41 | 0.66 | 1.6 |  |  |
|  |  |  | 1 in 3 | 0x10 | 79 | 0.73 | 1.8 |  |  |
| 60 |  |  |  | 2 | 27 | 0.6 | 1 |  |  |
| 61 |  |  |  | 0x10 | 79 | 1.73 | 2.8 |  |  |
| 62, 78, 81, 84, 98, 100, 102, 108, 110, 112, 113, 116, 117, 123, 129, 130, 132, 135, 137 to 139, 142, 143, 158, 161 |  |  | 1 in 2 | 0x15 | 101 | 0.43 |  | 0.4 | 0.4 |
|  |  |  | 1 in 2 | 0x1b | 106 | 0.4 |  | 0.55 | 0.4 |
|  |  | 0x15 |  | 0x16 | 102 | 0.36 |  | 0.4 | 0.4 |
|  |  | 0x1b |  | 0x1c | 107 | 0.4 |  | 0.55 | 0.4 |
|  |  | 0x16 |  | 0x17 | 103 | 0.33 |  | 0.5 | 0.4 |
|  |  | 0x1c |  | 0x1d | 108 | 0.4 |  | 0.55 | 0.4 |
|  |  | 0x17 |  | 0x1a | 121 | 0.33, 0.95 | 1.4 |  |  |
|  |  | 0x1d |  | 0x20 | 122 | 0.33 sweep 1023 to 0 in 0.43, 0.76 | 1.6 |  |  |
| 63, 149, 150 |  |  |  | 2 | 27 | 0.56 | 1.1 |  |  |
| 67 |  |  |  | 0xf | 41 | 0.2, 1.06 | 1.7 |  |  |
| 68 |  |  |  | 0 | 10 | 0.4 |  |  |  |
| 69, 72, 74 |  |  |  | 0x15 | 101 | 0.6 |  | 0.8 | 0.3 |
|  |  | 0x15 |  | 0x16 | 102 | 0.2 |  | 0.6 | 0.3 |
|  |  | 0x16 |  | 0x17 | 103 | 0.6 |  | 0.8 | 0.3 |
|  |  | 0x17 |  | 0x18 | 104 | 0.2 |  |  |  |
|  | with a second weapon |  | 1 in 3 | 0xa | 71 | 1.43 | 2.6 | 2 | 0.3 |
|  |  |  | 2 in 3 | 0xc | 73 | 0.6 |  | 0.8 | 0.3 |
|  |  | 0xa |  | 0xb | 72 | 0.23 | 1.5 |  |  |
|  |  | 0xc |  | 0xd | 74 | 0.26, 0.5 |  | 0.7 | 0.3 |
|  |  | 0xd |  | 0xe | 75 | 0.53, 0.76 |  |  |  |
| 70 |  |  | 1 in 4 | 2 | 27 | 0.5 | 1.7 |  |  |
|  |  |  | 3 in 4 | 0xc | 73 | 0.53 |  | 0.55 | 0.3 |
|  |  | 0xc |  | 0xd | 74 | 0.36 |  | 0.8 | 0.3 |
|  |  | 0xd |  | 0xe | 75 | 0.33 |  |  |  |
|  | in flight |  |  | 0xc | 73 | 0.53 |  | 0.55 | 0.3 |
|  | record 797 |  | 1 in 2 | 2 | 27 | 0.5 | 1.7 |  |  |
|  |  |  | 1 in 2 | 0xc | 73 | 0.53 |  | 0.55 | 0.3 |
|  | target within 1,720 |  | 1 in 4 | 8 | 67 | 0.5 | 1.7 |  |  |
|  |  |  | 3 in 4 | 0xc | 73 | 0.53 |  | 0.55 | 0.3 |
| 71, 82, 133 |  |  | 1 in 2 | 0x15 | 101 | 0.66 |  | 0.7 | 0.4 |
|  |  |  | 1 in 2 | 0x1b | 106 | 0.66 |  | 0.7 | 0.4 |
|  |  | 0x15 |  | 0x16 | 102 | 0.76 |  | 0.7 | 0.4 |
|  |  | 0x1b |  | 0x1c | 107 | 0.36 |  | 0.4 | 0.4 |
|  |  | 0x16 |  | 0x17 | 103 | 0.66 |  | 0.8 | 0.4 |
|  |  | 0x1c |  | 0x1d | 108 | 0.63 |  | 0.5 | 0.4 |
|  |  | 0x17 |  | 0x18 | 104 | 0.53 |  | 0.6 | 0.4 |
|  |  | 0x1d |  | 0x20 | 122 | 0.63 sweep 768 to 1280 in 0.23, 1.43 sweep 1280 to 768 in 0.16 | 2.5 |  |  |
|  |  | 0x18 |  | 0x1a | 121 | 0.83, 1.7 | 2.5 |  |  |
| 73 |  |  | 1 in 2 | 0x15 | 101 | 0.33 | 1.5 | 1 | 0.3 |
|  |  |  | 1 in 2 | 0xc | 73 | 0.53 | 1.65 | 1.15 | 0.3 |
|  |  | 0x15 |  | 0x16 | 102 | 0.33 | 1.25 | 0.75 | 0.3 |
|  |  | 0xc |  | 0xd | 74 | 0.46 | 1.25 | 0.75 | 0.3 |
|  |  | 0x16 |  | 0x17 | 103 | 0.33 | 1 | 0.55 | 0.3 |
|  |  | 0xd |  | 0xe | 75 | 0.56, 1.1 | 1.8 |  |  |
|  |  | 0x17 |  | 0x18 | 104 | 0.54 | 2.5 |  |  |
|  | in a leap |  |  | 9 | 70 | 0.56, 1.1 | 1.8 |  |  |
| 77 |  |  |  | 0x2f | 111 | 0.43 | 0.85 | 0.8 | 0.4 |
|  |  | 0x2f |  | 0x30 | 112 | 0.13 | 0.35 | 0.3 | 0.4 |
|  |  | 0x30 |  | 0x31 | 113 | 0.23 | 0.7 | 0.65 | 0.4 |
|  |  | 0x31 |  | 0x32 | 114 | 0.46 | 1.6 |  |  |
| 79 |  |  | 1 in 2 | 5 | 64 | 0.43, 0.48 | 1.2 | 0.85 | 0.3 |
|  |  |  | 1 in 4 | 0x10 | 79 | 0.6, 0.65 | 1.2 |  |  |
|  |  |  | 1 in 8 | 0xf | 41 | 0.6 | 1.3 |  |  |
|  |  |  | 1 in 8 | 0x11 | 82 | 1.43 | 3 |  |  |
|  |  | 5 |  | 6 | 65 | 0.56, 0.58 | 1 | 0.7 | 0.3 |
|  |  | 6 |  | 7 | 66 | 0.56 | 1.5 |  |  |
| 80, 94, 107, 109, 118, 144 |  |  | 1 in 2 | 0x15 | 101 | 0.5 |  | 0.75 | 0.35 |
|  |  |  | 1 in 2 | 0x1b | 106 | 0.46 |  | 0.75 | 0.4 |
|  |  | 0x15 |  | 0x16 | 102 | 0.3 |  | 0.5 | 0.4 |
|  |  | 0x1b |  | 0x1c | 107 | 0.3 |  | 0.5 | 0.4 |
|  |  | 0x16 |  | 0x17 | 103 | 0.36 |  | 0.5 | 0.4 |
|  |  | 0x1c |  | 0x1d | 108 | 0.2 |  | 0.35 | 0.4 |
|  |  | 0x17 |  | 0x18 | 104 | 0.36 |  | 0.5 | 0.4 |
|  |  | 0x1d |  | 0x1e | 109 | 0.16 |  | 0.3 | 0.4 |
|  |  | 0x18 |  | 0x1a | 121 | 0.73, 1.66 | 2.2 |  |  |
|  |  | 0x1e |  | 0x20 | 122 | 0.23 sweep 1023 to 256 in 0.33, 0.96 | 1.5 |  |  |
| 83 |  |  | 1 in 2 | 0xf | 41 | 1.1 | 1.6 |  |  |
|  |  |  | 1 in 4 | 0xc | 73 | 0.8, 1.2 | 2 | 1.5 | 0.3 |
|  |  |  | 1 in 4 | 0xa | 71 | 0.76 | 1.4 | 0.95 | 0.3 |
|  |  | 0xc |  | 0xd | 74 | 1.33, 1.35 | 2.2 |  |  |
|  |  | 0xa |  | 0xb | 72 | 0.4, 0.9 | 1.5 |  |  |
| 85, 156, 157 |  |  | 1 in 2 | 0xc | 73 | 0.76 | 1.6 | 1.1 | 0.3 |
|  |  |  | 1 in 2 | 0x15 | 101 | 1.13 | 1.8 | 1.25 | 0.3 |
|  |  | 0xc |  | 0xd | 74 | 0.5 | 1.3 | 0.8 | 0.3 |
|  |  | 0x15 |  | 0x16 | 102 | 1 | 1.6 | 1.1 | 0.3 |
|  |  | 0xd |  | 0xe | 75 | 0.46 | 1.6 |  |  |
|  |  | 0x16 |  | 0x17 | 103 | 0.9 | 1.5 | 1 | 0.3 |
|  |  | 0x17 |  | 0x18 | 104 | 1.13 | 1.6 |  |  |
| 86 |  |  |  | 2 | 27 | 0.6 | 1.4 |  |  |
| 87 to 90 |  |  |  | 2 | 27 | 0.45 | 1.2 |  |  |
| 101, 114, 134 |  |  | 1 in 2 | 0x15 | 101 | 0.3, 0.73 |  | 0.8 | 0.3 |
|  |  |  | 1 in 2 | 0x1b | 106 | 0.33, 0.66 |  | 0.8 | 0.3 |
|  |  | 0x15 |  | 0x16 | 102 | 0.2, 0.5 |  | 0.65 | 0.3 |
|  |  | 0x1b |  | 0x1c | 107 | 0.23, 0.36 |  | 0.6 | 0.3 |
|  |  | 0x16 |  | 0x17 | 103 | 0.36, 0.4 |  | 0.4 | 0.3 |
|  |  | 0x1c |  | 0x1d | 108 | 0.16, 0.33 |  | 0.45 | 0.3 |
|  |  | 0x17 |  | 0x1a | 121 | 0.73, 0.76, 1.1 sweep 0 to 256 in 0.16, 1.1 sweep 1024 to 768 in 0.16 | 1.8 |  |  |
|  |  | 0x1d |  | 0x20 | 122 | 0.3 sweep 1023 to 0 in 0.53, 0.16 sweep 1023 to 0 in 0.36 | 1.5 |  |  |
| 136, 140, 141 |  |  | 1 in 2 | 0x2f | 10 | 0.2, 0.53 |  | 0.6 | 0.35 |
|  |  |  | 1 in 4 | 0x33 | 10 | 0.2, 0.53 |  | 0.6 | 0.35 |
|  |  |  | 1 in 4 | 0x37 | 10 | 0.2, 0.53 |  | 0.6 | 0.35 |
|  |  | 0x2f | 1 in 3 | 0x30 | 111 | 0.33 | 0.66 | 0.5 | 0.35 |
|  |  | 0x2f | 1 in 3 | 0x30 | 112 | 0.3 | 0.76 | 0.6 | 0.35 |
|  |  | 0x2f | 1 in 3 | 0x30 | 113 | 0.43, 0.76 | 1.06 | 0.9 | 0.35 |
|  |  | 0x33 |  | 0x34 | 114 | 0.2, 1.03 | 1.46 | 1.35 | 0.35 |
|  |  | 0x37 |  | 0x38 | 115 | 0.2, 1.03 | 1.46 | 1.35 | 0.35 |
|  |  | 0x30 |  | 0x31 | 10 | 0.2, 0.53 |  | 0.6 | 0.35 |
|  |  | 0x34 |  | 0x35 | 10 | 0.2, 0.53 |  | 0.6 | 0.35 |
|  |  | 0x38 |  | 0x39 | 10 | 0.2, 0.53 |  | 0.6 | 0.35 |
|  |  | 0x31 |  | 0x2b | 134 | 0.5 | 1.3 |  |  |
|  |  | 0x35 |  | 0x2c | 135 | 1.03 sweep 256 to 1279 in 0.36 | 1.7 |  |  |
|  |  | 0x39 |  | 0x2d | 136 | 1.03 sweep 1792 to 769 in 0.36 | 1.7 |  |  |
|  | in a leap |  |  | 0x3b | 160 | 0.23 |  |  |  |

"In a leap" is a creature that is in the air from its leap, and "in flight" one that flies. A
record is that of [the monster table](../../formats/tables/data-tables.md), an instance the number of the
creature in its level, and a weapon the number of its item. A bite is flag `0x4` of the attacks
of the item, and the target's distance is in world units. Body types 4 and 5 play no action.
