# Prop lights

Some kinds of prop have a light of their own: a torch, a brazier, a window, an island of the shadow realm. The game
gives the prop this light when it makes the prop. No data file says which kinds have a light, or what the position,
colour and range of the light are. This is code: the routine that makes a prop has a case for each such kind.

| | Collector's Edition (1.5C) | Steam |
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

Steam has the lights of the Collector's Edition, each with the same numbers, and one more: a camp fire, kind 253. Its
compiler laid the same cases out as other calls.

Code also decides two other things about a prop, and the same import takes both out of the executable:

- how much of the light that falls on it a prop takes, by its kind ([below](#the-light-factors-of-a-kind));
- where and how the particle emitter of a prop is made ([below](#particle-emitters-of-props)).

## How a light is made

The routine gets the prop's slot in ECX, its kind in EDX, and on the stack its position, its angles and a flag. The
kind is a record of [`D6PROP.DAT`](data-tables.md#props-d6propdat), which the routine picks from a table of pointers. The
routine makes the object and loads its model. Then it goes by the kind, and in the cases counted in the table above it
calls the routine that keeps a light:

| Argument | Meaning |
|---|---|
| ECX | Pointer to the position, three floats in world units |
| EDX | The colour, `0xRRGGBB` |
| Stack | The range in world units, a float |
| Stack | 32 or 0. No routine that reads it has been found |
| Stack | Flags, 0 in every case. Bit 0 would make it a special light |

[model-drawing.md](../../systems/model-drawing.md#the-lights-of-an-object) describes how such a light then lights what
is near it. The ranges are 2,560 to 32,768 world units.

### The position

Each case computes the position in its own way, from a few parts:

- **The prop or a bone.** 37 of the 68 lights start from the prop's position. The other 31 start from a bone of the
  prop's model. The game finds the bone by its name with Granny's `GrannyFindBoneByName`, so the name has to match
  letter for letter. The routine gives the world position of the bone in the pose that the model has then. The names are
  `EmitBase` and, for one kind each, `EmitBaseA` and in Steam `EmitBase00`. Two lights of a statue mix the bone and the
  prop: one is half-way between the two, and the other is on the other side, as far from the prop as the bone is.
- **A fixed offset** along the world axes, most often upward: 37 lights.
- **The height of the kind**, once to four times, upward: 6 lights. This is the height in the kind's record if the
  record has a size of its own (flag 0x02), and 512 otherwise.
- **A distance ahead of the prop**, or to its side: 29 lights. With `a` the prop's angle about the up axis, 1,024 units
  to the turn, ahead is along `(sin a, 0, cos a)`. A case that passes one more angle `e` moves the light along
  `(sin(a + e), 0, cos(a + e))`. Two lights are set to the side in that way.

For example:

- A torch has its light at its bone.
- A window has its light one height up and 128 units ahead.
- An island of the shadow realm has a warm light of the widest range high above it and a blue light far below.

### Lights tied to an emitter

A kind's record can name an emitter, as a number above 0 at 0x3C: the flame or the smoke that streams from the prop.

- 33 of the 68 lights are made in the case that makes the emitter. A kind whose record names no emitter therefore gets
  no such light. In the `D6PROP.DAT` of both versions, every kind with such a light has an emitter.
- The other 35 lights are made whatever the record says.

The emitter itself is described [below](#particle-emitters-of-props).

### Four kinds with two lights

A statue, the two islands of the shadow realm and a potted tree have two lights each. The game makes the two one after
the other.

### Painted on the walls

The light described above lights the objects near the prop. It does nothing to the walls, whose lighting is in the
level's lightmaps. For 36 kinds, 37 in Steam, the routine therefore makes a second call, which paints the light into
the lightmaps of the level that the prop is in:

| Argument | Meaning |
|---|---|
| ECX | Pointer to the position, three floats in world units |
| Stack | The range of the light, a float in level units, 16 world units each |
| Stack | A float that is 0 in every case. It would be added to the range on every wall |
| Stack × 3 | Red, green and blue, each a float up to 255 |

[level-drawing.md](../../systems/level-drawing.md#the-light-that-props-paint) describes how the samples of the walls
change.

In every case this call follows the call that keeps the light. It has the same position and reaches as far as that
light: a sixteenth of its range, 160 to 512 level units. The colour of the painted light is given on its own. 10 kinds
paint the colour that their light has. The other 26 paint a colour that differs a little from it: the 23 whose light is
an orange of red 255, green 192 and blue 64 paint 255, 180 and 80.

The kinds that paint are mostly those with a flame or a lamp: torches, braziers, lamp posts, wall lamps, lanterns,
candles, fire stones and the alchemist's tables. Three thrones and a bridge paint too. 30 of the 36 paint in the case
that makes the emitter. Windows, tapestries and the islands of the shadow realm light the objects near them and paint
nothing. Many cases share one call, which is why the routine has so few calls.

## The light factors of a kind

The game sums the light on an object with three factors: one for the diffuse light, one for a specular highlight and one
for the ambient light ([model-drawing.md](../../systems/model-drawing.md#lighting-formulas)). The factors are three numbers in
the executable's memory, which start as the usual factors. The routines that draw an object put the usual factors back
after they have drawn it. The three numbers therefore differ from the usual factors only for the object that is being
drawn.

| | Collector's Edition | Steam |
|---|---|---|
| The three numbers | `006166a8` | `00759d40` |
| Their values from the start | 1.33, 0.5, 0.5 | 1.33, 0.5, 0.65 |
| The kind of the prop in each slot | `009f5ae0` | `00bd6940` |

So whatever keeps the usual factors takes 1.3 times as much of the ambient light in Steam as in the Collector's Edition.
The sums are the same in both versions.

Before the game draws an object, one routine chooses the object's lights and then looks at what the object is
(`0048d480`, Steam `004a4800`). For a prop, the routine takes the prop's kind from a table by the prop's slot, and
compares the kind with numbers in its code. The routine that makes a prop fills this table. The list below is what the
routine does in a segment without terrain, which is every segment that has a level with walls:

- A prop of one of 46 kinds gets the three factors of its model ([model-table.md](model-table.md#light)) in place of the
  usual ones:
  - The doors and gates, locks, levers, buttons and a loose brick all have 1.33, 0 and 0.5: the usual light without a
    specular highlight.
  - Fifteen kinds of bush and grass have 0.6, 0 and 1.9: less of the diffuse light and much more of the ambient light,
    which evens them out.
  - The islands of the shadow realm have 1, 0.5 and 1.
- A prop of one of 11 kinds, the ten tapestries and a potted tree, keeps the usual factors, except that the highlight is
  set to 0.
- Any other prop, and anything that is not a prop, keeps the usual factors.

The Collector's Edition places 665 props of the 46 kinds in its object files, 429 of them
bushes.

A number in the executable's memory says whether a segment has terrain (`006a3508`, Steam `007dac80`). In a segment
with terrain, the routine goes another way. It computes [the sunlight](../../systems/model-drawing.md#the-sun) for the
object and compares the kind of a prop with other numbers:

- A prop of one of nine kinds, the pieces of Fargrove's wall and its gates, gets the
  factors of its model, 1.33, 0 and 0.5. All nine are among the 46.
- A prop of one of 21 kinds, the trees and some landmarks, has the highlight set to 0. Steam has 15 more, its trees with
  snow.
- For one of the nine, a gate, the routine then dims the sunlight by the player's distance from the prop, while the
  player is at a lower z than the prop.

The doors and the bushes keep the usual factors there. The overworld has 38 props of the
nine kinds [placed on it](../../systems/terrain-drawing.md#the-light-on-a-placed-prop).

## Particle emitters of props

A prop whose record names an emitter is made with one. The emitter is of a kind of the [effect table](effect-table.md)
and emits for as long as the prop is there. The routine that makes the prop takes the number in the record as an index
into a table of 12-byte records in the executable (`0064cdb8`; Steam `00784e60`):

| Offset | Type | Meaning |
|---|---|---|
| 0 | i16 | Kind of emitter |
| 2 | f32 | Scale, of what an emitter [takes from its kind](effect-table.md#the-kinds-of-emitter) at a scale |
| 6 | i16 × 3 | Effect textures in place of the kind's, each -1 to keep the kind's |

Both versions have the same 16 records after the first one, which stands for no emitter, and zeroes after them. In each
version, 49 kinds of prop name an emitter in `D6PROP.DAT`, by 14 of the 16 numbers. The emitters are flames of four
sizes for torches, braziers, lanterns, fire pots and fires, and columns of shadow and of vapour.

The emitter is made at a position that the chain of cases works out together with the lights (`0050b6c0`; Steam
`0052e7b0`). The routine gives the emitter the direction straight up. The game takes this direction only for a kind
drawn as [rings](../../systems/effects/particles.md), and none of the 16 is such a kind: each points as its kind does.
The position is one of these:

- 32 kinds (33 in Steam, with its camp fire) have the emitter at a bone of their model. 29 (30) of them have a light
  there too, and three have their lights off the bone.
- Five have it above the prop's position, two of those also ahead of the prop and to its side.
- Every other kind has it at the prop's position.

The emitter of a prop differs from an emitter that an [effect](../../systems/effects/README.md) makes:

- Its time does not run down. It emits until the game stops it, and it stays when it has no
  particle left.
- A particle of it that ends leaves no emitter of the kind that follows its own.
- The game runs it once for 3 seconds as soon as it is made (`0050bd00`; Steam `0052ec40`), so that the flame is there
  when the prop is first seen. The emitters of two kinds, 422 and 525, are not run in this way.
- It is updated only in a frame that draws its prop (`0048e030`): out of view it stands still.

A kind with flag `0x40000` [starts switched off](../level.md#props). With an emitter that means that the prop's model
is not drawn, but the emitter emits all the same (`0050bc10`). The game stops the emitter of a prop that its level's
record hides (`005100c0`, `0050bae0`). It starts the emitter when
[an event shows the prop](../../systems/effects/carried-emitters.md#the-changes-to-a-prop) (`004a7f90`).

The game makes emitters of this sort for other things too: an item that lies in the world, and the hand or the weapon of
a creature ([carried emitters](../../systems/effects/carried-emitters.md)).

One kind, 26, gets its emitter only one time in two, at one of two bones. The game's random numbers decide both. Neither
version places a prop of that kind in a level or on the overworld.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the prop lights, to
`prop_lights.odl`.

```sh
dltool import <game-dir> <out-dir>            # writes <out-dir>/prop_lights.odl among others
dltool proplights <out-dir>/prop_lights.odl   # every light: kind, colour, range and position;
                                              # then the usual factors and the kinds
```

The importer (`extract_prop_lights`) does not read the cases. It runs the routine for every kind and watches what comes
out:

1. It looks for the string `DEEP6: Error Loading PROP RECNO# %d` and for the instructions
   that push its address. The routine starts shortly before such a push.
2. It follows every jump of the routine. The routine has to take 12 bytes of arguments off the stack. The table that the
   routine picks from most often is the table of records. The largest number below 4,096 that the routine compares
   anything with is the last kind.
3. Among the routines that the routine calls, the importer finds two by trying them:
   - The one that keeps a light has to store the position, the range and each component of the colour as a float when it
     is run with a position, a colour and a range.
   - The one that paints takes 20 bytes of arguments off the stack and passes its five numbers on, in a row, to a
     routine that it calls.
4. The routine is then run in the importer's x86 interpreter, once for each kind, with a record that the importer makes
   up. Calls do not go ahead as they are:
   - the call that keeps a light is noted, with its position, colour and range;
   - the call that paints one is noted, with its position, colour and range;
   - a call that takes two addresses on the stack and a name in EDX is the search for a
     bone, and gets a position the importer makes up;
   - a short routine that only computes something is run;
   - Steam calls a sine, a cosine or a square root of the C library where the Collector's Edition has the processor's
     instruction. The importer knows such a call by that instruction inside it, and computes it itself.
   - anything else is skipped and returns 0.
5. Each kind is run again with the prop moved along each axis, the bone moved along each axis, another height, another
   radius, and the prop rotated by 90 and by 180 degrees. How the light moves gives its parts: the weights of the bone
   and the prop, the rise for each unit of height, and the distances ahead and aside. What is left is the fixed offset.
6. All of this is done without an emitter and with one. The lights made with one have to
   start with the lights made without.
7. A run with an emitter comes to the call that makes the emitter. This call has 24 bytes of arguments on the stack: the
   first of them and EDX are two addresses on the stack, and the last of them is 1. The emitter's position is taken
   apart as the position of a light is. A kind whose emitter is at the prop's position is not listed.
8. One kind that makes an emitter is run with the numbers from 1 on in its record. Each run gives a record of the table
   of emitters, by the arguments of that call. This goes on until the scale of a record is not above 0.

The import fails, naming the kind, when a light does not fit:

- flags other than 0;
- a position that follows the radius;
- weights that differ from one axis to another;
- two bones before one light;
- a light that a 180-degree rotation does not move as the 90-degree rotation says.

A painted light does not fit when its second number is not 0, or when a component of its colour is not an integer up to
255.

The import also fails in these cases:

- The routine holds a call that keeps or paints a light and no run came to it. In this way a light behind a condition
  that the importer does not meet is not passed over.
- The routine calls nothing that paints.
- An emitter has a kind or a texture that cannot be a number of the effect table.

The random numbers of the game are all 0 while the importer runs the routine. The emitter of kind 26 is therefore not
seen, and the table has the emitter of that kind at the prop's position.

The light factors come from another routine, which the importer finds through the first:

1. While the routine that makes a prop runs for two kinds, the importer notes where it stores the number of the kind. An
   address that it stores both numbers to is where the game keeps the kind of a prop, by the prop's slot.
2. It looks for the routines that reference that address in their code. The one it wants does all of this:
   - it takes nothing from the stack;
   - it picks a kind from the table;
   - for some kind, it copies three consecutive numbers of the object that it is given to three consecutive numbers in
     the executable's memory.
3. To see that, it runs each such routine for every kind, with every call skipped, on an object that it makes up. Each
   number of the object says two things: that the object is a prop in a slot the importer has put the kind in, and which
   number of the object it is.
4. The three addresses the copies go to are the factors. What they hold in the executable's
   file are the usual factors.
5. A kind for which the three are copied is lit by its model. A kind for which the routine
   stores 0 to the second and nothing else has no highlight.
6. The routine goes one way or another by numbers in the executable's memory.
   - The importer notes every address whose content the routine loads whole or compares with a number.
   - For each such address that is 0 in the executable's file, it runs the routine for every kind once more, with 1
     there.
   - The one address for which other kinds come out lit by their models is the one that says there is terrain. What
     comes out are the two lists for a segment with terrain.
   - On that way the routine measures a length: a routine that it calls and that takes a square root is run, and every
     other call is skipped as before.

The import fails, naming the kind, when the routine does any of these:

- stores anything else to the three numbers for a kind;
- copies from other numbers of the object, or in another order;
- stores elsewhere what it does not store for every kind.

It also fails when no routine does what step 2 asks for, when no address of step 6 changes the kinds, and when two
addresses change them differently.

`odl::data::PropLightTable` reads the imported file.

- `PropLightTable::factors_of` gives the factors of a prop of a kind and a model where there is no terrain. Where there
  is terrain, the two lists `outdoors_lit_by_their_models` and `outdoors_without_highlight` say which factors the prop
  has.
- `emitter_anchor` gives where the emitter of a kind is, and `emitter_setup` gives the emitter that a number names.
- `odl::level::carried_emitter` puts these two together for a prop.

### The imported file

`prop_lights.odl` is little-endian. It is a 28-byte header, then the lights in order of their kind, then the light
factors and the emitters. The lights of one kind are in the order in which the game makes them.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLP` |
| 0x04 | u32 | Format version, 5. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of lights |

A light is an anchor, which is the point on a prop of one kind where the light is, followed by the light's own values:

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

Lengths are in world units, rounded to 1/4096. The range of a painted light is the range that the game's routine is
given, times 16.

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

- What the number 32 or 0 is that every light is made with.
- Which opcode makes the routine that runs events keep a light and paint one, with numbers that it computes (`004575d0`,
  Steam `0046f3f0`).
- Whether the game moves the light of a prop that moves afterwards. The bone's position is taken once, as the prop is
  made.
- How the game dims the sun of one gate by the player's position, in a segment with terrain. This is not imported.
- The highlight factor of some objects that are not props, which the routines that draw an object set to 0, 0.1 or 0.2
  (`0048dad0`, `0048e030`).
