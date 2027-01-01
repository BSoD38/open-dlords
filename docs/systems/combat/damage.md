# What a hit does

The damage of a hit and everything that comes with it, in the Collector's Edition unless it says otherwise.

Part of [combat](README.md), which lists the other pages on the subject.

## Damage

`0041ba50` takes the damage off: The Defender takes a fifth less and The Protector a tenth.
Resistance does not count against an attack. At 0 hit points the creature dies; there is no
state in between. The Angel stops at 1.

## What a hit may add

A weapon has up to four effects, each with a chance and a strength (0x8A of the item): 1 sleep, 2
and 3 stun, 4 paralysis, 5 fear, 6 blindness, 7 poison, 8 disease, 9 frost, 11 vines, 12 stone, 13 a
killing blow and 15 bleeding. Effects 10 and 14 do nothing in either release. Each comes when random
below 100 is below its chance, and only from a hit that does damage. The strength is in seconds, but
for the level of a poison:

| Effect | Resisted as | Does |
|---|---|---|
| 1 | Petrification, by the contest of levels | Sleep |
| 2, 3, 4 | Petrification | Paralysis, with action 143, 149 or 157 |
| 5 | Petrification, by the contest | Fear |
| 6 | Petrification | Blindness |
| 7 | Poison, drawn once | [Poison](../statuses.md#poison) |
| 8 | Poison | Disease, when random below 100 is below what is left of 50 |
| 9 | Ice, as [any frost](../statuses.md#the-conditions) | Frost |
| 11 | Petrification, and what is left again by the contest | Vines, for one that has none |
| 12 | Petrification, by the contest | [Stone](../statuses.md#the-conditions) |
| 13 | [In its own way](#the-killing-blow) | A killing blow |
| 15 | Nothing | [A wound](../statuses.md#fire-and-wounds), for no monster of the types 2, 3, 4 and 15 |

A hit makes a condition last for the longer of its time and what is left, and does not add to it. A
monster of body type 8 or 35 paralyses for 3 seconds with any weapon one time in four, and one of 69, 72,
74, 79 or 83 for 5 with action 149. Effects 2, 3, 4 and 9 of the weapon take the place of that, and the
last one of them counts.

Of the skills of a player, k being the level and c the chance of the weapon's own effect:

- **Inflict Wounds** bleeds and **Crushing Blow** stuns, with c + 3 × k + 5 %, 50 at the most.
- The Conqueror and The Vixen add 25 and 10 % of fear.

**A weapon with a strike effect** (0x5C) works for a creature, and for a player whose Magic
Weaponry (skill 34, 25 in the Steam release) reaches the item's level: a burn or a frost, and
[an effect that shows](../effects/launching.md#hits-and-what-they-do). The attack of a
[claw](../../formats/tables/item-table.md#attack-flags) has such an effect of its own on some body types.

| From | Number shown | Sprite of the fire | Frost |
|---|---|---|---|
| Strike effect 50 | 7 | 95 | |
| 57 | 2 | 116 | |
| 58 | 3 | 110 | |
| 74 | 6 | | 250 ms × (the item's level + 2); a creature, and an item without a level, count 4 |
| 85 | 8 | 126 | |
| Claw of body type 10 | 1 | 95 | |
| 45, 157 | 4 | 126 | |
| 57, 69, 72, 74, 156 | 5 | 110 | |
| 85 | None | | 3 seconds |
| 154 | 9 | 30 | |

A fire is resisted as fire. With h half the damage, 1 at the least, its strength is h and it lasts
250 × (h + 6) ms, 5 seconds at the most; in the Steam release h goes by the damage before armour,
and it is 6 seconds at the most. A missile sets the same.

## A spell on the weapon

Spells 7, 96, 107 and 117 enchant whoever holds a melee weapon and not the weapon: the
spell stays when another is taken, ends with its time or with death, and a later one takes its place.
Missiles have nothing of it. The table is at `009694e0`, in the Steam release at `00b53bc0`:

| Spell | S | Damage | Number shown | Sprite of the fire | Seconds in Steam |
|---|---|---|---|---|---|
| 7 | +10 | +50 % | 1 | 95 | 60 |
| 96 | +20 | +35 % | 10 | 115 | 30 |
| 107 | +5, Steam +10 | +20 %, Steam +25 | 9 | 30 | 30 |
| 117 | As 107 | As 107 | 9 | 30 | 20 |

A claw and a strike effect that the wielder can use take the place of its number and its fire.

## The killing blow

**A critical hit kills outright**, and does no more damage when it does not. Its chance is
2 × k + 8 % with Critical Strike, or Hawkeye for a missile, 35 at the most; The Eagle, The
Four Winds and The Serpent add 5 each. Then:

1. X = 125 − the target's hit points, not below 0, − 2 × its level.
2. X less its share of the petrification resistance, half of it in percent.
3. The target dies when random below 150 is below X.

So who has 125 hit points left cannot be killed that way.

## Stagger

Damage staggers its target, which breaks off its spell and the attack that it has on its way.
Within three seconds of the last damage it does not when the new damage is small (not above
random below the hit points left, + 2). Iron Will takes random below the skill + 2 off first. A
big creature, of the [body types](swings.md#the-guard) whose attacks are felt though they are stopped,
ignores damage below 5 + random below 5, and its own attacks stagger their target however
lately it was hurt.

**A creature that steps back.** When the damage is too small to stagger a creature within those
three seconds, it steps back one time in three (`0041ba50`): if the attacker is its target or
has it for a target, and it stands, walks or is kept from walking by its own attack. That attack
keeps it no longer, it takes a [step back](../creature-behaviour.md#steps-aside-and-back), and
thinks of its next step a quarter of a second later. Its wait goes on.

How heavy the stagger is goes by n, how often the damage can be divided by 3 before
nothing is left, 6 at the most:

| n | Stagger | For |
|---|---|---|
| 0, 1 | light | 100 × (n + 1) ms |
| 2 | light or medium, one time in two each | 300 or 500 ms |
| 3 | medium or heavy, one time in two each | 600 or 1,200 ms |
| 4 to 6 | heavy | 100 × (n + 9) ms |

A creature does nothing else for that time, and plays action 11 whatever the stagger is. A
player with a light one goes on with what it does, plays action 138 over that, and only
waits that long before its next attack. A medium one holds it as it holds a creature, and a
heavy one does the same with action 139.

**Knockdown.** A goblin or a goblin mage (body types 20, 31 and 155) that staggers with an n
above 1 is knocked down one time in two, action 76, and lies for 1.75 seconds. A borloth (body
type 73) is with an n of 4 or more one time in three, for 4 seconds.

## The push

A hit that does damage, the killing one too, pushes its target straight away from the attacker.
How hard, from the damage that it does:

1. 128 × the damage + 3,072 for a player, for the body types of the table and for damage that
   nobody does, or 1,536 for any other creature, 5,120 at the most.
2. More for a big attacker:

   | Body type of the attacker | More |
   |---|---|
   | 41 | 1 |
   | 16, 44, 63, 149, 150 | 1,024 |
   | 8, 34, 40, 46, 51, 73, 147, 148, 151 | 2,048 |
   | 25, 35, 36, 61, 69, 72, 74, 79, 83, 146, 152 | 3,072 |

3. A big target takes a share of it alone, that of [a blast](../event-instructions.md#a-blast), with a
   sixteenth for body types 149 and 150 as well. The body types and the records that a blast does
   not move are not pushed by a hit either.
4. 0.08 % goes for each unit of the target's weight, of which 200 count at most. A player
   weighs 150, whoever it is.
5. Of a move with two plain hits, the first pushes by half its damage, rounded down, and not at
   all when a shield blocks it or armour stops it. The second pushes in full, and so does every
   hit of a sweep (`00426d60`, by a flag that `0042cbb0` puts on the hit; Steam `0042b0d0`,
   `004389d0`).

What is left is a speed, which carries the target on and wears off as a blast's does: some
1,200 units for a light hit of a player on a goblin, and 600 for one of a goblin on a player.
On the ground nothing lifts the target, in water it goes half as far, and walls stop it. **An
attacker whose record has the flag `0x4000` pushes nobody.** A big attacker pushes with an
attack that a shield blocks or armour stops as well, by the damage that it would have done.

## Area damage

Traps, spells and what burns on the ground: whole within an inner radius, then straight down
to 0 at the outer one, with a roll for each target. Without a falloff everybody up to 2,048 beyond the
radius gets the whole.

A raised shield within 160 of 1,024 of the point stops it, but for poison and gas. For a few spells
it has to face the caster. Statuses 27, 28 and 29 are a shield too. In the Collector's Edition
nothing gets past it. In the Steam release (`004296c0`) it stops all with a chance of 10 × (the
tenth of its condition + 1) percent, or when random below the damage is below its rating n, 5 for a
status. Else random below n + 1 comes off n times.

Then the resistance:

1. R is the target's number for the type. That of a player is the sum of its race, of the items that
   it wears without the record of a shield, and of [its
   heraldries](../character-growth.md#the-heraldries), 100 at the most. In the Collector's Edition only
   the weapon in the main hand counts.
2. Status 12 adds 30. A ward (statuses 16, 24, 25 and 26) makes it 90 + random below 20 at the
   least, less random below 10 × Spellfire of the attacker. Status 16 is none against poison and gas.
   Status 13 makes it 100 against fire.
3. Body type 83 and the monsters 733 and 735 get through a player's: R is 95 at the most, less
   random below 20.
4. At 100 nothing gets through.
5. For a condition, not for damage: − random below the attacker's level + random below the
   target's. In the Steam release a tenth of R more for each level that the target is above the
   attacker, or less.
6. R is 95 at the most, and R / 2 + random below R / 2 percent come off. When nothing is left it is
   random below 2.

So 40 % of resistance takes off 20 to 39 %. Damage without a type is not resisted, status 23 lets
nothing through, and nothing that a player does damages monster 659.

**Drain Life** gives a player back 1 + random below the skill, a third of the damage + 1 at the
most, with a chance of 10 + skill × damage percent. In the Steam release it adds random below the
skill once more. Of damage in an area only a half and random below a half count. It works here and
never with an attack.

## Wear

- **Armour** wears half the times that a hit of 2 or more reaches it, whether or not it stops the
  hit. One piece of it does: the torso 35 %, the legs, the shoulders and the helmet 15 each, the
  gloves 10, the boots and the belt 5. The share of a piece that is not worn goes to the next in
  that order, and nothing wears when none comes after it. Robes never wear. The piece loses its
  durability, and breaks, by the two rules of a shield below, with n its rating, one random number
  below 3 more and another less, 1 at the least.
- **A shield** wears when the damage that it blocked is above its rating n. A random number below 2,
  one below 3, and so on, n of them, come off the damage, down to 2 at the least. It loses a random
  number below what is left.
- Of a shield that has lost anything, with c left of its durability d, a number below d is drawn:
  **it breaks** when that is d / 2 + c or more, and when nothing is left. So one that is not yet half
  worn never does. It is gone from the arm and from the pack, or from the creature.
- Damage of a type that the record of the shield resists by R percent wears it less by R / 2 +
  random below R / 2 percent, and not at all from 100 on, in either release. An attack has no type.
- What has no durability left breaks. **Weapons never wear.** Nor do the shields of body types 25,
  40, 43, 61, 63, 87 to 90, 149, 150 and 152, in either release.
