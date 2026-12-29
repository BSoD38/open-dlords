# Combat

From the roll of a blow or a missile to the harm that it does. The two releases go by
different rules, so each has its own part. What a member brings to a fight is worked out in
[character-growth.md](character-growth.md), what spells do is in [spells.md](spells.md), and
what a status or a condition is in [statuses.md](statuses.md). Everything here was read from
the code and nothing was tried in the running games.

| Routine | 1.5C | Steam |
|---|---|---|
| The chance to hit | `00426cb0` | none |
| A blow lands | `00426d60` | `0042b0d0` |
| A missile lands | `00428ba0` | `0042d9b0` |
| What a hit may add | `00425250` | `0042a2a0` |
| The killing blow | `0042b7e0` | `00437510` |
| Harm is done | `0041ba50` | `00427eb0` |
| What armour takes off | none | `00426150` |
| What resistance takes off | `00418a10` | `0041ec60` |
| A character is told of a blow | `0041cdc0` | `00421470` |
| The flinch | `0041b760` | `00427b00` |
| The push | `00426890` | `00425d20` |
| Harm round a point | `0041cf30`, `0041d300` | `0042ee40`, `0042f340` |
| Starts an attack | `0042cbb0` | `004389d0` |
| The block button | `00443a40` | `0044bd70` |
| A guard goes up, comes down | `00424d70`, `00424c50` | `00424e50`, `00424cf0` |
| A member goes on behind its guard | `00442420` | `0044ab40` |
| Whom a member has to fight | `00494910` | `004a9e60` |
| The wait after an attack | `0042bcd0`, `0042bb10` | `00437a10`, `00437860` |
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

### A blow

One number is drawn for the whole blow and set against two chances:

1. **Parry.** Above the chance of the strike against the parry: warded off.
2. **The shield.** A target that holds its guard up, has a shield and faces the attacker
   within an eighth of a turn blocks the blow whole.
3. **Armour.** Above the chance of the strike, plus twice the weapon's accuracy and Kung Fu,
   against the armour: stopped.

What gets through does all its harm. **Armour never lessens a blow**, it only decides whether
one gets through, and because one number serves both chances the smaller of the two is the
chance of the blow.

The totals:

