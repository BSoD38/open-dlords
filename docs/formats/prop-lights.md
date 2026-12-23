# Prop lights

The game gives a prop of some kinds a light of its own when it makes the prop: a torch, a
brazier, a window, an island of the shadow realm. Which kinds, where the light is, its colour
and how far it reaches are not in a data file. They are code: the routine that makes a prop
has a case for each such kind.

| | Collector's Edition (1.5C) | Steam Edition |
|---|---|---|
| Makes a prop | `0050e7e0` | `00533980` |
| Keeps a light | `0048ab20` | `004a26f0` |
| Calls of it in the routine | 17 | 27 |
| Kinds with a light | 64 | 65 |
| Lights | 68 | 69 |
| Finds where a bone is | `00473340` | `00486ef0` |
| Gives a point ahead | `0051bfb0` | `00540030` |
| Paints a light on the walls | `0044f560` | `00463490` |
| Calls of it in the routine | 5 | 4 |
| Kinds that paint their light | 36 | 37 |

The Steam release has the lights of the Collector's Edition, each with the same numbers, and
one more: a camp fire, kind 253. Its compiler laid the same cases out as other calls.

## What the routine does

The routine gets the prop's slot in ECX, its kind in EDX, and on the stack where it stands,
its angles and a flag. The kind is a record of
[`D6PROP.DAT`](data-tables.md#d6propdat), which the routine picks from a table of pointers.
After it has made the object and loaded its model it goes by the kind, and in the cases of
the table above it calls the routine that keeps a light:

| Argument | Meaning |
|---|---|
| ECX | Points to the place, three floats in world units |
| EDX | The colour, `0xRRGGBB` |
| Stack | The range in world units, a float |
| Stack | 32 or 0. No routine that reads it has been found |
| Stack | Flags, 0 in every case. Bit 0 would make it a special light |

How such a light then lights what stands near it is in
[model-drawing.md](../systems/model-drawing.md#the-lights-of-an-object). The ranges are
2,560 to 32,768 world units.

### The place

Each case works the place out in its own way, from a few parts:

- **The prop or a bone.** 37 of the 68 lights start from where the prop stands. The other 31
  start from a bone of the prop's model, which the game finds by its name with Granny's
  `GrannyFindBoneByName`: the name has to match letter for letter. The routine gives where
  the bone is in the world in the pose the model has then. The names are `EmitBase` and, for
  one kind each, `EmitBaseA` and in the Steam release `EmitBase00`. Two lights of a statue
  mix both: one is half-way between the bone and the prop, the other as far from the prop
  as the bone is, on the other side.
- **A fixed step** along the axes of the world, most often upward: 37 lights.
- **The height of the kind**, once to four times, upward: 6 lights. It is the height of the
  kind's record when the record has a size of its own (flag 0x02), 512 otherwise.
- **A distance ahead of the prop**, or to its side: 29 lights. With `a` the prop's angle about
  the upright, 1,024 units to the turn, ahead is along `(sin a, 0, cos a)`. A case that
  hands over one more angle `e` moves the light along `(sin(a + e), 0, cos(a + e))`; two
  lights are set to the side that way.

A torch has its light at its bone. A window has it one height up and 128 units ahead. An
island of the shadow realm has a warm light of the widest range high above it and a blue one
far below.

### With an emitter

A kind's record can name an emitter, a number above 0 at 0x3C: the flame or the smoke that
streams from the prop. 33 of the 68 lights are made in the case that makes the emitter, so a
kind whose record names none gets no such light. The other 35 are made whatever the record
says. Every kind with a light of the first sort has an emitter in the `D6PROP.DAT` of both
releases.

### Four kinds with two lights

A statue, the two islands of the shadow realm and a potted tree have two lights each. The
game makes them one after the other.

### Painted on the walls

The light above lights the things that stand near the prop. It does nothing to the walls,
whose light is in the level's lightmaps. For 36 kinds, 37 in the Steam release, the routine
therefore goes on to a second call, which paints the light into the lightmaps of the level
the prop stands in:

| Argument | Meaning |
|---|---|
| ECX | Points to the place, three floats in world units |
| Stack | How far the light reaches, a float in level units, 16 world units each |
| Stack | A float that is 0 in every case. It would be added to the reach on every wall |
| Stack × 3 | Red, green and blue, each a float up to 255 |

How the samples of the walls change is in
[level-drawing.md](../systems/level-drawing.md#the-light-that-props-paint).

In every case the call follows the one that keeps the light, with the same place, and
reaches as far as that light: a sixteenth of its range, 160 to 512 level units. The colour
is its own. 10 kinds paint the colour they carry. The other 26 paint one a little off it:
the 23 that carry an orange of red 255, green 192 and blue 64 paint 255, 180 and 80.

The kinds that paint are mostly those with a flame or a lamp: torches, braziers, lamp
posts, wall lamps, lanterns, candles, fire stones and the alchemist's tables, and with them
three thrones and a bridge. 30 of the 36 do so in the case that makes the emitter. Windows,
tapestries and the islands of the shadow realm light the things near them and paint
nothing. Many cases share one call, which is why the routine has so few.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the prop lights, to
`prop_lights.odl`.

```sh
dltool import <game-dir> <out-dir>            # writes <out-dir>/prop_lights.odl among others
dltool proplights <out-dir>/prop_lights.odl   # every light: kind, colour, range and place
```

The importer (`extract_prop_lights`) does not read the cases. It runs the routine for every
kind and watches what comes out:

1. It looks for the text `DEEP6: Error Loading PROP RECNO# %d` and for the instructions that
   push its address. The routine starts shortly before such a push.
2. It follows every jump of the routine. The routine has to take 12 bytes of arguments off
   the stack. The table it picks from most often is the table of records, and the largest
   number below 4,096 that it compares anything with is the last kind.
3. Among the routines it calls, the one that keeps a light is found by trying: run with a
   place, a colour and a range, it has to store the place, the range and each part of the
   colour as a float. The one that paints is found the same way: it takes 20 bytes of
   arguments off the stack and hands its five numbers on, in a row, to a routine it calls.
4. The routine is then run in the importer's x86 interpreter, once for each kind, with a
   record the importer makes up. Calls do not go ahead as they are:
   - the call that keeps a light is noted, with its place, colour and range;
   - the call that paints one is noted, with its place, colour and reach;
   - a call that takes two addresses on the stack and a name in EDX is the search for a
     bone, and gets a place the importer makes up;
   - a short routine that only works something out is run;
   - a sine, a cosine or a square root of the C library, which the Steam release calls where
     the Collector's Edition has the processor's instruction, is known by that instruction
     inside it and is worked out by the importer;
   - anything else is left out and gives back 0.
5. Each kind is run again with the prop moved along each axis, the bone moved along each
   axis, another height, another radius, and the prop turned by a quarter and by half. How
   the light moves gives its parts: the shares of the bone and the prop, the rise for each
   unit of height, the distances ahead and aside, and what is left, the fixed step.
6. All of this is done without an emitter and with one. The lights made with one have to
   start with the lights made without.

The import fails, naming the kind, when a light does not fit: flags other than 0, a place
that follows the radius, shares that differ from one axis to another, two bones before one
light, or a light that a half turn does not move as the quarter turn says. A painted light
does not fit when its second number is not 0, or when a part of its colour is not a whole
number up to 255. The import also fails when the routine holds a call that keeps or paints
a light and no run came to it, so a light behind a condition the importer does not meet is
not passed over, and when the routine calls nothing that paints.

`odl::data::PropLightTable` reads the imported file.

### The imported file

`prop_lights.odl` is little-endian: a 28-byte header, then the lights in order of their
kind, those of one kind in the order the game makes them.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLP` |
| 0x04 | u32 | Format version, 2. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of lights |

A light:

| Type | Meaning |
|---|---|
| u16 | Kind of prop |
| u8 | 1 when the light is made only for a kind whose record names an emitter, else 0 |
| u8 | Length of the bone's name, 0 for a light that asks for no bone, 31 at most |
| chars | The bone's name |
| f32 | Share of the bone's place |
| f32 | Share of the prop's place |
| f32 × 3 | Fixed step along X, Y and Z of the world; Y is upright |
| f32 | Rise for each unit of the kind's height |
| f32 | Distance ahead |
| f32 | Distance aside, along `(cos a, 0, -sin a)` |
| u8 × 3 | Red, green, blue |
| f32 | Range |
| u8 | 1 for a light painted on the walls, 0 for one that lights the things near the prop |

Lengths are in world units, rounded to 1/4096. The range of a painted light is the reach
the game's routine is given, times 16.

Imported files are original data and stay out of the repository.

## Open points

- The number 32 or 0 that every light is made with.
- One more routine (`004575d0`, Steam `0046f3f0`) keeps a light and paints one, with numbers
  it works out. It was not read.
- The bone's place is taken once, as the prop is made. Whether the game moves the light of
  a prop that moves afterwards was not read.
