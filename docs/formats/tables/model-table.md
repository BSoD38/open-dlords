# Model table

A prop is drawn with a model, and which one is a number in the prop's
[`D6PROP.DAT`](data-tables.md#d6propdat) record. The number is an index into a table that is
not in a data file: each executable holds it as initialised data. It names the Granny file
of each model, the scale the model is drawn at, the animation files that belong to it, and
for a tree or a bush the sprites that are its leaves.

| | Collector's Edition (1.5C) | Steam Edition |
|---|---|---|
| Table of models | `0063b700` | `00773358` |
| Models, number 0 included | 564 | 575 |
| Table of animations | `00649350` | `007813f8` |
| Loads a model by its number | `0050e610` | `00531ec0` |
| Makes a prop, and with it the model it names | `0050e7e0` | `00533980` |
| Keeps a file name under an animation number | `0044aa30` | `0045b630` |
| Sets up the leaves of a model | `0050e560` | `00531e10` |
| Draws the leaves of a model | `0052b670` | `005504b0` |
| Moves the wind on, once a frame | `0052b9b0` | `005508a0` |

The models 15 to 563 are the same in both releases. Where the Collector's Edition has
switches, consoles, columns and arches in the numbers 1 to 14, the Steam release has twelve
trees and bushes with snow on them and two other models. It also adds the models 564 to
574.

## The tables in the executable

A model is a record of 100 bytes, model 0 first. Model 0 has no name: the number stands for
no model.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[80] | File name, zero-padded |
| 0x50 | f32 | Scale |
| 0x54 | 3 × f32 | Factors for the light on the model, [below](#light) |
| 0x60 | i16 | First animation, a record of the table of animations, or 0 |
| 0x62 | i16 | Sprite kind of the leaves, or 0 |

An animation is a record of 84 bytes. Record 0 is empty.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[80] | File name, zero-padded |
| 0x50 | i16 | Number the model keeps the animation under |
| 0x52 | i16 | Next animation of the same model, or 0 |

The table of animations follows the models, straight away in the Collector's Edition and
after four bytes in the Steam release. It has 177 animations in both.

## What the game does with a model

### Files

The name is that of a file in `grn_model/`. The game opens a name that ends in `.gr2`, in
either letter case, as it is. Of any other name it replaces the last character by `2`, so
that the `.grn` of two thirds of the names becomes `.gr2`. Animation files go the same way.

- One model, 388, has a name without an extension, `keyhookA`. The rule turns it into
  `keyhook2`, which is not a file of the game, though `keyhookA.GR2` is.
- The eleven models that the Steam release adds, 564 to 574, name files that the release
  does not have. Their scale is 1024.
- Every other model and every animation has its file.

The loader accepts numbers up to 579. The routine that makes a prop refuses a model number
that is not below the number of models, 564 or 575.

### Scale

A model is drawn at its scale. The scale of a single object starts as that of its model;
for a prop of the overworld's scenery the game multiplies it by the scale in the prop's
record of [`TERRDATA.OBJ`](../terrain.md#scenery-terrdataobj). Scales run from 2 to 1125.

### Animations

A model keeps up to 256 file names by number. The loader keeps the model's own file under
the number 0, and then each animation of the model's chain under the number in the
animation's record. A new object plays the first animation of the chain, or number 0 when
the model has none.

The numbers are the same from model to model: 100 to 103 for the states of a prop and the
moves between them, such as a chest that is closed, opening and open, and 90 to 93 for the
talking and twitching of the head on a chest. A model has seven animations at most. Every
chain starts with 100, and [prop-animation.md](../../systems/prop-animation.md) has when the
game plays which.

### Leaves

A model with a sprite kind at 0x62 has leaves that are [sprites](sprite-kinds.md), not part
of its meshes. The loader fetches the texture and the size of that kind. For model 18 alone
it also fetches the kind after it, as a second kind of leaves.

After the game has drawn the meshes of such a model it goes through the bones of the
model's skeleton:

- A bone whose name starts with `LeafBase` gets a sprite of the first kind.
- If the model has a second kind, a bone whose name starts with `BLeafBase` gets one of the
  second kind.

The [Granny files](../gr2.md) of all models with leaves have such bones: from 22 to 112 named
`LeafBase…`, and in `treeT2PineA` alone 47 more named `BLeafBase…`. The Steam release has a
second model of that file, model 14, with one kind of leaves only, so the `BLeafBase…`
bones of that one carry none.

A leaf is a camera-facing quad, a billboard, with the bone at its centre. Its size is

```
scale of the object / scale of the model × size of the sprite kind
```

which for a prop of the overworld's scenery is the scale in the prop's record times the size
of the kind. The sway of the kind plays no part. How the quad is oriented, lit and drawn is
in [model-drawing.md](../../systems/model-drawing.md#leaves).

Leaves move with a wind that is the same for all of them. It is two numbers, an amplitude
and a phase, both in units of 1/1024 of a turn. Once a frame (`0052b9b0`, Steam `005508a0`)
the game

1. advances a gust angle by `(r + 64) × t / 6`, `r` being a random integer from 0 to 191 and
   `t` the time of the frame in seconds, and takes its sine `s`,
2. sets the amplitude to `32 × s`,
3. advances the phase by `256 × t / (1.8 − s)`, so the leaves sway quicker while the gust
   is up.

`t` is the mean of the last seven frames, each counted for a tenth of a second at most.

Leaf `i` of a skeleton of `n` bones, `i` being the index of its bone, is

```
w = sin(96 × i + 512 × i / n + phase)
```

through its sway. It is rolled about the view direction by `amplitude × w`, to the left for
a positive angle, and offset by `0.05 × w` of its size to its right and by `0.033 × w` of it
to its top. So the leaves of a tree do not move in step.

The tree and bush models have leaves: twelve models that the overworld's scenery uses,
two tree fortresses, and the potted tree of the interiors. In the Collector's Edition
15,766 of the 37,973 props of the scenery are such trees and bushes, in the Steam release
10,681 of 32,040. The trees of the swamp, the ferns and the mushrooms have none.

The twelve models with snow-covered leaves in the Steam release belong to the props 1 to
15. No file of that release places one of them: not the scenery, not the placements of the
overworld and not the object files of the levels.

One creature has leaves as well. The routine that sets up the
[body types](body-table.md#what-the-set-up-does) of creatures gives one of them the sprite kind
29, whose texture is `TREANTA.AL8`, with the scale 10.

### Light

Each prop takes the three numbers at 0x54 from its model. They are the factors of
[the light on a model](../../systems/model-drawing.md#the-sums): the first is for the diffuse
light, the second for the specular highlight, the third for the ambient light. Where there
is no terrain the game uses a model's numbers only for props of 46 kinds that its code lists
(`0048d480`), and its usual factors for every other object
([prop-lights.md](prop-lights.md#the-light-factors-of-a-kind)).

Most models have 0, 1 and 0.5: with them a model would take no diffuse light. No kind that
the code lists has such a model. The trees have 0, 1 and 0.33, some forty doors, gates and
switches have 1.33, 0 and 0.5, and fifteen bushes and tufts of grass have 0.6, 0 and 1.9.
The two islands of the shadow realm have 1, 0.5 and 1. Of the 3,650 props placed in the
Collector's Edition, 665 are of a listed kind, 429 of them bushes.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the models, to `models.odl`.

```sh
dltool import <game-dir> <out-dir>     # writes <out-dir>/models.odl among others
dltool models <out-dir>/models.odl     # every model: file, scale, light, leaves, animations
```

The importer (`extract_models`) finds the models without fixed addresses:

1. It looks for the string `DAKGRANNY_MAX_PROPMODELS EXCEEDED`, which the loader reports
   when a number is past the room it has, and for a routine that starts shortly before a
   place in the code that references the string.
2. It runs that routine in the importer's x86 interpreter with a model number in ECX, and
   notes what the routine hands to the routines it calls. Calls that take nothing from the
   stack come first and are passed over; the Steam loader clears the model's memory with
   one. The first call that takes one argument from the stack has to hand over the model's
   own file: the number 0 and a name at the start of the memory the model is kept in.
   Further calls to the same routine are the animations, each with a number and a name. A
   call that takes two arguments is the one that sets up leaves, with a sprite kind and a
   second one or 0. The run ends at the next call, where the loader goes on to make an
   object.
3. It does so for one number after another. The first number after 0 whose file name is
   empty ends the table; so does the loader's report that it is out of room.
4. A routine that calls the loader has to compare a number with the number of models found
   shortly before the call, as the routine that makes a prop does. Otherwise the table ends
   somewhere else than the game thinks and the import fails.
5. The loader copies a name before it hands it on, so the names do not say where the table
   lies. The importer looks for the name of model 1 in the executable, and takes the place
   where all the names lie 100 bytes apart. The code has to name the address of the scale
   of record 0 there, which is how the game reads the scale of any model, and likewise the
   address of each of the three light factors.
6. Each model has to have a plain file name, a scale above 0, light factors that are not
   below 0 and animations with plain file names. The leaves have to be kinds of the
   [sprite table](sprite-kinds.md), which is imported in the same step.

Running the loader rather than reading its table gives the second kind of leaves of model
18 without the importer knowing that rule.

`odl::data::ModelTable` reads the imported file, and `ModelTable::opened_file` gives the
name the game opens a file by.

### The imported file

`models.odl` is little-endian: a 28-byte header, then the models in order of their number.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLM` |
| 0x04 | u32 | Format version, 2. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of models |

A model:

| Type | Meaning |
|---|---|
| u8 | Length of the file name, 0 for a number without a model |
| chars | File name as the executable spells it: letters, digits, `_` and dots |
| f32 | Scale |
| u8 | `0x01` leaves follow, `0x02` second leaves follow |
| u16 | Sprite kind of the leaves, if any |
| u16 | Sprite kind of the second leaves, if any |
| u8 | Number of animations |
| animations | For each: u8 number, u8 length of the file name, file name |
| f32 × 3 | Light factors: for the diffuse light, the specular highlight, the ambient light |

Imported files are original data and stay out of the repository.

## Open points

- Whether anything makes the props with snow-covered leaves of the Steam release, or the
  eleven models it has no files for.
- The models of creatures, which a routine sets up in code, the leaves of one of them
  included.
