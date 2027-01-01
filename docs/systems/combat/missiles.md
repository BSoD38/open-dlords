# Shooting and throwing

How creatures and players use bows and thrown weapons, and how a missile flies and hits.

Part of [combat](README.md), which lists the other pages on the subject.

## A missile

As an attack, with these changes:

- The arrow counts and not the bow: its damage, its accuracy, its effects.
- S is the skill with the bow or the throw and what the gear adds, less one for each 3,072
  that the target is beyond the range of the item that flies, the arrow's and not the bow's,
  and 1,024 a level of the skill.
- The Parry skill counts once, and the heraldries of the defender by half. A creature has
  parry and armour 10 less.
- An attacker that is blind has S −15. Its statuses count for nothing, nor do statuses 9 and 12 of
  the target; vines do. The rest of what is wrong with the target counts as in an attack.
- **The damage is the roll alone.** Strength, the damage of the gear, statuses, the type of
  the target and Backstab add nothing. The Hunter's 25 % is all there is.
- Beyond 2,048 the aim is off by up to ((distance − 2,048) − 512 × k) / 8 on each axis,
  with k twice the skill, or a creature's level + 2.

A missile wears nothing: not the shield that blocks it, and not the armour that it reaches
([wear](damage.md#wear)). The Steam release wears both.

Only two missiles push: items 324 and 356, the second being the spear of the goblin ballista.
One that is blocked or stopped makes its target stagger and [pushes](damage.md#the-push) it by the
roll of its damage, and one that hits pushes by half of that.

## Which weapon a creature holds

A creature has a melee weapon, of gear placement 1, and may have a ranged one beside it, of
placement 6: a bow or a weapon to throw. Every time that it is about to pick what it does
to its target, the game settles which of the two is in its hand (`00419360`, Steam
`0041f6c0`):

- **The ranged weapon** can be used on a target that is no nearer than the reach of the
  item (0x4E) and no farther than its range (0x56). Item flag `0x20000` drops the first of
  the two. A bow whose arrows are counted needs one at least, and nothing takes an arrow
  from a creature. A creature with flag 8 of its flags at `+0x400` (Steam `+0x5E8`) cannot
  use it; what sets that flag was not followed.
- **The melee weapon** can be used on a target that is [near
  enough](../creature-behaviour.md#going-after-somebody) to strike, by a test of its own
  (`0053afd0`, Steam `0056e050`) that takes 960 off in both releases. Item 365 cannot be
  used on a target that is nearer than its own range.
- The ranged weapon is in the hand when it can be used and the melee weapon cannot. In
  every other case the melee weapon is. A creature with no melee weapon keeps the ranged
  one from when it first took it.

A short bow has a reach of 2,560 and a range of 16,384, so a goblin with one shoots from
between the two, and has its blade in its hand again for whoever comes nearer.

**A second melee weapon**, of gear placement 2, is carried by 65 of the [records of this
game](../../formats/tables/data-tables.md): the bite of a hound, a rat or a ghoul beside its claws, for
one. The creature strikes with it in place of the first one time in three (`0042cbb0`, Steam
`004389d0`): when it starts a combo, and when it is near enough to strike with it by the test
above, with the reach of that item. The game rolls for it then alone. Body type 16 never takes
it for the attack of its leap. The attack is that item's (`00426d60`): its roll of damage, its
reach, its claws or its bite, its stance and what a hit of it shows. The accuracy is the
creature's own with either weapon; the 10 less of a second weapon is a player's alone. Body
types 69, 72 and 74 start their combos [by other styles](moves.md) when
they have one.

The change (`00418f80`, Steam `0041f170`) shows the weapon in the hand at once, if the item
has flag `0x200`, and drops the actions that were to show an item in socket 0 or 1. The
hand is socket 0; for a weapon to throw it is socket 1 with body type 77 and socket 7 with
body type 61, and body types 40 and 79 are not shown one, since their throw brings it out.

## How a creature shoots and throws

The routine that starts an attack goes by the kind of the weapon in the hand: a bow
(`0042c1e0`, Steam `00437f40`) or a weapon to throw (`0042c620`, Steam `004383c0`). The
creature has to be free to act, and to have **a clear line** (`004299b0`, Steam `004263b0`),
from 0.75 of its own height to 0.75 of its target's. The world blocks that line, and so does
any object within 384 units of it that is neither the target nor a player character. With no
clear line nothing happens, and no wait is set.

**A bow.** The arrow is the projectile of the bow (0x74 of the item, Steam 0x7A), and a bow
that names none shoots nothing. The arrow shows in socket 1, the creature plays action 61,
and the arrow leaves:

| Body types | The arrow shows after | Leaves after |
|---|---|---|
| 14, 54 to 56, 78, 80 to 82, 133 to 135 | 0.3 s | 0.6 s |
| 38, 57 | 0.3 s | 1.0 s |
| Any other | 0.5 s | 0.933 s |

**A throw.** The creature plays action 60. The hand is socket 26 for body type 40, 1 for 77,
7 for 61 and 0 for the others. A weapon that the hand does not show yet shows after 0.01 s,
and after 0.43 s with body type 79. The weapon shows again 1.0 s after the start, 2.75 s with
body type 61, and never with body types 40 and 79.

| Body types | The weapon leaves after |
|---|---|
| 22 | 0.525 s |
| 38, 57 | 0.63 s |
| 40 | 0.8 s |
| 61 | 1.73 s, and the creature is busy for 3 s |
| 79 | 1.36 s |
| 77, 78, 80 to 82, 100, 109, 114, 133 to 136, 140 to 144 | 0.43 s |
| Any other | 0.6 s |

Body type 40 takes two attacks for a throw. With no weapon in its hand, the routine that
picks what it does lets it attack one time in ten, and asks again 500 ms later. That attack
shows the weapon after 0.5 s, plays action 56, sets a wait of 600 ms at least and throws
nothing; the next one throws.

Sound 480 plays as the arrow shows, and 481 or 482 as it leaves. A throw has sound 483,
0.05 to 0.1 s before the weapon leaves, and body type 40 a sound of its own.

## How a player shoots and throws

The same two routines serve a player, with one set of times whatever its body type:

| | Action | The item shows after | Leaves after | Added to the wait |
|---|---|---|---|---|
| A bow | 61 | 0.3 s, the arrow | 0.6 s | 700 ms |
| A throw | 60 | 1.0 s, the weapon again | 0.43 s | 600 ms |

A player whose sheet has body type 1 shoots in the times of any other creature, with 1,166 ms;
no body type of the player is 1.

**Nothing is used up.** The routine that says whether there is ammunition says yes whatever
it is asked (`0042bb00`, Steam `00437850`), and no shot and no throw takes anything out of the
pack. A bow shoots the arrow that its record names for as long as it is held. A weapon to
throw is in the hand again after 1.0 s, and the one that flew lies where the world stopped it.

**The target** is the foe ahead. The Collector's Edition takes the one that [the stance of a
fight](swings.md#the-weapon-and-its-stance) goes by, within 24,576 units (`00494910`), as the missile leaves. In the Steam
release it is [the target that the player has](../ui/hud.md#who-is-the-target). When a shot starts
without a target within the range of the weapon in the hand, the foe ahead within that range
becomes the target (`004a9e60`). With nobody there the missile flies in the direction the player
faces, 32 units of angle above where it looks, and nothing throws its aim off.

A player needs no clear line. Its k for [the aim](#a-missile) is twice its skill with the item
that flies.

## How a missile flies

**It leaves** by a [delayed action](../effects/launching.md#delayed-actions) of type 5 (in
`0044ae80`, Steam `0045d0a0`). The game takes the object that the socket shows, and when the
socket shows nothing, nothing flies. The missile starts where it is, in the hand. It is
aimed at the target's place, 0.75 of the target's height up, with the error
[above](#a-missile) and then taken 512 nearer to the point at 0.75 of the creature's own
height. It lies along its way; the models 19, 793, 825, 826 and 891 to 895 of a thrown
weapon are pitched a quarter of a turn more, and model 1213 is turned another way. Its speed
is 16,384 units a second, whatever shot or threw it.

**It flies** straight (`0048c7c0`, Steam `004a3ae0`). Nothing pulls it down.

- **The world stops it.** It lies there. An arrow, as all ammunition, is gone at once, and a
  thrown weapon after 5 seconds. Nobody can [pick it up](../scene-logic.md#using-a-prop) meanwhile.
- **It meets an object**, any but the creature that shot it, when its step comes within 128
  units of the triangles of that object's model as it is posed (`0050d4f0`). The roll
  [above](#a-missile) follows. A missile that hits or is blocked stays in its target for 15
  seconds, at the nearest of a few bones on the side that it came from, or on the shield
  that blocked it. Where the target is no living creature, and for items 324, 356 and 923,
  it ends as one that the world stopped.
- **A missile that misses**, or that the parry or the armour stops, goes back to where it
  was before the step and flies on. It does not meet that object again, and from then on it
  sinks: the vertical part of each step is 1,024 units a second downwards, in place of
  what its own way has.
