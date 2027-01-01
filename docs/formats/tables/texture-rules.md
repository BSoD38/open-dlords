# Texture rules

A model's file does not say how its textures are drawn. The game reads this from the name of each texture's file. A tag
at the start of the name says whether the texture is alpha-blended, alpha-tested, double-sided, lit or scrolling. A
list of names inside the executable covers textures that were not named that way.

One routine reads the names. The game runs it, with the file name without its folders, for:

- every [texture of a Granny file](../gr2.md#how-the-game-uses-the-textures) that comes with its pixels;
- every image file it loads from `CacheTex/`.

| | Collector's Edition (1.5C) | Steam |
|---|---|---|
| Reads the traits from a name | `0046e6a0` | `00484450` |
| Names it lists | 82 | 82 |

The two routines do the same, almost instruction for instruction, and list the same names. The import therefore gives
the same rules for both versions.

## What a name sets

The routine gives a flags word, the index of a pixel format and two scroll amounts.

| Bit | In `TextureTraits` | Meaning |
|---|---|---|
| 0x01 | `AlphaTested` | Alpha-tested: pixels of little alpha are discarded |
| 0x02 | `DoubleSided` | Double-sided: no back-face culling |
| 0x04 | | Does not come from the name: a model made this texture record for itself, and gives it back when the model is freed (1.5C `0046efc0`) |
| 0x08 | `AlphaBlended` | Alpha-blended |
| 0x10 | `Foliage` | No effect found |
| 0x20 | `Sorted` | No effect found |
| 0x40 | `Unlit` | Drawn at its own brightness |

A texture is never both alpha-tested and alpha-blended. When the name asks for both, the texture is alpha-blended.

The pixel format is 0 for an alpha-tested or an alpha-blended texture, and 2 for every other texture. The game makes
its model textures in one of three formats, which it picks from what the display offers (1.5C `004727e0`):

| Format | Alpha |
|---|---|
| 0 | Four or eight bits |
| 1 | One bit |
| 2 | None |

The routine never gives format 1. Granny converts the pixels to the format when the texture is made. As a result, a
texture that is neither alpha-tested nor alpha-blended loses its alpha.

## Tags

A tag is the start of the name. Letter case does not count.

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

The routine does not look up a name with one of the first eight tags in the list of names. It does look up a name that
starts with `LITE` or `SCR`.

### Scrolling names

A scrolling name is `SCR` followed by five characters:

| Character | Meaning |
|---|---|
| 4th | `A`: alpha-blended. `G`: alpha-blended and unlit. Anything else: neither |
| 5th | `N` negates the first amount. Anything else leaves it |
| 6th | The first amount, along U |
| 7th | `N` negates the second amount |
| 8th | The second amount, along V |

For example, `SCRGP0N5` scrolls an alpha-blended, unlit texture backwards along V. The textures of the game have `P`
where they do not have `N`, a digit for each amount, and `A`, `G` or `L` as the fourth character.

The routine does not check any of these characters:

- An amount is the code of the character less the code of `0`, whatever the character is.
- If a name ends before its eighth character, the routine reads on into the zeros that follow the name. This gives
  amounts of -48 or 48.

`TextureRules` does the same.

## Textures listed by name

For a name without one of the first eight tags, the routine cuts the name at its last dot. It compares the
rest with 82 names, as a whole and without regard to letter case. A name that is found gets the traits that the list
gives it:

| Names | Traits |
|---|---|
| 32 | Alpha-tested |
| 27 | Alpha-tested, double-sided |
| 13 | Double-sided |
| 6 | Alpha-blended |
| 4 | Alpha-tested, foliage |

These names are for the hair, teeth, capes and helmets of characters, the leaves and branches of plants, cobwebs,
chains, banners and the like. The four with the foliage flag are branches and canopies of trees.

## What the game does with the traits

This section was read in the Collector's Edition only. [model-drawing.md](../../systems/model-drawing.md) describes all
of how a model is drawn, with the pose, the world transform and the render states.

The game draws a model one triangle group after another, each group with the texture of its material (`00470ef0`).

- **Alpha-tested.** The game draws the group with the alpha test: a pixel passes if its alpha is 40 or more of 255. The
  group is not alpha-blended, unless the whole object is fading.
- **Alpha-blended.** The game does not draw the group together with the other groups.
  - It puts the group into a list that is sorted by distance (`00466ae0`).
  - After everything else, it draws the list back to front, without depth writes (`00466600`).
  - For each entry of the list, it sorts the triangles of the group by depth, front to back (`00467240`).
  - The blend factors are source alpha and one minus source alpha, also for the unlit textures. Pixels with an alpha of
    0 are discarded.
- **Double-sided.** The group is drawn without back-face culling. The later pass of the alpha-blended groups sets the
  cull mode itself and ignores this trait. No texture of the game is both alpha-blended and double-sided.
- **Unlit.** The game turns off lighting and the shaders that light a model for the group, in both passes.
- **Sorted.** A mesh with such a texture gets a flag when it is loaded (`0046f110`). No routine that reads the flag has
  been found. Every alpha-blended group has its triangles sorted anyway.
- **Foliage.** The drawing routine keeps track of the flag from group to group but does nothing with it.
- **Shadows.** A model casts its shadow without the groups whose texture is alpha-tested, alpha-blended, double-sided
  or unlit (`0046b0f0`).
- **Fading.** A fading object is drawn alpha-blended, whatever its textures are. The transparency of the object gives
  the alpha of a texture that is neither alpha-tested nor alpha-blended, and is multiplied into the alpha of the other
  textures.

### Scrolling

A texture with a scroll amount scrolls over a mesh without bones. When the game draws the first group of a mesh with
such a texture, it adds a step to the texture coordinates of every vertex of the mesh (in `00470ef0`). It also flags
the mesh so that this happens only once a frame. The flags are cleared again at the start of the next frame
(`00511580`). The step is:

```
step = amount × 0.2 × seconds since the last frame, less its integer part
```

If the step is below 0, the game adds 1 to it. If the coordinate of the mesh's first vertex is above 2, the game takes
1 off the step, which keeps the coordinates small. An amount of 5 scrolls the texture by its own size every second. The
seconds are the mean of the last seven frames, 0.1 at most.

The game changes the vertices in place. It changes all of them, and by the amounts of that one texture, so every object
drawn with the model scrolls together. A mesh with bones does not scroll.

## The textures of the game

Counted over the names of the textures in every Granny file:

| | Collector's Edition | Steam |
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

In the Collector's Edition, of the textures that come with their pixels:

- 1,620 have alpha and keep it;
- 130 have alpha that the game drops;
- 29 are alpha-tested or alpha-blended but have no alpha.

What the game draws for those 29 is not defined: see
[model-drawing.md](../../systems/model-drawing.md#textures-drawn-by-an-alpha-they-do-not-have).

## Getting the rules

The running engine never opens the executable. The tags and the reading of a scrolling name are part of the engine. The
listed names are data of the game: the import step that writes the [item table](item-table.md#getting-the-table) writes
them to `textures.odl`.

```sh
dltool import <game-dir> <out-dir>                    # writes <out-dir>/textures.odl among others
dltool textures <out-dir>/textures.odl                # the listed names with their traits
dltool textures <out-dir>/textures.odl MASK_grate.tif # how a texture of that name is drawn
```

The importer (`extract_texture_rules`) finds the routine without fixed addresses and runs it to find out what it does:

1. It looks for the string `GSRT` and for the instructions that push its address.
2. It runs a routine that starts shortly before such a push in the importer's x86 interpreter, calling it as the game
   does: the name in ECX, a pointer for the flags in EDX, and pointers for the pixel format and the two amounts on the
   stack.
3. To work on the name, the routine calls four routines of the C library: the search for the last dot, the capital of a
   letter, and two comparisons, one of which takes a number of characters. The importer stands in for these routines,
   and tells them apart by what they are handed. In a first run it answers every comparison with "different". This shows
   every string that the routine compares a name with: the tags come with their length, the listed names without one.
4. The tags have to be the ten above.
5. The importer runs the routine on each listed name, and what the routine gives goes into the file. A name that gets
   nothing is left out.
6. It then runs the routine on some 500 made-up names:
   - each tag alone, in small letters, with a letter missing and in front of other text;
   - scrolling names with every kind of fourth character, sign and amount;
   - names that end early;
   - each listed name in small letters, with an extension and with a character more at either end.

   For every one of these names, the routine has to give what `TextureRules` gives with the imported names. Otherwise
   the import fails and says which name.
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

The bits of the traits are those of `TextureTraits`, not those of the game's flags word.

Imported files are original data and stay out of the repository.

## Open points

- How the Steam version draws these textures. The drawing was read in the Collector's Edition only.
- Whether anything reads the flag that a sorted texture leaves on its mesh.
- What a texture that is both alpha-blended and double-sided was meant to look like.
- The image files of `grn_texture/`, which stand in for textures of a model, and how their
  names are read.
