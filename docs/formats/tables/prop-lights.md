# Prop lights

The game gives a prop of some kinds a light of its own when it makes the prop: a torch, a
brazier, a window, an island of the shadow realm. Which kinds, the light's position, its
colour and its range are not in a data file. They are code: the routine that makes a prop
has a case for each such kind.

| | Collector's Edition (1.5C) | Steam Edition |
|---|---|---|
| Makes a prop | `0050e7e0` | `00533980` |
| Keeps a light | `0048ab20` | `004a26f0` |
| Calls of it in the routine | 17 | 27 |
| Kinds with a light | 64 | 65 |
| Lights | 68 | 69 |
| Finds the position of a bone | `00473340` | `00486ef0` |
| Gives a point ahead | `0051bfb0` | `00540030` |
| Paints a light on the walls | `0044f560` | `00463490` |
| Calls of it in the routine | 5 | 4 |
| Kinds that paint their light | 36 | 37 |
| Sets the light factors of an object | `0048d480` | `004a4800` |
| The usual light factors | 1.33, 0.5, 0.5 | 1.33, 0.5, 0.65 |
| Kinds lit by the factors of their models | 46 | 46 |
| Kinds without a specular highlight | 11 | 11 |
| Makes the emitter of a prop | `0050b6c0` | `0052e7b0` |
| The emitters that the records name | `0064cdb8` | `00784e60` |
| Kinds with a case for where their emitter is | 37 | 38 |

The Steam release has the lights of the Collector's Edition, each with the same numbers, and
one more: a camp fire, kind 253. Its compiler laid the same cases out as other calls.

