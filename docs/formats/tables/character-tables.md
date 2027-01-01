# The tables of races, skills, classes and spells

The executables hold the tables by which a player character is made and grows, and the table of the spells. No file of
the install has these tables. [character-growth.md](../../systems/character-growth.md) and
[spells.md](../../systems/spells.md) describe what the game does with them.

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
| [The spells](#spells) | `00661e40` | `0078d988` | Everything that casts; `0052a830` lists their rows by number |
| [The reagents](#reagents-and-rune-stones) | `00663b18` | `0078f978` | `004dc8d0`, `00424a10` |
| [The stones of the runes](#reagents-and-rune-stones) | `00663d68` | none | `0052a830` |

[The kit of a new character](#the-kit-of-a-new-character) is not a table: a routine gives it item by item (`0050a0c0`,
Steam `0052d040`).

Numbers are four bytes long unless the page says otherwise. The names are strings of `D6STRING.DAT`:

| Names | First string |
|---|---|
| Attributes | 1100 |
| Races | 1300 |
| Classes | 1400 |
| Skills | 1800 |
| Spells | 9000 |

The same skill number stands for another skill in the other version.

## The races

There are eight races. Their data is in four blocks, one after the other:

| Block | Rows | Meaning |
|---|---|---|
| Attributes | 8 × 6 | What a player of the race starts with |
| Affinities | 8 × 6 | How much cheaper an attribute is, or, below 0, how much dearer. Steam does not read them |
| Female | 1 × 6 | Added on top of the affinities |
| Resistances | 8 × 6 | Magic, fire, petrification, poison, ice, gas, in percent |

An attribute row is strength, intellect, dexterity, agility, vitality and honor. The difference between a woman's
attributes and those of her race is in code (`004d800d`): −2, +2, 0, +1, −1 and 0.

## The skills

**The prices** are 12 bytes for each skill, in the order of the skill numbers, and end at a factor of 0. In Steam, every
row has a factor of 1 and no required level, and the factor is not read.

| Offset | Type | Meaning |
|---|---|---|
| 0 | float | Factor of the price, 1 to 4 |
| 4 | i32 | The skill that this skill builds on |
| 8 | i32 | The level required in that skill, 0 for none |

**The list** is in the order in which the character page shows the skills. Its numbers are two bytes long. It has 45
skills in the Collector's Edition and 57 in Steam. A row in Steam has one more number, a 0, at the end.

| Offset | Type | Meaning |
|---|---|---|
| 0 | i16 | Skill |
| 2 | i16 | The same number: the icon of the skill |
| 4 | i16 | 0; the game keeps the state of the row there |
| 6 | i16 | 1 if only a class that lists the skill may start learning it |
| 8 | i16 | Group, −1 for the hidden first one |

The order of the groups differs:

- Collector's Edition: weapons, defence, general, magic, thief and special;
- Steam: weapons, defence, magic, thief, general and special.

**The descriptions** table has a number for each skill, in the order of the skill numbers. The number says where the
strings of the skill start, counted from string 8500 on. It is −1 for the hidden skill 0. Each skill has five strings.
Steam has no such table: there the strings of a skill start at 8501 + 5 × the skill.

## Classes

A class has a number. Numbers 1 to 4 are the first classes: Fighter, Mage, Adept and Rogue.

- **The skills of each class** are pairs of a class and a skill. The pairs of one class are together, and the list ends
  with a class of 0.
- **The skills that a class learns for less** are listed in the same way, with a factor as a float after each pair.
- **What a class asks for** is six attributes for each class number from 0 on. Right behind them (`00651de8`) are rows
  of a class, a skill and a level. The first five have no requirements. Steam has only the attributes, and nothing reads
  them.
- **The descriptions** of the classes are a number for each class number from 0 on, which says where the strings of the
  class start, counted from string 8300 on. Classes 1 to 4 have four strings each and the other classes five. Class 0
  has the number of class 1.

In the Collector's Edition, 30 classes require skills.

## The kit of a new character

One routine gives a new player character its first items. It takes the player and a flag:

- With 0, it gives the kit that everyone gets, six items. The making of a character does this.
- With any other value, it gives the kit of the player's first class. The character creation screen does this at its
  end. Only the first four classes have such a kit.

The routine gives each item by calling a second routine (`00509fe0`, Steam `0052cf40`) with the player, the item and an
amount. The amount is 0 for one piece of an item that is not counted. Steam also passes a placement: a place among what
is worn, a quick slot, or −1 for neither.

Before the Fighter gets its armour, the routine looks for the armour from everyone's kit with a third routine and takes
that armour off. After the kit, the game works out the player's numbers again.

[The making of a player](../../systems/character-growth.md#the-kit) says what the player puts on.

## Spells

There are 141 spells in rows of 52 bytes, and in Steam 145 in rows of 56 bytes. All numbers are two bytes long, and the
name is the exception.

| 1.5C | Steam | Meaning |
|---|---|---|
| 0 | 0 | The spell's number, which items, scripts and monsters use |
| 2 | 2 | School: 0 Arcane, 1 Celestial (Crystal in Steam), 2 Nether, 3 Rune, 4 creatures' own |
| | 4 | The number of the icon |
| 4 | 6 | Name, 32 bytes, empty: the game fills it in when it starts |
| 0x24 | 0x26 | Level. 0 in Steam for a spell that is out of use |
| 0x26 | 0x28 | Place among the spells of the level; a screen of Steam reads it |
| 0x28 | 0x2A | Time of a cast in ms, for creatures. A player uses the time of the item |
| | 0x2C | The level that a player needs to learn the spell |
| 0x2A | 0x2E | 1 if the spell is aimed at an enemy. In Steam, nothing has been found that reads it |
| 0x2C | 0x30 | Bit 0: a creature needs a clear line to its target. Bit 1 is set in some spells and read nowhere |
| 0x2E | 0x32 | What a creature casts the spell for: 0 damage, 2 healing, 7 help, 8 a weapon, 10 summoning |
| 0x30 | 0x34 | [Action](action-table.md) of the caster |
| 0x32 | 0x36 | 0 |

This table does not hold the damage, the reach and the time of a spell. They are constants in the routine that applies
the spell, and [the page of the spells](../../systems/spells.md) lists them.

### Reagents and rune stones

Each table ends at a row whose spell is −1.

| Table | Row | After the spell and its item |
|---|---|---|
| Reagents, 1.5C | 36 × 16 bytes | The kinds of up to eight reagents, a byte each, −1 for none. All are used up |
| Reagents, Steam | 27 × 24 bytes | Eight pairs of a kind and a chance in percent to be used up, a byte each. Only the first is used |
| Stones, 1.5C | 24 × 40 bytes | Eight pairs of a kind of stone and its charges, two bytes each |

Reagents are the items 30 to 58 and stones are the items 8 to 17. Their kinds count from 0 on, in the order of the
items.

## Getting the tables

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these tables, to
`character_rules.odl` and `spells.odl`.

```sh
dltool import <game-dir> <out-dir>    # writes both among others
dltool characterrules <out-dir>/character_rules.odl [D6STRING.DAT]
dltool spells <out-dir>/spells.odl [D6STRING.DAT]
```

With `D6STRING.DAT`, the tool prints the names too.

The importer (`extract_character_rules`, `extract_spells`) finds each table without fixed addresses. It goes through
the addresses in the data that the code names, and tries to read the table at each of them. Every number has to lie
within the values it can have.

- A table counts if exactly one place reads as it. Places that are rows further on in the same table read as a table
  too, and the importer passes over them.
- If an executable has no such place, or two, the import stops.

The importer tells the versions apart by the length of the rows of the skill list and of the spells.

The importer gets the kit by running code:

1. It runs every routine that something calls, with a player of its own and a flag of 0. It drops a routine that calls
   anything other than one single routine with that player, an item and at least one argument on the stack. The routines
   that are left give the kit of everyone.
2. It runs each of these routines again for every class number, with another flag and a player whose every byte is the
   number of the class. In this way the routine reads the class wherever it keeps it. A call of another routine with an
   item that the player was given is the look for what the routine takes off. Any other call ends the kit.
3. The kit routine is the one that gives one class another kit than the next class. Many routines call one routine with
   one item whatever the class is, and they are not the kit routine.

The import stops if no routine or two routines qualify. It also stops if the kit has an item that the game does not
have.

`odl::data::CharacterRules` and `odl::data::SpellTable` read the imported files.

### character_rules.odl

The file is little-endian. It has a 24-byte header as in
[the encounter table](encounter-table.md#the-imported-file), with `ODLH`, and then:

| Type | Meaning |
|---|---|
| 8 races | 6 × u8 attributes, 6 × i8 affinities, 6 × u8 resistances |
| 6 × i8 | The female affinities |
| u8, skills | Number of skills, 64 at the most; for each the factor (float), the skill it builds on, the level asked for, the group (0 hidden, 1 weapons, 2 defence, 3 magic, 4 thief, 5 general, 6 special) and whether only a class starts it, a byte each, and the place of its description as an i16, −1 for none |
| bytes | The numbers of the skills in the order of the list |
| u8, classes | Number of classes, 64 at the most, from class 0 on |
| u8, kit | The kit of everyone |

A class is 6 × u8 for the least attributes, followed by five lists. Each list starts with its number of entries in a
byte:

- the least skills (skill, level);
- the favoured skills (skill, factor as a float);
- the skills of the class;
- the kit of the class;
- the items that the class takes off (u16 each).

The place of the class's description follows as an i16, −1 for none.

An item of a kit is the item (u16), the amount (i32) and the placement (i16). The placement is 0 in an import of the
Collector's Edition. The version of the layout is 3.

### spells.odl

The file has the same header with `ODLG`, then a u16 with the number of spells, 256 at the most, and then for each
spell:

| Type | Meaning |
|---|---|
| u16 | Number |
| u8, u8, u8 | School, level, place |
| u8 | Purpose |
| u8, u8 | Aimed at an enemy; needs a clear line |
| u16 | Time of a cast in ms |
| u8 | Level to learn it at, 0 in the Collector's Edition |
| i16 | Action, or −1 |

The reagents and the stones follow. Each of the two is a u16 with the number of rows, and for each row the spell (u16),
the item (u16), the number of parts (u8), and for each part its kind (u8) and amount (u16). The amount of a reagent is a
chance in percent, 100 in the Collector's Edition. The amount of a stone is its charges.
