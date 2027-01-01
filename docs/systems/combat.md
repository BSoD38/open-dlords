# Combat

From the roll of an attack or a missile to the damage that it does. The two releases go by
different rules, so each has its own part. What a player brings to a fight is worked out in
[character-growth.md](character-growth.md), what spells do is in [spells.md](spells.md), and
what a status or a condition is in [statuses.md](statuses.md). Everything here was read from
the code and nothing was tried in the running games.

| Routine | 1.5C | Steam |
|---|---|---|
| The chance to hit | `00426cb0` | none |
| An attack lands | `00426d60` | `0042b0d0` |
| A missile lands | `00428ba0` | `0042d9b0` |
| Which weapon a creature takes in its hand | `00419360` | `0041f6c0` |
| A creature or a player shoots, throws | `0042c1e0`, `0042c620` | `00437f40`, `004383c0` |
| Whether there is ammunition | `0042bb00` | `00437850` |
| A clear line for a shot | `004299b0` | `004263b0` |
| A shot or thrown item leaves | in `0044ae80` | in `0045d0a0` |
| A missile flies, ends | `0048c7c0`, `0048cc30` | `004a3ae0`, `004a3f60` |
| What a hit may add | `00425250` | `0042a2a0` |
| The killing blow | `0042b7e0` | `00437510` |
| Damage is done | `0041ba50` | `00427eb0` |
| What armour takes off | none | `00426150` |
| What resistance takes off | `00418a10` | `0041ec60` |
| An NPC is told of an attack | `0041cdc0` | `00421470` |
| Stagger | `0041b760` | `00427b00` |
| The push | `00426890` | `00425d20` |
| Area damage | `0041cf30`, `0041d300` | `0042ee40`, `0042f340` |
| Starts an attack | `0042cbb0` | `004389d0` |
| The block button | `00443a40` | `0044bd70` |
| A guard goes up, comes down | `00424d70`, `00424c50` | `00424e50`, `00424cf0` |
| A player goes on behind its guard | `00442420` | `0044ab40` |
| Whom a player has to fight | `00494910` | `004a9e60` |
| The attack delay | `0042bcd0`, `0042bb10` | `00437a10`, `00437860` |
| Wear of armour, of a shield | `00425a40`, `00426020` | `00425380`, `00428f40` |
| Wear of a weapon | none | `004258f0` |

"Random below `n`" is an integer from 0 to `n − 1`. Quotients and products are cut to a whole
number towards zero unless it says otherwise.

## The Collector's Edition

### The chance to hit

The attacker's total A against the defender's total D:

1. c = 50 + (A − D) / 2.
2. When A is above D, c + A / 100 × (100 − c) × (1 − D / A).
3. Rounded, and held from 5 to 95.