Code also says how much a prop takes of the light that falls on it, by its kind
([below](#the-light-factors-of-a-kind)), and where and how the particle emitter of a prop is
made ([below](#the-emitter-of-a-kind)). The same import takes both out of the executable.

## What the routine does

The routine gets the prop's slot in ECX, its kind in EDX, and on the stack its position, its
angles and a flag. The kind is a record of [`D6PROP.DAT`](data-tables.md#d6propdat), which
the routine picks from a table of pointers. After it has made the object and loaded its
model it goes by the kind, and in the cases of the table above it calls the routine that
keeps a light:

| Argument | Meaning |
|---|---|
| ECX | Pointer to the position, three floats in world units |
| EDX | The colour, `0xRRGGBB` |
| Stack | The range in world units, a float |
| Stack | 32 or 0. No routine that reads it has been found |
| Stack | Flags, 0 in every case. Bit 0 would make it a special light |

How such a light then lights what is near it is in
[model-drawing.md](../../systems/model-drawing.md#the-lights-of-an-object). The ranges are
2,560 to 32,768 world units.

### The position

Each case computes the position in its own way, from a few parts:

- **The prop or a bone.** 37 of the 68 lights start from the prop's position. The other 31
  start from a bone of the prop's model, which the game finds by its name with Granny's
  `GrannyFindBoneByName`: the name has to match letter for letter. The routine gives the
  bone's world position in the pose the model has then. The names are `EmitBase` and, for
  one kind each, `EmitBaseA` and in the Steam release `EmitBase00`. Two lights of a statue
  mix both: one is half-way between the bone and the prop, the other as far from the prop as
  the bone is, on the other side.
- **A fixed offset** along the world axes, most often upward: 37 lights.
- **The height of the kind**, once to four times, upward: 6 lights. It is the height of the
  kind's record when the record has a size of its own (flag 0x02), 512 otherwise.
- **A distance ahead of the prop**, or to its side: 29 lights. With `a` the prop's angle
  about the up axis, 1,024 units to the turn, ahead is along `(sin a, 0, cos a)`. A case
  that hands over one more angle `e` moves the light along `(sin(a + e), 0, cos(a + e))`;
  two lights are set to the side that way.

A torch has its light at its bone. A window has it one height up and 128 units ahead. An
island of the shadow realm has a warm light of the widest range high above it and a blue one
far below.

### With an emitter

A kind's record can name an emitter, a number above 0 at 0x3C: the flame or the smoke that
streams from the prop. 33 of the 68 lights are made in the case that makes the emitter, so a
kind whose record names none gets no such light. The other 35 are made whatever the record
says. Every kind with a light of the first sort has an emitter in the `D6PROP.DAT` of both
releases. The emitter itself is [below](#the-emitter-of-a-kind).

### Four kinds with two lights

A statue, the two islands of the shadow realm and a potted tree have two lights each. The
game makes them one after the other.

### Painted on the walls

The light above lights the objects near the prop. It does nothing to the walls, whose
lighting is in the level's lightmaps. For 36 kinds, 37 in the Steam release, the routine
therefore goes on to a second call, which paints the light into the lightmaps of the level
the prop is in:

| Argument | Meaning |
|---|---|
| ECX | Pointer to the position, three floats in world units |
| Stack | The range of the light, a float in level units, 16 world units each |
| Stack | A float that is 0 in every case. It would be added to the range on every wall |
| Stack × 3 | Red, green and blue, each a float up to 255 |

How the samples of the walls change is in
[level-drawing.md](../../systems/level-drawing.md#the-light-that-props-paint).

In every case the call follows the one that keeps the light, with the same position, and
reaches as far as that light: a sixteenth of its range, 160 to 512 level units. The colour
is its own. 10 kinds paint the colour they carry. The other 26 paint one a little off it:
the 23 that carry an orange of red 255, green 192 and blue 64 paint 255, 180 and 80.

The kinds that paint are mostly those with a flame or a lamp: torches, braziers, lamp posts,
wall lamps, lanterns, candles, fire stones and the alchemist's tables, and with them three
thrones and a bridge. 30 of the 36 do so in the case that makes the emitter. Windows,
tapestries and the islands of the shadow realm light the objects near them and paint
nothing. Many cases share one call, which is why the routine has so few.

## The light factors of a kind

The game sums the light on an object with three factors: one for the diffuse light, one for
a specular highlight and one for the ambient light
([model-drawing.md](../../systems/model-drawing.md#the-sums)). They are three numbers in the
executable's memory that start as the usual factors. The routines that draw an object put
the usual factors back when they have drawn it, so the numbers hold something else only for
the object that is being drawn.

| | Collector's Edition | Steam Edition |
|---|---|---|
| The three numbers | `006166a8` | `00759d40` |
| Their values from the start | 1.33, 0.5, 0.5 | 1.33, 0.5, 0.65 |
| The kind of the prop in each slot | `009f5ae0` | `00bd6940` |

So whatever keeps the usual factors takes 1.3 times as much of the ambient light in the
Steam release as in the Collector's Edition. The sums are the same in both.

Before the game draws an object, one routine (`0048d480`, Steam `004a4800`) chooses the
object's lights and then looks at what the object is. For a prop it takes the prop's kind
from a table that the routine that makes a prop fills, by the prop's slot, and compares it
with numbers in its code. What follows is what it does in a segment without terrain, which
is every segment that has a level with walls:

- A prop of one of 46 kinds gets the three factors of its model
  ([model-table.md](model-table.md#light)) in place of the usual ones. Those kinds are the
  doors and gates, locks, levers, buttons and a loose brick, which all have 1.33, 0 and 0.5:
  the usual light without a specular highlight. Fifteen kinds of bush and grass have 0.6, 0
  and 1.9, less of the diffuse light and much more of the ambient light, which evens them
  out. The islands of the shadow realm have 1, 0.5 and 1.
- A prop of one of 11 kinds, the ten tapestries and a potted tree, keeps the usual factors
  but for the highlight, which is set to 0.
- Any other prop, and anything that is not a prop, keeps the usual factors.

The Collector's Edition places 665 props of the 46 kinds in its object files, 429 of them
bushes.

In a segment with terrain, which a number in the executable's memory says (`006a3508`, Steam
`007dac80`), the routine goes another way. It computes
[the sunlight](../../systems/model-drawing.md#the-sun) for the object and compares the kind of
a prop with other numbers:

- A prop of one of nine kinds, the pieces of Fargrove's wall and its gates, gets the
  factors of its model, 1.33, 0 and 0.5. All nine are among the 46.
- A prop of one of 21 kinds, the trees and some landmarks, has the highlight set to 0. The
  Steam release has 15 more, its trees with snow.
- For one of the nine, a gate, it then dims the sunlight by the player's distance from the
  prop, while the player is at a lower z than it.

The doors and the bushes keep the usual factors there. The overworld has 38 props of the
nine kinds [placed on it](../../systems/terrain-drawing.md#the-light-on-a-placed-prop).

## The emitter of a kind

A prop whose record names an emitter is made with one: a kind of the
[effect table](effect-table.md) that emits for as long as the prop is there. The routine that
makes the prop takes the number as an index into a table of 12-byte records in the executable
(`0064cdb8`; Steam `00784e60`):

| Offset | Type | Meaning |
|---|---|---|
| 0 | i16 | Kind of emitter |
| 2 | f32 | Scale, of what an emitter [takes from its kind](effect-table.md#the-kinds-of-emitter) at a scale |
| 6 | i16 × 3 | Effect textures in place of the kind's, each -1 to keep the kind's |

Both releases have the same 16 records after the first, which stands for no emitter, and
zeroes after them. 49 kinds of prop name an emitter in the `D6PROP.DAT` of each release, by
14 of the 16 numbers: flames of four sizes for torches, braziers, lanterns, fire pots and
fires, and columns of shadow and of vapour.

The emitter is made (`0050b6c0`; Steam `0052e7b0`) at a position that the chain of cases
works out with the lights. The routine gives it the direction straight up, which the game
takes only for a kind drawn as [rings](../../systems/effects/particles.md),
and none of the 16 is one: each points as its kind does.

- 32 kinds (33 in the Steam release, with its camp fire) have it at a bone of their model.
  29 (30) of them have a light there too, and three have their lights off the bone.
- Five have it above the prop's position, two of those also ahead of the prop and to its
  side.
- Every other kind has it at the prop's position.

Such an emitter is not as one that an [effect](../../systems/effects/README.md) makes:

- Its time does not run down. It emits until the game stops it, and it stays when it has no
  particle left.
- A particle of it that ends leaves no emitter of the kind that follows its own.
- The game runs it once for 3 seconds as soon as it is made (`0050bd00`; Steam `0052ec40`),
  so that the flame is there when the prop is first seen. The emitters of two kinds, 422
  and 525, are not run so.
- It is updated only in a frame that draws its prop (`0048e030`): out of view it stands
  still.

A kind with flag `0x40000` [starts switched off](../level.md#props). With an emitter that means
that the prop's model is not drawn, and the emitter emits all the same (`0050bc10`). The
game stops the emitter of a prop that its level's record hides (`005100c0`, `0050bae0`), and
starts it when [an event shows the prop](../../systems/effects/carried-emitters.md#the-changes)
(`004a7f90`).

The game makes emitters of this sort for other things too: an item that lies in the world,
and the hand or the weapon of a creature
([carried emitters](../../systems/effects/carried-emitters.md)).

One kind, 26, gets its emitter only one time in two, at one of two bones, both by the
game's random numbers. Neither release places a prop of that kind in a level or on the
overworld.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the prop lights, to
`prop_lights.odl`.

```sh
dltool import <game-dir> <out-dir>            # writes <out-dir>/prop_lights.odl among others
dltool proplights <out-dir>/prop_lights.odl   # every light: kind, colour, range and position;
                                              # then the usual factors and the kinds
```

The importer (`extract_prop_lights`) does not read the cases. It runs the routine for every
kind and watches what comes out:

1. It looks for the string `DEEP6: Error Loading PROP RECNO# %d` and for the instructions
   that push its address. The routine starts shortly before such a push.
2. It follows every jump of the routine. The routine has to take 12 bytes of arguments off
   the stack. The table it picks from most often is the table of records, and the largest
   number below 4,096 that it compares anything with is the last kind.
3. Among the routines it calls, the one that keeps a light is found by trying: run with a
   position, a colour and a range, it has to store the position, the range and each
   component of the colour as a float. The one that paints is found the same way: it takes
   20 bytes of arguments off the stack and hands its five numbers on, in a row, to a routine
   it calls.
4. The routine is then run in the importer's x86 interpreter, once for each kind, with a
   record the importer makes up. Calls do not go ahead as they are:
   - the call that keeps a light is noted, with its position, colour and range;
   - the call that paints one is noted, with its position, colour and range;
   - a call that takes two addresses on the stack and a name in EDX is the search for a
     bone, and gets a position the importer makes up;
   - a short routine that only computes something is run;
   - a sine, a cosine or a square root of the C library, which the Steam release calls where
     the Collector's Edition has the processor's instruction, is known by that instruction
     inside it and is computed by the importer;
   - anything else is skipped and returns 0.
5. Each kind is run again with the prop moved along each axis, the bone moved along each
   axis, another height, another radius, and the prop rotated by 90 and by 180 degrees. How
   the light moves gives its parts: the weights of the bone and the prop, the rise for each
   unit of height, the distances ahead and aside, and what is left, the fixed offset.
6. All of this is done without an emitter and with one. The lights made with one have to
   start with the lights made without.
7. A run with an emitter comes to a call with 24 bytes of arguments on the stack, the first
   of them and EDX two addresses on the stack and the last of them 1: the making of the
   emitter. Its position is taken apart as a light's is. A kind whose emitter is at the
   prop's position is not listed.
8. One kind that makes an emitter is run with the numbers from 1 on in its record. Each run
   gives a record of the table of emitters, by the arguments of that call, until the scale
   of one is not above 0.

The import fails, naming the kind, when a light does not fit: flags other than 0, a position
that follows the radius, weights that differ from one axis to another, two bones before one
light, or a light that a 180-degree rotation does not move as the 90-degree rotation says. A
painted light does not fit when its second number is not 0, or when a component of its
colour is not an integer up to 255. The import also fails when the routine holds a call that
keeps or paints a light and no run came to it, so a light behind a condition the importer
does not meet is not passed over, and when the routine calls nothing that paints. It fails
on an emitter whose kind or texture cannot be a number of the effect table.

The random numbers of the game are all 0 as the importer runs the routine, so the emitter of
kind 26 is not seen, and the table has that kind's emitter at the prop's position.

The light factors come from another routine, which the importer finds through the first:

1. While the routine that makes a prop runs for two kinds, the importer notes where it
   stores the number of the kind. An address it stores both to is where the game keeps the
   kind of a prop, by the prop's slot.
2. It looks for the routines that reference that address in their code. The one it wants
   takes nothing from the stack, picks a kind from the table, and for some kind copies three
   consecutive numbers of the object it is given to three consecutive ones in the
   executable's memory.
3. To see that, it runs each such routine for every kind, with every call skipped, on an
   object it makes up: each number of the object says that the object is a prop in a slot
   the importer has put the kind in, and says which number of the object it is.
4. The three addresses the copies go to are the factors. What they hold in the executable's
   file are the usual factors.
5. A kind for which the three are copied is lit by its model. A kind for which the routine
   stores 0 to the second and nothing else has no highlight.
6. The routine goes one way or another by numbers in the executable's memory. The importer
   notes every address whose content the routine loads whole or compares with a number, and
   for each that is 0 in the executable's file it runs the routine for every kind once more,
   with 1 there. The one address for which other kinds come out lit by their models is the
   one that says there is terrain, and what comes out are the two lists for a segment with
   terrain. On that way the routine measures a length: a routine it calls that takes a
   square root is run, and every other call is skipped as before.

The import fails, naming the kind, when the routine stores anything else to the three
numbers for a kind, copies from other numbers of the object or in another order, or stores
elsewhere what it does not store for every kind. It also fails when no routine does what the
second step asks for, when no address of the sixth step changes the kinds, and when two
change them differently.

`odl::data::PropLightTable` reads the imported file. `PropLightTable::factors_of` gives the
factors of a prop of a kind and a model where there is no terrain; where there is, the two
lists `outdoors_lit_by_their_models` and `outdoors_without_highlight` say which it has.
`emitter_anchor` gives where the emitter of a kind is and `emitter_setup` the
emitter that a number names, and `odl::level::carried_emitter` puts the two together for a
prop.

### The imported file

`prop_lights.odl` is little-endian: a 28-byte header, then the lights in order of their
kind, those of one kind in the order the game makes them, then the light factors and the
emitters.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLP` |
| 0x04 | u32 | Format version, 5. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of lights |

A light is an anchor, the point of a prop of one kind that it is at, and what is its own:

| Type | Meaning |
|---|---|
| u16 | Kind of prop |
| u8 | Length of the bone's name, 0 for an anchor that asks for no bone, 31 at most |
| chars | The bone's name |
| f32 | Weight of the bone's position |
| f32 | Weight of the prop's position |
| f32 × 3 | Fixed offset along the world's X, Y and Z; Y is up |
| f32 | Rise for each unit of the kind's height |
| f32 | Distance ahead |
| f32 | Distance aside, along `(cos a, 0, -sin a)` |
| u8 | 1 when the light is made only for a kind whose record names an emitter, else 0 |
| u8 × 3 | Red, green, blue |
| f32 | Range |
| u8 | 1 for a light painted on the walls, 0 for one that lights the objects near the prop |

Lengths are in world units, rounded to 1/4096. The range of a painted light is the range the
game's routine is given, times 16.

After the lights:

| Type | Meaning |
|---|---|
| f32 × 3 | The usual factors: for the diffuse light, the specular highlight, the ambient light |
| u32 | Number of kinds that are lit by the factors of their models |
| u16 each | Those kinds, in ascending order |
| u32 | Number of kinds without a highlight |
| u16 each | Those kinds, in ascending order. None is in the list before |
| u32 | Number of kinds that are lit by the factors of their models where there is terrain |
| u16 each | Those kinds, in ascending order |
| u32 | Number of kinds without a highlight where there is terrain |
| u16 each | Those kinds, in ascending order. None is in the list before |

The first two lists are those of a segment without terrain.

After the lists:

| Type | Meaning |
|---|---|
| u32 | Number of kinds whose emitter is elsewhere than at the prop's position |
| anchor each | Where the emitter of such a kind is, in ascending order of the kinds, one for a kind |
| u32 | Number of emitters that the records name, 255 at most |
| 12 bytes each | The emitter of each number from 1: u16 kind of emitter, f32 scale, above 0 and 100 at most, u16 × 3 effect textures, each `0xFFFF` to keep the kind's |

Imported files are original data and stay out of the repository.

## Open points

- The number 32 or 0 that every light is made with.
- The routine that runs events (`004575d0`, Steam `0046f3f0`) keeps a light and paints one,
  with numbers it computes. The opcode that does so was not read.
- The bone's position is taken once, as the prop is made. Whether the game moves the light
  of a prop that moves afterwards was not read.
- How the game dims the sun of one gate by the player's position, in a segment with terrain.
  It is not imported.
- The routines that draw an object (`0048dad0`, `0048e030`) set the highlight factor to 0,
  0.1 or 0.2 for some objects that are not props. That was not followed.
