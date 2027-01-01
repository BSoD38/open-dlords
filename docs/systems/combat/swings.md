# Swings, the guard and combos

How a player or a creature makes an attack, from the press of a button to the moment it lands. Whether it then
hits is on [the main page](README.md).

Part of [combat](README.md), which lists the other pages on the subject.

## From the swing to the hit

An attack lands a moment after it starts, so its target can move away. The routine that starts
one (`0042cbb0`) has attacks of its own for about 120 body types: the action that plays, when the
attack lands, and for some a second hit, a sweep or a combo. [The moves of each body
type](moves.md) has them all. A creature of any other body type plays action
10, and its attack lands 0.35 seconds later. The goblins, body type 20, play action 71, and
theirs lands after 0.45; their second, action 72, lands after 0.25.

**A combo.** An attack of a combo sets two times: how long it takes, and how long after that
the next of the combo can still follow. For the first chop of a goblin they are 0.6 to 0.7
seconds and 0.2. Once the first has run out a creature goes on with its next attack two times
in three, in that same turn of the loop and so only if it still reaches its target; else the
combo is over, and its next attack is the first again (`00497f80`). Going on takes what is left
of its wait away, and of the time for which its last attack keeps it from walking. A creature
raises no shield while its combo can go on.

**A player** swings on the action button (`00443af0`), which the left button of the mouse
presses as well (`00443e00`); the right one is the block button. A click starts a swing when
the player stands or walks and its wait is over (`0048ed70`), and one that comes too early
is lost. The wait after a swing is the attack interval, or the time that the swing takes
when that is longer. A click after that time, while the next can still follow, takes the
wait away, so that the next swing of the combo starts at once (`0049a4a0` counts both times
down).

## The guard

**The guard.** The block button, which the right button of the mouse presses as well, asks for
the guard at a press, of a player that stands on the ground (`00443a40`), and the guard goes up
once the player could swing: well, not staggered, and its wait over (`0048ed70`). **It stays up
for between one and two seconds**: the routine that raises it sets a count of 1,000 to 1,999
thousandths of a second, and the one that moves every creature takes the guard down when that
has run out (`00497f80`). Nothing renews the count, so holding the button keeps the guard no
longer. Letting go of the button takes it down sooner, and so does any stagger (`0041b760`).
After each of the three the player has to press again. Behind it the player

- starts no swing and does not jump;
- only walks: forward at 0.45 of its speed, sideways at 0.6, and back as fast as ever;
- stands in action 13, and moves in the steps of a fight: action 62 forward, 44 back, 42 to
  the left and 43 to the right. Forward comes before sideways, and sideways before back, so
  one that goes back and to one side steps aside. When the guard comes down it stands or walks
  as before.

