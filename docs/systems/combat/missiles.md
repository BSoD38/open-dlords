# Shooting and throwing

This page explains how creatures and players use bows and thrown weapons, and how a missile flies and hits.

Part of [combat](README.md), which lists the other pages on the subject.

## How a missile hits

A missile's hit works like an attack, with these changes:

- The damage, accuracy and effects are those of the arrow, not those of the bow.
- S is the skill with the bow or the throw, plus what the gear adds. It is one less for each 3,072 units that the target
  is too far away. "Too far" means beyond the range of the item that flies (the arrow's range, not the bow's) plus 1,024
  for each level of the skill.
- The Parry skill counts once, and the defender's heraldries count by half. A creature that is the target has parry and
  armour 10 less.
- A blind attacker has S −15. The attacker's statuses count for nothing. Statuses 9 and 12 of the target count for
  nothing either, but vines count. The other things that are wrong with the target count as in an attack.
- **The damage is the roll alone.** Strength, the damage of the gear, statuses, the type of the target and Backstab add
  nothing. The only addition is the 25 % of The Hunter.
- A missile flies on through [four NPCs](immunities.md) as if they were not there, and a player's missile through
  monster 659.
- Beyond 2,048 units the aim is off by up to ((distance − 2,048) − 512 × k) / 8 on each axis. Here k is twice the skill
  for a player, and the level + 2 for a creature.

