# Combat

This page explains how the game decides whether an attack hits. It gives the rules of the Collector's Edition. The Steam
version has [its own rules](steam.md). All of it was read from the code, and none of it has been tried in the
running games.

| Page | What it covers |
|---|---|
| [Combat](README.md) | Who hits: the chance to hit, parrying, armour and the time between attacks |
| [Swings, the guard and combos](swings.md) | How an attack is made, by a player or a creature |
| [The moves of each body type](moves.md) | A reference table of every attack of every creature |
| [Shooting and throwing](missiles.md) | Bows, thrown weapons and how missiles fly |
| [What a hit does](damage.md) | Damage, stagger, knockback, added effects, area damage and wear |
| [Immunities](immunities.md) | The creatures that attacks cannot hurt, or that one item alone hurts |
| [Combat in the Steam version](steam.md) | Where its rules differ |
| [Combat in this engine](engine.md) | What is built, and what still differs from the game |

What a fighter brings to a fight comes from [the character sheet](../character-growth.md). [Spells](../spells.md) and
[statuses and conditions](../statuses.md) have pages of their own.

"Random below `n`" is an integer from 0 to `n − 1`. Unless a rule says otherwise, the game cuts quotients and products
to a whole number towards zero.

## The chance to hit

The game works out the chance from the attacker's total A and the defender's total D:

1. c = 50 + (A − D) / 2.
2. When A is above D, c + A / 100 × (100 − c) × (1 − D / A).
3. c is rounded, and held from 5 to 95.

The game then draws a number from 0 to 99. The attack succeeds if that number is not above c, so the true chance is
c + 1 percent.

The second step lowers the result once c is above 100. Against a D of 40, for example:

- the chance is best for an A from 120 to 160,
- it is down to 82 at an A of 200,
- and it is down to 5 from an A of 280 on.

