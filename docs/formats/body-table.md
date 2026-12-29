# Body table

A **body type** is what a creature or a character is drawn as: a model, the animations the game
plays on it, and the scale it is drawn at. Many kinds of creature can share one. Each has a number,
which a creature gets from:

- the field at 0xB0 of its [`D6MONS.DAT`](data-tables.md#d6monsdat) record, for a monster or an
  NPC;
- its race and sex, for a member of the party, whose character keeps the number.

No data file holds the body types. Each executable sets one up in code, in a routine with a
case for every number. The table is the same in both releases: 162 numbers, of which four
have no body type.

| | Collector's Edition (1.5C) | Steam Edition |
|---|---|---|
| Sets up the model of a body type in a slot | `00475ed0` | `0048e700` |
| Gives a body type the animations of a style, or takes them away | `004752e0` | `0048c220` |
| Swaps one style for another | `00475c60` | `0048cb80` |
| The four letters that a body type's file names start with | `00475190` | `0048c0e0` |
| Puts those letters over the start of a name and keeps the file | `004750d0` | `0048c000` |
| The model file of a body type | in the set-up, and `00475ca0` | `0048cdf0` |
| Keeps a file name under an animation number | `0044aa30` | `0045b630` |
| Forgets the file of an animation number | `0044aac0` | not looked up |
| Makes the object | `0046d100` | `00489700` |
| The records of the slots | `00b33920` | `00d5a700` |
| The body type of a creature, from its monster record | `00493540` | not looked up |
| The body type of a member of the party | `00493520` | not looked up |

How the game plays the animations is in
[systems/creature-animation.md](../systems/creature-animation.md).

## What the set-up does

The game keeps the model of every creature and prop in a **slot**. A slot has a record of
0x4A24 bytes, the same in both releases:

| Offset | Type | Meaning |
|---|---|---|
| 0x0000 | chars | File name of the model |
| 0x0100 | 256 × char[64] | File name of each animation, by its number |
| 0x4100 | 256 × u8 | Flags of each number |
| 0x4200 | f32 | Scale |

What lies behind the scale was not read.

The model loader of the [model table](model-table.md) fills the same record for a prop,
from its table. For a body type the set-up routine fills it in code. Given a slot and a body type,
it clears the record and copies the name of the body type's model file to its start. Then it

- hands one animation after another to the routine that keeps a file under a number;
- stores the scale;
- for some body types, has the style routine add the animations of a [style](#styles);
- for one body type sets up leaves, as the model table does for a tree: body type 79, the walking
  tree, has the [sprite kind](sprite-kinds.md) 29 at its `LeafBase` bones.

Last it makes the object, which starts the animation with the number 0.

A number from 162 up is set up as body type 0 is. No monster record of the game names body type 0.

The files are opened as those of the model table are: a name that does not end in `.gr2`
has its last character replaced by `2`.

## The body types

- **2, 12, 13 and 127** have no model. The first three get nothing at all; 127 gets
  animations without a model.
- **3 to 6** cannot be shown: neither release has their animation files, and for 3, 4 and
  5 not the models either.
- **30, 32, 33, 49, 64, 65, 66, 75 and 76** are the body types of the party, one for each race
  and sex of a player's character. No monster record uses them.
- **64 more are people** who move as one of those body types does, each with a model of its
  own: named NPCs, guards, armed enemies. They take their animations from the files of
  that race and sex.
- The other 81 are monsters and animals, each with animation files of its own.

The records of `D6MONS.DAT` from 385 on are those of this game. Each of them names a body type
with a model that the game has; together they use 139 of the body types. The records below 385
carry names of other settings, and their body types do not fit this table: they are left
from other work on the engine, and so, it seems, are the body types 3 to 6.

### File names of a race and sex

The animation files of the people start with four letters for the race and sex, and the
set-up names most of them by one template. A routine gives the four letters for a body type, and
another puts them over the first four characters of a template name before the file is
kept. So the same lines of code give `PCHM_move_runloop.grn` to one body type and the same name
with other letters to another.

There are seven sets of letters. The two elven body types of the party use those of the human
man and woman. A body type that is not a person gets the letters of the first set from the
routine, but its set-up does not use them.

### Scale

A body type's scale is that of an object of it, as a model's is in the model table. A human is
7.2. The smallest scale is 2.25 and the largest 15.

## The numbers

A body type keeps up to 256 animations by number, and the game plays an animation by its
number. A number stands for the same thing in every body type, as far as a body type has it:

| Numbers | What the files under them show |
|---|---|
| 0 | Standing |
| 1, 2 | Walking, running |
| 3, 4, 5 | Stepping right, left and back |
| 6, 7, 8 | A jump: taking off, in the air, landing |
| 9 | Standing with the weapon in hand |
| 10 to 19 | Attacks |
| 20 to 22, 25, 26 | Blocking |
| 23 | Falling |
| 27 to 35 | Sidesteps, dodges and rolls in a fight |
| 36, 37 | The jump and the kick of martial arts |
| 40 to 43 | Being hit |
| 45, 46 | Stepping forward in a fight |
| 50, 51 and 55, 56 | Dying in two ways, and lying dead in each |
| 54 | Asleep or held |
| 57 to 69 | Beams and gazes, throwing, guns and bows, breath, casting, leaps |
| 70 to 75 | Looking around while standing |
| 76 to 89 | More casting, climbing, being choked, turning on the spot |
| 110, 115 | Drinking, disarming a trap |
| 121 to 125 | Attacks in a row |
| 130, 131 | A pose of the creature's own and the way out of it: a mimic as a chest, a creature in chains or in a sarcophagus |
| 140 to 144 | More attacks, and the poses of a statue |
| 150 to 165 | Flying and hovering |
| 170 to 172 | Swimming and wading |
| 175 to 183, 195 to 198 | The single blows of the attacks in a row |
| 185 to 189, 200 to 202 | The blows and kicks of fighting without a weapon |
| 230 to 241 | Kneeling, lying on the ground, getting up, landing from a fall |
| 245 | One more attack, of three body types |

Every body type with a model has the number 0. The set-up fills numbers a body type has no animation
for with another of its files: a creature that cannot block has its standing animation
there.

A body type has between 17 and 76 animations. The table names 1,849 animation files in all, the
styles included, and all but those of the body types 3 to 6 are in both releases.

## Styles

How a body type stands and strikes with a weapon depends on how it holds it. There are seven
**styles**:

| Style | Holds |
|---|---|
| 0 | Nothing: fists |
| 1 | A weapon in one hand |
| 2 | A weapon in both hands |
| 3 | Two daggers |
| 4 | Two swords |
| 5 | A staff or a polearm |
| 6 | Nothing: martial arts |

The style routine takes a slot, a body type, a style and whether to give or to take away. Giving
keeps between 6 and 14 files: the stance under 9 and the style's attacks, most of them
under 10 to 13, 175 to 183, 195 and 196. Taking away forgets exactly the numbers that
giving keeps. A third routine swaps: it takes the old style away and gives the new one.

- The set-up gives 42 body types a style. All of them are people, none is a body type of the party.
- The game swaps the style when the weapon in a creature's hand changes (1.5C `004825a0`).

The names come from the templates and the four letters of the body type, so there are seven sets
of styles, one for each set of letters.

A style's numbers are forgotten when it is taken away, whoever kept a file under them. A
body type that the set-up gave a file under 9 has none there once a style was taken from it,
until the next style is given.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the body types, to `bodies.odl`.

```sh
dltool import <game-dir> <out-dir>     # writes <out-dir>/bodies.odl among others
dltool bodies <out-dir>/bodies.odl     # every body type, then every style of every set
```

The importer (`extract_bodies`) finds the body types without fixed addresses:

1. It looks for the string `DAKGRANNY_MAX_MODELINFO EXCEEDED`, which the set-up and the
   style routine report when a slot is past the room for slots, and for the routines that
   start shortly before a place in the code that references the string.
2. It runs each of them in the importer's x86 interpreter as the set-up of body type 0, with a
   slot in ECX and the body type in EDX, and notes what the routine hands to the routines it
   calls. The first call that takes one argument from the stack, with a number below 256
   in EDX and a file name as the argument, is to the routine that keeps a file; what is in
   ECX then is the slot's record. The run ends at a call that takes one argument and the
   slot in ECX, where the routine goes on to make the object. The routine that leaves a
   file name at the start of the record and keeps at least one animation is the set-up.
3. Of the other routines, the one that hands files to the same routine for at least one of
   the seven styles when told to give, and none when told to take away, is the style
   routine.
4. It runs the set-up for one body type after another. A call to the style routine is not run:
   the style it is told to give is noted. A call that takes two arguments and the slot in
   ECX sets up leaves, unless the routine it goes to calls the style routine, as the one
   that swaps styles does; that one is run. The name and the scale are read from the
   record afterwards. Everything else the set-up calls is run as it is.
5. The game sets up every number it has no body type for as body type 0. After 64 numbers in a row
   that come out as body type 0, the importer stops, and the table ends at the last body type
   before them.
6. It runs the style routine for every body type and every style, and keeps each different set
   of seven styles once.
7. Each body type has to have a plain file name, a scale above 0 and animations with plain file
   names. Its leaves have to be a kind of the [sprite table](sprite-kinds.md).

A number whose set-up leaves no file name is no body type, whatever animations it was given.

`odl::data::BodyTable` reads the imported file. `BodyTable::body_type` gives body type 0 for a
number past the end, and `BodyTable::animations` a body type's animations with those of a style put
over them.

### The imported file

`bodies.odl` is little-endian. It starts with the 24 bytes that every imported file starts
with:

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLB` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |

Then the sets of styles: a u32 with their number, at most 255, and for each set its seven
styles in order. A style is a list of animations:

| Type | Meaning |
|---|---|
| u8 | Number of animations |
| animations | For each: u8 number, u8 length of the file name, file name. In the order of the numbers, each number once |

Then the body types: a u32 with their number, between 1 and 1,024, and for each body type

| Type | Meaning |
|---|---|
| model | As a model of [`models.odl`](model-table.md#the-imported-file) without its light factors: file name, scale, leaves and animations. The animations are in the order of their numbers, each number once. A body type without a model has an empty name and no animations |
| u8 | The style the set-up gives it, `0xFF` for none |
| u8 | Which set of styles is the body type's |

## Open points

- One routine (1.5C `004e2c60`) sets a flag (`0077b4a0`) around its call of the set-up,
  and the set-up then leaves out most animations of a body type of the party. What the object
  made there is for was not read. The importer runs the set-up with the flag clear.
- What the game passes as the old style the first time it swaps a creature's style.
- Whether the game ever swaps the style of a body type that is not a person. The style routine
  would give it the files of the first set, which have nothing for its model.
- Where a character's body type comes from when the character is made, and whether a
  spell or an item can change it.
- The addresses marked as not looked up in the Steam release. Its set-up and its style
  routine were found and run; they give the same table.