Any player can hold its guard up, and only one with a shield blocks with it: one whose shield
has a rating, or that a spell shields (`00418690`). An attack that the shield blocks throws
[sparks](../effects/launching.md#hits-and-what-they-do) and wears the shield.

**The guard of a creature** goes up in place of what it would do next (`00429dc0`, Steam
`00435ac0`). It thinks of it whenever it is free to strike, sees its target and has it within 192
units of angle, and nothing else came up that it does first: a leap, a spell or a theft.

1. It holds a shield with a rating, and random below 100 is below the chance of
   [its record](../../formats/tables/data-tables.md#what-a-creature-does-in-a-fight), 0x11E.
2. n is 1, and 1 more when its target is swinging or shooting, 2 more when that target has this
   very creature for its own, and another 1 for both. The guard goes up when random below n is
   not 0: never before one that minds somebody else and does not strike, and four times in five
   before one that strikes at it.
3. When the first roll came up, or when it does not reach its target, it thinks of it again after
   half a second at the soonest.

The guard lasts one to two seconds as a player's does. The creature stands in action 13 meanwhile
and turns with its target. Then, and after a stagger, it thinks of its shield again after 0.2
seconds at the soonest, but may strike at once. It blocks as a player does.

**A creature that avoids an attack** counters it one time in two, whether by its parry or with
its shield: its guard comes down, and what is left of its own wait is gone.

**A big attacker** is felt all the same when a shield blocks its attack or armour stops it: the
target [staggers](damage.md#stagger) as from a hit of 0 damage, whenever it was hurt last, which has a
player play its light stagger for 0.1 seconds and takes its guard down, and [it is
pushed](damage.md#the-push). The big body types are 8, 16, 25, 35, 36, 40, 44, 51, 61, 63, 69, 72, 73,
74, 79, 83, 146, 149, 150 and
152. In the Steam release nobody staggers from 0 damage, so the push alone is left there.

## The weapon and its stance

**The stance of a fight.** A player stands in animation 9 in place of 0 while it has somebody
to fight (`00449330`): the creature that is nearest by its distance and its angle of those
within 24,576 units and an eighth of a turn to either side of where the player faces, that it
sees, that an attack can strike, and whose script, if it has one, was provoked (`00494910`,
asked by `00442700` in every frame). With a bow in its hand the animation is 62. It goes back
to 0 for a swing, and passes no time with the actions of one that waits.

**What it strikes with** is the weapon in its hand. A hand that holds nothing holds item 1,
the fist: 1 to 2 damage, a reach of 1,536, the skill Fist.

**The weapon stance** is one of the seven [styles of a body type](../../formats/tables/body-table.md#styles),
and the game works it out whenever it dresses a player (`004825a0`, Steam `00498fb0`). It is the
stance, 0x24 of the item, of the first melee weapon it wears: of kind 0, or a magic weapon of kind 3
with flag `0x20000`. It is 3, two daggers, when a weapon that shows is in the second hand, whatever
the two are. With no weapon it is 0, the fists, or 6 for one that knows Kung Fu.

## The combos of a player

**The combo** starts with style 0x15, and goes on with 0x16 and 0x17. After that comes the
finisher, 0x1a, in the weapon stances 1, 3 and 4; in the others 0x18 comes first. Only a
player with 5 or more in the skill of the weapon in its first hand gets to the finisher: for
any other the combo is over before it. The combo of the fists is over after 0x16, and Kung
Fu adds nothing to it: it counts for the combos of the weapon stance 6, which are other
styles.

**How the player moves** picks the combo, where a creature rolls for it. One that stands, walks or
runs starts with 0x15. One that steps aside, to either side, starts with 0x1b, whose combo goes on
with 0x1c and 0x1d, in the weapon stance 2 with 0x1e after them, and ends with 0x20; that of the
fists is over after 0x1c. One that steps back strikes with style 1, which is no combo: action 26, S
+1, one hit after 0.525 seconds, and in the weapon stance 3 two hits, after 0.4 and 0.9. With Kung
Fu the three combos are 0x2f for one that goes ahead, 0x37 for a step to the left and 0x33 for one
to the right, and the attack of a step back hits after 0.2 and 0.53 seconds. The
[hops](../player-movement.md#the-moves-of-athletics) of Athletics count as the steps of their side,
and a flip backwards as a step back. A player in a jump has style 1, or 0x3b with Kung Fu, which
hits after 0.23 seconds. A hit that lands before the jump is over does 25 % more damage
(`00426d60`, Steam `0042b0d0`). One that falls strikes as one that stands. One that rolls or climbs
a ledge starts no attack (`00443af0`). The attacks of all these combos, their hits, their sweeps
and their times are those of the body types [in the table of the moves](moves.md) that
hold their weapon alike: 62 for one hand, 80 for both, 101 for a weapon in each hand, 71 for a pole
and 136 for Kung Fu. The weapon stance 4 has the attacks of 3 but for that of a step back, and the
fists hit 0.65 and 0.5 seconds after 0x1b and 0x1c as after 0x15 and 0x16. The finishers of the
combos of Kung Fu, 0x2b to 0x2d, ask for no skill.

**The second hit** of a move, and the second of its two sweeps, is a second attack: S is 10
less, plus the skill for two weapons of that kind, and the skill of the weapon counts half. In
the weapon stances 3 and 4 it is dealt with the weapon in the second hand, with its roll, its
skill and what it adds; in the others with the same weapon.

**The Steam release starts the finisher another way** (`004389d0`, `0044be60`). No click gets
to the finisher there. A player with 5 or more in the skill of its weapon that starts any
attack of a combo has a time set, and when that time is up while the left button of the mouse
is held, and held since a double click, the finisher starts at once, whatever is left of the
wait. A double click is a press within 200 ms of the one before it (`004b5b00`). Until the
time is up no click starts an attack (`0044bd70`). The time is 0.4 seconds for the combo of
0x15, 0.7 in the weapon stance 2 and 1 second in 5; 0.4 for the combo of 0x1b, 0.8 in the
weapon stances 3, 4 and 5; 0.8 for the combo of 0x2f and 1.2 for those of 0x33 and 0x37. The
skill is that of the item in the first hand, and the fist has the skill Fist, which nobody
has: by the code a player never gets to the finisher of Kung Fu there.

Each swing plays its action, 101 for 0x15 to 104 for 0x18, and 0x15 adds 256 to the reach.
The times are the seconds after which the attack lands, those that the swing takes, and
those in which the next can follow:

| Weapon stance | 0x15 | 0x16 | 0x17 | 0x18 |
|---|---|---|---|---|
| 0, fists | 0.65, 0.8, 0.3 | 0.5, none, none | | |
| 1, one hand | 0.43, 0.4, 0.4 | 0.36, 0.4, 0.4 | 0.33, 0.5, 0.4 | |
| 2, both hands | 0.5, 0.75, 0.35 | 0.3, 0.5, 0.4 | 0.36, 0.5, 0.4 | 0.36, 0.5, 0.4 |
| 3 and 4, a weapon in each hand | 0.3, 0.8, 0.3 | 0.2, 0.65, 0.3 | 0.36, 0.4, 0.3 | |
| 5, a staff or a pole | 0.66, 0.7, 0.4 | 0.76, 0.7, 0.4 | 0.66, 0.8, 0.4 | 0.53, 0.6, 0.4 |

With a weapon in each hand the second one strikes too, 0.73, 0.5 and 0.4 seconds after the
swing starts.

The Steam release has the same numbers, and divides the time after which an attack lands and
the time that a swing takes by 1 + 0.02 × the level of the player: by 0.8 of that in the
weapon stance number 3, and by 1.35 times it for a player with flag `0x80` (`004389d0`). The
time for which an attack keeps the player from walking is handed over whole.

**An attack that keeps the player from walking** stops its steps and its jump and leaves it
free to turn (`00442420`), and the wait after it is no shorter than that time.

## Whom an attack meets

When it lands the game looks anew for whom it meets (`00417e90`). Its reach is 0x4E of the
item, and what the attacker's radius is above 512, up to the edge of the target, in a cone of
51 degrees to each side of where the attacker faces: 144 units of angle. The two must be no
farther apart in height than the reach, with nothing between them. Of several it meets the
one with the least distance and twice the angle. In the Steam release [the
target](../ui/hud.md#who-is-the-target) of a player goes first (`0041dc40`), and whom the attack
meets becomes its target.

An NPC with a script [is told of the attack](../npc-scripts.md#who-is-told-of-an-attack)
before anything is rolled, and one with `bflag` 2 is not struck at all. One that cannot be
hurt is met like any other, so that the attack ends there.
