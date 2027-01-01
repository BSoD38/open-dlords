# Combat

How the game decides whether an attack hits. This page has the rules of the Collector's Edition; the Steam
version has [its own](steam.md). All of it was read from the code, and none of it has been tried in the
running games.

| Page | What it covers |
|---|---|
| [Combat](README.md) | Who hits: the chance to hit, parrying, armour and the time between attacks |
| [Swings, the guard and combos](swings.md) | How an attack is made, by a player or a creature |
| [The moves of each body type](moves.md) | A reference table of every attack of every creature |
| [Shooting and throwing](missiles.md) | Bows, thrown weapons and how missiles fly |
| [What a hit does](damage.md) | Damage, stagger, knockback, added effects, area damage and wear |
| [Combat in the Steam version](steam.md) | Where its rules differ |
| [Combat in this engine](engine.md) | What is built, and what still differs from the game |

What a fighter brings to a fight comes from [the character sheet](../character-growth.md). [Spells](../spells.md) and
[statuses and conditions](../statuses.md) have pages of their own.

"Random below `n`" is an integer from 0 to `n − 1`. Quotients and products are cut to a whole
number towards zero unless it says otherwise.

## The chance to hit

The attacker's total A against the defender's total D:

1. c = 50 + (A − D) / 2.
2. When A is above D, c + A / 100 × (100 − c) × (1 − D / A).
3. Rounded, and held from 5 to 95.

A number from 0 to 99 that is not above c succeeds, so the true chance is c + 1 percent. The
second step takes away once c is above 100: against a D of 40 the chance is best for an A
from 120 to 160, is down to 82 at 200 and to 5 from 280 on. See
[the oddities](#oddities-of-the-original).

## An attack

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

- **Strike**: the [sheet's](../character-growth.md#what-the-attributes-give) attack + 2 × S. For the
  second of two weapons the attack is 10 less, plus the skill for two weapons.
- **Parry**: the sheet's + what the gear adds + 2 × Parry + Sneak / 2 + the heraldries + 5 with
  status 12. A target that is asleep, held, in vines, charmed, of stone or blind has only what its
  gear adds. Fear halves the part of the heraldries.
- **Armour**: the sheet's + what the gear adds − the attacker's skill with the weapon, + 5 with
  status 9, + 5 with status 12, + 10 in vines.

**What a player wears** (`004defe0`). The sheet's armour is the rating, 0x6A of [the
item](../../formats/tables/item-table.md), of the armour and the belt that it wears. The rating of a
shield is kept apart, for the guard that is held up. What the gear adds to the armour, the
strike, the parry, the damage and the wait is the sum of 0xA6 to 0xAE over everything worn,
and of the weapons the one in the hand alone adds anything. [Gear that asks for more than its
wearer has](../character-growth.md#what-the-attributes-give) takes its shortfall off the strike
and the parry.

S is the sum of these, and beside it the damage in percent:

| What | S | Damage |
|---|---|---|
| The weapon's skill, half of it on the second hit | + skill | |
| What the gear adds, less the shortfall | its sum | its sum |
| Strength of a player | | Strength − 25 |
| Heraldries | [their own](../character-growth.md#the-heraldries) | their own |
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
| [A spell on the weapon](damage.md#a-spell-on-the-weapon) | its own | its own |

Backstab counts for nothing without Sneak, and neither asks for hiding.

**The style of an attack** adds to it: the finisher of a combo has S +4, damage +100 % and
strikes everybody within an arc; a kick has +100 %; the finisher of bare hands +300 or
+400 %. The finisher with a weapon needs level 5 in its skill.

**The damage** is the roll of the weapon, 0x7A of [the item](../../formats/tables/item-table.md), and the
damage in percent on top, with the fraction as a chance of one more. A punch or a kick of Kung
Fu, styles 0x2b to 0x2d and 0x2f to 0x3b, adds a roll from 1 to Kung Fu + 1 and half of Kung
Fu, once the attack is past the armour. For those styles Kung Fu also stands for the skill of
the weapon, in S and against the armour. The plain fists, styles 0x15 and 0x16, count no skill
at all. A creature's attack on a player does 1 less half the time.

## The attack delay

A player waits for the attack interval of [the sheet](../character-growth.md#what-the-attributes-give)
with what the gear adds; the heraldries, status 12 (a quarter) and status 7 (half) take their shares
off one after the other, and 200 ms are left at the least. A bow adds 1,166 or 700 ms, a throw 600,
a magic weapon its time of use.

A creature waits 500 ms + field 0x128 of its record for an attack, 1,166 + that for a missile,
and no less than the time that its [shot or throw](missiles.md#how-a-creature-shoots-and-throws) keeps it
busy. After an attack it waits no less than the time for which [that
attack](moves.md) keeps it from walking, and than the time that an attack
of a combo takes. While it waits it [holds back, and may step aside or
back](../creature-behaviour.md#steps-aside-and-back).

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
- The offset of the heading of a player's missile that flies at nobody (`006a3530`), which was
  not followed.
- Whether a creature that dies with a shot under way still lets it go. Nothing that was read takes
  the queued action back.
- What state 0x12 is, in which a creature of the Steam release may shoot as well.
- The state of a target that is aimed at a quarter of its height up, not at 0.75.
- Whether a held key presses the block button again and again, as a keyboard repeats a key.
  The command sets the bit of a press each time that it runs (`004156f0`); the mouse sets it
  once for a click.

## Where it is in the code of the games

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
