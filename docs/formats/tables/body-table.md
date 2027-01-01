# Body table

A **body type** is what a creature is drawn as: a model, the animations the game plays on it, and the scale it is drawn
at. Many kinds of creature can share one body type. Each body type has a number. A creature gets the number from:

- the field at 0xB0 of its [`D6MONS.DAT`](data-tables.md#monsters-d6monsdat) record, for a monster or an
  NPC;
- its race and sex, for a player character. The character then keeps the number.

No data file holds the body types. Each executable sets them up in code, in a routine with a case for every number. The
table is the same in both versions. It has 162 numbers, and four of them have no body type.

| | Collector's Edition (1.5C) | Steam |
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
| The body type of a player character | `00493520` | not looked up |

[systems/creature-animation.md](../../systems/creature-animation.md) describes how the game plays the animations.

## How a body type is loaded

The game keeps the model of every creature and prop in a **slot**. A slot has a record of 0x4A24 bytes, the same in both
versions:

| Offset | Type | Meaning |
|---|---|---|
| 0x0000 | chars | File name of the model |
| 0x0100 | 256 × char[64] | File name of each animation, by its number |
| 0x4100 | 256 × u8 | Flags of each number |
| 0x4200 | f32 | Scale |

It is not known what comes after the scale.

The model loader of the [model table](model-table.md) fills the same record for a prop, from its table. For a body type,
the set-up routine fills the record in code. The routine gets a slot and a body type. It clears the record and copies
the name of the body type's model file to the start of the record. Then it:

- passes one animation after another to the routine that keeps a file under a number;
- stores the scale;
- for some body types, has the style routine add the animations of a [style](#styles);
- for one body type, sets up leaves, as the model table does for a tree: body type 79, the walking tree, has the
  [sprite kind](sprite-kinds.md) 29 at its `LeafBase` bones.

Last, the routine makes the object. The new object starts the animation with the number 0.

A number of 162 or higher is set up the same way as body type 0. No monster record of the game names body type 0.

The game opens the files as it opens those of the model table: if a name does not end in `.gr2`, its last character is
replaced by `2`.

## The body types

- **2, 12, 13 and 127** have no model. The first three get nothing at all. 127 gets animations but no model.
- **3 to 6** cannot be shown: neither version has their animation files, and for 3, 4 and 5 neither version has the
  model files either.
- **30, 32, 33, 49, 64, 65, 66, 75 and 76** are the body types of the player, one for each race and sex. No monster
  record uses them.
- **64 more are people** who move as one of those body types does, each with a model of its own: named NPCs, guards and
  armed enemies. They take their animations from the files of that race and sex.
- The other 81 are monsters and animals, each with animation files of its own.

The records of `D6MONS.DAT` from 385 on are the ones of this game. Each of them names a body type with a model that the
game has, and together they use 139 of the body types. The records below 385 carry names of other settings, and their
body types do not fit this table. These records are left over from other work on the engine, and so, it seems, are the
body types 3 to 6.

### File names of a race and sex

The names of the animation files of the people start with four letters for the race and sex. The set-up names most of
these files by one template:

1. A routine gives the four letters for a body type.
2. Another routine puts the letters over the first four characters of a template name before the file is kept.

In this way the same lines of code give `PCHM_move_runloop.grn` to one body type, and the same name with other letters
to another body type.

There are seven sets of letters. The two elven body types of the player use the letters of the human man and woman. For
a body type that is not a person, the routine gives the letters of the first set, but the set-up of that body type does
not use them.

### Scale

The scale of a body type is the scale of an object of that body type, as with a model in the model table. A human is
7.2. The smallest scale is 2.25 and the largest is 15.

## Animation numbers

A body type keeps up to 256 animations by number, and the game plays an animation by its number. A number stands for the
same thing in every body type that has it:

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
| 121 to 125 | Combos |
| 130, 131 | A pose of the creature's own and the way out of it: a mimic as a chest, a creature in chains or in a sarcophagus |
| 140 to 144 | More attacks, and the poses of a statue |
| 150 to 165 | Flying and hovering |
| 170 to 172 | Swimming and wading |
| 175 to 183, 195 to 198 | The single attacks of the combos |
| 185 to 189, 200 to 202 | The attacks and kicks of fighting without a weapon |
| 230 to 241 | Kneeling, lying on the ground, getting up, landing from a fall |
| 245 | One more attack, of three body types |

Every body type with a model has the number 0. If a body type has no animation for some number, the set-up fills the
number with another of the body type's files. For example, a creature that cannot block has its standing animation
there.

A body type has between 17 and 76 animations. The table names 1,849 animation files in all, the styles included. Both
versions have all of these files, except those of the body types 3 to 6.

## Styles

How a body type stands and attacks with a weapon depends on how it holds the weapon. There are seven **styles**:

| Style | Holds |
|---|---|
| 0 | Nothing: fists |
| 1 | A weapon in one hand |
| 2 | A weapon in both hands |
| 3 | Two daggers |
| 4 | Two swords |
| 5 | A staff or a polearm |
| 6 | Nothing: martial arts |

The style routine takes a slot, a body type, a style and whether to give the style or to take it away.

- Giving keeps between 6 and 14 files: the stance under the number 9 and the attacks of the style, most of them under 10
  to 13, 175 to 183, 195 and 196.
- Taking away forgets exactly the numbers that giving keeps.
- A third routine swaps styles: it takes the old style away and gives the new one.

- The set-up gives 42 body types a style. All of them are people, and none is a body type of the player.
- The game swaps the style when the weapon in a creature's hand changes (1.5C `004825a0`).

The file names of a style come from the templates and the four letters of the body type. There are therefore seven sets
of styles, one for each set of letters.

Taking a style away forgets its numbers, whichever code kept a file under them. Suppose the set-up gave a body type a
file under the number 9. Once a style has been taken from that body type, it has no file under 9 until the next style is
given.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the body types, to `bodies.odl`.

```sh
dltool import <game-dir> <out-dir>     # writes <out-dir>/bodies.odl among others
dltool bodies <out-dir>/bodies.odl     # every body type, then every style of every set
```

The importer (`extract_bodies`) finds the body types without fixed addresses:

1. It looks for the string `DAKGRANNY_MAX_MODELINFO EXCEEDED`. The set-up and the style routine report this string when
   a slot number is past the room for slots. The importer then looks for the routines that start shortly before a place
   in the code that references the string.
2. It runs each of these routines in the importer's x86 interpreter as the set-up of body type 0, with a slot in ECX and
   the body type in EDX, and notes what the routine passes to the routines it calls.
   - The routine that keeps a file is the one called by the first call that takes one argument from the stack, with a
     number below 256 in EDX and a file name as the argument. What is in ECX at that call is the record of the slot.
   - The run ends at a call that takes one argument and has the slot in ECX, where the routine goes on to make the
     object.
   - The set-up is the routine that leaves a file name at the start of the record and keeps at least one animation.
3. Of the other routines, one passes files to the same keeping routine for at least one of the seven styles when told to
   give, and none when told to take away. That routine is the style routine.
4. It runs the set-up for one body type after another.
   - A call to the style routine is not run. The importer notes the style that the call says to give.
   - A call that takes two arguments and has the slot in ECX sets up leaves. The exception is a call whose routine calls
     the style routine, as the routine that swaps styles does. That routine is run.
   - Everything else the set-up calls is run as it is.
   - Afterwards the importer reads the name and the scale from the record.
5. The game sets up every number that it has no body type for as body type 0. After 64 numbers in a row that come out as
   body type 0, the importer stops. The table ends at the last body type before these numbers.
6. It runs the style routine for every body type and every style, and keeps each different set of seven styles once.
7. Each body type has to have a plain file name, a scale above 0 and animations with plain file names. Its leaves have
   to be a kind of the [sprite table](sprite-kinds.md).

If the set-up of a number leaves no file name, the number is not a body type, even if it was given animations.

`odl::data::BodyTable` reads the imported file. `BodyTable::body_type` gives body type 0 for a number past the end.
`BodyTable::animations` gives the animations of a body type with those of a style put over them.

### The imported file

`bodies.odl` is little-endian. It starts with the 24 bytes that every imported file starts with:

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLB` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |

Then come the sets of styles: a u32 with the number of sets, at most 255, and for each set its seven styles in order. A
style is a list of animations:

| Type | Meaning |
|---|---|
| u8 | Number of animations |
| animations | For each: u8 number, u8 length of the file name, file name. In the order of the numbers, each number once |

Then come the body types: a u32 with their number, between 1 and 1,024, and for each body type:

| Type | Meaning |
|---|---|
| model | As a model of [`models.odl`](model-table.md#the-imported-file) without its light factors: file name, scale, leaves and animations. The animations are in the order of their numbers, each number once. A body type without a model has an empty name and no animations |
| u8 | The style the set-up gives it, `0xFF` for none |
| u8 | Which set of styles the body type uses |

## Open points

- What the object is for that one particular routine makes (1.5C `004e2c60`). That routine sets a flag (`0077b4a0`)
  around its call of the set-up, and the set-up then leaves out most animations of a body type of the player. The
  importer runs the set-up with the flag clear.
- What the game passes as the old style the first time it swaps a creature's style.
- Whether the game ever swaps the style of a body type that is not a person. The style routine
  would give it the files of the first set, which have nothing for its model.
- Where a character's body type comes from when the character is made, and whether a
  spell or an item can change it.
- The addresses marked as not looked up in Steam. The set-up and the style routine of Steam were found and run, and
  they give the same table.