A missile causes no [wear](damage.md#wear): neither to the shield that blocks it nor to the armour that it reaches. In
Steam a missile wears both.

Only two missiles push: items 324 and 356. Item 356 is the spear of the goblin ballista. When one of these two is
blocked or stopped, it makes its target stagger and [pushes](damage.md#knockback) it by the roll of its damage. When it
hits, it pushes by half of that.

## Which weapon a creature holds

A creature has a melee weapon (gear placement 1). It may also have a ranged weapon (placement 6): a bow or a weapon to
throw. Every time the creature is about to pick what it does to its target, the game decides which of the two weapons is
in its hand (`00419360`, Steam `0041f6c0`).

**The ranged weapon** can be used if all of this is true:

- The target is no nearer than the reach of the item (field 0x4E). Item flag `0x20000` removes this condition.
- The target is no farther than the range of the item (field 0x56).
- A bow whose arrows are counted has at least one arrow. Nothing takes an arrow away from a creature.
- The creature does not have flag 8 in its flags at `+0x400` (Steam `+0x5E8`). It is not known what sets that flag.

**The melee weapon** can be used on a target that is [near
enough](../creature-behaviour.md#going-after-somebody) to hit. This has a test of its own (`0053afd0`, Steam
`0056e050`), which takes 960 off in both versions. Item 365 also cannot be used on a target that is nearer than the
item's own range.

The ranged weapon is in the hand when it can be used and the melee weapon cannot. In every other case the melee weapon
is in the hand. A creature with no melee weapon keeps the ranged weapon in its hand from the first time it took it.

For example, a short bow has a reach of 2,560 and a range of 16,384. So a goblin with a short bow shoots at a target
between those two distances, and takes its blade again when somebody comes nearer.

**A second melee weapon** (gear placement 2) is carried by 65 of the [records of this
game](../../formats/tables/data-tables.md). An example is the bite of a hound, a rat or a ghoul, beside its claws. The
creature attacks with the second weapon instead of the first one time in three (`0042cbb0`, Steam `004389d0`). The game
rolls for this only when the creature starts a combo and is near enough to hit with the second weapon, by the test above
with the reach of that item. Body type 16 never uses the second weapon for the attack of its leap.

The attack then uses the second item (`00426d60`): its roll of damage, its reach, its claws or its bite, its stance and
what a hit of it shows. The accuracy is the creature's own with either weapon. The 10 less of a second weapon applies to
players only. Body types 69, 72 and 74 start their combos [with other styles](moves.md) when they have a second weapon.

When the weapon changes (`00418f80`, Steam `0041f170`), the new weapon shows in the hand at once if the item has flag
`0x200`. The change also drops the actions that were going to show an item in socket 0 or 1. The hand is socket 0. For a
weapon to throw, the hand is socket 1 with body type 77 and socket 7 with body type 61. Body types 40 and 79 are not
shown a weapon to throw, because their throw brings it out.

## How a creature shoots and throws

What happens when a creature attacks depends on the kind of weapon in its hand: a bow (`0042c1e0`, Steam `00437f40`) or
a weapon to throw (`0042c620`, Steam `004383c0`). The creature has to be free to act, and it needs **a clear line** to
its target (`004299b0`, Steam `004263b0`). The line runs from 0.75 of the creature's height to 0.75 of the target's
height. The world blocks the line. So does any object within 384 units of the line that is neither the target nor a
player character. Without a clear line nothing happens, and no wait is set.

**A bow.** The arrow is the projectile of the bow (field 0x74 of the item, in Steam 0x7A). A bow that names no
projectile shoots nothing. The arrow shows in socket 1, the creature plays action 61, and the arrow leaves:

| Body types | The arrow shows after | Leaves after |
|---|---|---|
| 14, 54 to 56, 78, 80 to 82, 133 to 135 | 0.3 s | 0.6 s |
| 38, 57 | 0.3 s | 1.0 s |
| Any other | 0.5 s | 0.933 s |

**A throw.** The creature plays action 60. The hand is socket 26 for body type 40, socket 1 for body type 77, socket 7
for body type 61 and socket 0 for the others. A weapon that the hand does not show yet appears after 0.01 s, or after
0.43 s with body type 79. The weapon appears in the hand again 1.0 s after the start of the throw, 2.75 s with body type
61, and never with body types 40 and 79.

| Body types | The weapon leaves after |
|---|---|
| 22 | 0.525 s |
| 38, 57 | 0.63 s |
| 40 | 0.8 s |
| 61 | 1.73 s, and the creature is busy for 3 s |
| 79 | 1.36 s |
| 77, 78, 80 to 82, 100, 109, 114, 133 to 136, 140 to 144 | 0.43 s |
| Any other | 0.6 s |

Body type 40 needs two attacks for a throw. While it has no weapon in its hand, the routine that picks what it does lets
it attack only one time in ten, and asks again 500 ms later. That first attack makes the weapon appear after 0.5 s,
plays action 56, sets a wait of at least 600 ms and throws nothing. The next attack throws.

[The sounds of attacks](../audio.md#attacks) lists the sounds of a shot and of a throw.

## How a player shoots and throws

The same two routines handle a player's shots and throws. A player has one set of times, whatever its body type:

| | Action | The item shows after | Leaves after | Added to the wait |
|---|---|---|---|---|
| A bow | 61 | 0.3 s, the arrow | 0.6 s | 700 ms |
| A throw | 60 | 1.0 s, the weapon again | 0.43 s | 600 ms |

One throw in two plays action 56 instead of 60, with the same times. This engine always plays action 60.

A player whose character sheet has body type 1 shoots with the times of any other creature, and the bow adds 1,166 ms to
the wait. No body type of a player is 1.

**Nothing is used up.** The routine that checks for ammunition always answers yes (`0042bb00`, Steam `00437850`), and no
shot or throw takes anything out of the pack. A bow shoots the arrow that its record names for as long as the player
holds the bow. A weapon to throw is back in the hand after 1.0 s, and the weapon that flew lies where the world stopped
it.

**The target** is the enemy ahead:

- The Collector's Edition picks the target when the missile leaves. It takes the same creature as [the stance of a
  fight](swings.md#the-weapon-and-its-stance) does, within 24,576 units (`00494910`).
- Steam uses [the target that the player has](../ui/hud.md#who-is-the-target). A shot may start without a target within
  the range of the weapon in the hand. The enemy ahead within that range then becomes the target (`004a9e60`).

With no target, the missile flies in the direction that the player faces, 32 units of angle above where the player
looks. Nothing throws its aim off.

A player needs no clear line. For [the aim](#how-a-missile-hits), a player's k is twice the skill with the item that flies.

## How a missile flies

**A missile leaves** the hand through a [delayed action](../effects/launching.md#delayed-actions) of type 5 (in
`0044ae80`, Steam `0045d0a0`). The game takes the object that the socket shows. When the socket shows nothing, nothing
flies. The missile starts where that object is, in the hand.

The missile is aimed at the target's position, 0.75 of the target's height up, with the error [above](#how-a-missile-hits). The
aim point is then moved 512 nearer to the point at 0.75 of the shooting creature's own height.

The missile's model lies along its flight path. The models 19, 793, 825, 826 and 891 to 895 of thrown weapons are
pitched a quarter of a turn more, and model 1213 is turned another way. The speed of a missile is 16,384 units a second,
whatever shot or threw it.

**A missile flies** straight (`0048c7c0`, Steam `004a3ae0`). Nothing pulls it down. Then one of these happens:

- **The world stops it.** The missile lies there. An arrow, like all ammunition, disappears at once. A thrown weapon
  disappears after 5 seconds. Nobody can [pick it up](../scene-logic.md#using-a-prop) meanwhile.
- **It meets an object.** This is any object except the creature that shot it. The missile meets it when its step comes
  within 128 units of the triangles of the object's posed model (`0050d4f0`). The roll [above](#how-a-missile-hits) follows.
- **A missile that hits or is blocked** stays for 15 seconds. It sticks in the target, at the nearest of a few bones on
  the side that it came from, or on the shield that blocked it. If the target is not a living creature, and for items
  324, 356 and 923, the missile ends like a missile that the world stopped.
- **A missile that misses**, or that the parry or the armour stops, goes back to where it was before the step and flies
  on. It does not meet that object again, and from then on it sinks. The vertical part of each step is then 1,024 units
  a second downwards, whatever the direction of its flight.
