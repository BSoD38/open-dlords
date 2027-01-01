# Granny GR2 models and animations

Every model of the game, and every animation of a model, is a file of RAD Game Tools' Granny 2. These files hold meshes,
skeletons, materials, textures and animation curves. The reader described here is written for this project and needs no
`granny2.dll`.

| Reader | Gives |
|---|---|
| `Gr2File` | The sections of a file, decompressed, and the targets of their pointers |
| `Gr2Object`, `Gr2Array`, `Gr2Type` | Any structure of a file, read by the names of its fields |
| `Gr2Scene` | The models of a file: textures, materials, skeletons, meshes, models and animations |
| `Gr2Scene::Texture::rgba()` | The pixels of a texture, [compressed](#compressed-textures) or not |

Verified: all 4,965 files of the Collector's Edition and all 4,974 of Steam decompress and their checksums match. Every
structure in them can be walked, every texture in them decodes to an image and every curve of their animations is read.

## The files

- The files lie in `grn_model/`. 4,964 are byte-identical between the two versions. The Collector's Edition has 1 file
  of its own and Steam has 10 (sky domes and a test dungeon).
- A model and each of its animations are separate files. The animation files are named `<Model>_<group>_<action>.gr2`.
  The [model table](tables/model-table.md) says which files a prop uses. It names many of them `.grn`, and the game
  opens those as `.gr2`.
- The Collector's Edition ships `granny2.dll` 2.4.0.11 and Steam ships 2.7.0.6. The files were written by exporters
  2.2.0.6, 2.4.0.11 and 2.7.0.6.

| Magic (first 4 bytes) | Header size | Sections | Tag | Files |
|---|---|---|---|---|
| `B8 67 B0 CA` | 440 | 8 | `0x80000010` | 3,765 |
| `B8 67 B0 CA` | 440 | 8 | `0x8000000F` | 680 |
| `B8 67 B0 CA` | 352 | 6 | `0x8000000F` | 520 |
| `29 DE 6C C0` | 440 | 8 | `0x8000001C` | 9 (Steam only) |

Both magics stand for 32-bit little-endian data. The tag is the revision of Granny's structures that the data follows. A
file describes its own structures, so the reader needs no knowledge of any revision.

## Container

All offsets are from the start of the file unless stated otherwise.

| Offset | Type | Meaning |
|---|---|---|
| 0 | 16 bytes | Magic |
| 16 | u32 | Size of the header with its section records: 88 + 44 × sections |
| 20 | u32 | 0: the header is not compressed |
| 24 | 8 bytes | Not read |
| 32 | u32 | Revision of the file format: 6 |
| 36 | u32 | Size of the file |
| 40 | u32 | [Checksum](#checksum) |
| 44 | u32 | Offset of the section records, from 32: 56 |
| 48 | u32 | Number of sections |
| 52 | u32, u32 | Section and offset of the type definition of the root structure |
| 60 | u32, u32 | Section and offset of the root structure |
| 68 | u32 | Tag |
| 72 | 16 bytes | Not read |

A section record is 44 bytes:

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Compression: 0 none, 1 Oodle0, 2 Oodle1 |
| 4 | u32 | Offset of the section's data |
| 8 | u32 | Size of the data in the file |
| 12 | u32 | Size of the data once decompressed |
| 16 | u32 | Alignment of the data in memory: 4 or 32 |
| 20 | u32 | Offset of the 16-bit data in the decompressed section |
| 24 | u32 | Offset of the 8-bit data |
| 28 | u32 | Offset of the section's pointer fixup records |
| 32 | u32 | Number of pointer fixup records |
| 36 | u32 | Offset of the byte-swap records, for machines of the other endianness |
| 40 | u32 | Number of those records |

The two offsets at 20 and 24 split a section into data made of 32-bit values, of 16-bit values and of 8-bit values. Both
offsets are multiples of 4, in ascending order, and they matter only to the [compression](#compressed-sections). The
byte-swap records at 36 are 16 bytes each and say how to swap the bytes of mixed data. The reader does not need them.

After the header, the file holds three things for each section in turn, without padding: the section's pointer fixup
records, its byte-swap records and its data.

Each section has its own use:

| Section | Holds |
|---|---|
| 0 | The structures |
| 1 | Vertices of rigid meshes, each bound to one bone |
| 2 | Indices of those meshes |
| 3 | Vertices of skinned meshes |
| 4 | Indices of those meshes |
| 5 | Pixels of textures. The section is never compressed, but the textures in it [are](#compressed-textures) |
| 6 | What can be discarded after loading: the type definitions of the structures |
| 7 | What is not loaded |

Files with six sections do not have the last two, and keep the type definitions in section 0.

### Checksum

The checksum is the CRC-32 of zlib and PNG (polynomial `0xEDB88320`). It covers the file from the section records to the
end of the file, that is from offset 88.

### Pointers

A pointer is 4 bytes in a section. The reader ignores what those bytes hold in the file: a pointer fixup record gives
the target of the pointer.

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Offset of the pointer in the section the record belongs to |
| 4 | u32 | Section of the target |
| 8 | u32 | Offset of the target in that section |

A pointer without a fixup record is null.

## Structures

The type definition of a structure is an array of 32-byte field records, terminated by a
record of kind 0:

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Kind |
| 4 | pointer | Name, a null-terminated string |
| 8 | pointer | Type definition of the structure the field holds or points to, for the kinds that have one |
| 12 | u32 | Array length: how many values the field holds; 0 stands for 1 |
| 16 | 16 bytes | Not read |

The fields of a structure follow one another without padding.

| Kind | Name in the reader | Bytes | Holds |
|---|---|---|---|
| 1 | `Inline` | as described | A structure |
| 2 | `Reference` | 4 | Pointer to a structure |
| 3 | `ReferenceToArray` | 8 | u32 count, pointer to an array of structures |
| 4 | `ArrayOfReferences` | 8 | u32 count, pointer to an array of pointers to structures |
| 5 | `VariantReference` | 8 | Pointer to a type definition, pointer to a structure of that type |
| 7 | `ReferenceToVariantArray` | 12 | Pointer to a type definition, u32 count, pointer to an array of structures of that type |
| 8 | `String` | 4 | Pointer to a null-terminated string |
| 9 | `Transform` | 68 | u32 flags, position (3 × f32), orientation (quaternion x y z w), scale and shear (3 × 3 f32) |
| 10 | `Real32` | 4 | |
| 11, 12 | `Int8`, `UInt8` | 1 | |
| 13 | `BinormalInt8` | 1 | Signed normalised: a fraction of 127 |
| 14 | `NormalUInt8` | 1 | Unsigned normalised: a fraction of 255 |
| 15, 16 | `Int16`, `UInt16` | 2 | |
| 17 | `BinormalInt16` | 2 | Signed normalised: a fraction of 32,767 |
| 18 | `NormalUInt16` | 2 | Unsigned normalised: a fraction of 65,535 |
| 19, 20 | `Int32`, `UInt32` | 4 | |
| 21 | `Real16` | 2 | A half-precision float |
| 22 | `EmptyReference` | 4 | Pointer to data without a type definition |

The flags of a transform say which of its parts differ from the identity: 1 is the position, 2 the orientation, 4 the
scale and shear.

The header of a file names the place of the type definition of the root structure. Everything else is reached from the
root structure.

## Compressed sections

Both compression schemes code a section in the LZ77 way, as a sequence of **literals** (single bytes) and **matches**
(copies of bytes that came earlier in the section). The two schemes differ in how they entropy-code the numbers of that
sequence. In both, a number is decoded with an adaptive table of weights, which is updated as the stream goes.

A compressed section starts with 36 bytes: twelve for each of three **runs**. The runs are the bytes before the offset
of the 16-bit data, the bytes from there up to the offset of the 8-bit data, and the rest.

| Offset | Bits | Meaning |
|---|---|---|
| 0 | 0 to 8 | Every literal of the run is below this |
| 0 | 9 to 31 | Window: how far back the matches of the run go |
| 4 | 0 to 8 | How many different literals the run has |
| 4 | 9 to 31 | How many different high parts its distances have |
| 8 | 4 bytes | How many different length symbols follow a length symbol, for four groups of symbols |

One coded stream for all three runs follows. A run without bytes still has its twelve bytes. The tables are reset with
each run, but the state of the decoder carries over.

A run is read like this:

```
before = 0
until the run is full:
    symbol = next number of the length table for `before`
    if symbol is 0: the next number of the literals is one byte of the run
    otherwise:      the next numbers give a distance; copy as many bytes as the symbol says
                    from that far back
    before = symbol
```

A symbol from 1 to 60 is a match that is one byte longer than the number of the symbol. The symbols 61 to 64 are matches
of 128, 192, 256 and 512 bytes. A match may overlap the bytes that the match itself is writing. There are 65 length
tables, one for each symbol that can come before. The table that follows symbol `s` expects as many different symbols as
byte `3 − min(s / 16, 3)` of the four bytes at offset 8 says.

### Oodle0

The stream is 32-bit little-endian words whose bits are read from the least significant up.
Past its end it reads as zeros.

**The decoder** is a 31-bit arithmetic decoder. It keeps `low` = 0, `high` = 2³¹ − 1 and
`code` = the first 31 bits of the stream, the first being the most significant.

- To choose among weights that add up to `total` it computes
  `point = ((code − low + 1) × total − 1) / (high − low + 1)`.
- Once the choice is known to cover the weights from `start` to `start + weight`, with
  `width = high − low + 1`: `high = low + width × (start + weight) / total − 1` and
  `low = low + width × start / total`.
- Then it renormalises: while the most significant bits of `low` and `high` are equal, all
  three are shifted left by a bit, `high` taking a 1 and `code` the next bit of the stream.
  While `low` starts with bits 01 and `high` with 10, the second bit of all three is taken
  out, the rest shifted left the same way.
- A **plain** number below a limit is a choice among `limit` weights of 1.

**A table** is told how many different numbers it will see, `n`. It holds entries with a weight each. Entry 0 is the
escape, which stands for numbers that have no entry yet, and it starts with weight 3. A table gives its next number like
this:

1. If the weights add up to 16,384 or more they are [halved](#halving-an-oodle0-table).
2. The decoder chooses an entry by the weights, in the order of the entries. Its weight
   goes up by 1.
3. An entry other than the escape gives its number.
4. After the escape a new entry of weight 2 is added at the end, and its number follows as a
   plain number. When the table then has `n` entries besides the escape, the weight of the
   escape becomes 0.

The limit of the plain number and `n` depend on the table:

| Table | `n` | Limit of a plain number |
|---|---|---|
| Lengths, one for each symbol before | as the run's byte for the group says | 65 |
| Literals | different literals of the run | the run's limit for literals |
| Low part of a distance | min(window, 4) | the same |
| High part of a distance | different high parts of the run | (min(window, bytes of the run so far) >> 2) + 1 |

A distance is read low part first and is `low + 1 + 4 × high`.

#### Halving an Oodle0 table

1. The weight of the escape is halved, rounding down.
2. The other entries are gone through in order. An entry of weight 1 or less is removed: the last entry takes its place
   and is looked at next. Any other weight is halved.
3. The entry that now has the greatest weight, the first of them if several do, is swapped
   with the entry at index `p`.
4. If the escape has weight 0 and the table has fewer than `n` entries, the escape gets
   weight 2.

The index `p` comes from the 16 bins in which the original keeps its entries. Let `e` be the number of entries before
step 2, the escape included:

- If `e` is below 6, `p` is 1.
- Otherwise a bin size is chosen among the powers of two, from 1 up to the first power that is greater than `e`. A size
  gives `bins = min(⌈e / size⌉, 16)` bins, and a last bin of `max(e − size × (bins − 1), size)` entries. The size with
  the smallest last bin wins, and of two sizes that tie, the smaller one. Let `u` be the number of entries after step 2,
  the escape not counted. `p` is `u` rounded down to a multiple of the winning size, but no more than `15 × size` and no
  less than 1.

### Oodle1

The stream is bytes. Past its end it reads as zeros.

**The decoder** is a range decoder. From the first byte `b` it takes `code = b >> 1`,
`spare = b & 1` and `range = 0x80`. Before each choice, while `range` is `0x800000` or less,
it takes a byte `b`: `code = code << 8 | spare << 7 | b >> 1`, `spare = b & 1` and
`range = range << 8`.

- To choose among shares that add up to `total`: `step = range / total` and
  `point = min(code / step, total − 1)`.
- Once the choice is known to cover the shares from `start` to `start + share`:
  `code = code − step × start`, and `range = step × share` if `start + share` is below
  `total`, otherwise `range = range − step × start`.
- A plain number below a limit is a choice among `limit` shares of 1.

**A table** is told the largest number it can see, `L`, and how many different numbers it will see, `n`. Its entries
have weights, but the decoder chooses by **shares** of `0x4000`, which are recomputed from the weights only now and
then. An entry that was added since the shares were last computed is **late** and has no share yet. Entry 0 is the
escape. It starts with weight 4 and the whole of `0x4000`.

A table starts with `total = 4`, `step = 4`, `settle at = 8`,
`halve at = 32 × L` kept between 256 and 15,160, and
`step limit = min(2 × L, halve at / 2 − 32)` if `L` is above 64, otherwise 128. The next
number of a table is read like this:

1. If `total` has reached `settle at`: first, if `settle at` has reached `halve at`, the
   weights are halved. Then the shares are recomputed.
2. The decoder chooses an entry by the shares. Its weight and `total` go up by 1.
3. An entry other than the escape gives its number.
4. After the escape, if the table has late entries, a plain number below 2 follows. If it
   is 1, a plain number below the count of late entries chooses one of them in the order
   they were added. Its weight and `total` go up by 2 and it gives its number.
5. Otherwise a plain number follows. It gets a late entry of weight 2 at the end, and `total` goes up by 2. When the
   table then has `n` entries besides the escape, the weight of the escape is taken off `total` and becomes 0.

Computing the shares: with `unit = 0x4000 × 8 / total`, entry `i` starts where the entry before it ends and has
`weight × unit / 8` of the scale. The last entry runs to `0x4000`. Then, if `2 × step` is above `step limit`,
`settle at = total + step limit`. Otherwise `step` doubles and `settle at = total + step`. No entry is late afterwards.

Halving: the weight of the escape is halved, rounding down. The other entries are gone through in order. An entry of
weight 1 or less is removed: the last entry takes its place and is looked at next. Any other weight is halved. The entry
that now has the greatest weight, the first of them if several do, is swapped with the last entry. If the escape has
weight 0 and the table has fewer than `n` entries, the escape gets weight 1. `total` is then the sum of the weights
again.

| Table | `L` | `n` | Limit of a plain number |
|---|---|---|---|
| Lengths, one for each symbol before | 64 | as the run's byte for the group says | 65 |
| Literals, one for each offset in the section modulo 4 | limit for literals − 1 | different literals of the run | the run's limit for literals |
| Low part of a distance | `c − 1` | `c` = min(window + 1, 4) | `c` |
| High part of a distance | window >> 10 | (the run's count of high parts >> 10) + 1 | (min(window, bytes of the run so far) >> 10) + 1 |
| Middle part, one for each high part | `m − 1` | `m` = min((window >> 2) + 1, 256) | min((min(window, bytes of the run so far) >> 2) + 1, 256) |

A distance is read low part, high part, middle part, and is
`low + 1 + 4 × middle + 1024 × high`.

## What a file holds

The root structure of a file lists what the file has. `Gr2Scene` reads the following fields of it and leaves the rest:

| Field | Holds | Fields read |
|---|---|---|
| `ArtToolInfo` | The art tool the model was made in, and its coordinate system | `FromArtToolName`, `UnitsPerMeter`, `Origin`, `RightVector`, `UpVector`, `BackVector` |
| `Textures` | Textures | `FromFileName`, `Width`, `Height`, `Encoding`, `SubFormat`, `Layout` (`BytesPerPixel`, `ShiftForComponent`, `BitsForComponent`), `Images` → `MIPLevels` → `Pixels` |
| `Materials` | A texture, or other materials by their usage | `Name`, `Texture`, `Maps` (`Usage`, `Map`) |
| `Skeletons` | Bones | `Name`, `Bones` (`Name`, `ParentIndex`, `Transform`, `InverseWorldTransform`) |
| `Meshes` | Vertices and triangles | `Name`, `PrimaryVertexData` → `Vertices`, `PrimaryTopology` (`Indices` or `Indices16`, `Groups`), `MaterialBindings`, `BoneBindings` (`BoneName`, `OBBMin`, `OBBMax`) |
| `Models` | A skeleton and the meshes bound to it | `Name`, `Skeleton`, `InitialPlacement`, `MeshBindings` |
| `TrackGroups` | The animation curves of one model | `Name`, `TransformTracks` (`Name`, `PositionCurve`, `OrientationCurve`, `ScaleShearCurve`), `InitialPlacement`, `AccumulationFlags`, `LoopTranslation` |
| `Animations` | Track groups played together | `Name`, `Duration`, `TimeStep`, `TrackGroups` |

### Meshes

The vertices of a mesh are an array, and the file describes the layout of a vertex. The game's files use three layouts.
All values in them are 32-bit floats, except the weights:

| Layout | Bytes | Meshes (Collector's Edition) |
|---|---|---|
| `Position` 3, `Normal` 3, `TextureCoordinates0` 2 | 32 | 9,759 |
| `Position` 3, `BoneWeights` 4, `BoneIndices` 4, `Normal` 3, `TextureCoordinates0` 2 | 40 | 801 |
| The same with 6 weights and 6 indices | 44 | 1 |

Two more meshes have no vertices at all.

- Vertices are in model space, which is where the `InverseWorldTransform` of the bones expects them. `ArtToolInfo` gives
  the units and axes that the art tool had. The game does not read them, and every file has Z up whatever `ArtToolInfo`
  says there ([model-drawing.md](../systems/model-drawing.md#the-pose)).
- A weight is a byte out of 255, and the weights of a vertex add up to 255. A bone index is an index into the
  `BoneBindings` of the mesh. The bone bindings name bones of the skeleton and give each a bounding box in the bone's
  space.
- A mesh without weights has one bone binding and is rigidly bound to the bone of that binding.
- Three meshes out of four have 32-bit indices and the rest 16-bit indices, three to a triangle. A group is a run of
  triangles with one material, which it names by its index in the `MaterialBindings` of the mesh. 1,437 meshes have no
  material bindings, though their groups name material 0, and 125 meshes have a binding without a material.
- No mesh has morph targets.
- Not all numbers in the meshes are sound. About twenty meshes have one vertex or a few whose texture coordinates are
  NaN or absurdly large, such as −10³⁰, on triangles that face straight down. The same values come out of files
  compressed either way, so they are in the files themselves. One test model has NaN normals. 498 meshes have
  zero-length normals. All other normals are of unit length, and every position is finite and within 3,000 units.

### Skeletons

A bone has the index of its parent, −1 for none, and a parent always comes before its children. A skeleton can have
several root bones. `Transform` is the local transform of the bone, relative to its parent. `InverseWorldTransform` is
the inverse bind matrix: a 4×4 matrix of 16 floats that takes a point of the model in bind pose into the space of the
bone, with the translation in the thirteenth to fifteenth floats.

The largest skeleton has 282 bones. The bones that carry the
[leaves](tables/model-table.md#leaves) of the trees are named `LeafBase…` and `BLeafBase…`.

### Materials and textures

A material either has a texture or names other materials by usage: `Diffuse Color` 6,969 times, `Opacity` 1,926 times,
and a few others. The files that were made with Maya use the names of Maya instead.

A texture says how it is stored:

| `Encoding` | `SubFormat` | Bytes per pixel | Textures (Collector's Edition) | |
|---|---|---|---|---|
| 1 | 0 | 4 | 1,727 | No pixels in the file, only the name of the image file it was made from |
| 1 | 0 | 2 or 4 | 8 | Uncompressed pixels, row after row |
| 3 | 0, 4 or 6 | 3 | 3,439 | [Compressed](#compressed-textures) |
| 3 | 0, 1 or 5 | 4 | 1,747 | [Compressed](#compressed-textures), with alpha |

A texture with pixels has one image of one mip level in these files. `Gr2Scene::Texture::rgba()` gives its pixels as
8-bit RGBA, top row first.

**Uncompressed pixels.** A mip level has a `Stride`, which is the number of bytes from one row to the next. `Layout` is
the pixel format: a pixel is a little-endian integer of `BytesPerPixel` bytes, and component `i` of red, green, blue and
alpha is the `BitsForComponent[i]` bits from bit `ShiftForComponent[i]` upwards. The eight uncompressed textures belong
to one model:

- five are 16-bit, with red in the 5 least significant bits, green in the next 6 and blue in the 5 most significant;
- three are 32-bit, with red in the least significant byte.

Granny converts pixels to the pixel format that its caller asks for (granny `500032c0`). It shifts each component so
that the most significant bit of the component lands where the most significant bit of that component belongs in the new
format. It drops the bits that do not fit, and leaves at 0 the bits that it has nothing for, which can be a whole
component. So an uncompressed texture without alpha gets an alpha of 0. A compressed texture without alpha gets whatever
was in the memory of a plane that Granny does not fill
([model-drawing.md](../systems/model-drawing.md#textures-drawn-by-an-alpha-they-do-not-have)).

The reader of this project does otherwise: it widens a component of fewer than 8 bits to the nearest value from 0 to
255, and gives an alpha of 255 where a texture has none.

**Compressed.** Encoding 3 is Granny's own wavelet compression, named after Bink. The 5,186 textures of this encoding
take up 307 MiB of section 5, which is close to half of all the data in the files, and decompress to 283 million pixels.

### How the game uses the textures

This is what the executable of the Collector's Edition does:

- When the game loads the file of a model, it goes through the `Textures` of the file (1.5C `0046e440`). It names each
  texture by its `FromFileName` without the folders. For a texture whose `Width` and `Height` are not 0, it makes a
  Direct3D texture of one mip level and has Granny copy the first mip level of the first image into it with
  `GrannyCopyTextureImage` (1.5C `0046e520`).
- When the game sets up a mesh, it asks Granny for the diffuse texture of each material
  (`GrannyGetMaterialTextureByType` with type 2, which Granny finds by the usage `Diffuse Color`, or `color` in the
  files made with Maya). It then looks for the name of that texture among the textures of the file. If the name is not
  there, or the first texture of that name has no pixels, the game loads the image file `CacheTex/<name>` with D3DX,
  once for all models that name it (1.5C `0046f420`, `0040c6b0`). It asks for no other usage here, `Opacity` included.
  `Gr2Scene::diffuse_texture` finds the texture the way Granny does. The steps are in
  [model-drawing.md](../systems/model-drawing.md#the-texture-of-a-group).
- So the 1,727 textures without pixels stand for image files in `cachetex/`. They have 432 different names, and 15 of
  those names have no image file there.
- The name of a texture also decides the pixel format of the Direct3D texture and how the texture is drawn:
  alpha-blended, alpha-tested, double-sided, unlit or scrolling (1.5C `0046e6a0`). See
  [texture-rules.md](tables/texture-rules.md). A texture keeps its alpha only when its name makes it alpha-tested or
  alpha-blended.

### Animations

Every file but three has exactly one animation, and that includes the model files. An animation has a duration, up to
13.3 seconds, and a time step, which is 1/30 second in nine files out of ten. It names track groups, one for each model
that it animates. A track group has a transform track for each bone that it animates, and the track is named after the
bone. A track has three curves.

In the files of the two older tags a curve is three fields:

| Field | Holds |
|---|---|
| `Degree` | 0 to 3 |
| `Knots` | Times in seconds, ascending |
| `Controls` | The control points: for each knot 3 numbers of a position, 4 of an orientation or 9 of scale and shear |

A curve of one knot is a constant. A curve without knots stands for no translation, no rotation or a scale of 1.
[model-drawing.md](../systems/model-drawing.md#evaluating-a-track) describes how Granny evaluates the other curves at a
given time, and `odl::model::sample` does the same.

One of the `AccumulationFlags` of a track group, the flag of value 2, says that the tracks are sorted by name. Granny
then searches for a track by its name in that way. 6,369 track groups have the flag and 1,354 do not; every group that
has it is in order. 202 tracks share their name with another track of their group.

| Curve | Without knots | One knot | Degree 0 | Degree 1 | Degree 2 | Degree 3 |
|---|---|---|---|---|---|---|
| Position | 7,368 | 252,177 | 42 | 36 | 24,633 | 1,532 |
| Orientation | 45,080 | 92,723 | | 315 | 141,580 | 6,090 |
| Scale and shear | 232,313 | 48,677 | | 4,798 | | |

#### The curves of the newest tag

The nine sky domes of Steam, which have the newest tag, store a curve in another way. A curve there has one field,
`CurveData`. It is a reference to a structure in whichever of Granny's forms of curve the exporter chose; the library of
Steam has 19 forms (granny-steam `5006f3a0`). Every form starts with a header of two bytes, `Format` and `Degree`. The
game's files use two forms:

| `Format` | Granny's name | Further fields | Holds |
|---|---|---|---|
| 2 | `DaIdentity` | `Dimension`, i16 | Nothing: a curve without knots |
| 9 | `D4nK8uC7u` | `ScaleOffsetTableEntries`, u16; `OneOverKnotScale`, f32; `KnotsControls`, bytes | Quaternions, each knot in one byte and each quaternion in three |

`KnotsControls` holds four bytes for each knot. All the knots come first, one byte each, and then all the quaternions,
three bytes each (granny-steam `50004280` hands them out).

- A knot is its byte divided by `OneOverKnotScale`, in seconds.
- A quaternion stores three of its four components, in the low 7 bits of its three bytes. The top bits of the second and
  the third byte give the number of the component that was left out, with the bit of the second byte worth 2. The three
  stored components are the ones that follow the omitted one, in order, wrapping from the fourth to the first.
- A stored component is its 7 bits times a scale plus an offset. Each of the four hex digits of
  `ScaleOffsetTableEntries` chooses one of 16 pairs of scale and offset, and the lowest digit is for the first
  component. With s = √2, the first eight pairs are

  | Digit | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
  |---|---|---|---|---|---|---|---|---|
  | Scale × 127 | s | s/2 | s/4 | s/4 | s/4 | s/8 | s/8 | s/8 |
  | Offset | −s/2 | −s/4 | −3s/8 | −s/8 | s/8 | −s/8 | −s/16 | 0 |

  and the other eight are those negated.
- The omitted component is the square root of 1 minus the squares of the other three, and it is negative when the top
  bit of the first byte is set. Where rounding pushes the sum of the squares past 1, Granny takes the root of a negative
  number; `Gr2Scene` takes the root of 0 there.

Each dome has one bone and one track. The position and the scale of the track are of the first form. The orientation is
of the second form, of degree 2, and its three quaternions are the identity. Its first two knots are equal.

### Art tools the files were made with

| Art tool | Units to the metre | Up | Files (Collector's Edition) |
|---|---|---|---|
| 3D Studio MAX | 39.37 | +Z | 4,070 |
| `grn2gr2`, by its name a converter from the older `.grn` format | 39.37 | −Z | 516 |
| Maya | 100 | +Z, in two files +Y | 349 |
| None named | | | 30 |

Other figures of the Collector's Edition:

- 2,405 files have meshes.
- There are 3,252 models, and 10,563 meshes with 1,266,408 vertices and 1,365,837 triangles.
- There are 70,805 bones and 285,788 transform tracks.
- 72 files hold several models, one of them 81.
- The largest mesh has 5,047 vertices.

## Compressed textures

Encoding 3 decomposes each plane of an image with a wavelet, four levels deep. It codes the coefficients with the
decoder and the tables of one of the two [section compressions](#compressed-sections). Granny's routine that
decompresses such a texture is `GrannyBinkDecompressTexture` (granny `5000a320`). Three flags of `SubFormat` say how an
image is compressed:

| Bit, by its value | When set | When clear |
|---|---|---|
| 1, alpha | A fourth plane holds alpha | Three planes |
| 2, plain colours | The planes are red, green and blue, four times as large | The planes are a mean of the colours and two differences |
| 4, coder | The decoder and tables of [Oodle1](#oodle1) | Those of [Oodle0](#oodle0) |

Before Granny decompresses a texture, it sets the alpha flag itself if the `Layout` has bits for alpha (granny
`50034d50`).

| `SubFormat` | Decoder | Planes | Textures (Collector's Edition) |
|---|---|---|---|
| 0 | Oodle0 | Mean and differences; alpha too in the 95 whose layout has it | 1,126 |
| 1 | Oodle0 | Mean, differences and alpha | 369 |
| 4 | Oodle1 | Mean and differences | 2,405 |
| 5 | Oodle1 | Mean, differences and alpha | 1,283 |
| 6 | Oodle1 | Red, green and blue | 3 |

The dimensions of these textures are powers of two from 8 to 1,024. The `Stride` of a
compressed mip level is 0.

### Small images

An image of 256 pixels or fewer is not compressed. Its bytes are the colours, row after row: red, green, blue and, with
the alpha flag, alpha. Two textures of 8 by 8 pixels are stored in this way.

### The stream

For any other image, both dimensions are rounded up to a multiple of 16. The result is the size of the planes, `w` by
`h`. The textures of the game need no rounding.

| Offset | Size | |
|---|---|---|
| 0 | 4 | The bytes of memory Granny's decoder asks for. Not needed |
| 4 | | The planes, one after the other |

A plane:

| Offset | Size | |
|---|---|---|
| 0 | 4 | `c`, the bytes of the code stream |
| 4 | 4 | `b`, the bytes of the bit stream |
| 8 | `c` | The code stream: what the decoder of Oodle0 or Oodle1 reads, started anew for each plane |
| 8 + `c` | `b` | The bit stream: 32-bit little-endian words whose bits are read from the least significant up |

Below, a **`k`-bit number** comes from the bit stream, least significant bit first, and a **plain number** comes from
the decoder. A **table up to `m`** is a table of the plane's decoder for the numbers 0 to `m`. For Oodle0 it is a table
that will see `m + 1` different numbers. For Oodle1 it is a table with `L = m` and `n = m + 1`. The number after the
escape of such a table is a plain number below `m + 1`, unless stated otherwise. A **sign** is one bit, 1 for negative,
and it follows only a number that is not 0. `bits(x)` is the number of bits needed to write `x`, and 0 for 0.

A plane is `w × h` signed 16-bit samples. The stream gives a plane as 13 **bands** and a flag for each row:

1. The averages, `w/16` by `h/16`.
2. For each level `l` from 4 down to 1, three bands of differences of `w >> l` by `h >> l`:
   the differences along the rows, those along the columns, and those of both.
3. The row flags.

**The averages.** One bit says whether all averages are the same. If they are, a 16-bit number is that average.
Otherwise the stream gives `m`, a 16-bit number, and then the first average, a 16-bit number. A table up to `m` gives
every other average, row after row, as a magnitude with a sign. This signed value is added to a prediction, which is:

- in the first row, the average before it;
- in the first column, the average above it;
- elsewhere, half the sum of the average above and the average before, rounded towards zero.

**A band of differences.** A 16-bit number is the scale `q` of the band: every value that is read for the band is
multiplied by it. One bit says whether all differences are the same. If they are, a 16-bit number, times `q` and
truncated to 16 bits, is that difference. Otherwise:

1. The stream gives `m`, a 16-bit number. There are `min(15, bits(m × q)) + 1` tables up to `m` for the differences, a
   table up to 63 for the runs of values and a table up to 255 for the runs of zeros. After the escape of one of the
   last two tables, the number comes from the bit stream: 6 bits for the runs of values and 8 bits for the runs of
   zeros.
2. The first difference is a plain number below `m + 1` with a sign.
3. The rest follows row after row, in turns. A turn reads a number from the table of the runs of values, then a number
   from the table of the runs of zeros. That many differences follow, each a magnitude from one of the tables with a
   sign, and after them come that many zeros. A run goes on into the next row. The band ends with its last row, even if
   some of a run is left.

| Table | Number | Stands for |
|---|---|---|
| Runs of values | 0 to 59 | As many differences |
| | 60, 61, 62, 63 | 128, 256, 512, 1,024 differences |
| Runs of zeros | 0 | No zeros |
| | 1 to 251 | The number + 2 zeros |
| | 252, 253, 254, 255 | 514, 1,026, 2,050, 3,074 zeros |

The table of a difference is number `min(15, bits(s >> 2))`, where `s` is the sum of the magnitudes of four differences
of the band that are already known, after their scaling: the difference before it, and the three above it to the left,
straight above and to the right. At the edges of a band, some of these do not exist:

- The first difference of a row has none before it and none above to the left: the one straight above stands for both.
- The last difference of a row has none above to the right: the one before it counts twice instead.
- The first row has none above it. The row itself stands in, two places back: for the difference in column `x`, the one
  "above to the right" is column `x − 1`, the one "above" is column `x − 2` and the one "above to the left" is column
  `x − 3`. Column 0 stands in for columns before it.

**The row flags.** A plain number below `h + 1` is `z`, the number of rows without detail. Then, for each of the `h`
rows, the decoder chooses between two weights that add up to `h`: first `z` for a row without detail, then `h − z` for a
row with detail.

### Putting a plane together

Level 4 is put together first. A level takes its averages and its three bands, all of the same size, and gives averages
that are twice as wide and twice as high for the level below. The last level gives the plane. A level is merged in two
steps:

1. Each row of the averages is merged with the same row of the differences along the rows. Each row of the differences
   along the columns is merged with the same row of the differences of both.
2. Each column of the first result of step 1 is merged with the same column of the second result.

In the last level, each merge of step 1 has a row flag: flag `2k` is for row `k` of the averages and flag `2k + 1` for
row `k` of the differences along the columns. In a row without detail, the values that the row is merged with are
treated as all zero.

Merging `n` averages `L` and `n` differences `H` gives `2n` samples. A row of 12 samples or more, and a column of 10 or
more, is merged with the filters of the 9/7 wavelet of Cohen, Daubechies and Feauveau, in 65,536ths:

```
even[k] = 51674 × L[k] − 2667 × (L[k−1] + L[k+1])
        + 24733 × (H[k−1] + H[k]) − 1563 × (H[k−2] + H[k+1])
odd[k]  = 27400 × (L[k] + L[k+1]) − 4230 × (L[k−1] + L[k+2])
        − 55882 × H[k] + 7250 × (H[k−1] + H[k+1]) − 2479 × (H[k−2] + H[k+2])
```

Past the ends, both `L` and `H` are mirrored: `L[−1] = L[1]`, `L[n + i] = L[n − 1 − i]`, `H[−1 − i] = H[i]` and
`H[n + i] = H[n − 2 − i]`. The sums are 32-bit and wrap. A sample is `(sum + 32767) >> 16`, an arithmetic shift,
truncated to 16 bits. A merge with these filters expects averages that are √2 times the samples that they stand for.
Where every merge is done with the filters, an average of level 4 is 16 times the mean of its 256 samples.

A shorter row or column is merged without the filters: `even[k] = half(2 × L[k] + H[k])` and
`odd[k] = half(2 × L[k] − H[k])`. Here `half(x)` is `(x + 1) / 2` for an `x` of 0 or more and `(x − 2) / 2` for an `x`
below 0, both rounded towards zero.

### Colours

The planes are cropped to the size of the image and each sample becomes a byte, clamped to
the range 0 to 255:

- Without the plain-colours flag: `green = p0 − (p1 + p2) / 4`, the division rounded towards
  zero, `red = p1 + green`, `blue = p2 + green`, and alpha is `p3`.
- With the plain-colours flag, every plane is shifted right by 2 bits, and the planes are red, green, blue and alpha.

## How the reader was checked

- Every file of both versions decompresses to the size that its header gives, its checksum matches, every pointer leads
  into a section and every structure that is reached from the root structure can be read. `dltool gr2check <folder>`
  repeats this check.
- Sections of every compression give data that makes sense as a whole: every index of the 10,563 meshes names a vertex
  of its mesh, every position is finite and within 3,000 units, the weights of every vertex add up to 255, the knots of
  all 857,364 curves ascend and each curve has as many control points as its knots ask for.
- 56 sections of 256 bytes or more are found in two files that compress them differently, and they decompress to the
  same bytes: 54 as Oodle0 and Oodle1, 2 as Oodle0 and uncompressed.
- The tests compress data with compressors of their own and decompress it again, and they feed the reader corrupt files.
  The compressors share the tables of the reader, so these tests do not show that the tables are right. The files of the
  game do.
- The decompressed bytes of sections have **not** been compared with the bytes that `granny2.dll` gives.
- 37 compressed textures were decompressed by Granny's own routine, run in Ghidra's emulator from the `granny2.dll` of
  the Collector's Edition (`DecodeTexture` in [the guide](../reverse-engineering.md#running-scripts-from-the-command-line)),
  and the reader gives the same bytes for every one. The 37 cover each `SubFormat` that the game has, with and without
  alpha, dimensions from 16 to 1,024, and the image of 8 by 8 that is not compressed. The tests of the game's data check
  eight of them by a checksum of their pixels.
- The planes of every compressed texture of both versions end exactly where the bytes of the texture end.
- The routine of Steam's `granny2.dll` that unpacks a curve of the newest tag (granny-steam `50004280`) was run in
  Ghidra's emulator on 24 curves that were made up for it, and on the curves of the domes. `Gr2Scene` gives the same
  knots and quaternions to within 0.0000001.
- Granny's own routine for a curve (granny `50038720`) was run in Ghidra's emulator on 279 curves that were made up for
  it (`EmulateCalls` in [the guide](../reverse-engineering.md#running-scripts-from-the-command-line)): positions, orientations
  and scales of every degree, with 2 to 12 knots. Each curve was evaluated 40 times: with each end held or wrapping, at
  its ends, at knots and between them. `odl::model::sample` gives the same numbers to within 0.000002. In 120 of the
  11,160 cases the emulator gives the negated quaternion, which is the same rotation. The difference comes from the
  emulator taking −0 for less than 0 where Granny compares two quaternions.
- The tests compress images with a compressor of their own, which decomposes an image with the wavelet in floating
  point. They get the images back to within 3 of each colour, or within 1 where the planes are red, green and blue. They
  cover what the textures of the game do not: dimensions that are not powers of two, and every combination of the flags
  of `SubFormat`.

## Tools

- `dltool gr2 <file.gr2> [bones|tracks]` lists the textures, materials, skeletons, meshes,
  models and animations of a file, with every bone or every track if asked.
- `dltool gr2tree <file.gr2> [depth] [elements]` prints every structure of a file with the
  names of its fields.
- `dltool gr2texture <file.gr2> <texture> <out.tga>` decodes one texture of a file into an
  image file.
- `dltool gr2check <folder>` reads every Granny file under a folder, decodes its textures
  and names the files it cannot read.

## Sources

The container and the structures are described by the files themselves and by open readers. Others worked out the two
compression schemes. The decoders here were written for this project from the following implementations, without copying
their code:

- [blendergranny](https://github.com/Rasetsuu/blendergranny) (MIT): Oodle0 and Oodle1.
- [nwn2mdk](https://github.com/Arbos/nwn2mdk), `gr2_decompress.cpp` (Boost Software
  License 1.0), derived from a branch of xoreos-tools: Oodle1.
- [opengr2](https://github.com/arves100/opengr2) and its notes on the file format: the
  container.

Their notices are in [THIRD_PARTY_NOTICES.md](../../THIRD_PARTY_NOTICES.md).

The compression of textures was worked out for this project from the `granny2.dll` that comes with the Collector's
Edition, version 2.4.0.11, which was read in the way that [the guide](../reverse-engineering.md) describes for the
executables of the game. Addresses marked `granny` are addresses in that file. No open description of the compression
was used. The one open decoder that was found says of itself that Granny's own source was consulted for it, so it was
left unread.

## Open points

- Why 15 names of textures without pixels have no image file in `cachetex/`.
- What the bitmaps of `grn_texture/` replace.
- Whether the reader agrees with Granny on the kinds of compressed texture that the game does not have. These were never
  compared: the plain-colours flag together with alpha or with the tables of Oodle0, and dimensions that are not powers
  of two. Among the latter are columns of 10 samples, which are the only ones to be merged with the filters where a row
  of the same length is not. Encoding 2, which is S3TC, is not read; no file uses it.
- Whether the newer `granny2.dll` of Steam decompresses a texture to the same pixels as the older one. The ten files
  that only Steam has were not compared with either library.
- What the 17 forms of curve of the newest tag hold that no file of the game uses. `Gr2Scene` refuses a file that has
  one.
- Whether the newer `granny2.dll` of Steam evaluates a curve in the same way, and what it gives at a time between two
  equal knots.
- What `LoopTranslation` of a track group and the first bit of its `AccumulationFlags` do. They have to do with moving a
  model along with its animation.
- How the game brings files with different units into one space. The game leaves the axes as they are and draws every
  model of a file ([model-drawing.md](../systems/model-drawing.md)).
- What else goes into the `InverseWorldTransform` of a root bone. It is not always the identity, even where the bone's
  own transform is.
- What is in the fields that `Gr2Scene` does not read: `ExtendedData`, the light and camera of a bone, the vector tracks
  of the newest tag, the text tracks and the `_GrannyFileStringTable` of the oldest tag.
- Whether the decompressed bytes of sections are the same as those that `granny2.dll` gives.