See [the oddities](#oddities-of-the-original).

## An attack

The game draws one number for the whole attack and compares it with two chances:

1. **Parry.** The chance uses the attacker's strike against the target's parry. If the number is above this chance, the
   target parries the attack.
2. **The shield.** The target blocks the whole attack if it holds its guard up, has a shield and faces the attacker
   within an eighth of a turn.
3. **Armour.** The chance uses the strike, plus twice the weapon's accuracy and Kung Fu, against the target's armour.
   If the number is above this chance, the armour stops the attack.

An attack that gets through does all its damage. **Armour never lessens the damage.** It only decides whether the attack
gets through. Because one number serves both chances, the smaller of the two is the chance that the attack gets through.

The three totals are these:

- **Strike**: the attack of the [character sheet](../character-growth.md#what-the-attributes-give) + 2 × S. For the
  second of two weapons, the attack is 10 less, plus the skill for two weapons.
- **Parry**: the sheet's parry + what the gear adds + 2 × Parry + Sneak / 2 + the heraldries + 5 with status 12. A
  target that is asleep, held, in vines, charmed, of stone or blind has only what its gear adds. Fear halves the part
  of the heraldries.
- **Armour**: the sheet's armour + what the gear adds − the attacker's skill with the weapon, + 5 with status 9, + 5
  with status 12, + 10 in vines.

**What a player wears** counts like this (`004defe0`):

- The sheet's armour is the rating of the armour and the belt that the player wears. The rating is field 0x6A of [the
  item](../../formats/tables/item-table.md).
- The rating of a shield is kept apart. It is used when the player holds the guard up.
- What the gear adds to the armour, the strike, the parry, the damage and the wait is the sum of fields 0xA6 to 0xAE
  over everything worn. Of the weapons, only the one in the hand adds anything.
- [Gear can ask for more than its wearer has](../character-growth.md#what-the-attributes-give). The shortfall is then
  taken off the strike and the parry.

S is the sum of the values in this table. The table also lists what each one adds to the damage, in percent.

| What | S | Damage |
|---|---|---|
| The weapon's skill, half of it on the second hit | + skill | |
| What the gear adds, less the shortfall | the gear's sum | the gear's sum |
| Strength of a player | | Strength − 25 |
| Heraldries | [each has its own](../character-growth.md#the-heraldries) | each has its own |
| Axe, for a Dwarf; for any other player | +1; −2 | +10 |
| From behind with Sneak; from the side | + Sneak; half | 25 + 10 × Backstab, 200 at the most; a third |
| Weapon made against the target's type | +5 | twice, at the end |
| Attacker blind; afraid | −10; −2 | |
| Target asleep, held, charmed or of stone | +10 | |
| Target blind; afraid, when none of those | +5; +2 | |
| Target unseen; faint | −25; −15 | |
| Attacker unseen; faint | +4; +2 | |
| Target that cannot act or walk yet, unless it guards | +1 for each quarter of a second that it still has to wait, 5 at the most | |
| Target staggered or held | +4 | |
| Status 1; status 12 of the attacker | +2; +5 | ; +35 |
| Status 3 of either; status 4 of either | | +100; +50 |
| Status 10 of the target, last | S / 2 − 10, and the attack halved | |
| Status 5 of the attacker, before statuses 3 and 4; P is the damage in percent | | P / 2 − 50 |
| [A spell on the weapon](damage.md#a-spell-on-the-weapon) | the spell's own | the spell's own |

Backstab counts for nothing without Sneak. Neither skill requires the attacker to be hidden.

A weapon is made against a type when [field 0xC6 of its
item](../../formats/tables/item-table.md#record-layout-in-the-executable) has the bit of [the target's
type](../../formats/tables/data-tables.md#the-type-of-a-creature) (`00426d60`, Steam `0042b0d0`). Only a strike on a
creature asks, whoever deals it. A strike on a player gains nothing, and neither does [a
missile](missiles.md#how-a-missile-hits).

**The style of an attack** adds more:

- The finisher of a combo has S +4 and damage +100 %, and it hits everybody within an arc. The finisher with a weapon
  needs level 5 in that weapon's skill.
- A kick has damage +100 %.
- The finisher of bare hands has damage +300 or +400 %.

**The damage** is the damage roll of the weapon (field 0x7A of [the item](../../formats/tables/item-table.md)), plus the
damage in percent. A fraction of a point is the chance of one more point.

Kung Fu changes this:

- A punch or a kick of Kung Fu (styles 0x2b to 0x2d and 0x2f to 0x3b) adds a roll from 1 to Kung Fu + 1, and half of
  Kung Fu. This is added once the attack is past the armour.
- For those styles, Kung Fu also takes the place of the weapon's skill, both in S and against the armour.
- The plain fists (styles 0x15 and 0x16) count no skill at all.

When a creature attacks a player, the attack does 1 less damage half the time.

## The attack delay

A player has to wait between attacks. The wait starts as the attack interval of [the character
sheet](../character-growth.md#what-the-attributes-give), with what the gear adds. Then these take their shares off, one
after the other:

- the heraldries,
- status 12 (a quarter),
- status 7 (half).

At least 200 ms are always left. After that, a bow adds 1,166 or 700 ms, a throw adds 600 ms, and a magic weapon adds
its time of use.

A creature waits 500 ms + field 0x128 of its record for an attack, and 1,166 ms + that field for a missile. It also
waits at least as long as:

- its [shot or throw](missiles.md#how-a-creature-shoots-and-throws) keeps it busy,
- [the attack that it just made](moves.md) keeps it from walking,
- an attack of a combo takes.

While a creature waits, it [holds back, and may step aside or back](../creature-behaviour.md#holding-back-and-stepping-aside).

## Oddities of the original

- Collector's Edition: **a much stronger attacker hits less often**, because of the second step of the chance. A player
  with an attack of 200 against an armour of 20 gets through two times in three. A player with an attack of 260 gets
  through one time in twenty.
- Collector's Edition: one number serves for both the parry and the armour.
- Collector's Edition: Backstab does nothing without Sneak, and Drain Life does nothing when it comes with an attack.
- Collector's Edition: for a trap's missile, the game reads the skills from the memory before the first character.
- Both: a raised shield always blocks a trap's missile, whatever way the shield faces.
- Both: the creature that a level places first pushes as hard as a player. The cause is apparently an index that is
  one too high.
- Steam: the character sheet shows a critical bonus of the gear (field 0xE8 of the item), but the attack never reads it.
  Nothing reads the power bonus (field 0xEA).
- Steam: the equipment window divides the speed as whole numbers, so nearly every player has 0 or 100 there.
- Steam: Kung Fu counts twice for the hit.
- Both: the monsters of body types 32, 49, 64, 66 and 75 that fight hand to hand have only the plain attack (action
  10). The set of animations that the five body types share has no animation for it. This is from the files; what the
  running game shows was not seen.
- Both: **a missile has no weight.** It flies level for as far as the world lets it. A missile that has missed somebody
  sinks at a flat 1,024 units a second, however steeply it was shot up or down.
- Both: an arrow is not stopped when the parry or the armour stops its attack. It flies on through its target like an
  arrow that missed.
- Both: a monster's missile hits whatever is in its way, also another monster, with the whole roll of an attack.
- Both: nothing calls a shot off. A creature that is knocked back, and apparently a creature that dies, still lets its
  arrow go when the time is up. The game does not take the queued action back.
- Both: the game counts a creature's arrows but never uses them up.
- Both: a player uses nothing up either. The player shoots without an arrow in the pack, and a weapon to throw is back
  in the hand a second after it left. This is from the code; the running game was not seen.
- Both: a creature with a weapon to throw and no melee weapon has an empty hand until its target first comes within
  range. The goblin ballista stands unloaded until then.
- Collector's Edition: the item that flies is whatever the hand shows at the moment of release. A creature that changes
  weapons between the start of a throw and that moment throws its blade. Steam lets only ammunition and weapons to throw
  fly.
- Collector's Edition: the bow and the throw read the weapon of the first hand, although the routine before them chose
  by the hand that attacks.

## Open points

- Whether Steam counts down the time for which an attack keeps a player from walking faster for a player of a higher
  level. The routine that starts the attack passes on the whole time. The routine that counts it down was read for the
  Collector's Edition only (`0049a4a0`).
- Whether the combos of a player, the attack of a held button and the skills in an attack are as the running game does
  them. They are read from the code and were not compared with it.
- What gives a player the weapon stance 4, two swords. The routine that dresses the player sets stance 3 for any second
  weapon, so only the stance of an item could give stance 4.
- What the action button does when the player faces a prop whose kind has flag `0x4000`. The button then calls
  `004acd10` in place of a swing.
- Whether the attacks of the body types, the steps aside and back, and the rule by which a hit makes a creature step
  back are as the running game does them. They are read from the code and were not compared with it.
- The offset of the heading of a player's missile that flies at nobody (`006a3530`).
- Whether a creature that dies with a shot under way still lets it go. No code that takes the queued action
  back is known.
- What state 0x12 is. A creature of the Steam version may shoot in that state as well.
- Which state of a target makes missiles aim a quarter of the way up its height, not at 0.75.
- Whether a held key presses the block button again and again, as a keyboard repeats a key. The block command sets the
  bit of a press each time that it runs (`004156f0`). The mouse sets the bit once for a click.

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
