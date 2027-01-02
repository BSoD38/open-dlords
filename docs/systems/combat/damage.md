# What a hit does

This page explains the damage of a hit and everything that comes with it. The rules are those of the Collector's Edition
unless the page says otherwise.

Part of [combat](README.md), which lists the other pages on the subject.

## Damage

The game takes the damage off the target's hit points (`0041ba50`). The Defender makes the damage a fifth less, and The
Protector a tenth. Resistance does not count against an attack. A creature dies at 0 hit points. There is no state in
between. With The Angel, the hit points stop at 1.

## Extra effects of a hit

A weapon has up to four effects that a hit may add. Each has a chance and a strength (field 0x8A of the item). The
effects are these:

- 1: sleep
- 2 and 3: stun
- 4: paralysis
- 5: fear
- 6: blindness
- 7: poison
- 8: disease
- 9: frost
- 11: vines
- 12: stone
- 13: a killing blow
- 15: bleeding

Effects 10 and 14 do nothing in either version. Only a hit that does damage can add an effect. Each effect happens when
random below 100 is below its chance. The strength is a time in seconds, except for poison, where it is the level of the
poison:

| Effect | Resisted as | Does |
|---|---|---|
| 1 | Petrification, by the contest of levels | Sleep |
| 2, 3, 4 | Petrification | Paralysis, with action 143, 149 or 157 |
| 5 | Petrification, by the contest | Fear |
| 6 | Petrification | Blindness |
| 7 | Poison, drawn once | [Poison](../statuses.md#poison) |
| 8 | Poison | Disease, when random below 100 is below what is left of 50 |
| 9 | Ice, as [any frost](../statuses.md#the-conditions) | Frost |
| 11 | Petrification, then what is left again by the contest | Vines, on a target that is not in vines yet |
| 12 | Petrification, by the contest | [Stone](../statuses.md#the-conditions) |
| 13 | [Has its own rule](#the-killing-blow) | A killing blow |
| 15 | Nothing | [A wound](../statuses.md#fire-and-wounds); monsters of the types 2, 3, 4 and 15 never get one |

When a hit gives the target a condition that it already has, the times are not added. The condition lasts for the longer
of the new time and the time that is left.

Some monsters paralyse with any weapon, one time in four:

- A monster of body type 8 or 35 paralyses for 3 seconds.
- A monster of body type 69, 72, 74, 79 or 83 paralyses for 5 seconds, with action 149.

Effects 2, 3, 4 and 9 of the weapon take the place of this paralysis. The last one of these effects counts.

Some player skills and heraldries add effects too. Here k is the level of the skill and c is the chance of the weapon's
own effect:

- **Inflict Wounds** bleeds and **Crushing Blow** stuns, with c + 3 × k + 5 %, 50 at the most.
- The Conqueror and The Vixen add 25 and 10 % of fear.

**A weapon with a strike effect** (field 0x5C) burns or freezes the target and shows [a visual
effect](../effects/launching.md#hits-and-what-they-do). Any creature can use it. A player needs a level of Magic
Weaponry (skill 34, in Steam 25) that is at least the item's level. On some body types, the attack of a
[claw](../../formats/tables/item-table.md#attack-flags) has such an effect of its own.

| From | Number shown | Sprite of the fire | Frost |
|---|---|---|---|
| Strike effect 50 | 7 | 95 | |
| 57 | 2 | 116 | |
| 58 | 3 | 110 | |
| 74 | 6 | | 250 ms × (the item's level + 2); the level counts as 4 for a creature and for an item without one |
| 85 | 8 | 126 | |
| Claw of body type 10 | 1 | 95 | |
| 45, 157 | 4 | 126 | |
| 57, 69, 72, 74, 156 | 5 | 110 | |
| 85 | None | | 3 seconds |
| 154 | 9 | 30 | |

The target resists such a fire with its resistance to fire. Let h be half the damage, 1 at the least. The strength of
the fire is h, and it lasts 250 × (h + 6) ms, 5 seconds at the most. In Steam, h is worked out from the damage before
armour, and the fire lasts 6 seconds at the most. A missile sets the same fire.

## A spell on the weapon

Spells 7, 96, 107 and 117 enchant the creature that holds a melee weapon, not the weapon itself. So:

- the spell stays when the creature takes another weapon,
- it ends when its time is up, or when the creature dies,
- a later spell of this kind takes its place.

Missiles do not get this bonus. The table of these spells is at `009694e0`, in Steam at `00b53bc0`:

| Spell | S | Damage | Number shown | Sprite of the fire | Seconds in Steam |
|---|---|---|---|---|---|
| 7 | +10 | +50 % | 1 | 95 | 60 |
| 96 | +20 | +35 % | 10 | 115 | 30 |
| 107 | +5, Steam +10 | +20 %, Steam +25 | 9 | 30 | 30 |
| 117 | As 107 | As 107 | 9 | 30 | 20 |

A claw, and a strike effect that the wielder can use, replace the spell's number shown and its sprite of the fire.

## The killing blow

**A critical hit can kill the target outright.** When it does not kill, it does no extra damage.

The chance of a critical hit is 2 × k + 8 %, 35 at the most. Here k is the level of Critical Strike, or of Hawkeye for a
missile. The Eagle, The Four Winds and The Serpent add 5 each. A critical hit then works like this:

1. X = 125 − the target's hit points, not below 0, − 2 × the target's level.
2. X is lowered by a percentage of itself: half the target's resistance to petrification.
3. The target dies when random below 150 is below X.

So a target with 125 hit points left cannot be killed that way.

## Stagger

Damage staggers its target. A stagger breaks off the target's spell and any attack that it has under way.

Small damage does not stagger a target that already took damage in the last three seconds. Damage is small when it is
not above random below the hit points left, + 2. Iron Will first takes random below the skill + 2 off the damage.

A big creature is one of the [body types](swings.md#the-guard) whose attacks are felt even when they are stopped. A big
creature ignores damage below 5 + random below 5. Its own attacks stagger their target, no matter how recently the
target was hurt.

**A creature that steps back.** Sometimes the damage is too small to stagger a creature within those three seconds.
The creature then steps back one time in three (`0041ba50`), if both of these are true:

- The attacker is the creature's target, or has the creature as its target.
- The creature stands, walks, or is kept from walking by its own attack.

The attack then no longer keeps the creature from walking. The creature takes a [step
back](../creature-behaviour.md#holding-back-and-stepping-aside) and thinks about its next step a quarter of a second later. The
wait before its next attack goes on.

How heavy a stagger is depends on n. n is how often the damage can be divided by 3 before nothing is left, 6 at the
most:

| n | Stagger | For |
|---|---|---|
| 0, 1 | light | 100 × (n + 1) ms |
| 2 | light or medium, one time in two each | 300 or 500 ms |
| 3 | medium or heavy, one time in two each | 600 or 1,200 ms |
| 4 to 6 | heavy | 100 × (n + 9) ms |

A creature does nothing else during a stagger, and plays action 11 however heavy the stagger is. A player is treated
differently:

- With a light stagger, the player goes on with what it is doing and plays action 138 over that. The player only has to
  wait that long before the next attack.
- A medium stagger holds the player as a stagger holds a creature.
- A heavy stagger also holds the player, with action 139.

**Knockdown.** A goblin or a goblin mage (body types 20, 31 and 155) that staggers with an n above 1 is knocked down one
time in two. It plays action 76 and lies for 1.75 seconds. A borloth (body type 73) that staggers with an n of 4 or more
is knocked down one time in three, for 4 seconds.

## Knockback

A hit that does damage pushes its target straight away from the attacker. The hit that kills the target pushes it too.
The game works out how hard the push is from the damage:

1. The push is 128 × the damage + 3,072 or 1,536, 5,120 at the most. The 3,072 is for a player, for the body types of
   the table below, and for damage that nobody does. The 1,536 is for any other creature.
2. A big attacker pushes harder:

   | Body type of the attacker | More |
   |---|---|
   | 41 | 1 |
   | 16, 44, 63, 149, 150 | 1,024 |
   | 8, 34, 40, 46, 51, 73, 147, 148, 151 | 2,048 |
   | 25, 35, 36, 61, 69, 72, 74, 79, 83, 146, 152 | 3,072 |

3. A big target gets only a share of the push, the same share as for [a blast](../event-instructions.md#pushing-creatures-away).
   Body types 149 and 150 get a sixteenth as well. A hit also does not push the body types and the records that a blast
   does not move.
4. The push loses 0.08 % for each unit of the target's weight. At most 200 units of weight count. Every player weighs
   150.
5. Some moves have two plain hits. The first pushes by half its damage, rounded down. It does not push at all when a
   shield blocks it or armour stops it. The second pushes in full, and so does every hit of a sweep (`00426d60`, by a
   flag that `0042cbb0` puts on the hit; Steam `0042b0d0`, `004389d0`).

The result is a speed. It carries the target on and wears off as the speed from a blast does. A light hit of a player on
a goblin pushes the goblin some 1,200 units. A light hit of a goblin on a player pushes the player some 600 units.

On the ground nothing lifts the target. In water the target goes half as far. Walls stop it.

**An attacker whose record has the flag `0x4000` pushes nobody.** A big attacker also pushes with an attack that a
shield blocks or armour stops. The push then uses the damage that the attack would have done.

## Area damage

Traps, spells and things that burn on the ground damage an area. A target within an inner radius takes the whole damage.
Further out, the damage goes down in a straight line to 0 at the outer radius. The game rolls the damage for each
target. Without a falloff, everybody up to 2,048 beyond the radius gets the whole damage.

**Shields.** A raised shield stops the damage when it faces the point of the damage to within 160 units of angle, where
1,024 units are a full turn. It does not stop poison or gas. For a few spells the shield has to face the caster instead.
Statuses 27, 28 and 29 count as a shield too.

In the Collector's Edition nothing gets past a shield. In Steam some damage can (`004296c0`). The shield stops all of it
with a chance of 10 × (the tenth of its condition + 1) percent, or when random below the damage is below its rating n.
For a status, n is 5. Otherwise random below n + 1 is taken off the damage n times.

**Resistance** comes next:

1. R is the target's resistance to the type of damage. A player's R is the sum of what the player's race, worn items and
   [heraldries](../character-growth.md#the-heraldries) give, 100 at the most. The record of a shield does not count.
   In the Collector's Edition, the only weapon that counts is the one in the main hand.
2. Status 12 adds 30. A ward (statuses 16, 24, 25 and 26) makes R at least 90 + random below 20, less random below
   10 × Spellfire of the attacker. Status 16 does not ward against poison or gas. Status 13 makes R 100 against fire.
3. Body type 83 and the monsters 733 and 735 get through a player's resistance: R is 95 at the most, less random below
   20.
4. At an R of 100 nothing gets through.
5. This step is for a condition, not for damage. R − random below the attacker's level + random below the target's
   level. In Steam, R instead grows by a tenth of itself for each level that the target is above the attacker, and
   shrinks in the same way for each level below.
6. R is 95 at the most. R / 2 + random below R / 2 percent are taken off. When nothing is left, the result is random
   below 2.

So a resistance of 40 % takes off 20 to 39 %. Three things are special:

- Damage without a type is not resisted.
- Status 23 lets nothing through.
- Nothing that a player does damages [monster 659](immunities.md).

**Drain Life** gives a player hit points back when the player does damage. The chance is 10 + skill × damage percent.
The player gets back 1 + random below the skill, a third of the damage + 1 at the most. Steam adds random below the
skill once more. Of damage in an area, only a half and random below a half count. Drain Life works with this kind of
damage and never with an attack.

## Wear

- **Armour** can wear when a hit of 2 or more damage reaches it, whether or not the armour stops the hit. It wears half
  of those times. Only one piece wears at a time: the torso 35 %, the legs, the shoulders and the helmet 15 each, the
  gloves 10, the boots and the belt 5. If the player does not wear the piece that was picked, its share goes to the next
  piece in that order. Nothing wears when no piece comes after it. Robes never wear.
- The armour piece loses durability, and breaks, by the two rules for shields below. Here n is the piece's rating, plus
  a random number below 3, minus another one, 1 at the least.
- **A shield** wears when the damage that it blocked is above its rating n. The game takes n random numbers off the
  damage: one below 2, one below 3, and so on, but the damage stays at least 2. The shield loses a random number below
  the damage that is left.
- When a shield has lost any durability, it may break. With c left of its durability d, the game draws a number below d.
  **The shield breaks** when that number is d / 2 + c or more. It also breaks when nothing is left. So a shield that is
  not yet half worn never breaks from this draw. A broken shield is gone from the arm and from the pack, or from the
  creature.
- A shield's record may resist a type of damage by R percent. Damage of that type then wears the shield less, by R / 2 +
  random below R / 2 percent. From an R of 100 on, it does not wear the shield at all. This is so in both versions. An
  attack has no type.
- Anything with no durability left breaks. **Weapons never wear.** The shields of body types 25, 40, 43, 61, 63, 87 to
  90, 149, 150 and 152 never wear either, in both versions.
