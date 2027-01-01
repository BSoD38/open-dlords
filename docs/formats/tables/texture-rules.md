# Texture rules

The game does not keep how a model's texture is drawn in the model's file. It reads it from
the name of the texture's file: a tag at the start of the name says whether the texture is
alpha-blended, alpha-tested, double-sided, lit, or scrolling, and a list of names inside the
executable covers textures that were not named that way.

One routine does the reading. The game runs it for every
[texture of a Granny file](../gr2.md#how-the-game-uses-the-textures) that comes with its pixels
and for every image file it loads from `CacheTex/`, with the file name without its folders.

| | Collector's Edition (1.5C) | Steam Edition |
|---|---|---|
| Reads the traits from a name | `0046e6a0` | `00484450` |
| Names it lists | 82 | 82 |

The two routines do the same, almost instruction for instruction, and list the same names:
the import gives the same rules for both releases.

## What the routine gives

A flags word, the index of a pixel format and two scroll amounts.

| Bit | In `TextureTraits` | Meaning |
|---|---|---|
| 0x01 | `AlphaTested` | Alpha-tested: pixels of little alpha are discarded |
| 0x02 | `DoubleSided` | Double-sided: no back-face culling |
| 0x04 | | Not from the name: the texture's record is one a model made for itself and gives back when it is freed (1.5C `0046efc0`) |
| 0x08 | `AlphaBlended` | Alpha-blended |
| 0x10 | `Foliage` | No effect found |
| 0x20 | `Sorted` | No effect found |
| 0x40 | `Unlit` | Drawn at its own brightness |

A texture is alpha-tested or alpha-blended, never both: when the name asks for both, it is
alpha-blended.

The pixel format is 0 for an alpha-tested or an alpha-blended texture and 2 for every other.
The game makes its model textures in three formats, which it picks from what the display
offers (1.5C `004727e0`): 0 has an alpha of four or eight bits, 1 one bit of alpha, 2 none.
The routine never gives 1. Granny converts the pixels to the format when the texture is
made, so the alpha of a texture that is neither alpha-tested nor alpha-blended is dropped.

## Tags

A tag is the start of the name; letter case does not count.

| Tag | Traits |
|---|---|
| `ALPH` | Alpha-blended |
| `ALPD` | Alpha-blended, double-sided |
| `SORT` | Alpha-blended, sorted |
| `SORD` | Alpha-blended, sorted, double-sided |
| `GLOW` | Alpha-blended, unlit |
| `GSRT` | Alpha-blended, sorted, unlit |
| `MASK` | Alpha-tested |
| `MASD` | Alpha-tested, double-sided |
| `LITE` | Unlit |
| `SCR` | Scrolling, see below |

A name with one of the first eight tags is not looked up in the list of names. One that
starts with `LITE` or `SCR` is.

### Scrolling names

`SCR`, then five characters:

| Character | Meaning |
|---|---|
| 4th | `A`: alpha-blended. `G`: alpha-blended and unlit. Anything else: neither |
| 5th | `N` negates the first amount. Anything else leaves it |
| 6th | The first amount, along U |
| 7th | `N` negates the second amount |
| 8th | The second amount, along V |

`SCRGP0N5` scrolls an alpha-blended, unlit texture backwards along V. The game's textures
have `P` where they do not have `N`, a digit for each amount and `A`, `G` or `L` as the
fourth character.

The routine does not check any of it. An amount is the character's code less that of `0`,
whatever the character is, and a name that ends before its eighth character is read on
into the zeros that follow it, which gives amounts of -48 or 48. `TextureRules` does the
same.

## Listed names

When no tag settles the surface, the routine cuts the name at its last dot and compares it
with 82 names, whole and without regard to letter case. A name that is found gets what the
list gives it:

| Names | Traits |
|---|---|
| 32 | Alpha-tested |
| 27 | Alpha-tested, double-sided |
| 13 | Double-sided |
| 6 | Alpha-blended |
| 4 | Alpha-tested, foliage |

They are the hair, teeth, capes and helmets of characters, the leaves and branches of
plants, cobwebs, chains, banners and the like. The four with the foliage flag are branches
and canopies of trees.

## What the game does with the traits

Read in the Collector's Edition only. The whole of how a model is drawn, with the pose, the
world transform and the render states, is in
[model-drawing.md](../../systems/model-drawing.md).

A model is drawn one triangle group after the other, each with the texture of its material
(`00470ef0`).

- **Alpha-tested.** The group is drawn with the alpha test: a pixel passes when its alpha is
  40 or more of 255. It is not alpha-blended, unless the whole object is fading.
- **Alpha-blended.** The group is not drawn with the others. It goes into a list sorted by
  distance (`00466ae0`), and once the rest is drawn the list is drawn back to front
  (`00466600`), without depth writes. For each entry the triangles of the group are sorted
  by depth (`00467240`), front to back. Source alpha and one minus source alpha are the
  blend factors, also for the unlit textures, and pixels with an alpha of 0 are discarded.
- **Double-sided.** The group is drawn without back-face culling. The later pass of the
  alpha-blended groups sets the cull mode itself and does not look at the trait; no texture
  of the game is both alpha-blended and double-sided.
- **Unlit.** Lighting and the shaders that light a model are turned off for the group, in
  both passes.
- **Sorted.** A mesh with such a texture gets a flag when it is loaded (`0046f110`). No
  routine that reads the flag has been found; every alpha-blended group has its triangles
  sorted anyway.
- **Foliage.** The drawing routine keeps track of the flag from group to group and does
  nothing with it.
- **Shadows.** The groups whose texture is alpha-tested, alpha-blended, double-sided or
  unlit are left out of the geometry a model casts its shadow with (`0046b0f0`).
- **Fading.** An object that is fading is drawn alpha-blended whatever its textures are. Its
  transparency is the alpha of a texture that is neither alpha-tested nor alpha-blended, and
  is multiplied into the alpha of the others.

### Scrolling

A texture with a scroll amount scrolls over a mesh without bones. When the first group with
such a texture is drawn, the game adds to the texture coordinates of every vertex of the
mesh (in `00470ef0`), and flags the mesh so that it happens once a frame; `00511580` clears
the flags again at the start of the next:

```
step = amount × 0.2 × seconds since the last frame, less its integer part
```

A step below 0 gets 1 added. When the coordinate of the mesh's first vertex is above 2, the
step gets 1 taken off, which keeps the coordinates small. An amount of 5 scrolls the texture
by its own size every second. The seconds are the mean of the last seven frames, 0.1 at
most.

The vertices are changed in place, all of them and by the amounts of that one texture, so
every object drawn with the model scrolls together. A mesh with bones does not scroll.

## The textures of the game

Counted over the names of the textures in every Granny file:

| | Collector's Edition | Steam Edition |
|---|---|---|
| Names | 3,041 | 3,050 |
| Without a tag and not listed | 2,215 | 2,224 |
| `MASK` | 430 | 430 |
| `GLOW` | 103 | 103 |
| `GSRT` | 93 | 93 |
| `SORT` | 76 | 76 |
| `ALPH` | 41 | 41 |
| `SCR` | 15 | 15 |
| `LITE` | 2 | 2 |
| Listed | 66 | 66 |

No texture has `ALPD`, `SORD` or `MASD`. 65 of the 82 listed names are names of textures;
the four with the foliage flag are not among them.

Of the textures that come with their pixels in the Collector's Edition, 1,620 have alpha and
keep it, 130 have alpha that the game drops, and 29 are alpha-tested or alpha-blended
without having any. What the game draws of those 29 is not defined: see
[model-drawing.md](../../systems/model-drawing.md#textures-drawn-by-an-alpha-they-do-not-have).

## Getting the rules

The running engine never opens the executable. The tags and the reading of a scrolling name
are part of the engine; the listed names are data of the game, and the import step that
writes the [item table](item-table.md#getting-the-table) writes them to `textures.odl`.

```sh
dltool import <game-dir> <out-dir>                    # writes <out-dir>/textures.odl among others
dltool textures <out-dir>/textures.odl                # the listed names with their traits
dltool textures <out-dir>/textures.odl MASK_grate.tif # how a texture of that name is drawn
```

The importer (`extract_texture_rules`) finds the routine without fixed addresses and lets
the routine itself say what it does:

1. It looks for the string `GSRT` and for the instructions that push its address.
2. A routine that starts shortly before such a push is run in the importer's x86 interpreter
   as the game calls it: the name in ECX, a pointer for the flags in EDX, pointers for the
   pixel format and the two amounts on the stack.
3. The routine leaves the work on the name to four routines of the C library: the search for
   the last dot, the capital of a letter, and two comparisons, one of which takes a number
   of characters. The importer stands in for them, and tells them apart by what they are
   handed. In a first run it answers every comparison with "different", which shows every
   string the routine compares a name with: the tags come with their length, the listed
   names without.
4. The tags have to be the ten above.
5. The routine is run on each listed name, and what it gives goes into the file. A name
   that gets nothing is left out.
6. The routine is then run on some 500 made-up names: each tag alone, in small letters,
   with a letter missing and in front of other text, scrolling names with every kind of
   fourth character, sign and amount, names that end early, and each listed name in small
   letters, with an extension and with a character more at either end. For every one it
   has to give what `TextureRules` gives with the imported names. Otherwise the import
   fails and says which name.
7. The pixel format has to be 0 for the alpha-tested and the alpha-blended names and 2 for
   the others.

`odl::data::TextureRules` reads the imported file and gives the `TextureTraits` of a name.
`Gr2Scene::Texture::name()` is the name the game uses for a texture of a Granny file.

### The imported file

`textures.odl` is little-endian: a 28-byte header, then the listed names in the order of
the executable.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLT` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the names came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of names |

A name:

| Type | Meaning |
|---|---|
| u8 | Length of the name, 1 to 62 |
| chars | The name without an extension, as the executable spells it |
| u8 | Traits: 0x01 alpha-tested, 0x02 alpha-blended, 0x04 double-sided, 0x20 foliage. Alpha-tested and alpha-blended do not come together |

The bits are those of `TextureTraits`, not those of the game's flags word.

Imported files are original data and stay out of the repository.

## Open points

- The drawing was read in the Collector's Edition only.
- Whether anything reads the flag that a sorted texture leaves on its mesh.
- What a texture that is both alpha-blended and double-sided was meant to look like.
- The image files of `grn_texture/`, which stand in for textures of a model, and how their
  names are read.
