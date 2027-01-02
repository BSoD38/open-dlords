# Launching effects

This page says what makes the game show each [effect](README.md). An effect starts with a request, which names its kind,
two places and what it belongs to. The page describes the request, the routines that send one, and [the reasons for each
kind](#kind-by-kind). Thirty-nine kinds are [never used](#the-kinds-that-nothing-launches).

**Source:** the code of the Collector's Edition (1.5C). Of the Steam code, only the delayed actions, the spells and the
weapons that shoot magic were read. The triggers and NPC scripts of both versions use the same effects.

| | 1.5C | Steam |
|---|---|---|
| Makes an effect of a kind | `0044fc60` | |
| Sends a request, and the routine that receives one | `004a7000`, `004a6f40` | |
| Adds a delayed action, and runs those that are due | `0044adf0`, `0044ae80` | `0045cff0`, `0045d0a0` |
| Removes the delayed actions of a type, and all of a creature | `0044ad70`, `0044ad00` | `0045cf70`, `0045cf10` |
| Queues a missile of a creature | `00421310` | `00424440` |
| Casts a spell | `00421550` | `00431e40` |
| Applies a spell that has no missile | `0041f7a0` | `00430270` |
| Shoots a weapon that shoots magic | `0042bd10` | `00437a40` |
| Uses an item | `00424070` | `00435460` |
| An attack lands, a shot or thrown item lands | `00426d60`, `00428ba0` | |
| Shows a hit effect by its number | `00426780` | |
| Shows the kind for a hit that does no damage | `00426340` | `00429290` |
| Puts an effect at a creature's body | `0041b340` | |
| Hurts a creature | `0041ba50` | `00427eb0` |
| Gives a creature a [condition](../statuses.md#the-conditions) | `0041dae0` | `00429c70` |
| Gives a creature a status, and puts the effect of one on it | `00451d60`, `00451c40` | `004667c0` |
| Hurts one creature of an area, and all those around a place | `0041cf30`, `0041d300` | |
| Launches an effect for an event or an NPC script | `004545a0` | |
| A trap goes off | `0053bd30` | |
| A prop breaks | `0053b420` | |
| An item is picked up | `0042a810` | |
| A player character under water | `00496ac0` | |
| A player character comes back to life | `00419890` | `00426de0` |
| A creature appears | `00465740` | `0047bb20` |

## The request that starts an effect

A request is a message of 88 bytes with the number 0x50. The game that makes a request runs it at once and, when
more than one player is in the game, sends it to the others.

| | |
|---|---|
| Kind | The number of the kind of effect |
| From | Where the effect starts |
| Orientation | Three axes, of what launched it |
| To | Where it goes, or the same place |
| Source | The object that launched it, or 0. A creature is `0x20000000` plus its number |
| Target | The object that it is aimed at, or 0 |
| Spell | The number of a spell that the effect carries, or -1 |
| A flag | 0 or 1 |
| Where on the source | `0x40000000` plus a [socket](../../formats/tables/attachment-table.md#sockets) of the source's body, `0x20000000` plus the number of an item, 0 or -1 |

The spell is what the effect does where it ends: the routine that [applies a spell](#spells) takes it from there. The
spell number is the number of a record of the game's [table of spells](../../formats/tables/character-tables.md#spells).

## Delayed actions

Many things that launch an effect do not send the request themselves. They add an action to a list of at most 255, with
a delay in seconds, and the game runs each action once its delay has gone by. An action has a creature, a second
creature or -1, a type and three numbers. These are the types that matter here:

| Type | What it does |
|---|---|
| 1 | An attack lands: the game works out [what it does](#hits-and-what-they-do) |
| 2 | A missile leaves a creature that is not of the player |
| 3 | A missile leaves a player character |
| 4 | [A prop breaks](#props-and-places) |
| 5 | A shot or thrown item [leaves](../combat/missiles.md#how-a-missile-flies). It is not an effect |
| 7 | Steam alone: a [spell without a missile](#spells) works |
| 20 | An effect at the creature, 16 units up. Only kind 113 is launched so |
| 43 | The emitter on a hand of the creature stops |
| 50 | A [sound](../audio.md#casts-and-effects) |
| 60 | An item shows in a socket of the creature, in place of what the socket showed: the arrow of a shot, a weapon to throw |

A creature that staggers, is held, dies or goes away loses all its actions but those of types 41 and 43.

**A missile** is queued with its kind, the number of its spell, a delay, an angle and the place on the creature where it
starts (`00421310`). When it is due the game works out how it is aimed:

- **By a creature** that is not of the player: the aim starts 128 units in front of the creature, 0.75 of its height up,
  and goes to 0.75 of the height of the second creature of the action. Past 2,048 units the aim is off by up to a
  sixteenth of the distance beyond that, along both axes of the ground. With no second creature the missile is aimed
  16,384 units ahead.
- **By a player character**: the aim starts 0.75 of the player's height up, and goes to the same height of the target
  that the player has by then, or 49,152 units along the player's view direction. The place that is aimed at is then
  taken 512 units nearer.
- **An angle** that is not 0 turns the aim to the side by that much, in units of 1,024 to a turn, before the aim strays.
- **Where it starts** is the [socket](#spells) that the missile is queued with, if it has one, and not the place that it
  is aimed from.

**In Steam** the target of a player is the one of the cast, or else the player's target of the moment, and the view
direction counts for 65,536 units. An action can also wait for the countdown of [a cast that damage puts
off](../spells.md#damage-during-a-cast): actions of types 3, 7 and 50 wait when they are queued that way, and a
creature's missile never does.

## Spells

The routine that casts a spell takes the first number of the spell's record and has a case for each number (`00421550`).
A spell with a missile queues it, and the missile carries the spell to where it ends. The missiles of 26, 128, 135 and
137 carry [other spells](#missiles-of-another-spell). Sixteen cases also put an emitter on one or both hands of the
caster for the time of the cast ([carried emitters](carried-emitters.md#a-spell-that-is-cast)).

| First number of the record | Kinds queued |
|---|---|
| 1 | 117 |
| 2 | 115 |
| 3 | 111 |
| 4, 85, 86 | 62 |
| 97 | 63 |
| 95 | 64 |
| 8 | 24 |
| 9 | 25 |
| 10, 20 | 67 |
| 13 | 36 |
| 15 | 126 |
| 16 | 115 from each hand |
| 18 | 124 |
| 19 | 133 |
| 21 | 134 |
| 24 | 88 |
| 26 | 124, then three of 111 |
| 30, 31, 32 | 29, 28, 27 |
| 33 | 23 |
| 35 | 31 |
| 36 | 137 from each hand |
| 37 | 32 |
| 38 | 33 |
| 43 | 90 |
| 65, 136 | 92 from each hand |
| 70 | 41 |
| 71 | 93 from each hand |
| 72 | 34 |
| 73 | 69 |
| 79 | Five of 26, a quarter to three quarters of a second apart, turned to one side and the other in turn |
| 83 | 105 from each hand |
| 119 | 91 |
| 128 | 94, then three of 42 |
| 129 | 35 |
| 134 | 42 |
| 135 | 134, then 32 |
| 137 | 31, then three of 23 |
| 138 | 89 |

### Missiles of another spell

The missiles that follow the first leave a quarter of a second apart. Of three, one is turned to one side, one not at
all and one to the other side, in units of 1,024 to a turn:

| Spell | First: kind, spell | Then: kind, spell | Turned |
|---|---|---|---|
| 26 | 124, 18 | Three of 111, 3 | -1 to -7, 0, 2 to 8 |
| 128 | 94, 129 | Three of 42, 134 | -7 to -13, 0, 7 to 13 |
| 135 | 134, 21 | One of 32, 37 | Not |
| 137 | 31, 35 | Three of 23, 33 | -1 to -7, 0, 2 to 8 |

The four later blasts of 79 are turned by 64 to 127, and carry spell 79.

### Where a spell's missiles start

A missile from the hands starts at sockets 0 and 1. Those are 21 and 22 for body type 37, and the other way round for
83. The beams of 24 and 138 start at socket 27, as does 83 from body types 63, 149 and 150. A breath starts at the first
hand of a player and at the mouth of a creature. In the last column, "13 of 29 and 50" means socket 13 for body types 29
and 50.

| Spell | Socket | Of body types |
|---|---|---|
| 8 | 7 | 13 of 29 and 50 |
| 9 | First hand | 7 of 52, 63, 149 and 150; 13 of 57 |
| 10, 20 | 7 | 13 of 29, 50 and 87 to 90; 25 of 43 |
| 18, 35 | 7 | 13 of 36, 69, 72, 74, 83, 87 to 90 and 146 |
| 21 | 13 | 7 of 63, 79, 149 and 150 |
| 26, 73, 129 | 7 | 13 of 36, 69, 72, 74, 83 and 146 |
| 37, 134 | None | 7 of 44 and 79; for 37 alone, 13 of 40 |
| 43 | 7 | 13 of 72; the first hand of 81 |
| 70 | First hand | 7 of 63, 85, 149, 150, 156 and 157; 13 of 36, 69, 72, 74, 83 and 146 |
| 119 | 7 | 13 of 72 |
| 128 | 7 | 13 of 83 |
| 135 | 7 | 13 of 40 |
| 137 | 7 | 13 of 36 and 146 |

These spells queue their missiles with no socket: 4, 19, 30 to 32, 38, 72, 79, 85, 86, 95 and 97.

### Spells without a missile

**A spell that calls a creature** (6, 17, 47, 50, 55, 58, 61, 64, 66, 69, 99, 103, 130 to 133, 139, 141) queues nothing.
The creature that it spawns appears with kind 65 at its place (`00465740`).

**Every other spell** is applied at once (`0041f7a0`). So is the spell that a missile carries, when the missile ends.
The routine that applies it has a case for each first number too. What the spell shows comes from what it does:

- A spell that gives a status shows [the kind of that status](#statuses-and-conditions).
- A spell that hurts around a place can show kind 102 on each creature that it hurts: the two routines that do the
  hurting show it when their caller asks for it (`0041cf30`, `0041d300`). Blast Nova, Fire Nova and Dispel Evil ask.
- Radiant Heal (90) launches kind 62 from the caster at each creature that it heals (`0041e400`).

[spells.md](../spells.md) says which spell gives which status, and how much it hurts.

### Whom a spell is aimed at

In the Collector's Edition every missile goes to the target of the cast, and so do spells 14, 34, 67, 77 and 80. The
other spells work at the caster.

In Steam:

- 4, 85 to 87, 91, 92, 94, 95, 97, 98, 100 and 101 go to a target on the side of the caster, and else to the caster
  (`00422490`).
- 11, 12, 14, 34, 45, 63, 67, 77, 79, 80, 84, 115 and 122 go to the target. A player that has no target casts them at
  the nearest enemy ahead (`00422460`).

### What Steam does differently

- **More kinds queued**: kind 23 from the first hand for spells 41 and 42, kind 27 for 88, kind 62 for 90, 91 and 100,
  kind 20 for 109 and 112, and kind 95 for 115.
- **When spells work.** A missile leaves at the end of the cast, and most spells without a missile work then too, by an
  action of type 7. [Some](../spells.md#how-long-it-takes-in-steam) work at the start.
- **More emitters on the hands.** They stop at the same point of the action as in the Collector's Edition, which comes
  later when the action is slowed down.

  | Spell | Kind of emitter | Textures | On |
  |---|---|---|---|
  | 41, 42 | 74 | 9, 10 | One hand |
  | 77 | 74 | 9, 10 | Both hands |
  | 72 | 87 | 124, 109 | Both hands |
  | 79 | 50 | 95, 106 | Both hands |
  | 88 | 58 | 110, 106 | Both hands |

## Weapons and items

**A weapon that shoots magic** uses one of its charges and queues a missile by the [kind of its
charges](../../formats/tables/item-table.md), both for a creature and for a player (`0042bd10`). Both versions have the
same table:

| Number | Kinds queued | Spell | After |
|---|---|---|---|
| 4 | 25 | 9 | 0 s |
| 5 | 24 | 8 | 0 s |
| 6 | 137 | 36 | 0.5 s |
| 7 | 115 | 2 | 0.5 s |
| 8 | 31 | 35 | 0 s |
| 9 | 35 | 129 | 0 s |
| 10 | Five of 126 | 15 | 0.5 s and an eighth of a second apart, turned by -18, 0, 18, 36 and 54 |
| 11 | Three of 126 | 15 | 0.5 s and a quarter of a second apart, turned by -12, 0 and 12 |
| 12 | 92 | 65 | 0.5 s |

The missile starts at the weapon and is aimed as the missile of a spell is. A shot takes the use time of the weapon, or
200 ms for a weapon that asks for no ammunition, plus the delay between the attacks of its bearer. A player plays action
51 for all but number 5, as do body types 7, 84, 107 and 116; other creatures stand still.

The same routine has one case of its own (`0042c121`, Steam `00437a40`). Item 215 in the hand of the creature with NPC
number 102 launches kind 21, without a spell, 0.7 s later and with sound 41. The missile flies at the last creature of
the level that has NPC number 103, which becomes the target of the bearer. With no such creature the routine only
queues sound 4 for 0.7 s later. [The last scene](../combat/immunities.md#shaduroth) is where this happens, when the
script of NPC 102 has him attack with [`fightfoe`](../npc-scripts.md#the-npc-itself).

**An item that is invoked** casts its spell through the routine above (`00424070`). An item with 1 for [its
invoking](../../formats/tables/item-table.md) is special, and only [the horn](../inventory.md#galdryns-horn) is one:
every use launches kind 128 from its user. In two segments it flies once at one creature, and otherwise 8,192 units
ahead.

**An item that blows up** when it is picked up, flag `0x100000`, shows kind 102 at its place and hurts everything around
(`0042a810`).

## Hits and what they do

**A hit that does no damage** throws sparks, kind 109, at a place and on no creature (`00426340`, Steam `00429290`).
That happens:

- when the creature that the hit lands on cannot be hurt,
- when that creature blocks it with a shield,
- in the Collector's Edition, when the armour stops it,
- in Steam, also when the skill Parry parries it.

An attack that misses, that the Collector's Edition has parried, or that gets through and does nothing throws none.

- **At a shield** the sparks are 128 units from the socket that holds it, towards the attacker's chest: socket 15 of a
  player's body, and for a creature the one that a table by its body type gives (`00425f00`). There the kind depends on
  what shields the target: 114 with status 27, 95 with 28, 96 with 29, and 118, 1,024 units higher, for body types 63,
  149 and 150.
- **Elsewhere**, and for a body type without such a socket, the sparks are some way from the target's feet towards the
  attacker's, and higher by three quarters of the attacker's height. The distance from the target's feet is:
  - 380 units,
  - 640 for body types 43 and 61,
  - 1,024 for 25, 40, 63, 87 to 90, 149 and 150,
  - 1,280 for 152.

  Body types 63, 149 and 150 have the sparks 768 units lower.

**A hit effect** is shown at the body of the creature that the attack lands on, 512 units towards the one that struck
(`00426780`, `0041b340`). The routine for an attack picks the number of the effect from the enchantment on the weapon,
from the kind of monster that strikes, or from the spell that the weapon carries. A shot or thrown item that lands does
the same.

| Number | Kind | | Number | Kind |
|---|---|---|---|---|
| 1 | 114 | | 6 | 68 |
| 2 | 118 | | 7 | 114 |
| 3 | 122 | | 8 | 125 |
| 4 | 125 | | 9 | 95 |
| 5 | 122 | | 10 | 96 |

The game shows a hit effect for an attack that hits, whatever damage it does, and for one that a shield or armour stops,
but not for one that misses or is avoided.

The number comes from the [strike effect](../combat/damage.md#extra-effects-of-a-hit) of a weapon that its bearer can use:
number 7 for strike effect 50, 2 for 57, 3 for 58, 6 for 74 and 8 for 85. There are 48 such weapons in either version.
Otherwise the claw of a creature has 1 for body type 10, 4 for 45 and 157, 5 for 57, 69, 72, 74 and 156, and 9 for 154.

A creature with status 28 that blocks an attack hurts the attacker, which shows kind 95 on the attacker.

**A creature that is hurt** shows a kind three quarters up its body and 212 units in front of it, by a number in its
record: 107 for 0, 108 for 1, 112 for 2, and nothing for any other (`0041ba50`). A player character shows 107. Four
causes of damage show nothing.

**A creature that dies** queues kind 113 for the moments when its body comes down, for some kinds of creature: once or
twice, between 0.75 and 4.03 seconds later. One kind of monster shows kind 120 as it dies (`00419710`). One attack of
two kinds of creature queues kind 113 as it lands.

## Statuses and conditions

When a creature gets a status that it does not have yet, the game puts an effect on it, at a socket of its body
(`00451d60`). The socket is 10, where a helm goes, for statuses 5, 8, 10 and 19, a hand or the shield where the table
says so, and 24 for the others. The effect lasts as long as the status.

| Status | Kind | | Status | Kind |
|---|---|---|---|---|
| 1 | 1 | | 14 | 49 |
| 3 | 77, on both hands | | 16 | 44 |
| 4 | 77, on one hand | | 19 | 17 |
| 5 | 14 | | 24 | 48 |
| 7 | 6 | | 25 | 46 |
| 8 | 15 | | 26 | 47 |
| 9 | 50 | | 27 | 37, at the shield |
| 10 | 13 | | 28 | 40 and 38, at the shield |
| | | | 29 | 38, at the shield |

The other statuses put no effect on the creature. Statuses 21 and 22 keep an
[emitter on its hand](carried-emitters.md#two-statuses).

In Steam, statuses 5 and 10 put nothing on the creature, and statuses 1, 4 and 11 put an emitter on its hand in place of
an effect: kind 50 with texture 95, 60 with 30 and 85 with 126. Status 6 puts kind 45 at socket 24, and status 3 the
same as in the Collector's Edition.

In the Collector's Edition, status 28 runs on into the code for status 29 and so launches kind 38 too, which [is
kept](kinds.md#models) by status 29 alone. Steam does not run on: its status 28 launches kind 40 alone (`004667c0`).

The routine that gives a creature a [condition](../statuses.md#the-conditions) puts a kind on it too (`0041dae0`): 12
for condition 0, 16 for 1, 10 for 2, 18 for 8 and 30 for 13. Those effects sit at socket 10, and that of condition 13 at
24.

The conditions are a list of their own and not the six types that a creature
[resists](../../formats/tables/data-tables.md#monsters-d6monsdat). The routine that gives a condition takes one of each
(`0041ddc0`). These pairs were read: conditions 0, 3, 8 and 13 are rolled against the resistance to petrification, 7
against gas and 12 against ice (`0041e8c0`, `0041f7a0`, `00425250`).

Steam's routine also launches kind 11 at socket 10 for condition 3 (`00429c70`), and a poison that gets stronger
launches kind 13 there (`004252b0`).

## Props and places

**A trap that goes off** launches a missile from 512 units above its prop at the creature that set it off (`0053bd30`).
[The effect that the trap rolled](../scene-logic.md#traps) picks the kind and the spell that the missile carries:

| Effect of the trap | Kind | Spell |
|---|---|---|
| 1, 2, 13 | 115 | 15 |
| 3 to 6 | 25 | 9 |
| 7, 10, 12 | 111 | 3 |
| 8, 9, 11 | 115 | 2 |

**A [prop that breaks](../prop-animation.md#a-prop-that-breaks)** launches a kind 512 units above it (`0053b420`). A
table of two entries gives the kind for the number at 0x32 of the prop's
[record](../../formats/tables/data-tables.md#props-d6propdat): kind 113 for the first entry and nothing for the second, each
with a sound.

**An event** of a level launches the effect that its trigger names ([scene
tables](../../formats/tables/scene-tables.md)). Six opcodes take an effect, a sound and a spell among their arguments
and [launch the effect as they run](../event-instructions.md#effects-sounds-and-lights) (`004545a0`):

| Opcode | Where |
|---|---|
| 38 | At a prop, a number of units above it |
| 66 | From a prop at the actor |
| 54, 75 | From a place to a prop |
| 78 | From a place to another |
| 97 | From a prop, 2,048 units along an angle |

Opcode 94 takes an effect too and launches nothing as it runs. Three routines launch the effect that a record of theirs
names, on a timer (`0045cec0`, `0045f260`, `0045f560`). The first routine is that of the
[spawners](../event-instructions.md#spawners) of opcode 94. The records of the third are [a table of the
executable](carried-emitters.md#a-prop-that-spins), three props of segment 46 that spin and launch kind 136. It is not
known what fills the records of the other two.

The triggers of the game name eight kinds: 113 and 121 with opcode 38, 33 and 123 with 78,
121 and 123 with 94, and 25, 124, 134 and 136 with 97. Opcodes 39 and 40, the
[pools and fires](../event-instructions.md#pools-and-fires), hurt the actor through the same
routine as a spell, and do not ask for kind 102.

**An NPC script** launches an effect at its NPC with [one of its commands](../npc-scripts.md). Every script of the game
that does this names kind 123.

**Three levels** have code of their own that launches kinds 96, 121, 123 and 125. Kinds 96 and 125 are those of
[the awards of Talendor](../scene-logic.md#the-relics-of-talendor).

## Other causes

- **Under water.** A player character whose head is under water, and who has breath left, shows kind 43 at its head
  every four seconds (`00496ac0`).
- **Back to life.** A player character that comes back to life shows kind 63 when the routine has somebody who brings it
  back. It shows kind 61 when there is nobody and the player loses a point of an attribute instead (`00419890`).
- **What an effect leaves.** Some kinds make another where they end: [the lit
  kinds](lights.md) leave 102, 116 or 127.

## Kind by kind

| Kinds | Launched by |
|---|---|
| 1, 6, 13 to 15, 17, 37, 38, 40, 44, 46 to 50, 77 | [A status](#statuses-and-conditions) |
| 10, 12, 16, 18, 30 | [A condition](#statuses-and-conditions) |
| 21 | [One item in one creature's hand](#weapons-and-items) |
| 23, 26 to 29, 32, 34, 36, 41, 42, 67, 69, 88 to 91, 93, 94, 105, 117, 133 | [A spell](#spells) |
| 24, 31, 35, 92, 126, 137 | A spell, and [a weapon that shoots magic](#weapons-and-items) |
| 25 | A spell, a weapon that shoots magic, [a trap and an event](#props-and-places) |
| 33, 124, 134 | A spell and an event |
| 43 | [A player character under water](#other-causes) |
| 61 | [A player character that comes back to life](#other-causes) |
| 62, 64 | A spell |
| 63 | A spell, and a player character that comes back to life |
| 65 | [A creature that a spell calls](#spells) |
| 68, 95, 114, 122 | [A hit effect](#hits-and-what-they-do) |
| 96, 125 | A hit effect, and the code of a level |
| 102 | A spell that hurts around a place, an item that blows up, and what a lit kind leaves |
| 107, 108, 112 | [A creature that is hurt](#hits-and-what-they-do) |
| 109 | [A hit that does no damage](#hits-and-what-they-do) |
| 111 | A spell and a trap |
| 113 | A creature that dies or lands an attack, a prop that breaks, and an event |
| 115 | A spell, a weapon that shoots magic and a trap |
| 116, 127 | What a lit kind leaves |
| 118 | A hit effect, and an attack that some body types block |
| 120 | One kind of monster that dies |
| 121 | An event, and the code of a level |
| 123 | An event, an NPC script and the code of a level |
| 128 | [An item that is special](#weapons-and-items) |
| 136 | An event |

## The kinds that nothing launches

No routine of 1.5C names these kinds, and no trigger or NPC script of either version:
2 to 5, 7 to 9, 11, 22, 39, 45, 51 to 55, 60, 70 to 76, 78, 97 to 101, 103, 104, 106,
110, 129 to 132 and 135.

Among them are five missiles, the second burst, two kinds that are only emitters, and the beam that lasts: [that
beam](beams.md#beams) has no end of its own, and nothing in the game starts it. An event or a script could name any of
these kinds.

## Open points

- The code of Steam for attacks, statuses, props and places.
- Where the number of a hit effect comes from in each case.
- Event opcodes 54 and 94, and what fills the records that launch an effect on a timer.
