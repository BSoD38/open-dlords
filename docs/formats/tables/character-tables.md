# The tables of races, skills, classes and spells

The executables hold the tables that a player is made and grows by, and that of the spells.
What the game does with them is in
[../systems/character-growth.md](../../systems/character-growth.md) and
[../systems/spells.md](../../systems/spells.md). No file of the install has them.

| Table | 1.5C | Steam | Read by (1.5C, Steam) |
|---|---|---|---|
| [The races](#the-races) | `006579d0` | `00787470` | `004d7f10`, `004f3db0`; the affinities `004eb110`, none |
| [The prices of the skills](#the-skills) | `00657c28` | `007876c8` | `004eb180`, `004eb210`; `004fdf70` reads what a skill builds on |
| [The list of the skills](#the-skills) | `00659140` | `00787f38` | `004eb830`, `004fdf70` |
| [The skills that a class learns for less](#classes) | `00657f28` | none | `004eb180`, `004eb830` |
| [The skills of each class](#classes) | `00658b50` | `007879c8` | `004eb830`, `004fdf70` |
| [What a class asks for](#classes) | `00651aa0` | `00786e68` | `004c9610`, none |
| [The descriptions of the skills](#the-skills) | `00659304` | none | `004eb9f0` |
| [The descriptions of the classes](#classes) | `006593d0` | none | `004eb9f0` |
| [The spells](#spells) | `00661e40` | `0078d988` | All that casts; `0052a830` lists their rows by number |
| [The reagents](#what-a-spell-is-made-of) | `00663b18` | `0078f978` | `004dc8d0`, `00424a10` |
| [The stones of the runes](#what-a-spell-is-made-of) | `00663d68` | none | `0052a830` |

[The kit of a new character](#the-kit-of-a-new-character) is no table: a routine gives it item
by item (`0050a0c0`, Steam `0052d040`).

Numbers are of four bytes unless it says otherwise. The names are strings of `D6STRING.DAT`:
the attributes from 1100, the races from 1300, the classes from 1400, the skills from 1800 and
the spells from 9000. A skill's number is another skill in the other release.

## The races

Eight races, in four blocks one after the other:

| Block | Rows | Meaning |
|---|---|---|
| Attributes | 8 × 6 | What a player of the race starts with |
| Affinities | 8 × 6 | How much cheaper an attribute is, or dearer below 0. The Steam release does not read them |
| Female | 1 × 6 | On top of the affinities |
| Resistances | 8 × 6 | Magic, fire, petrification, poison, ice, gas, in percent |

An attribute row is strength, intellect, dexterity, agility, vitality and honor. What a
woman's attributes differ by from the race's is code (`004d800d`): −2, +2, 0, +1, −1 and 0.

## The skills

**The prices**, 12 bytes for each skill in the order of their numbers, ending at a factor of
0. The Steam release has a factor of 1 and nothing asked in every row, and does not read the
factor.

| Offset | Type | Meaning |
|---|---|---|
| 0 | float | Factor of the price, 1 to 4 |
| 4 | i32 | The skill that this one builds on |
| 8 | i32 | The level of it that is asked for, 0 for none |

**The list**, in the order the character page shows it, two-byte numbers. 45 skills in the
Collector's Edition and 57 in the Steam release, whose rows have one more number of 0 at the
end.

| Offset | Type | Meaning |
|---|---|---|
| 0 | i16 | Skill |
| 2 | i16 | The same number: its icon |
| 4 | i16 | 0; the game keeps the state of the row there |
| 6 | i16 | 1 if only a class that lists the skill may start it |
| 8 | i16 | Group, −1 for the hidden first one |

The groups are weapons, defence, general, magic, thief and special in the Collector's
Edition, and weapons, defence, magic, thief, general and special in the Steam release.

**The descriptions**, a number for each skill in the order of their numbers: where its strings
start, from string 8500 on, and −1 for the hidden skill 0. Each skill has five strings. The
Steam release has no such table: its strings start at 8501 + 5 × the skill.

## Classes

A class has a number; 1 to 4 are the first ones, Fighter, Mage, Adept and Rogue.

- **The skills of each class**: pairs of a class and a skill, those of a class together,
  ending with a class of 0.
- **The skills that it learns for less**: the same with a factor as a float after each.
- **What it asks for**: six attributes for each class number from 0 on, and right behind them
  (`00651de8`) rows of a class, a skill and a level. The first five have no requirements. The
  Steam release has the attributes alone, and nothing reads them.

- **The descriptions**: a number for each class number from 0 on, where its strings start,
  from string 8300 on. Classes 1 to 4 have four strings each and the others five; class 0 has
  the number of class 1.

30 classes of the Collector's Edition ask for skills.

## The kit of a new character

One routine gives a player what it starts with. It takes the player and a flag: with 0 it
gives the kit of everyone, six items, which the making of a character does; with anything
else the kit of the player's first class, which the character creation screen does at its end. Only the four first classes have one.

It gives an item by a call of a second routine (`00509fe0`, Steam `0052cf40`) with the
player, the item and an amount, 0 for one of an item that is not counted. The Steam release
passes a placement too: a place among what is worn, a quick slot, or −1 for neither. Before
its armour the Fighter looks for the armour of everyone's kit, with a third routine, and
takes it off. What follows the kit works the player's numbers out anew.

What is put on is in [the making of a player](../../systems/character-growth.md#the-kit).

## Spells

141 spells in rows of 52 bytes, and 145 in rows of 56 in the Steam release. Two-byte numbers
but for the name.

| 1.5C | Steam | Meaning |
|---|---|---|
| 0 | 0 | The spell's number, which items, scripts and monsters use |
| 2 | 2 | School: 0 Arcane, 1 Celestial (Crystal in Steam), 2 Nether, 3 Rune, 4 creatures' own |
| 4 | 4 | Name, 32 bytes, empty: the game fills it in when it starts |
| | 0x24 | 0 |
| 0x24 | 0x26 | Level. 0 in the Steam release for a spell that is out of use |
| 0x26 | 0x28 | Place among those of the level; a screen of the Steam release reads it |
| 0x28 | 0x2A | Time of a cast in ms, for creatures. A player takes the item's |
| | 0x2C | The level of a player that can learn it |
| 0x2A | 0x2E | 1 if it is aimed at an enemy. No reader was found in the Steam release |
| 0x2C | 0x30 | Bit 0: a creature needs a clear line to its target. Bit 1 is set in some and read nowhere |
| 0x2E | 0x32 | What a creature casts it for: 0 damage, 2 healing, 7 help, 8 a weapon, 10 summoning |
| 0x30 | 0x34 | [Action](action-table.md) of the caster |
| 0x32 | 0x36 | 0 |

The damage, the reach and the time of a spell are not here: they are constants in the
routine that applies it, and are on [the page of the spells](../../systems/spells.md).

### What a spell is made of

Each table ends at a spell of −1.

| Table | Row | After the spell and its item |
|---|---|---|
| Reagents, 1.5C | 36 × 16 bytes | The kinds of up to eight reagents, a byte each, −1 for none. All are used up |
| Reagents, Steam | 27 × 24 bytes | Eight pairs of a kind and a chance in percent to be used up, a byte each. Only the first is used |
| Stones, 1.5C | 24 × 40 bytes | Eight pairs of a kind of stone and its charges, two bytes each |

Reagents are the items 30 to 58 and stones the items 8 to 17, by their kind from 0 on.

## Getting the tables

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these tables, to
`character_rules.odl` and `spells.odl`.

```sh
dltool import <game-dir> <out-dir>    # writes both among others
dltool characterrules <out-dir>/character_rules.odl [D6STRING.DAT]
dltool spells <out-dir>/spells.odl [D6STRING.DAT]
```

With `D6STRING.DAT` the names are printed too.

The importer (`extract_character_rules`, `extract_spells`) finds each table without fixed
addresses: it goes through the addresses that the code names in the data and tries to read
the table there, with every number held to what it can be. A table counts when exactly one
place reads as it; rows further on in the same table read as one too, and are passed over. An
executable with none or with two stops the import. The release is told by the length of the
rows of the skill list and of the spells.

The kit it gets by running code. It runs every routine that something calls, with a player of
its own and a flag of 0, and stops one that calls anything but a single routine with that
player, an item and at least one argument on the stack: what is left gives the kit of
everyone. Each of those it runs again for every class number, with another flag and a player
whose every byte is the number of the class, so that the routine reads the class wherever it
keeps it. A call of another routine with an item that the player was given is the look for
what it takes off, and any other call ends the kit. The routine that gives one class another
kit than the next is the one; the many that call one routine with one item whatever the class
are not. None or two of them stop the import, and so does an item that the game does not have.

`odl::data::CharacterRules` and `odl::data::SpellTable` read the imported files.

### character_rules.odl

Little-endian. A 24-byte header as in [the encounter table](encounter-table.md#the-imported-file)
with `ODLH`, then:

| Type | Meaning |
|---|---|
| 8 races | 6 × u8 attributes, 6 × i8 affinities, 6 × u8 resistances |
| 6 × i8 | The female affinities |
| u8, skills | Number of skills, 64 at the most; for each the factor (float), the skill it builds on, the level asked for, the group (0 hidden, 1 weapons, 2 defence, 3 magic, 4 thief, 5 general, 6 special) and whether only a class starts it, a byte each, and the place of its description as an i16, −1 for none |
| bytes | The numbers of the skills in the order of the list |
| u8, classes | Number of classes, 64 at the most, from class 0 on |
| u8, kit | The kit of everyone |

A class is 6 × u8 for the least attributes and then five lists, each with its number in a
byte: least skills (skill, level), favoured skills (skill, factor as a float), its skills, its
kit, and the items that it takes off (u16 each). The place of its description follows as an
i16, −1 for none.

An item of a kit is the item (u16), the amount (i32) and the placement (i16), which is 0 in an
import of the Collector's Edition. The version of the layout is 3.

### spells.odl

The same header with `ODLG`, then a u16 with the number of spells, 256 at the most, and for
each:

| Type | Meaning |
|---|---|
| u16 | Number |
| u8, u8, u8 | School, level, place |
| u8 | Purpose |
| u8, u8 | Aimed at an enemy; needs a clear line |
| u16 | Time of a cast in ms |
| u8 | Level to learn it at, 0 in the Collector's Edition |
| i16 | Action, or −1 |

Then the reagents and the stones, each a u16 with their number and for each the spell (u16),
the item (u16), the number of parts (u8), and a part's kind (u8) and amount (u16). The amount
of a reagent is a chance in percent, 100 in the Collector's Edition, and that of a stone its
charges.
