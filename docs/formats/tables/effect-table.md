# The effect table

The game [draws its effects](../../systems/effects/README.md) with three things that it knows by a number: textures,
particle emitters of 90 kinds and 30 models. None of the three lists is in a data file. The executable holds the names
of the texture files in a routine, sets up the kinds of emitter in another routine and holds the models in a table. The
importer takes all three out of the executable, into one table.

| | 1.5C | Steam |
|---|---|---|
| Loads an effect texture by its number, and keeps it | `004508b0` | `004660b0` |
| Gives the file name of a number | `00450a60` | `00464d10` |
| Sets up the kinds of emitter | `004855f0` | |
| The kinds of emitter, 90 records of 0x60 bytes | `00b11e20` | |
| Loads the model of an effect by its number | `0051fd20` | |
| The models, 30 records of 84 bytes | `00661320` | `0078cfa8` |

## The textures

An effect texture has a number from 1 to 140. A routine names the textures: for a number it knows, it writes the path
of a file under the install into a buffer. For other numbers it leaves the buffer alone. 76 numbers have a file.

The files are [AL8 and AL4 textures](../al-texture.md) in one folder of the install. Four of them are AL4, and most have
several frames. The folder holds four files that no number names.

Steam has one more number, 141, whose file is in a folder of its own. It is
[the cone over the target](../../systems/ui/hud.md#the-marks-over-the-target). Its naming routine also takes the number
and the buffer in other registers than the routine of the Collector's Edition does.

The game loads a texture the first time something asks for it, and keeps it. It makes the two textures of the bursts,
99 and 100, at a quarter of their size.

## The kinds of emitter

This is a record of the table in the game's memory, as the set-up routine fills it:

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | u32 | The number of the kind, which is its place in the table |
| 0x04 | u32 | [Flags](#flags) |
| 0x08 | u32 | How many particles an emitter has at once, at the most |
| 0x0C | f32[3] | The direction that the particles leave in |
| 0x18 | i32 | How wide the cone around the direction is, in hundredths of the length along it |
| 0x1C | i32 | How far from the emitter a particle can start, in world units |
| 0x20 | f32 | How long an emitter emits, in seconds |
| 0x24 | f32 | Gravity: bends a particle's path downwards, or upwards if negative |
| 0x28 | f32 | Seconds from one particle to the next |
| 0x2C | f32[3] | How long a particle fades in, stays and fades out, in seconds |
| 0x38 | i32 | The speed of a particle, in world units a second |
| 0x3C | i32 | How far a particle's speed can be from that, either way |
| 0x40 | i32 | Half the width and the height of a particle, in world units |
| 0x44 | i32 | How far a particle's size can be from that, either way |
| 0x48 | i32 | The kind of emitter that a particle leaves where it ends, −1 for none |
| 0x4C | u32 | Number of textures, 3 at the most |
| 0x50 | i32[3] | The numbers of the textures |
| 0x5C | u32 | How the particles are blended: 0 added, 1 by their alpha, 2 multiplied |

The two versions have the same 90 kinds, except that Steam draws two of the kinds lit.

Six kinds have particles that [circle their emitter](../../systems/effects/particles.md). For these kinds some numbers
mean something else:

- The number at 0x18 is how far out the particles are.
- The speed is how fast the particles go round, in 1,024ths of a turn a second.
- Of the direction, the game uses only the first number, after it has made the vector unit length.

One kind is drawn as rings of sprites. For this kind:

- the number at 0x18 is also how many sprites a ring has;
- the number at 0x1C is how fast a ring widens;
- the range of the speed is how fast a ring turns.

### Flags

| Flag | A particle of the kind | In this engine |
|---|---|---|
| 0x4 | Leaves within a cone around the direction. Without it, in any direction | Done |
| 0x8 | Bounces off what stops it | Done |
| 0x10 | Ends at what stops it, and leaves the next kind there | Done |
| 0x40 | Circles its emitter on a ring | Done |
| 0x80 | Circles its emitter on a sphere | Done |
| 0x100 | With 0x80: circles in a funnel that widens as it rises | Done |
| 0x200 | Is drawn as a ring of sprites around its direction of flight, and its emitter takes the direction it is given | Done |
| 0x400 | Keeps the frame of its texture that it started with | Done |
| 0x4000 | Is stopped by another test of the world. It is not known how that test works | Uses the same test as the other kinds |
| 0x8000 | Shrinks while it fades | Done |
| 0x10000 | Slows down while it fades | Done |
| 0x20000 | Leaps at once over the distance it would cover while fading in | Done |
| 0x80000 | Takes its first, second and third texture as it fades in, stays and fades out | Done |
| 0x100000 | Is drawn without multisample antialiasing | Not drawn differently |
| 0x200000 | Is lit: its texture is multiplied by the light on it | Done |
| 0x400000 | Has 0.35 of its opacity | Done |
| 0x800000 | Has half of its opacity | Done |
| 0x1000000 | Has a fifth of its opacity | Done |
| 0x2000000 | Has a size that follows its fade | Done |
| 0x4000000 | Starts beside the emitter at its height, not above or below | Done |
| 0x8000000 | Is drawn from the farthest of its emitter to the nearest | Done |

The flags 0x2 and 0x40000 are set for some kinds, but nothing has been found that reads them. The
[drawing page](../../systems/effects/particles.md) describes in full what each flag does.

## The models

A record of the table has the name of a model file in 80 bytes, followed by a scale (f32). A record without a name
follows the last model. The two versions have the same 30 models. All of their files are among
[the game's models](model-table.md#files), and most of these models have an animation of their own.

The routine that loads a model also gives the model its animations, each under a number. Number 0 is the animation that
plays once the model is loaded:

| Models | Animations |
|---|---|
| 10 to 15 | 0: that of one other file, the same for the six |
| 22 | Those of four other files: 0 and 100 lie still, 101 comes out, 102 is out, 103 goes back in |
| The others | 0: that of the model's own file |

The scale in the table has no visible effect: an effect draws its model at
[a scale of its kind](../../systems/effects/kinds.md#models). Nothing has been found that uses models 23 and 24. Model
29 is [the cone over the target](../../systems/ui/hud.md#the-marks-over-the-target) in the Collector's Edition
(`005253d0`).

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the effect table, to `effects.odl`.

```sh
dltool import <game-dir> <out-dir>        # writes <out-dir>/effects.odl among others
dltool effects <out-dir>/effects.odl      # a line for each texture, kind of emitter and model
```

The importer (`extract_effects`) finds the textures and the kinds of emitter without fixed
addresses:

1. It looks for the message that the game logs when its store of effect textures gives nothing for a number, and for
   the routine that mentions this message. That routine is the one that loads a texture by its number.
2. Among the routines that this routine calls, the one that names the files is the one that writes the path of a texture
   file into a buffer for at least 8 of the numbers 1 to 16. To find it, the importer runs each routine in its
   interpreter, with the number and the buffer in each pair of registers that a compiler would pass them in.
3. It runs the naming routine for the numbers 0 to 1,023 and keeps the paths, with forward slashes. A number has no
   texture if it gets no path, or a path that is not a file of a folder with the extension of an AL8 or AL4 texture.
4. For the kinds of emitter, it runs every routine of the executable that is long, calls nothing and compares nothing,
   and watches what the routine stores. The set-up routine is the one that leaves the longest run of records of 0x60
   bytes, each starting with its own place in the run, with at least two records.
5. The import stops at a kind whose blend is none of the three, or which names a texture or a next kind that the table
   does not have.

The importer finds the models (`extract_effect_models`) as it finds
[those of the props](model-table.md#getting-the-table): by the message that their loader logs when a number is past the
room it has, and by running that loader for one number after another. It reads the scales from the table that holds the
names.

`odl::data::EffectTable` reads the imported file.

### The imported file

`effects.odl` is little-endian: a 24-byte header, the three counts, the paths of the textures
by their number, the kinds of emitter, then the models.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLE` |
| 0x04 | u32 | Format version, 2. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of textures, 1,024 at the most: one more than the highest number |
| 0x1C | u32 | Number of kinds of emitter, 1,024 at the most |
| 0x20 | u32 | Number of models, 1,024 at the most |

A texture:

| Type | Meaning |
|---|---|
| u8 | Length of the path, 0 for a number without a texture |
| chars | The folder and the file as the executable spells them, with a forward slash between |

A kind of emitter, 72 bytes and two more for each texture:

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | u32 | Flags |
| 0x04 | u32 | Particles at once |
| 0x08 | f32[3] | Direction |
| 0x14 | i32 | Width of the cone |
| 0x18 | i32 | Distance from the emitter |
| 0x1C | f32 | Seconds the emitter emits |
| 0x20 | f32 | Gravity |
| 0x24 | f32 | Seconds between particles |
| 0x28 | f32[3] | Seconds a particle fades in, stays and fades out |
| 0x34 | i32 | Speed |
| 0x38 | i32 | Range of the speed |
| 0x3C | i32 | Size |
| 0x40 | i32 | Range of the size |
| 0x44 | u16 | Next kind, 0xFFFF for none |
| 0x46 | u8 | Blend: 0 added, 1 by alpha, 2 multiplied |
| 0x47 | u8 | Number of textures, 3 at the most |
| 0x48 | u16[] | The numbers of the textures |

A model is stored like a model of [`models.odl`](model-table.md#the-imported-file), but without the light factors. A
model that plays the animation of its own file has no animation here.

The engine does not read a file in any of these cases:

- a kind names a texture number or a next kind past the end of its list;
- a kind holds a number that is not finite, or that is past the limits of `odl::data::EmitterKind`;
- a path has more than 255 characters.

Imported files are original data and stay out of the repository.
