# Swings, the guard and combos

This page explains how a player or a creature makes an attack, from the press of a button to the moment the attack
lands. [The main page](README.md) explains whether the attack then hits.

Part of [combat](README.md), which lists the other pages on the subject.

## From the swing to the hit

An attack lands a moment after it starts, so its target can move away. About 120 body types have attacks of their own.
For each of them the game sets the action that plays and the moment the attack lands. Some also get a second hit, a
sweep or a combo (`0042cbb0`). [The moves of each body type](moves.md) lists them all.

A creature of any other body type plays action 10, and its attack lands 0.35 seconds later. The goblins (body type 20)
play action 71 for their first attack, which lands after 0.45 seconds. Their second attack is action 72, which lands
after 0.25 seconds.

**A combo.** An attack of a combo sets two times: how long the attack takes, and how long after that the next attack of
the combo can still follow. For the first chop of a goblin, the attack takes 0.6 to 0.7 seconds and the next one can
follow for 0.2 seconds.

When an attack's time has run out, a creature goes on with the next attack of the combo two times in three. It does so
in the same turn of the loop, so only if it still reaches its target. Otherwise the combo is over, and the creature's
next attack is the first one again (`00497f80`).

When a creature goes on with a combo, what is left of its wait is taken away. So is what is left of the time for which
its last attack keeps it from walking. A creature raises no shield while its combo can go on.

**A player** swings with the action button (`00443af0`). The left mouse button presses the action button too
(`00443e00`), and the right mouse button is the block button.

A click starts a swing when the player stands or walks and its wait is over (`0048ed70`). A click that comes too early
is lost. The wait after a swing is the attack interval, or the time that the swing takes if that is longer.

The next swing of the combo can still follow for a while after the time that the swing takes. A click during that while
takes the wait away, and the next swing starts at once (`0049a4a0` counts both times down).

## The guard

**The guard.** A player raises the guard with the block button, which the right mouse button presses too. The player has
to stand on the ground when the button is pressed (`00443a40`). The guard goes up as soon as the player could swing: the
player is well, is not staggered, and its wait is over (`0048ed70`).

**The guard stays up for between one and two seconds.** The routine that raises it sets a count of 1,000 to 1,999
thousandths of a second. The routine that moves every creature takes the guard down when that count has run out
(`00497f80`). Nothing renews the count, so holding the button does not keep the guard up longer.

Letting go of the button takes the guard down sooner, and so does any stagger (`0041b760`). Whichever of the three took
the guard down, the player has to press again.

While the guard is up, the player:

- starts no swing and does not jump;
- only walks: forward at 0.45 of its speed, sideways at 0.6, and back at full speed;
- stands in action 13, and moves with the steps of a fight: action 62 forward, 44 back, 42 to the left and 43 to the
  right.

Forward comes before sideways, and sideways before back. So a player who goes back and to one side steps aside. When the
guard comes down, the player stands or walks as before.