A number from 0 to 99 that is not above c succeeds, so the true chance is c + 1 percent. The
second step takes away once c is above 100: against a D of 40 the chance is best for an A
from 120 to 160, is down to 82 at 200 and to 5 from 280 on. See
[the oddities](#oddities-of-the-original).

### An attack

One number is drawn for the whole attack and set against two chances:

1. **Parry.** Above the chance of the strike against the parry: parried.
2. **The shield.** A target that holds its guard up, has a shield and faces the attacker
   within an eighth of a turn blocks the whole attack.
3. **Armour.** Above the chance of the strike, plus twice the weapon's accuracy and Kung Fu,
   against the armour: stopped.

What gets through does all its damage. **Armour never lessens the damage**, it only decides
whether the attack gets through, and because one number serves both chances the smaller of
the two is the chance of the attack.

The totals:

- **Strike**: the [sheet's](character-growth.md#what-the-attributes-give) attack + 2 × S. For the
  second of two weapons the attack is 10 less, plus the skill for two weapons.
- **Parry**: the sheet's + what the gear adds + 2 × Parry + Sneak / 2 + the heraldries + 5 with
  status 12. A target that is asleep, held, in vines, charmed, of stone or blind has only what its
  gear adds. Fear halves the part of the heraldries.
- **Armour**: the sheet's + what the gear adds − the attacker's skill with the weapon, + 5 with
  status 9, + 5 with status 12, + 10 in vines.

**What a player wears** (`004defe0`). The sheet's armour is the rating, 0x6A of [the
item](../formats/item-table.md), of the armour and the belt that it wears. The rating of a
shield is kept apart, for the guard that is held up. What the gear adds to the armour, the
strike, the parry, the damage and the wait is the sum of 0xA6 to 0xAE over everything worn,
and of the weapons the one in the hand alone adds anything. [Gear that asks for more than its
wearer has](character-growth.md#what-the-attributes-give) takes its shortfall off the strike
and the parry.

S is the sum of these, and beside it the damage in percent:

| What | S | Damage |
|---|---|---|
| The weapon's skill, half of it on the second hit | + skill | |
| What the gear adds, less the shortfall | its sum | its sum |
| Strength of a player | | Strength − 25 |
| Heraldries | [their own](character-growth.md#the-heraldries) | their own |
| Axe, for a Dwarf; for any other player | +1; −2 | +10 |
| From behind with Sneak; from the side | + Sneak; half | 25 + 10 × Backstab, 200 at the most; a third |
| Weapon made against the target's type | +5 | twice, at the end |
| Attacker blind; afraid | −10; −2 | |
| Target asleep, held, charmed or of stone | +10 | |
| Target blind; afraid, when none of those | +5; +2 | |
| Target unseen; faint | −25; −15 | |
| Attacker unseen; faint | +4; +2 | |
| Target that cannot act or walk yet, unless it guards | +1 for each quarter of a second left, 5 at the most | |
| Target staggered or held | +4 | |
| Status 1; status 12 of the attacker | +2; +5 | ; +35 |
| Status 3 of either; status 4 of either | | +100; +50 |
| Status 10 of the target, last | S / 2 − 10, and the attack halved | |
| Status 5 of the attacker, before statuses 3 and 4 | | P / 2 − 50 |
| [A spell on the weapon](#a-spell-on-the-weapon) | its own | its own |

Backstab counts for nothing without Sneak, and neither asks for hiding.

**The style of an attack** adds to it: the finisher of a combo has S +4, damage +100 % and
strikes everybody within an arc; a kick has +100 %; the finisher of bare hands +300 or
+400 %. The finisher with a weapon needs level 5 in its skill.

**The damage** is the roll of the weapon, 0x7A of [the item](../formats/item-table.md), and the
damage in percent on top, with the fraction as a chance of one more. A punch or a kick of Kung
Fu, styles 0x2b to 0x2d and 0x2f to 0x3b, adds a roll from 1 to Kung Fu + 1 and half of Kung
Fu, once the attack is past the armour. For those styles Kung Fu also stands for the skill of
the weapon, in S and against the armour. The plain fists, styles 0x15 and 0x16, count no skill
at all. A creature's attack on a player does 1 less half the time.

An attack lands a moment after it starts, so its target can move away. The routine that starts
one (`0042cbb0`) has attacks of its own for about 120 body types: the action that plays, when the
attack lands, and for some a second hit, a sweep or a combo. [The moves of each body
type](#the-moves-of-each-body-type) has them all. A creature of any other body type plays action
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
[sparks](effect-launching.md#hits-and-what-they-do) and wears the shield.

**The guard of a creature** goes up in place of what it would do next (`00429dc0`, Steam
`00435ac0`). It thinks of it whenever it is free to strike, sees its target and has it within 192
units of angle, and nothing else came up that it does first: a leap, a spell or a theft.

1. It holds a shield with a rating, and random below 100 is below the chance of
   [its record](../formats/data-tables.md#what-a-creature-does-in-a-fight), 0x11E.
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
target [staggers](#stagger) as from a hit of 0 damage, whenever it was hurt last, which has a
player play its light stagger for 0.1 seconds and takes its guard down, and [it is
pushed](#the-push). The big body types are 8, 16, 25, 35, 36, 40, 44, 51, 61, 63, 69, 72, 73,
74, 79, 83, 146, 149, 150 and
152. In the Steam release nobody staggers from 0 damage, so the push alone is left there.

**The stance of a fight.** A player stands in animation 9 in place of 0 while it has somebody
to fight (`00449330`): the creature that is nearest by its distance and its angle of those
within 24,576 units and an eighth of a turn to either side of where the player faces, that it
sees, that an attack can strike, and whose script, if it has one, was provoked (`00494910`,
asked by `00442700` in every frame). With a bow in its hand the animation is 62. It goes back
to 0 for a swing, and passes no time with the actions of one that waits.

**What it strikes with** is the weapon in its hand. A hand that holds nothing holds item 1,
the fist: 1 to 2 damage, a reach of 1,536, the skill Fist.

**The weapon stance** is one of the seven [styles of a body type](../formats/body-table.md#styles),
and the game works it out whenever it dresses a player (`004825a0`, Steam `00498fb0`). It is the
stance, 0x24 of the item, of the first melee weapon it wears: of kind 0, or a magic weapon of kind 3
with flag `0x20000`. It is 3, two daggers, when a weapon that shows is in the second hand, whatever
the two are. With no weapon it is 0, the fists, or 6 for one that knows Kung Fu.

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
[hops](player-movement.md#the-moves-of-athletics) of Athletics count as the steps of their side,
and a flip backwards as a step back. A player in a jump has style 1, or 0x3b with Kung Fu, which
hits after 0.23 seconds. A hit that lands before the jump is over does 25 % more damage
(`00426d60`, Steam `0042b0d0`). One that falls strikes as one that stands. One that rolls or climbs
a ledge starts no attack (`00443af0`). The attacks of all these combos, their hits, their sweeps
and their times are those of the body types [in the table below](#the-moves-of-each-body-type) that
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

When it lands the game looks anew for whom it meets (`00417e90`). Its reach is 0x4E of the
item, and what the attacker's radius is above 512, up to the edge of the target, in a cone of
51 degrees to each side of where the attacker faces: 144 units of angle. The two must be no
farther apart in height than the reach, with nothing between them. Of several it meets the
one with the least distance and twice the angle.

An NPC with a script [is told of the attack](npc-scripts.md#who-is-told-of-an-attack)
before anything is rolled, and one with `bflag` 2 is not struck at all. One that cannot be
hurt is met like any other, so that the attack ends there.

### The moves of each body type

The routine that starts an attack (`0042cbb0`, Steam `004389d0`) picks the attack of a creature by
its **body type**: its entry in the [body table](../formats/body-table.md), which is a model with
its animations. Many records of the monster table share one: body type 20 is that of the goblins.
Both releases have the same attacks with the same times for every body type of a monster. An
attack has

- a **style**, which sets the action that plays, [what the attack adds](#an-attack) and which
  attack can follow it;
- one or more **hits**, each with the seconds after the start of the attack at which it lands;
- for some, the seconds for which the creature **cannot walk**, and it starts nothing else
  before they are over;
- for an attack of a combo, the seconds after which the **next** can follow, and for how long.

**The wait.** After an attack a creature waits as [below](#the-attack-delay), and at least for
as long as it cannot walk and as its attack of a combo takes.

**A sweep** is a hit that meets everybody inside an arc, where a plain hit meets the one in
front (`004181f0`). It has two angles, counted from where the attacker faces as its heading
counts, 1,024 to a turn, and a time. The game looks for who is inside the arc when the attack
starts. Each of them is hit later by the share of that time that the arc has gone when it comes
to them: of a hit after 0.5 seconds with a sweep from 0 to 1,023 in 0.58, one straight ahead is
hit after 0.5 seconds and one right behind after 0.79. An arc whose second angle is the smaller
goes the other way round. The reach is that of the weapon by the rule of a plain hit, without
what the style adds, and the heights and the clear line are asked for alike.

**What a style adds**, besides those of [a player](#an-attack): style 1 and 0x10 S +1; style 9 S +2;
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
record is that of [the monster table](../formats/data-tables.md), an instance the number of the
creature in its level, and a weapon the number of its item. A bite is flag `0x4` of the attacks
of the item, and the target's distance is in world units. Body types 4 and 5 play no action.

### A missile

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
([wear](#wear)). The Steam release wears both.

Only two missiles push: items 324 and 356, the second being the spear of the goblin ballista.
One that is blocked or stopped makes its target stagger and [pushes](#the-push) it by the
roll of its damage, and one that hits pushes by half of that.

### Which weapon a creature holds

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
  enough](creature-behaviour.md#going-after-somebody) to strike, by a test of its own
  (`0053afd0`, Steam `0056e050`) that takes 960 off in both releases. Item 365 cannot be
  used on a target that is nearer than its own range.
- The ranged weapon is in the hand when it can be used and the melee weapon cannot. In
  every other case the melee weapon is. A creature with no melee weapon keeps the ranged
  one from when it first took it.

A short bow has a reach of 2,560 and a range of 16,384, so a goblin with one shoots from
between the two, and has its blade in its hand again for whoever comes nearer.

**A second melee weapon**, of gear placement 2, is carried by 65 of the [records of this
game](../formats/data-tables.md): the bite of a hound, a rat or a ghoul beside its claws, for
one. The creature strikes with it in place of the first one time in three (`0042cbb0`, Steam
`004389d0`): when it starts a combo, and when it is near enough to strike with it by the test
above, with the reach of that item. The game rolls for it then alone. Body type 16 never takes
it for the attack of its leap. The attack is that item's (`00426d60`): its roll of damage, its
reach, its claws or its bite, its stance and what a hit of it shows. The accuracy is the
creature's own with either weapon; the 10 less of a second weapon is a player's alone. Body
types 69, 72 and 74 start their combos [by other styles](#the-moves-of-each-body-type) when
they have one.

The change (`00418f80`, Steam `0041f170`) shows the weapon in the hand at once, if the item
has flag `0x200`, and drops the actions that were to show an item in socket 0 or 1. The
hand is socket 0; for a weapon to throw it is socket 1 with body type 77 and socket 7 with
body type 61, and body types 40 and 79 are not shown one, since their throw brings it out.

### How a creature shoots and throws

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

### How a player shoots and throws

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
fight](#an-attack) goes by, within 24,576 units (`00494910`); the Steam release looks as far
as the weapon in the hand carries (`004a9e60`). With nobody there the missile flies in the
direction the player faces, 32 units of angle above where it looks, and nothing throws its
aim off.

A player needs no clear line. Its k for [the aim](#a-missile) is twice its skill with the item
that flies.

### How a missile flies

**It leaves** by a [delayed action](effect-launching.md#delayed-actions) of type 5 (in
`0044ae80`, Steam `0045d0a0`). The game takes the object that the socket shows, and when the
socket shows nothing, nothing flies. The missile starts where it is, in the hand. It is
aimed at the target's place, 0.75 of the target's height up, with the error
[above](#a-missile) and then taken 512 nearer to the point at 0.75 of the creature's own
height. It lies along its way; the models 19, 793, 825, 826 and 891 to 895 of a thrown
weapon are pitched a quarter of a turn more, and model 1213 is turned another way. Its speed
is 16,384 units a second, whatever shot or threw it.

**It flies** straight (`0048c7c0`, Steam `004a3ae0`). Nothing pulls it down.

- **The world stops it.** It lies there. An arrow, as all ammunition, is gone at once, and a
  thrown weapon after 5 seconds.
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

### What a hit may add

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
| 7 | Poison, drawn once | [Poison](statuses.md#poison) |
| 8 | Poison | Disease, when random below 100 is below what is left of 50 |
| 9 | Ice, as [any frost](statuses.md#the-conditions) | Frost |
| 11 | Petrification, and what is left again by the contest | Vines, for one that has none |
| 12 | Petrification, by the contest | [Stone](statuses.md#the-conditions) |
| 13 | [In its own way](#the-killing-blow) | A killing blow |
| 15 | Nothing | [A wound](statuses.md#fire-and-wounds), for no monster of the types 2, 3, 4 and 15 |

A hit makes a condition last for the longer of its time and what is left, and does not add to it. A
monster of body type 8 or 35 paralyses for 3 seconds with any weapon one time in four, and one of 69, 72,
74, 79 or 83 for 5 with action 149. Effects 2, 3, 4 and 9 of the weapon take the place of that, and the
last one of them counts.

Of the skills of a player, k being the level and c the chance of the weapon's own effect:

- **Inflict Wounds** bleeds and **Crushing Blow** stuns, with c + 3 × k + 5 %, 50 at the most.
- The Conqueror and The Vixen add 25 and 10 % of fear.

**A weapon with a strike effect** (0x5C) works for a creature, and for a player whose Magic
Weaponry (skill 34, 25 in the Steam release) reaches the item's level: a burn or a frost, and
[an effect that shows](effect-launching.md#hits-and-what-they-do). The attack of a
[claw](../formats/item-table.md#attack-flags) has such an effect of its own on some body types.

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

### A spell on the weapon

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

### The killing blow

**A critical hit kills outright**, and does no more damage when it does not. Its chance is
2 × k + 8 % with Critical Strike, or Hawkeye for a missile, 35 at the most; The Eagle, The
Four Winds and The Serpent add 5 each. Then:

1. X = 125 − the target's hit points, not below 0, − 2 × its level.
2. X less its share of the petrification resistance, half of it in percent.
3. The target dies when random below 150 is below X.

So who has 125 hit points left cannot be killed that way.

### Damage

`0041ba50` takes the damage off: The Defender takes a fifth less and The Protector a tenth.
Resistance does not count against an attack. At 0 hit points the creature dies; there is no
state in between. The Angel stops at 1.

### The attack delay

A player waits for the attack interval of [the sheet](character-growth.md#what-the-attributes-give)
with what the gear adds; the heraldries, status 12 (a quarter) and status 7 (half) take their shares
off one after the other, and 200 ms are left at the least. A bow adds 1,166 or 700 ms, a throw 600,
a magic weapon its time of use.

A creature waits 500 ms + field 0x128 of its record for an attack, 1,166 + that for a missile,
and no less than the time that its [shot or throw](#how-a-creature-shoots-and-throws) keeps it
busy. After an attack it waits no less than the time for which [that
attack](#the-moves-of-each-body-type) keeps it from walking, and than the time that an attack
of a combo takes. While it waits it [holds back, and may step aside or
back](creature-behaviour.md#steps-aside-and-back).

### Stagger

Damage staggers its target, which breaks off its spell and the attack that it has on its way.
Within three seconds of the last damage it does not when the new damage is small (not above
random below the hit points left, + 2). Iron Will takes random below the skill + 2 off first. A
big creature, of the [body types](#an-attack) whose attacks are felt though they are stopped,
ignores damage below 5 + random below 5, and its own attacks stagger their target however
lately it was hurt.

**A creature that steps back.** When the damage is too small to stagger a creature within those
three seconds, it steps back one time in three (`0041ba50`): if the attacker is its target or
has it for a target, and it stands, walks or is kept from walking by its own attack. That attack
keeps it no longer, it takes a [step back](creature-behaviour.md#steps-aside-and-back), and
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

### The push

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

3. A big target takes a share of it alone, that of [a blast](event-instructions.md#a-blast), with a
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

### Area damage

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
   heraldries](character-growth.md#the-heraldries), 100 at the most. In the Collector's Edition only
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

### Wear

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

## The Steam release

The levels decide who hits, there are misses and dodges, and armour takes damage off.

### Who hits

Two numbers are drawn. La and Ld are the levels of the attacker and the target, and
G = (La − Ld) + 10 × ((La − Ld) / 3).

1. **Miss**: 100 − (B + G + 0.2 × (Dexterity + skill + S) / (1 + (La − 1) / 100)) percent, from
   0 to 95. B is 90; with the [difficulty](statuses.md#the-strength-of-a-creature) q above 1 it
   is 90 − 5 × q for a player and 90 + 5 × q for a creature that strikes one, and with q below
   1 it is 95 and 80. An attack under status 1, 4, 11, 21 or 22 never misses.
2. **Parry**: (Parry + half the skill with the weapon in hand) / (1 + Ld / 10) − G / 5, 0 at the
   least. Only a player that has the skill.
3. **Dodge**: 0.2 × Agility / (1 + (Ld − 1) / 100) − G / 5 + what the gear adds + the heraldries + 5 with
   status 12.

The second number is set against the parry, and then against parry and dodge together. Who is
asleep, held, charmed, of stone or blind does neither. Fear halves the dodge, but not the 5 of status 12.

**The skill** in the miss is the player's level in the skill of the weapon that deals the hit,
and its own level for a weapon that has none. For a weapon for two hands it is the mean of
that and Two-Hand where Two-Hand is the lower. For the second hit of a move it is then the
mean of that and Dual Weapon, or Dual Two-Hand for a weapon for two hands, where that is the
lower; the 10 less of the Collector's Edition are not taken off. For a punch or a kick of Kung
Fu it is Kung Fu, which S has too.

S is the sum of the Collector's Edition but for this:

| What | S in Steam |
|---|---|
| Axe | +2 for a Dwarf, nothing for others |
| Weapon made against the target's type | +10 |
| Attacker blind; afraid | −20; −5 |
| Target asleep, held, charmed or of stone | +20 |
| Target that cannot act or walk yet | As there, 3 at the most |
| Target sneaking | −15, as one that is faint |
| Statuses 1 and 10 | Nothing |
| The weapon's skill | Not in S: it has its own term above |

**Sneaking** is a status there (2), which any attack ends. Such an attack has S + 2 + Sneak and
damage + 100 + 5 × Sneak %, and from behind + Backstab and + 25 + 10 × Backstab %.

### The damage of an attack

1. The roll of the weapon, less when it is worn: r × condition / durability + 1.
2. + Strength / 10 × Q − Q, Q being the quality of the weapon. This is all that Strength does.
   A strike spell puts [its own roll](spells.md#in-the-steam-release) in place of these two.
3. The damage in percent: the style, sneaking, the heraldries, the gear, status 12 of the attacker
   (+35) and status 3 of either (+100).
4. Kung Fu as in the Collector's Edition; twice for a weapon made against the type.
5. **Critical**: twice the damage, with 3 % and a seventh of the Dexterity. An attacker with status
   5 does three quarters instead.
6. A creature's damage on a player × q above 1.
7. **The shield**: blocked whole with 10 × (its condition / 10 + 1) %, a tenth of the condition in
   percent; else with p = 40 + 10 × its rating %, 100 at the most; else p / 2 + random below p / 2
   percent comes off, and the rest goes on to the armour. A creature that counters the attack
   (below) takes nothing of it.
8. **Armour**: T / (1 + Ld / 10) / (1 + Q / 10) − G percent, from 0 to 75, with T the armour and
   the skill for its kind, less 5 % for each point of the weapon's accuracy and 1 % for each
   level of Kung Fu in a punch or a kick, 75 % at the most, and Q the quality of the pieces. Of the
   statuses 9 adds 15 % to that, 12 adds 5, vines 10, and 10 takes 25 off.
   When nothing came off, 1 less half the time.

The damage of spells and of what burns goes through the armour as well.

**The armour of a player** (`004fae80`). T is the rating of the armour, the belt, the bracers
and the shield that it wears, each less with its condition (`0041e920`): 1 + rating × what is
left of it, the rating at the most and 0 when nothing is. What the gear adds comes on top. **The
shield need not be raised for that.** T is taken times f (`0041e5a0`), from 0.25 to 1.5: 0.9,
and for each piece whose skill n is one of the five of armour, 11 for cloth to 15 for plate,
0.02 × (n − 10) × e more. With x the sum of the player's level in each of the five, divided by 1
+ how far that skill is from n and cut to a whole number, less the quality of the piece, e is x
when that is not above 0, else half of x and 5 at the most. Q is the mean quality of the pieces
(`0041e520`), less the difficulty rounded when that is above 1, from 1 to 10. What the gear adds
to the parry adds to the dodge.

A missile does (1 + La / 10) times its roll, and a shield always stops it. Where the target is a
player and the creature that shot is of a higher level, the player's level stands for La. The
term of S is less by one for each 3,072 that the target is beyond the range of the item that
flies, and 1,024 a level of a player's skill.

### What a hit may add in Steam

The weapon's effects are those of the Collector's Edition. Of the skills, k being the level
and c the chance of the weapon's own effect:

| Skill | Chance, % | Does |
|---|---|---|
| Bleeding Wound | c + 3 × k + 5, 50 at the most | Bleeds |
| Dragonfire | 3 × k + 5, 50 at the most | Burns, in place of bleeding |
| Stun | c + 3 × k + 5, 50 at the most | Stuns for up to 5 seconds |
| Terror | c + 3 × k + 5 | Fear for 8 to 15 seconds |
| Entangle | c + 2 × k + 8 | Vines, 5 seconds or more |
| Twisted Master | 2 × k + 8, 50 at the most | A creature fights for the player, 15 seconds |
| Seduction | 2 × k + 8, 50 at the most | Charms, and draws the others' hate, 10 seconds |
| Phantasm | 3 × k + 5, 50 at the most | The player is faint for 3 seconds |
| Whirlwind | 3 × k + 5, 50 at the most | The player is fast for 5 seconds |
| Cripple | 2 × k + 5 or 3 × k + 5 | One of seven at random: bleeding, fear, stun, weak, slow, blind, a killing blow |
| Divine Mend | 10 + k × the damage | Gives back up to a third of the damage |
| Lethal Strike, Hawkeye | 2 × k + 8, 35 at the most | The killing blow of the Collector's Edition |

What holds a player lasts 8 seconds at the most, half as long for each hold within the last
20 seconds, and does nothing after three ([more](statuses.md#the-conditions)).

A missile has the terms of S of an attack. Status 3 of its target adds random below 100 percent to
the damage, that of who shot nothing, and status 12 of who shot adds to S alone. It never hurts a
player when the creature that shot fights for one.

### Other rules in Steam

- **Stagger** comes no sooner than 100 ms after the last damage, and n is 20 × the damage / the
  most hit points: nothing below 2, light at 2 for 300 ms, medium at 3 for 600 ms, at 4 medium
  for 700 ms or heavy for 1,300 one time in two each, and heavy from 5 on. Iron Will takes a
  twentieth of the damage off for each level first, and a random number below the level + 2
  (`00427b00`). The same body types are knocked down. One that casts a spell does not stagger
  and the spell is not lost: damage delays it by up to 30 % of its time, then 20, then
  10. A creature steps back one time in three, by the rule of the Collector's Edition, when the
  damage comes within those 100 ms or is no more than a twentieth of its most hit points, and a
  big creature takes no notice of the same small damage (`00427eb0`).
- **Armour** wears from level 5 on, every time that a hit of 2 or more reaches it. The piece is the
  one that the Collector's Edition picks, and it loses its durability by the rule of a shield
  below. For that n is its rating as its condition leaves it, with the player's level in the skill
  of the piece less its grade for one of cloth to plate, and one random number below 3 more and
  another less, 1 at the least. It then gives less with its condition. At 0 it stays and does
  nothing.
- **Weapons wear** with a damage of 2 or more: those of a player from level 5 on, and those of a
  creature at any level. The weapon loses a random number from 0 to m, m being a random number below
  n or half the damage, whichever is less. n is the rating of the shield that blocked the attack, as
  its condition leaves it. Else it is half the armour of a creature that is struck, and of a player
  the n of the piece that the attack wears, or 0 below level 5. It is 2 at the least. The roll of a
  worn one is less, as [above](#the-damage-of-an-attack). At 0 it stays, and rolls 0. What a body
  holds is whole again.
- **A shield** wears at any level (`00428f40`), by its rating n as its condition leaves it. For a
  player with s levels in Shield n is n × (2 + (s − the grade of the shield) / 10), s at the most;
  it is 1 at the least. Nothing comes of damage that is not above a random number up to n. Then n
  random numbers come off, below 2, 3, 3, 4, 4 and so on. When less than 2 is left, it wears one
  time in two, as of 2. It loses a random number below what is left, and does not break.
- The push is the same, by the damage before armour takes its share: an attack of which
  nothing is left pushes too.
- **A creature** raises its shield by the same rule. It counters an attack that its shield
  blocked one time in two, and one that missed or that it parried or dodged one time in three.
- **The guard** of a player is up for as long as the block button is held. Its count runs out
  after one to two seconds as in the Collector's Edition, but the button asks for it again in
  every frame that it is held, so that it goes up again at once, and by itself after a
  stagger. The action button takes it down and swings (`0044bf70`), and it is up again when
  the wait after the swing is over. Behind it a player goes forward and sideways at 0.75 of
  its speed and back at 0.9, and back comes before sideways there. The steps are asked for
  faster than they are: 1.675 times forward, 1.5 times sideways and 1.35 times back
  (`0045bb60`). A player jumps behind its guard, which stays up in the air (`004064b0`; its
  mode is not that of a guard, as it is in the Collector's Edition), and a dodge or a roll
  goes on under it. No key holds it up: the command of the block button turns a mode of point
  and click on and off there, and the right button of the mouse alone blocks.
- **Whom a player has to fight** is looked for within 32,768 units and three sixteenths of a
  turn to either side.
- **A creature shoots and throws** as in the Collector's Edition, with the same times for the
  same body types, and its missile flies and ends the same way. Three things differ. The
  routine that starts the attack hands the bow or the throw the hand that it chose, where
  the Collector's Edition has them read the weapon in the first hand whatever was chosen.
  An item leaves a hand only when it is ammunition or a weapon to throw; else nothing
  flies and the hand keeps what it shows. And a creature is also free to shoot in state
  0x12, which was not followed further.

### The numbers in Steam's equipment window

[The window](ui-pages.md#the-equipment-window) shows six numbers (`004ff950`). Each counts what is
worn, by the record of the item and by its rolled bonuses, and [the
heraldries](character-growth.md#the-heraldries) (`004f4d20`). Of [the fight itself](#who-hits) they
leave out what the target, the difficulty and the statuses add, but for the statuses of the armour.

- **Strike**: 80 + Dexterity + the strike bonuses, held from 5 to 100. The skill with the weapon
  does not count.
- **Damage** (`004fe260`) is that of the weapon in the main hand, or of the fist, and beside it
  that of a second weapon. It is that of the melee weapons also with the ranged one in hand. The
  lowest roll is count + base + b and the highest count × sides + base + b, with b the rolled
  bonus of that weapon. The b of all that is no weapon adds to the main hand. To each of the two
  comes its share of the damage bonuses in percent, cut to a whole number towards 0. Strength, the
  grade and the condition do not count.
- **Critical**: 3 + a seventh of the Dexterity, cut to hundredths, + the critical bonuses / 100.
  No heraldry adds to it.
- **Speed**: 100 × (724 / the time between two attacks) − 100 + that of the heraldries. **The
  division is one of whole numbers**, so that it is −100, 0, 100 or 200 before the heraldries.
  724 ms is the time at an Agility of 12, and the least time is 200.
- **Parry and dodge**: [as in the fight](#who-hits) for an attacker of the same level, with the
  skill of the melee weapon in the main hand.
- **Protection**: [the share of the armour](#the-damage-of-an-attack) for an attacker of the same
  level whose weapon has no accuracy, cut to tenths.

## Oddities of the original

- Collector's Edition: **a much stronger attacker hits less often**, by the second step of the
  chance. A player with an attack of 200 against an armour of 20 gets through two times in
  three, and one with 260 one time in twenty.
- Collector's Edition: one number serves for the parry and the armour.
- Collector's Edition: Backstab does nothing without Sneak, and Drain Life nothing with an attack.
- Collector's Edition: the skills of a trap's missile are read from the memory before the
  first character.
- Both: a trap's missile is always blocked by a raised shield, whatever way the shield faces.
- Both: the creature that a level places first pushes as hard as a player, apparently from
  an index that is one too high.
- Steam: the sheet shows a critical bonus of the gear (0xE8 of the item) that the attack
  never reads, and nothing reads the power bonus (0xEA).
- Steam: the speed in the equipment window is divided as whole numbers, so nearly every player
  has 0 or 100 there.
- Steam: Kung Fu counts twice for the hit.
- Both: the monsters of body types 32, 49, 64, 66 and 75 that strike have the plain attack
  alone, action 10, and the set of animations that the five share has none for it. This is from
  the files; what the running game shows was not seen.
- Both: **a missile has no weight.** It flies level for as far as the world lets it, and one
  that has missed somebody sinks at a flat 1,024 units a second, however steeply it was shot
  up or down.
- Both: an arrow that the parry or the armour stops is not stopped. It flies on through its
  target like one that missed.
- Both: the missile of a monster hits whatever is in its way, another monster too, with the
  whole roll of an attack.
- Both: nothing calls a shot off. A creature that is knocked back, and apparently one that
  dies, still lets its arrow go when the time is up, since the action that was queued is not
  taken back.
- Both: a creature's arrows are counted and never used up.
- Both: a player uses nothing up either. It shoots without an arrow in its pack, and a weapon
  to throw is back in its hand a second after it left. This is from the code; the running
  game was not seen.
- Both: a creature with a weapon to throw and no melee weapon has an empty hand until its
  target first comes within range. The goblin ballista stands unloaded until then.
- Collector's Edition: the item that leaves is whatever the hand shows by then. A creature
  that changes weapons between the start of a throw and the moment the weapon leaves throws
  its blade. The Steam release lets only ammunition and weapons to throw fly.
- Collector's Edition: the bow and the throw read the weapon of the first hand, though the
  routine before them chose by the hand that attacks.

## Open points

- Whether the Steam release counts the time for which an attack keeps a player from walking down
  faster with its level. The routine that starts the attack hands it over whole; the one that counts
  it down was read for the Collector's Edition alone (`0049a4a0`).
- The combos of a player, the attack of a held button and the skills in an attack are read from
  the code and were not compared with the running game.
- What gives a player the weapon stance 4, two swords: the routine that dresses it sets 3 for any
  second weapon, so only the stance of an item could.
- What the action button does with a prop whose kind has flag `0x4000` in front of the player: it
  calls `004acd10` in place of a swing.
- The attacks of the body types, the steps aside and back and the rule by which a hit makes
  a creature step back are read from the code and were not compared with the running game.
- Whether the Collector's Edition hands back a weapon that was thrown. The Steam release
  refuses to pick up an item that flew (`004365b0`). The routine of the Collector's Edition
  does not ask (`0042a810`), and it gives a new item for an object that has no instance, so a
  weapon that is never used up could be picked up over and over. What finds the object ahead
  of the player was not read.
- The offset of the heading of a player's missile that flies at nobody (`006a3530`), which was
  not followed.
- Whether a creature that dies with a shot under way still lets it go. Nothing that was read takes
  the queued action back.
- What state 0x12 is, in which a creature of the Steam release may shoot as well.
- The state of a target that is aimed at a quarter of its height up, not at 0.75.
- Whether a held key presses the block button again and again, as a keyboard repeats a key.
  The command sets the bit of a press each time that it runs (`004156f0`); the mouse sets it
  once for a click.

## What the code here does

`odl::rules::collectors::chance_to_hit` is the chance above. `odl::rules::CombatRules` has the
rules of an attack for either release: what a creature and a player bring to it, how it ends,
and how a player holds its guard up (`odl::rules::Guard`). `odl::rules::next_move` has [the
moves of each body type](#the-moves-of-each-body-type), which are code and not read from the
game's files, since the game has them in its program alone. `odl::simulation::ActingCreature`
has a creature start them, with their hits, sweeps and combos, and
`odl::simulation::PlayerCharacter` the player character, on the left button of the mouse or the key
of `attack` in the settings: the moves of its weapon stance (`odl::rules::weapon_stance`) and of
where it steps, with the finisher by the rule of each release (`odl::rules::PlayerAttacker`).
`game/controls` tells a button that is held since a double click, which the Steam release asks
for. `odl::simulation::Simulation` lands them: a creature's on that player, and each hit of the
player's on the creature that it meets or that its sweep reached, whose script it tells, which
it provokes and which earns the player experience when it dies ([what a kill is
worth](character-growth.md#what-a-kill-is-worth)), with the skill experience of a hit that does
damage (`odl::rules::Growth`). `odl::rules::CombatRules::attacker` is the player as the attacker
of one hit, with the weapon and the skill that deal it. The player holds its guard up on the
right button of the mouse or the key of `block`, and the simulation says whether an attack comes
at that guard and whether somebody to fight is ahead (`odl::simulation::Simulation::foe_ahead`).
Who is hurt staggers by `odl::rules::CombatRules::hit_reaction`, in each release by its own
rule, and the simulation says whose [blood](effect-launching.md#hits-and-what-they-do) shows,
where a hit that does no damage throws its sparks and which weapons and claws show an effect of
their own (`odl::rules::hit_effect_of`), all of which the scenes launch.

What counts so far:

- **The Collector's Edition**: the strike, the parry and the armour of the two, the accuracy
  of the weapon, the roll of its damage, the Strength of a player, and the 1 less of a
  creature's attack on a player.
- **The Steam release**: the levels, the miss and the dodge, the quality of the weapon with
  the Strength, a player's critical hit, the damage of a creature on a player, and what
  armour takes off. A creature is spawned with the attributes, the hit points and the wait of
  that release.
- **The skills of a fight**, by the rule of each release: that of the weapon which deals the
  hit, those for two weapons and for a weapon for two hands on the second hit of a move, Kung
  Fu in a punch and a kick, Parry against an attack and a missile, and Iron Will when a player
  staggers. The second hit of a move is dealt with the weapon in the second hand of a player
  that holds two, which wears of it in the Steam release.
- **What a player wears** (`odl::rules::CombatRules::player_fighter`): the ratings of its armour and what
  its gear adds to the armour, the strike, the damage, the wait and to the parry, which is the dodge
  in the Steam release; there the rating of its shield, its skills of armour and the quality of the
  pieces as well. The [bonuses of a find](../formats/item-table.md#item-instances) add to the same
  numbers and to the attributes, but for those named below. In the Collector's Edition a piece that
  asks for more than its wearer has takes [its
  shortfall](character-growth.md#what-the-attributes-give) off the strike and the parry and adds to
  the wait.
- **The guard of a player**, by the rule of each release, and its stance of a fight. A shield
  with a rating blocks every attack that comes at the raised guard from within an eighth of a
  turn of where the player faces.
- **The guard of a creature** (`odl::simulation::ActingCreature::raises_shield`), and its counter
  to an attack that it avoids.
- **The wear of shields** (`odl::rules::CombatRules::condition_after`), of the player and of
  creatures, by the rule of each release. One that breaks is no longer drawn, and one of the Steam
  release that is worn lets its share through and is less armour. The
  [grade](treasure.md#how-a-find-is-made) of the weapon and of the pieces counts there.
- **The wear of a player's armour** (`odl::rules::CombatRules::wear_armour`), by the rule of each
  release, and in the Steam release that of its weapon (`odl::rules::CombatRules::wear_weapon`) and
  of the weapons of creatures (`odl::simulation::Actor::wear_weapon`), which then roll less damage.
- **The push** (`odl::rules::push_of` and `odl::simulation::Push`), of a player and of
  creatures, dead or alive. It wears off as in the game at 30 frames a second, whatever the
  frame rate is. The first of a move's two hits pushes less (`odl::rules::Move::pushes_less`),
  a player's as a creature's.
- **The second weapon of a creature** (`odl::level::second_weapon_of`): it is drawn, the
  creature strikes with it one time in three by [the rule
  above](#which-weapon-a-creature-holds), and the attack is then dealt, pushes and shows
  its effect with that item.
- **The light of claws** (`odl::rules::claw_light_of`): which attack lights which claw, the try
  that it takes, when both go out, and the [emitter](carried-emitters.md#what-the-code-here-does)
  on each hand meanwhile.
- **The attack of a leap**: a creature [in the air from its
  leap](creature-behaviour.md#leaping) starts the move that its body type has for that, as soon
  as it is near enough and free to strike.
- **The bows and the weapons to throw of creatures.** A creature carries its ranged weapon
  put away (`odl::level::ranged_weapon_of`, `put_away_of`), takes it in its hand by [the rule
  above](#which-weapon-a-creature-holds) (`odl::simulation::ActingCreature`), and shoots or
  throws in the time of its body type (`odl::rules::shot_of`) when it has a clear line.
  `odl::simulation::Simulation` has the missile fly, stop at the world and land on the player
  character, by the roll of each release (`odl::rules::CombatRules::resolve_missile`), with
  the push of items 324 and 356. The scenes draw the arrow in the hand and the missile in the
  air.
- **The bow and the weapon to throw of the player character.** An attack with either in the
  hand shoots or throws in the times above (`odl::rules::shot_of_a_player`,
  `odl::rules::CombatRules::shot_delay`), at the foe ahead by the rule of each release or
  where the player looks, and uses nothing up (`odl::rules::missile_in_hand`). The missile
  lands on the first creature in its way by the roll of a missile, with the range and the aim
  of the player's skill, and one that misses flies on past that creature and sinks. The
  missile of a creature lands the same way on another creature. A weapon that was thrown lies
  for 5 seconds and cannot be picked up.
- **The weapons that shoot magic** (`odl::rules::cast_of_a_weapon`), of players and of creatures:
  the attack launches [the missiles of the weapon](effect-launching.md#weapons-and-items), which do
  the damage of a spell and not that of an attack.
- **The statuses and conditions** of the two (`odl::rules::StatusRules::weigh`), and [what a hit
  may add](#what-a-hit-may-add) (`hit`), of attacks and of missiles.
- **[Area damage](#area-damage)**, for [spells](spells.md#what-the-code-here-does), traps and an
  item that blows up as it is picked up, with the shields and the resistances of both releases
  (`odl::rules::Spells`).

Not as in the game:

- Of the skills only those named above count, those of armour in the Steam release and that of a
  missile for its aim and its range: Sneak, Backstab, Critical Strike, Inflict Wounds, Crushing Blow
  and the rest add nothing to an attack, and neither does a target that is busy with its own attack
  or staggers. Heraldries count for the resistances alone. In the Collector's Edition the skill of a
  weapon to throw adds nothing to the strike of its missile. What gear adds to the critical hits,
  the power and the influence counts for nothing.
- A player that swims starts no attack until it stops. Only the [effect 13](#what-a-hit-may-add) of a
  weapon gives a killing blow.
- A push goes along the ground alone, also in the air. A creature is not pushed off a ledge: it
  stops where there is no floor within a step. The first creature of a level pushes like any
  other, and monster 744 is not pushed when it dies.
- A player that shoots shows no arrow in its hand, and one that throws keeps its weapon in sight.
- The magic weapon of a creature never runs out of charges.
- A weapon that was thrown cannot be picked up in the Collector's Edition either, which the
  game was [not read](#open-points) to settle.
- What a creature had that falls beside its body is whole, where the game leaves it as worn as it was.
- A worn weapon also does less with the damage that a spell on it gives, where the Steam release
  asks for its condition only when no spell does (`0042b0d0`).
- The guard of the Steam release stays up without a break, where the game takes it down and
  puts it up again every second or two.
- A creature that has no shield with a rating holds none up. The game has some body types block with
  none, but none of those would raise it by itself.
- The four NPCs that the game lets nobody hurt, or only with one item, can be hurt like
  any other.
- The bare hands of body types 136, 140 and 141 count as a Kung Fu of 1 in the game and as none here.
- A claw is lit on a hand that a cast or a status has put an emitter on already, where the game lights none.
- An attack or a sweep of a creature meets the player character, and another creature only [when
  the two are foes](creature-behaviour.md#what-the-code-here-does).
- A missile starts 0.75 of the creature's height up, not in its hand, and meets a cylinder round
  whom it meets, not the triangles of a model. Items 324 and 356 push the player alone. A missile
  does not stay in whom it hits, and makes no sound. One that is in the air is not saved with the
  game.
- Body type 40 throws in one attack, at its first try. A creature that dies with a shot under
  way does not let it go, which the game was [not read](#open-points) to settle.
- Of what settles [which weapon a creature holds](#which-weapon-a-creature-holds), the count of
  its arrows, item flag `0x20000`, the flag of the creature and the rule of item 365 are left
  out. No bow and no weapon to throw in the game's files has that item flag.
- A clear line minds other creatures within 384 units, but the world and the props on the line
  alone. A missile is always aimed at 0.75 of its target's height, a prop stops it as the
  world does, and it is gone after 10 seconds in the air. The arrow in a creature's left hand
  is drawn beside what that hand holds, where the game shows it in its place.
- In the Steam release a missile wears a shield and armour by the rule of an attack; the
  numbers that the game's routine for a missile hands over were not compared with those of an
  attack.