- **Strike**: the [sheet's](character-growth.md#what-the-attributes-give) attack + 2 × S. For the
  second of two weapons the attack is 10 less, plus the skill for two weapons.
- **Parry**: the sheet's + what the gear adds + 2 × Parry + Sneak / 2 + the heraldries + 5 with
  status 12. A target that is asleep, held, in vines, of stone or blind has only what its
  gear adds. Fear halves the part of the heraldries.
- **Armour**: the sheet's + what the gear adds − the attacker's skill with the weapon, + 5 with
  status 9, + 5 with status 12, + 10 in vines.

**What a member wears** (`004defe0`). The sheet's armour is the rating, 0x6A of
[the item](../formats/item-table.md), of the armour and the belt that it wears. The rating of
a shield is kept apart, for the guard that is held up. What the gear adds to the armour, the
strike, the parry, the damage and the wait is the sum of 0xA6 to 0xAE over everything worn,
and of the weapons the one in the hand alone adds anything.
[Gear that asks for more than its wearer has](character-growth.md#what-the-attributes-give)
takes its shortfall off the strike and the parry.

S is the sum of these, and beside it the damage in percent:

| What | S | Damage |
|---|---|---|
| The weapon's skill, half of it on the second blow | + skill | |
| What the gear adds, less the shortfall | its sum | its sum |
| Strength of a member | | Strength − 25 |
| Heraldries | [their own](character-growth.md#the-heraldries) | their own |
| Axe, for a Dwarf; for any other member | +1; −2 | +10 |
| From behind with Sneak; from the side | + Sneak; half | 25 + 10 × Backstab, 200 at the most; a third |
| Weapon made against the target's type | +5 | twice, at the end |
| Attacker blind; afraid | −10; −2 | |
| Target asleep, held or of stone | +10 | |
| Target blind; afraid | +5; +2 | |
| Target unseen; faint | −25; −15 | |
| Attacker unseen; faint | +4; +2 | |
| Target busy with its own attack | + a quarter of the seconds left, 5 at the most | |
| Target reeling from a blow | +4 | |
| Status 1; status 12 of the attacker | +2; +5 | ; +35 |
| Status 3 of either; status 4 of either | | +100; +50 |
| Status 10 of the attacker, last | S / 2 − 10, and the attack halved | |
| Status 5 of the attacker, last | | P / 2 − 50 |

Backstab counts for nothing without Sneak, and neither asks for hiding.

**The style of a blow** adds to it: the last blow of a row of swings has S +4, damage +100 %
and strikes everybody within an arc; a kick has +100 %; the last blow of bare hands +300 or
+400 %. A row's last blow needs level 5 in the skill.

**The harm** is the roll of the weapon, 0x7A of [the item](../formats/item-table.md), and the
damage in percent on top, with the fraction as a chance of one more. Bare hands add a roll
from 1 to Kung Fu + 1 and half of Kung Fu. A creature's blow on a member does 1 less half
the time.

A blow lands a moment after it starts, so its target can move away. The routine that starts
one (`0042cbb0`) has blows of its own for some sixty bodies, by the number of the body: the
action that plays, when the blow lands, and for some a second blow or a row of them. A
creature of any other body plays action 10, and its blow lands 0.35 seconds later. The
goblins, body 20, play action 71, and theirs lands after 0.45; their second, action 72, lands
after 0.25.

**A row of blows.** A blow of a row sets two times: how long it takes, and how long after
that the next of the row can still follow. For the first chop of a goblin they are 0.6 to 0.7
seconds and 0.2. Once the first has run out a creature goes on with its next blow two times
in three, in that same turn of the loop and so only if it still reaches its target; else the
row is over, and its next blow is the first again (`00497f80`).

**A member** swings on the action button (`00443af0`), which the left button of the mouse
presses as well (`00443e00`); the right one is the block button. A click starts a swing when
the member stands or walks and its wait is over (`0048ed70`), and one that comes too early
is lost. The wait after a swing is the time between two blows, or the time that the swing
takes when that is longer. A click after that time, while the next can still follow, takes
the wait away, so that the next swing of the row starts at once (`0049a4a0` counts both
times down).

**The guard.** The block button, which the right button of the mouse presses as well, asks for
the guard at a press, of a member that stands on the ground (`00443a40`), and the guard goes up
once the member could swing: well, not reeling, and its wait over (`0048ed70`). **It stays up
for between one and two seconds**: the routine that raises it sets a count of 1,000 to 1,999
thousandths of a second, and the one that moves every creature takes the guard down when that
has run out (`00497f80`). Nothing renews the count, so holding the button keeps the guard no
longer. Letting go of the button takes it down sooner, and so does any flinch (`0041b760`).
After each of the three the member has to press again. Behind it the member

- starts no swing and does not jump;
- only walks: forward at 0.45 of its speed, sideways at 0.6, and back as fast as ever;
- stands in action 13, and moves in the steps of a fight: action 62 forward, 44 back, 42 to
  the right and 43 to the left. Forward comes before sideways, and sideways before back, so
  one that goes back and to one side steps aside. When the guard comes down it stands or walks
  as before.

Any member can hold its guard up, and only one with a shield blocks with it: one whose shield
has a rating, or that a spell shields (`00418690`). A blow that the shield blocks throws
[sparks](effect-launching.md#blows-and-what-they-do) and wears the shield.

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

The guard lasts one to two seconds as a member's does. The creature stands in action 13
meanwhile and turns with its target. Then, and after a flinch, it thinks of its shield again after
0.2 seconds at the soonest, but may strike at once. It blocks as a member does.

**A creature that wards a blow off** answers it one time in two, whether by its parry or with its
shield: its guard comes down, and what is left of its own wait is gone.

**A big attacker** is felt all the same when a shield blocks its blow or armour stops it: the
target [reels](#the-flinch) as of no harm at all, whenever it was hurt last, which has a
member wince for 0.1 seconds and takes its guard down, and [it is pushed](#the-push). The big
bodies are 8, 16, 25, 35, 36, 40, 44, 51, 61, 63, 69, 72, 73, 74, 79, 83, 146, 149, 150 and
152. In the Steam release nobody reels of no harm, so the push alone is left there.

**The stance of a fight.** A member stands in animation 9 in place of 0 while it has somebody
to fight (`00449330`): the creature that is nearest by its distance and its angle of those
within 24,576 units and an eighth of a turn to either side of where the member faces, that it
sees, that a blow can strike, and whose script, if it has one, was provoked (`00494910`, asked
by `00442700` in every frame). With a bow in its hand the animation is 62. It goes back to 0
for a swing, and passes no time with the actions of one that waits.

**What it strikes with** is the weapon in its hand. A hand that holds nothing holds item 1,
the fist: 1 to 2 of harm, a reach of 1,536, the skill Fist.

**The way of holding** is one of the seven [styles of a body](../formats/body-table.md#styles),
and the game works it out whenever it dresses a member (`004825a0`, Steam `00498fb0`). It is
the stance, 0x24 of the item, of the first weapon it wears that is for blows: of kind 0, or
a magic weapon of kind 3 with flag `0x20000`. It is 3, two daggers, when a weapon that shows
is in the second hand, whatever the two are. With no weapon it is 0, the fists, or 6 for one
that knows Kung Fu.

**The row** starts with style 0x15, and goes on with 0x16 and 0x17. After that comes the
blow that ends a row, 0x1a, in the ways of holding 1, 3 and 4; in the others 0x18 comes
first. Only a member with 5 or more in the skill of its weapon gets to the blow that ends a
row: for any other the row is over before it. The row of the fists is over after 0x16, and
Kung Fu adds nothing to it: it counts for the rows of the way of holding 6, which are other
styles. A member that steps aside starts with 0x1b and one that steps back strikes with
style 1.

Each swing plays its action, 101 for 0x15 to 104 for 0x18, and 0x15 adds 256 to the reach.
The times are the seconds after which the blow lands, those that the swing takes, and those
in which the next can follow:

| Way of holding | 0x15 | 0x16 | 0x17 | 0x18 |
|---|---|---|---|---|
| 0, fists | 0.65, 0.8, 0.3 | 0.5, none, none | | |
| 1, one hand | 0.43, 0.4, 0.4 | 0.36, 0.4, 0.4 | 0.33, 0.5, 0.4 | |
| 2, both hands | 0.5, 0.75, 0.35 | 0.3, 0.5, 0.4 | 0.36, 0.5, 0.4 | 0.36, 0.5, 0.4 |
| 3 and 4, a weapon in each hand | 0.3, 0.8, 0.3 | 0.2, 0.65, 0.3 | 0.36, 0.4, 0.3 | |
| 5, a staff or a pole | 0.66, 0.7, 0.4 | 0.76, 0.7, 0.4 | 0.66, 0.8, 0.4 | 0.53, 0.6, 0.4 |

With a weapon in each hand the second one strikes too, 0.73, 0.5 and 0.4 seconds after the
swing starts.

The Steam release has the same numbers, and divides the time after which a blow lands and
the time that a swing takes by 1 + 0.02 × the level of the member: by 0.8 of that in the way
of holding number 3, and by 1.35 times it for a member with flag `0x80` (`004389d0`).

When it lands the game looks anew for whom it meets (`00417e90`). Its reach is 0x4E of the
item, and what the attacker's radius is above 512, up to the edge of the target, in a cone of
51 degrees to each side of where the attacker faces: 144 units of angle. The two must be no
farther apart in height than the reach, with nothing between them. Of several it meets the
one with the least distance and twice the angle.

A character with a script [is told of the blow](npc-scripts.md#who-is-told-of-a-blow) before
anything is rolled, and one with `bflag` 2 is not struck at all. One that cannot be hurt is
met like any other, so that a blow ends with it.

### A missile

As a blow, with these changes:

- The arrow counts and not the bow: its harm, its accuracy, its effects.
- S is the skill with the bow or the throw and what the gear adds, less one for each 3,072
  that the target is beyond the weapon's range and 1,024 a level of the skill.
- The Parry skill counts once, and the heraldries of the defender by half. A creature has
  parry and armour 10 less.
- **The harm is the roll alone.** Strength, the damage of the gear, statuses, the type of the
  target and Backstab add nothing. The Hunter's 25 % is all there is.
- The aim beyond 2,048 is thrown off by up to ((distance − 2,048) − 512 × k) / 8 on each
  axis, with k twice the skill, or a creature's level + 2.

### What a hit may add

A weapon has up to four effects, each with a chance and a strength (0x8A of the item): 1 sleep,
2 and 3 stun, 4 paralysis, 5 fear, 6 blindness, 7 poison, 8 disease, 9 frost, 11 vines,
12 stone, 13 a killing blow and 15 bleeding. Effects 10 and 14 do nothing in either release.

Of the skills of a member, k being the level and c the chance of the weapon's own effect:

- **Inflict Wounds** bleeds and **Crushing Blow** stuns, with c + 3 × k + 5 %, 50 at the most.
- The Conqueror and The Vixen add 25 and 10 % of fear.

**A weapon with a strike effect** (0x5C) works for a creature, and for a member whose Magic
Weaponry (skill 34, 25 in the Steam release) reaches the item's level: a burn, a wound or a
frost, and [an effect that shows](effect-launching.md#blows-and-what-they-do). The blow of a
[claw](../formats/item-table.md#attack-flags) has such an effect of its own on some bodies.

**A critical blow kills outright**, and does no more harm when it does not. Its chance is
2 × k + 8 % with Critical Strike, or Hawkeye for a missile, 35 at the most; The Eagle, The
Four Winds and The Serpent add 5 each. Then:

1. X = 125 − the target's hit points, not below 0, − 2 × its level.
2. X less its share of the petrification resistance, half of it in percent.
3. The target dies when random below 150 is below X.

So who has 125 hit points left cannot be killed that way.

### Harm

`0041ba50` takes the harm off: The Defender takes a fifth less and The Protector a tenth.
Resistance is not asked for a blow. At 0 hit points the creature dies; there is no state in
between. The Angel stops at 1.

### The wait after an attack

A member waits for the time between two blows of [the sheet](character-growth.md#what-the-attributes-give)
with what the gear adds; the heraldries, status 12 (a quarter) and status 7 (half) take
their shares off one after the other, and 200 ms are left at the least. A bow adds 1,166 or
700 ms, a throw 600, a magic weapon its time of use.

A creature waits 500 ms + field 0x128 of its record for a blow, 1,166 + that for a missile.

### The flinch

Harm makes its target reel, and that breaks off a spell and the blow that it has on its way.
Not within three seconds of the last harm when the harm is small (not above random below the
hit points left, + 2). Iron Will takes random below the skill + 2 off first. A big creature
takes no notice of less than 5 to 9, and its own blows always get through.

How hard it reels goes by n, how often the harm can be divided by 3 before nothing is left,
6 at the most:

| n | It reels | For |
|---|---|---|
| 0, 1 | lightly | 100 × (n + 1) ms |
| 2 | lightly or plainly, one time in two each | 300 or 500 ms |
| 3 | plainly or hard, one time in two each | 600 or 1,200 ms |
| 4 to 6 | hard | 100 × (n + 9) ms |

A creature does nothing else for that time, and takes the blow with action 11 however hard
it is. A member that reels lightly goes on as it was: the blow shows over what it does, action
138, and it waits as long before its next blow. One that reels plainly takes the blow as a
creature does, and one that reels hard staggers, action 139.

**Thrown on its back.** A goblin or a goblin mage (bodies 20, 31 and 155) that reels with an n
above 1 falls on its back one time in two, action 76, and lies for 1.75 seconds. A borloth
(body 73) does with an n of 4 or more one time in three, for 4 seconds.

### The push

A blow that does harm pushes its target straight away from the one that strikes, the blow that
kills it too. How hard, from the harm that it does:

1. 128 × the harm + 3,072 for a member and for the bodies of the table, or 1,536 for any other
   creature, 5,120 at the most.
2. More for a big attacker:

   | Body of the attacker | More |
   |---|---|
   | 41 | 1 |
   | 16, 44, 63, 149, 150 | 1,024 |
   | 8, 34, 40, 46, 51, 73, 147, 148, 151 | 2,048 |
   | 25, 35, 36, 61, 69, 72, 74, 79, 83, 146, 152 | 3,072 |

3. A big target takes a share of it alone, that of [a blast](event-instructions.md#a-blast),
   with a sixteenth for bodies 149 and 150 as well. The bodies and the records that a blast
   does not move are not pushed by a blow either.
4. 0.08 % goes for each unit of the target's weight, of which 200 count at most. A member
   weighs 150, whoever it is.

What is left is a speed, which carries the target on and wears off as a blast's does: some
1,200 units for a light blow of a member on a goblin, and 600 for one of a goblin on a member.
On the ground nothing lifts the target, in water it goes half as far, and walls stop it. **An
attacker whose record has the flag `0x4000` pushes nobody.** A big attacker pushes with a blow
that a shield blocks or armour stops as well, by the harm that it would have done.

### Harm round a point

Traps, spells and what burns on the ground: whole within an inner radius, then straight down
to 0 at the outer one, with a roll for each target. A shield that faces the point blocks it,
but for poison and gas. Then the resistance:

1. R is the target's number for the type. A member adds [its heraldries](character-growth.md#the-heraldries),
   100 at the most.
2. Status 12 adds 30. A ward (statuses 16, 24, 25 and 26) makes it 90 + random below 20 at the
   least, less random below 10 × Spellfire of the attacker.
3. At 100 nothing gets through.
4. For a condition, not for harm: − random below the attacker's level + random below the
   target's.
5. R is 95 at the most, and R / 2 + random below R / 2 percent come off.

So 40 % of resistance takes off 20 to 39 %. **Drain Life** gives a member back 1 + random
below the skill, a third of the harm + 1 at the most, with a chance of 10 + skill × harm
percent. It works here and never with a blow.

### Wear

- **Armour** wears half the times that a blow of 2 or more reaches it, whether or not it stops the
  blow. One piece of it does: the torso 35 %, the legs, the shoulders and the helmet 15 each, the
  gloves 10, the boots and the belt 5. The share of a piece that is not worn goes to the next in that
  order, and nothing wears when none comes after it. Robes never wear. The piece loses its durability,
  and breaks, by the two rules of a shield below, with n its rating, one random number below 3 more and
  another less, 1 at the least.
- **A shield** wears when the harm that it blocked is above its rating n. A random number below 2, one
  below 3, and so on, n of them, come off the harm, down to 2 at the least. It loses a random number
  below what is left.
- Of a shield that has lost anything, with c left of its durability d, a number below d is drawn:
  **it breaks** when that is d / 2 + c or more, and when nothing is left. So one that is not yet half
  worn never does. It is gone from the arm and from the pack, or from the creature.
- Harm of a type that the record of the shield resists by R percent wears it less by R / 2 + random
  below R / 2 percent, and not at all from 100 on, in either release. A blow has no type.
- What has no durability left breaks. **Weapons never wear.** Nor do the shields of bodies 25, 40, 43,
  61, 63, 87 to 90, 149, 150 and 152, in either release.

## The Steam release

The levels decide who hits, there are misses and dodges, and armour takes harm off.

### Who hits

Two numbers are drawn. La and Ld are the levels of the attacker and the target, and
G = (La − Ld) + 10 × ((La − Ld) / 3).

1. **Miss**: 100 − (B + G + 0.2 × (Dexterity + skill + S) / (1 + (La − 1) / 100)) percent, from
   0 to 95. B is 90; with the [difficulty](statuses.md#the-strength-of-a-creature) q above 1 it
   is 90 − 5 × q for a member and 90 + 5 × q for a creature that strikes one. A blow under
   status 1, 4, 11, 21 or 22 never misses.
2. **Parry**: (Parry + half the skill with the weapon in hand) / (1 + Ld / 10) − G / 5. Only a member
   that has the skill.
3. **Dodge**: 0.2 × Agility / (1 + (Ld − 1) / 100) − G / 5 + what the gear adds + the heraldries + 5 with
   status 12.

The second number is set against the parry, and then against parry and dodge together. Who is
asleep, held, of stone or blind does neither.

S is the sum of the Collector's Edition but for this:

| What | S in Steam |
|---|---|
| Axe | +2 for a Dwarf, nothing for others |
| Weapon made against the target's type | +10 |
| Attacker blind; afraid | −20; −5 |
| Target asleep, held or of stone | +20 |
| The weapon's skill | Not in S: it has its own term above |

**Sneaking** is a status there (2), which any attack ends. Such an attack has S + 2 + Sneak and
damage + 100 + 5 × Sneak %, and from behind + Backstab and + 25 + 10 × Backstab %.

### The harm of a blow

1. The roll of the weapon, less when it is worn: r × condition / durability + 1.
2. + Strength / 10 × Q − Q, Q being the quality of the weapon. This is all that Strength does.
   A strike spell puts [its own roll](spells.md#in-the-steam-release) in place of these two.
3. The damage in percent: the style, sneaking, the heraldries, the gear, status 12 (+35) and
   status 3 (+100).
4. Kung Fu as in the Collector's Edition; twice for a weapon made against the type.
5. **Critical**: twice the harm, with 3 % and a seventh of the Dexterity.
6. A creature's harm on a member × q above 1.
7. **The shield**: blocked whole with 10 × (its condition / 10 + 1) %, a tenth of the condition in
   percent; else with p = 40 + 10 × its rating %, 100 at the most; else p / 2 + random below
   p / 2 percent comes off, and the rest goes on to the armour. A creature that answers the
   blow (below) takes nothing of it.
8. **Armour**: T / (1 + Ld / 10) / (1 + Q / 10) − G percent, from 0 to 75, with T the armour and
   the skill for its kind, changed by the accuracy of the weapon, and Q the quality of the
   pieces. When nothing came off, 1 less half the time.

The harm of spells and of what burns goes through the armour as well.

**The armour of a member** (`004fae80`). T is the rating of the armour, the belt, the bracers
and the shield that it wears, each less with its condition (`0041e920`): 1 + rating × what is
left of it, the rating at the most and 0 when nothing is. What the gear adds comes on top. **The
shield need not be raised for that.** T is taken times f (`0041e5a0`), from 0.25 to 1.5: 0.9,
and for each piece whose skill n is one of the five of armour, 11 for cloth to 15 for plate,
0.02 × (n − 10) × e more. With x the sum of the member's level in each of the five, divided by
1 + how far that skill is from n and cut to a whole number, less the quality of the piece, e
is x when that is not above 0, else half of x and 5 at the most. Q is the mean quality of the
pieces (`0041e520`), less the difficulty rounded when that is above 1, from 1 to 10. What the
gear adds to the parry adds to the dodge.

A missile does (1 + La / 10) times its roll, and a shield always stops it.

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
| Twisted Master | 2 × k + 8, 50 at the most | A creature fights for the member, 15 seconds |
| Seduction | 2 × k + 8, 50 at the most | Charms, and draws the others' hate, 10 seconds |
| Phantasm | 3 × k + 5, 50 at the most | The member is faint for 3 seconds |
| Whirlwind | 3 × k + 5, 50 at the most | The member is fast for 5 seconds |
| Cripple | 2 × k + 5 or 3 × k + 5 | One of seven at random: bleeding, fear, stun, weak, slow, blind, a killing blow |
| Divine Mend | 10 + k × the harm | Gives back up to a third of the harm |
| Lethal Strike, Hawkeye | 2 × k + 8, 35 at the most | The killing blow of the Collector's Edition |

What holds a member lasts 8 seconds at the most, half as long for each hold within the last
20 seconds, and does nothing after three.

### Other rules in Steam

- **The flinch** comes no sooner than 100 ms after the last harm, and n is 20 × the harm /
  the most hit points: nothing below 2, lightly at 2 for 300 ms, plainly at 3 for 600 ms, at
  4 plainly for 700 ms or hard for 1,300 one time in two each, and hard from 5 on. The same
  bodies are thrown on their backs. One that casts a spell does not reel and the spell is not
  lost: harm puts it off by up to 30 % of its time, then 20, then 10.
- **Armour** wears from level 5 on, every time that a blow of 2 or more reaches it. The piece is the
  one that the Collector's Edition picks, and it loses its durability by the rule of a shield below. For
  that n is its rating as its condition leaves it, with the member's level in the skill of the piece less
  its grade for one of cloth to plate, and one random number below 3 more and another less, 1 at the
  least. It then gives less with its condition. At 0 it stays and does nothing.
- **Weapons wear** from level 5 on, with a harm of 2 or more. The weapon loses a random number from 0 to
  m, m being a random number below n or half the harm, whichever is less. n is the rating of the shield
  that blocked the blow, as its condition leaves it, else half the armour of who is struck, and 2 at the
  least. The roll of a worn one is less, as [above](#the-harm-of-a-blow). At 0 it stays.
- **A shield** wears at any level (`00428f40`), by its rating n as its condition leaves it. For a member
  with s levels in Shield n is n × (2 + (s − the grade of the shield) / 10), s at the most; it is 1
  at the least. Nothing comes of harm that is not above a random number up to n. Then n random
  numbers come off, below 2, 3, 3, 4, 4 and so on. When less than 2 is left, it wears one time in
  two, as of 2. It loses a random number below what is left, and does not break.
- The push is the same, by the harm before armour takes its share: a blow of which nothing is
  left pushes too.
- **A creature** raises its shield by the same rule. It answers a blow that its shield blocked one
  time in two, and one that missed or that it parried or dodged one time in three.
- **The guard** of a member is up for as long as the block button is held. Its count runs out
  after one to two seconds as in the Collector's Edition, but the button asks for it again in
  every frame that it is held, so that it goes up again at once, and by itself after a flinch.
  The action button takes it down and swings (`0044bf70`), and it is up again when the wait
  after the swing is over. Behind it a member goes forward and sideways at 0.75 of its speed
  and back at 0.9, and back comes before sideways there. The steps are asked for faster than
  they are: 1.675 times forward, 1.5 times sideways and 1.35 times back (`0045bb60`). A member
  jumps behind its guard, which stays up in the air (`004064b0`; its mode is not that of a
  guard, as it is in the Collector's Edition), and a dodge or a roll goes on under it. No key
  holds it up: the command of the block button turns a mode of point and click on and off
  there, and the right button of the mouse alone blocks.
- **Whom a member has to fight** is looked for within 32,768 units and three sixteenths of a
  turn to either side.

## Oddities of the original

- Collector's Edition: **a much stronger attacker hits less often**, by the second step of the
  chance. A member with an attack of 200 against an armour of 20 gets through two times in
  three, and one with 260 one time in twenty.
- Collector's Edition: one number serves for the parry and the armour.
- Collector's Edition: Backstab does nothing without Sneak, and Drain Life nothing with a blow.
- Collector's Edition: the skills of a trap's missile are read from the memory before the
  first member.
- Both: a trap's missile is always blocked by a raised shield, whatever way the shield faces.
- Both: the creature that a level places first pushes as hard as a member, by the look of an
  index that is one too high.
- Steam: the sheet shows a critical bonus of the gear (0xE8 of the item) that the blow never
  reads, and nothing reads the power bonus (0xEA).
- Steam: Kung Fu counts twice for the hit.

## Open points

- The times of the blow that ends a row, of the rows of a member that steps aside and of those of Kung
  Fu: they are in the routine that starts a blow, and are not written out here.
- What gives a member the way of holding 4, two swords: the routine that dresses it sets 3 for any second
  weapon, so only the stance of an item could.
- What the action button does with a prop whose kind has flag `0x4000` in front of the member: it calls
  `004acd10` in place of a swing.
- What sets the object flag `0x8000`: it gives an attacker S −5, and who has it, or `0x1000` as a
  member that hangs on a ledge does, is not pushed and does not reel.
- In the Steam release, the range of a missile's speed and whether it learns that it hit.
- Whether a held key presses the block button again and again, as a keyboard repeats a key.
  The command sets the bit of a press each time that it runs (`004156f0`); the mouse sets it
  once for a click.
- In the Steam release, which nine of the twenty places for what is worn the quality and the skills of
  armour are read from (`0041e520`, `0041e5a0`): the first nine, with the torso, the belt, the legs and
  the boots among them. Whether bracers lie there was not read.

## What the code here does

`odl::rules::collectors::chance_to_hit` is the chance above. `odl::rules::Fights` has the rules
of a blow for either release: what a creature and a member bring to it, how it ends, and how a
member holds its guard up (`odl::rules::Guard`). `odl::simulation::ActingCreature` has a
creature start its blows and `odl::simulation::PartyMember` the member that the player leads, on
the left button of the mouse or the key of `attack` in the settings, in the row of its way of
holding (`odl::rules::way_of_holding`). `odl::simulation::Simulation` lands them: a creature's
on that member, and the member's on the creature that it meets, whose script it tells, which it
provokes and which the member is paid for when it dies of it ([what a kill is
worth](character-growth.md#what-a-kill-is-worth)). The member holds its guard up on the right
button of the mouse or the key of `block`, and the simulation says whether a blow comes at that
guard and whether somebody to fight is ahead
(`odl::simulation::ActingCreature::is_a_foe_ahead`). Who is hurt reels by
`odl::rules::Fights::reeling`, in each release by its own rule, and the simulation says whose
[blood](effect-launching.md#blows-and-what-they-do) shows, where a blow that does no harm
throws its sparks and which weapons and claws show an effect of their own
(`odl::rules::hit_effect_of`), all of which the scenes launch.

What counts so far:

- **The Collector's Edition**: the strike, the parry and the armour of the two, the accuracy
  of the weapon, the roll of its harm, the Strength of a member, and the 1 less of a
  creature's blow on a member.
- **The Steam release**: the levels, the miss and the dodge, the quality of the weapon with
  the Strength, a member's critical blow, the harm of a creature on a member, and what armour
  takes off. A creature is made with the attributes, the hit points and the wait of that
  release.
- **What a member wears** (`odl::rules::Fights::member`): the ratings of its armour and what
  its gear adds to the armour and to the parry, which is the dodge in the Steam release;
  there the rating of its shield, its skills of armour and the quality of the pieces as well.
- **The guard of a member**, by the rule of each release, and its stance of a fight. A shield
  with a rating blocks every blow that comes at the raised guard from within an eighth of a
  turn of where the member faces.
- **The guard of a creature** (`odl::simulation::ActingCreature::raises_shield`), and its answer to
  a blow that it wards off.
- **The wear of shields** (`odl::rules::Fights::condition_after`), of the member and of creatures, by the
  rule of each release. One that breaks is no longer drawn, and one of the Steam release that is worn
  lets its share through and is less armour. The [grade](treasure.md#how-a-find-is-made) of the
  weapon and of the pieces counts there.
- **The wear of a member's armour** (`odl::rules::Fights::wear_armour`), by the rule of each release, and
  in the Steam release that of its weapon (`odl::rules::Fights::wear_weapon`), which then rolls less
  harm. No member gets to level 5 by itself yet, so neither shows there but with a saved game of the
  original.
- **The push** (`odl::rules::push_of` and `odl::simulation::Push`), of a member and of
  creatures, dead or alive. It wears off as in the game at 30 frames a second, whatever the
  frame rate is.

Not as in the game:

- No status and no heraldry counts, and of the skills only those of armour in the Steam
  release. What a member wears adds nothing to its strike, its harm
  and its wait, and a piece that asks for more than its wearer has takes nothing off. The
  bonuses of a find add nothing.
- A member strikes with the weapon for blows that it wears, or with its fists, in the row of
  its way of holding whichever way it moves: a row never gets to the blow that ends it, the
  second weapon of a pair deals none, and one that knows Kung Fu has fists like any other.
  The style of a blow adds its reach and nothing else, and there is no killing blow.
- What a hit may add shows and does nothing: a weapon that burns has the flames of it, and
  leaves no burn.
- A push goes along the ground alone, also in the air. A creature is not pushed off a ledge: it
  stops where there is no floor within a step. The first creature of a level pushes like any
  other, and monster 744 is not pushed when it dies.
- A member cannot put a weapon on or take it off, and shoots and throws nothing.
- Nothing is repaired. In the Steam release the weapon of a creature does not wear. No spell shields.
- One with a bow stands as any other does in a fight: no member holds a bow yet.
- The guard of the Steam release stays up without a break, where the game takes it down and
  puts it up again every second or two.
- A creature that has no shield with a rating holds none up. The game has some bodies block with
  none, but none of those would raise it by itself.
- The level of a member stays what it is, whatever it has earned.
- The four characters that the game lets nobody hurt, or only with one item, can be hurt
  like any other.
- The difficulty is the normal one, whatever the settings say.
- A creature strikes with a weapon for blows alone: one with a bow, a thrown weapon or a
  spell does nothing. It strikes as soon as its wait is over, with the plain blow or those of
  the goblins: the blows that the game has for the other bodies are not read yet.
- Iron Will counts for nothing when one reels, a big creature reels like any other, and one
  that takes harm steadily does not strike back the sooner for it.
- Nothing is hurt by a missile or by harm round a point.