Any player can hold the guard up, but only a player with a shield blocks with it: a shield with a rating, or a shield
from a spell (`00418690`). An attack that the shield blocks throws
[sparks](../effects/launching.md#hits-and-what-they-do) and wears the shield.

**The guard of a creature** goes up in place of what the creature would do next (`00429dc0`, Steam `00435ac0`). A
creature considers its guard when it is free to attack, sees its target, has the target within 192 units of angle, and
has not first chosen a leap, a spell or a theft.

1. The creature has to hold a shield with a rating, and random below 100 has to be below the chance in [its
   record](../../formats/tables/data-tables.md#what-a-creature-does-in-a-fight) (field 0x11E).
2. The game sets n to 1. It adds 1 when the target is swinging or shooting, 2 when the target has this creature as its
   own target, and another 1 when both are so. The guard goes up when random below n is not 0. So a creature never
   raises its guard against a target that minds somebody else and does not attack. It raises it four times in five
   against a target that attacks it.
3. When the first roll succeeded, or when the creature does not reach its target, it considers its guard again after
   half a second at the soonest.

The guard lasts one to two seconds, like a player's. The creature stands in action 13 meanwhile and turns with its
target. After the guard comes down, and after a stagger, the creature considers its shield again after 0.2 seconds at
the soonest, but it may attack at once. A creature blocks as a player does.

**A creature that avoids an attack**, by parrying it or with its shield, counters one time in two. The creature's guard
comes down, and what is left of its own wait is gone.

**A big attacker** is felt even when a shield blocks its attack or armour stops it. The target then:

- [staggers](damage.md#stagger) as from a hit of 0 damage, no matter when it was last hurt,
- [is pushed](damage.md#knockback).

For a player, this stagger plays the light stagger for 0.1 seconds and takes the guard down. In Steam nobody staggers
from 0 damage, so only the push is left there.

The big body types are 8, 16, 25, 35, 36, 40, 44, 51, 61, 63, 69, 72, 73, 74, 79, 83, 146, 149, 150 and 152.

## The weapon and its stance

**The stance of a fight.** While a player has somebody to fight, it stands in animation 9 instead of 0 (`00449330`).
With a bow in the hand, the animation is 62. It goes back to 0 for a swing, and passes no time with the actions of a
player who waits.

Somebody to fight is a creature that:

- is within 24,576 units,
- is within an eighth of a turn to either side of where the player faces,
- the player sees,
- an attack can hit,
- has a script that was provoked, if it has a script at all.

Of several, the game takes the creature that is nearest by its distance and its angle. It checks this in every frame
(`00494910`, `00442700`).

**A player attacks with** the weapon in its hand. A hand that holds nothing holds item 1, the fist: 1 to 2 damage, a
reach of 1,536, the skill Fist.

**The weapon stance** is one of the seven [styles of a body type](../../formats/tables/body-table.md#styles). The game
works it out whenever it dresses a player (`004825a0`, Steam `00498fb0`):

- It is the stance (field 0x24 of the item) of the first melee weapon that the player wears. A melee weapon is of kind
  0, or a magic weapon of kind 3 with flag `0x20000`.
- It is 3, two daggers, when a weapon that shows is in the second hand, whatever the two weapons are.
- With no weapon it is 0, the fists, or 6 for a player who knows Kung Fu.

## The combos of a player

**The combo** starts with style 0x15 and goes on with 0x16 and 0x17. In the weapon stances 1, 3 and 4 the finisher,
0x1a, comes next. In the other stances 0x18 comes before the finisher. Only a player with 5 or more in the skill of the
weapon in the first hand gets to the finisher. For any other player the combo is over before it.

The combo of the fists is over after 0x16. Kung Fu adds nothing to it: Kung Fu counts for the combos of the weapon
stance 6, which are other styles.

**How the player moves** picks the combo, whereas a creature rolls for it:

- A player who stands, walks or runs starts with 0x15.
- A player who steps aside, to either side, starts with 0x1b. This combo goes on with 0x1c and 0x1d, in the weapon
  stance 2 with 0x1e after them, and ends with 0x20. With the fists it is over after 0x1c.
- A player who steps back attacks with style 1, which is no combo: action 26, S +1, one hit after 0.525 seconds. In the
  weapon stance 3 it has two hits, after 0.4 and 0.9 seconds.

With Kung Fu, the three combos are 0x2f for a player who goes ahead, 0x37 for a step to the left and 0x33 for a step to
the right. The attack of a step back then hits after 0.2 and 0.53 seconds.

Other movements count like this:

- The [hops](../player-movement.md#hops-flips-and-rolls) of Athletics count as the steps to their side, and a flip
  backwards counts as a step back.
- A player in a jump attacks with style 1, or 0x3b with Kung Fu, which hits after 0.23 seconds. A hit that lands before
  the jump is over does 25 % more damage (`00426d60`, Steam `0042b0d0`).
- A player who falls attacks like a player who stands.
- A player who rolls or climbs a ledge starts no attack (`00443af0`).

A player's combos use the same attacks, hits, sweeps and times as the body types that hold their weapon in the same way
[in the table of the moves](moves.md):

| The player holds | Body type with the same attacks |
|---|---|
| A weapon in one hand | 62 |
| A weapon in both hands | 80 |
| A weapon in each hand | 101 |
| A pole | 71 |
| Nothing, with Kung Fu | 136 |

The weapon stance 4 has the attacks of stance 3, except for the attack of a step back. The fists hit 0.65 and 0.5
seconds after 0x1b and 0x1c, as after 0x15 and 0x16. The finishers of the combos of Kung Fu (0x2b to 0x2d) require no
skill.

**The second hit** of a move, and the second of its two sweeps, is a second attack. S is 10 less, plus the skill for two
weapons of that kind, and the skill of the weapon counts half. In the weapon stances 3 and 4 the weapon in the second
hand makes this attack, with its own roll, skill and bonuses. In the other stances the same weapon makes it.

**Steam starts the finisher another way** (`004389d0`, `0044be60`). No click gets to the finisher there:

1. A player with 5 or more in the skill of its weapon starts any attack of a combo. The game then sets a time.
2. When that time is up, the finisher starts at once if the left mouse button is held, and has been held since a double
   click. What is left of the wait does not matter.

A double click is a press within 200 ms of the press before it (`004b5b00`). Until the time is up, no click starts an
attack (`0044bd70`). The time depends on the combo and the weapon stance:

- for the combo of 0x15: 0.4 seconds, 0.7 in the weapon stance 2 and 1 second in stance 5;
- for the combo of 0x1b: 0.4 seconds, and 0.8 in the weapon stances 3, 4 and 5;
- for the combo of 0x2f: 0.8 seconds;
- for the combos of 0x33 and 0x37: 1.2 seconds.

The skill is the skill of the item in the first hand. The fist has the skill Fist, which nobody has. So by the code, a
player in Steam never gets to the finisher of Kung Fu.

Each swing plays its own action, from 101 for 0x15 to 104 for 0x18, and 0x15 adds 256 to the reach. The table gives
three times in seconds for each swing: when the attack lands, how long the swing takes, and how long the next swing can
follow.

| Weapon stance | 0x15 | 0x16 | 0x17 | 0x18 |
|---|---|---|---|---|
| 0, fists | 0.65, 0.8, 0.3 | 0.5, none, none | | |
| 1, one hand | 0.43, 0.4, 0.4 | 0.36, 0.4, 0.4 | 0.33, 0.5, 0.4 | |
| 2, both hands | 0.5, 0.75, 0.35 | 0.3, 0.5, 0.4 | 0.36, 0.5, 0.4 | 0.36, 0.5, 0.4 |
| 3 and 4, a weapon in each hand | 0.3, 0.8, 0.3 | 0.2, 0.65, 0.3 | 0.36, 0.4, 0.3 | |
| 5, a staff or a pole | 0.66, 0.7, 0.4 | 0.76, 0.7, 0.4 | 0.66, 0.8, 0.4 | 0.53, 0.6, 0.4 |

With a weapon in each hand, the second weapon attacks too, 0.73, 0.5 and 0.4 seconds after the swing starts.

Steam has the same numbers, but a player of a higher level is faster (`004389d0`). The time after which an attack lands
and the time that a swing takes are divided by 1 + 0.02 × the level of the player. In the weapon stance number 3 the
divisor is 0.8 of that, and for a player with flag `0x80` it is 1.35 times that. The time for which an attack keeps the
player from walking is passed on whole.

**An attack that keeps the player from walking** stops the player's steps and jump, but the player can still turn
(`00442420`). The wait after the attack is at least as long as that time.

## Who an attack hits

When an attack lands, the game looks again for a creature that it meets (`00417e90`). A creature is met if:

- the edge of the creature is within the reach. The reach is field 0x4E of the item, plus the amount by which the
  attacker's radius is above 512;
- it is in a cone of 51 degrees (144 units of angle) to each side of where the attacker faces;
- it is no farther from the attacker in height than the reach;
- there is nothing between the two.

Of several creatures, the attack meets the one with the least distance and twice the angle. In Steam, [the
target](../ui/hud.md#who-is-the-target) of a player goes first (`0041dc40`), and the creature that the attack meets
becomes the player's target.

An NPC with a script [is told of the attack](../npc-scripts.md#who-is-told-of-an-attack) before anything is rolled. An
NPC with `bflag` 2 is not hit at all. A creature that cannot be hurt is met like any other, so the attack ends there.
