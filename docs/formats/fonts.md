# Fonts

Two unrelated formats share the extension `.FNT`:

- **Bitmap fonts**, `DAKFNTnn.FNT` and `D6FNT49.FNT` in the game's folder, with a palette beside most of them
  (`dakfntnn.p16`). Both versions have the same 22 fonts and 23 palettes, byte for byte. The Collector's Edition draws
  all its text with them.
- **Atlas fonts**, `Fonts/DLII_Fontnn.FNT`, which only Steam has. Steam draws nearly all its text with them and still
  loads the bitmap fonts for the rest: its routine that draws text in a bitmap font is called from 17 places, the
  routine for an atlas font from 193.

## Bitmap fonts

A file is a 14-byte header followed by one record for each character code from 0 on. All records of a file have the same
size, and every file is exactly 14 + count × record size bytes.

| Offset | Type | Meaning |
|---|---|---|
| 0 | u16 | Width of a cell: no glyph is wider |
| 2 | u16 | Height of every glyph |
| 4 | u16 | Kind: 0 mask, 1 indexed |
| 6 | u16 | Number of glyphs, 128 or 256 |
| 8 | i16 | Spacing: added to the width of a glyph to get to the next glyph. From −3 to 0 |
| 10 | u16 | 0 in every file |
| 12 | u16 | Size of a record: 2 + cell width × height |

A record:

| Type | Meaning |
|---|---|
| u16 | Width of the glyph |
| bytes | Pixels, rows top to bottom. Each row is as wide as the glyph, not as wide as the cell. The rest of the record is not read |

A pixel of 0 is the background, and a pixel of `0xFF` is the outline of the glyph. Any other value is the glyph itself:

- in a font of the **mask** kind, the value only says that the pixel belongs to the glyph, and the pixel takes the
  colour of the text. `D6FNT49.FNT` is the only font of this kind;
- in a font of the **indexed** kind, the value is the index of a colour in the font's palette.

The routines that draw and measure text (1.5C `00460030` to `00460440`) read the height, the kind, the spacing and the
record size. None of them reads the cell width, the number of glyphs or the field at 10, and none checks a character
code against the number of glyphs.

Nine fonts, `DAKFNT12` to `DAKFNT19` and `DAKFNT21`, have glyphs above 127. They have 53 of them, at the places that
Windows-1252 gives them: ¡, ¨, ª, º, ¿ and the letters from À to ü without Å, Æ, Ï, Ð, ×, Ø, Ý, Þ and the small letters
of those. `DAKFNT18` has 175 and 239 in place of 191 and 255. The other 13 fonts have nothing above 127, and no font has
anything from 128 to 160. The record of a character without a glyph has a width and shows nothing.

255 has the glyph bitmap of 223, ß. 255 is also what 223 turns into when
[Steam adds 0x20 to a capital](../systems/ui/player-frame.md#the-player-frame-of-steam).

## Palettes

A `.p16` file is 16,384 bytes: 32 rows of 256 colours, each colour a u16 in RGB565. All rows hold the same 256 colours,
from dark in row 0 to full strength in row 31. Text is always drawn with row 31, called the drawn row below.

The loader changes the colours as it reads them (1.5C `004d31a0`):

- it brightens each colour by the brightness setting `b` (1.5C `0077b428`): a channel `c`, widened to 8 bits, becomes
  `c + min(c × b / 128, b)`, kept between 0 and 255 (`004d3430`);
- on a screen that is not RGB565, it packs the colours in the format of the screen (`004d3230`).

All fonts that the game loads without a `.p16` share one palette, which is made from `DEEP6.PAL` (1.5C `004d3350`). That
file starts with 256 colours of three bytes each, red, green and blue. The 8,192 bytes after them are not read for this.
Row `r` of the palette holds each colour times `(r + 1) / 32`, packed as RGB565 with the low bits dropped. The loader
then makes the same two changes to it.

`jfont00.p16` and `mfont00.p16` have the same layout, and their contents are identical. Neither executable names them.

### The colours of text

The game has a routine that changes the colour of a font by copying another row over the drawn row: colour `c` is row
`31 − c`. The routine copies only the entries 0 to 64 (1.5C `0045fef0`, steam `004763c0`), so it changes the colour of a
whole font only if all pixels of the font stay below 65.

In both versions, only the loader of the fonts calls that routine, and it calls it twice. So a font keeps the colour
that the loader leaves it in, and of all the colours that the loader makes, described below, the game draws only one:

- `DAKFNT11` is drawn in colour 1, a ramp from a pale blue, 224, 252, 255, down to black. Its pixels stay below 65;
- `DAKFNT01` is put back to colour 31, which is the colours of its file. The other colours made for it are never drawn;
- every other font is drawn in the colours of its palette.

For two fonts, `DAKFNT01` and `DAKFNT11`, the loader fills rows with colours of its own after reading the palette (1.5C
`0045fdc0`):

- the entries 0 to 64 of the drawn row are copied to row 0, so colour 31 is the colours of the file;
- colours 1 to 13 are ramps made from thirteen colours. The executable holds these thirteen as triples of red, green and
  blue, each a 32-bit number (1.5C `0061273c`, steam `007565bc`, the same in both). Entry `k` of a ramp, with `k` from 1
  to 65, is the colour times `(65 − k) / 64`, rounded down. It is packed as RGB565 with the low bits dropped, or in the
  format of the screen on a screen that is not RGB565 (1.5C `0045fb30`, steam `00475ff0`). So entry 1 is the full colour
  and entry 65 is black.

`DAKFNT01` then gets seven colours of its own, four of which replace colours from those thirteen. The red, green and
blue of each are in the code:

- colours 3, 5 and 12 are ramps of the same shape (`0045fe20`);
- colours 28, 29 and 30 are ramps in which no channel goes below a floor, which is also in the code (`0045fe60`);
- colour 13 is a ramp the other way round: entry `k` is the colour times `(k − 1) / 64` (`0045feb0`).

The loader leaves `DAKFNT01` at colour 31, and `DAKFNT11` at colour 1.

## How the game loads and draws the bitmap fonts

One routine loads every font at startup (1.5C `00445dd0`, steam `00457c30`) into a table of 17 slots (1.5C `0315e500`,
steam `0347a3a0`). The text routines are given the number of a slot.

| Slot | Font | Palette |
|---|---|---|
| 0 | `DAKFNT17` | its `.p16` |
| 1 | `DAKFNT16` | from `DEEP6.PAL` |
| 3 | `DAKFNT01` | its `.p16` |
| 4 | `D6FNT49` | from `DEEP6.PAL` |
| 5 | `DAKFNT21` | its `.p16` |
| 6 | `DAKFNT19` | its `.p16` |
| 7 | `DAKFNT18` | its `.p16` |
| 8 | `DAKFNT13` | its `.p16` |
| 10 | `DAKFNT14` | its `.p16` |
| 11 | `DAKFNT15` | its `.p16` |
| 12 | `DAKFNT11` | its `.p16` |
| 13 | `DAKFNT12` | its `.p16` |
| 14 | `DAKFNT09` | its `.p16` |
| 15 | `DAKFNT10` | its `.p16` |
| 16 | `DAKFNT08` | its `.p16` |

Slots 2 and 9 stay empty. `DAKFNT00` and `DAKFNT02` to `DAKFNT07` are named in neither
executable, and `dakfnt16.p16` is not read.

Text is drawn onto the 16-bit screen one glyph at a time (1.5C `00460110`, steam `00476500`):

- the glyph of a character is the record with the character's code. The top left corner of the glyph goes to the pen,
  and the pen then moves right by the width of the glyph plus the spacing of the font;
- drawing stops at the first character that would go past the right edge of the screen;
- a slot holds a mode and three indices into the drawn row: for the text, the background and the outline. At first they
  are 255, 0 and 255. The mode says what is drawn besides the text:
  - mode 0 draws neither background nor outline;
  - mode 1 draws the background;
  - mode 2 draws the outline;
  - mode 3 draws both, each in its colour.
- nearly all text goes through one routine (1.5C `004603f0`, 227 callers), which sets mode 0 and, if asked, the index of
  the text;
- a pixel of a mask font is drawn in the colour of the text (1.5C `00551eeb`). A pixel of an indexed font is drawn in
  the colour of the drawn row that the pixel names (`0055206c`). In the modes other than 0, the routine for indexed
  fonts stores indices where it should store colours, which is a leftover of 8-bit screens.

The routine that measures a text (1.5C `00460220`, steam `00476620`) adds up width plus spacing over the characters, and
counts nothing for the codes below 15. The routine that tells how many characters fit in a given width (1.5C `00460260`,
steam `00476660`) adds up in the same way.

## Atlas fonts

A file is a 20-byte header, then a 24-byte record for each glyph, then one image that holds all the glyphs. Every file
is exactly as long as these three parts.

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Width of the image |
| 4 | u32 | Height of the image |
| 8 | u32 | Number of glyphs |
| 12 | u32 | 0 in every file. The loader puts the spacing of the font here once the file is read |
| 16 | u32 | 0 in every file. Read and not used |

A glyph:

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Character code, at most 255 |
| 4 | u32 | Left edge in the image |
| 8 | u32 | Top edge in the image |
| 12 | u32 | Width |
| 16 | u32 | Height |
| 20 | i32 | Ascent: how many rows the top of the glyph is above the line that the text is drawn at. Negative for a glyph that starts below the line |

The image is 4 bytes per pixel in B, G, R, A order (Direct3D `A8R8G8B8`), rows top to
bottom, and becomes one texture.

The images of the 53 files go from 512 × 64 pixels to 2,048 × 256. 30 files hold 92 glyphs: the letters, digits and
signs from 33 to 125. 23 files hold 145 glyphs: those 92, and 53 accented letters and signs from 161 to 255, the same 53
as in [`DAKFNT12`](#bitmap-fonts). The glyphs are not in the order of their codes, and no file has a glyph for the
space.

### How the game loads and draws them

The routine that loads the bitmap fonts loads the atlas fonts first, calling `00461080` for each. It puts them into a
table that is indexed by the number in the file's name (`007e4338`). It loads 46 of them: `00` to `04`, `10` and `14`
are not named in the executable. With each file name, the code gives three numbers that the file does not hold:

- the **spacing**, from −15 to −1, which is added to the width of a glyph to get to the next glyph;
- the **width of a space**, from 2 to 12;
- whether the font is **filtered** when it is drawn at its own size: 0 or 1.

Text is drawn as two triangles for each glyph (`00461580`, and `004612a0` for a single glyph):

- positions are given on a screen of 1,280 × 1,024, whatever the size of the real screen. On a screen wider than 4:3,
  that area stays 4:3. One global (`007ec410`) says where it is placed: −1 for the left, 0 for the middle, 1 for the
  right;
- the caller gives a position, a colour and a scale. Nothing is drawn at a scale of 0.05 or
  less;
- a space moves the pen by the width of a space of the font, without the spacing. A character without a glyph is
  skipped. Any other character moves the pen by the width of its glyph plus the spacing;
- the top of a glyph is at the height that the caller gave, minus the ascent;
- every vertex has the colour of the text, opaque. This colour multiplies the colour of the texture, and the alpha of
  the texture blends the glyph over the screen (`004156f0`);
- the texture is sampled without filtering only if all of these are true: the font is not filtered, the scale is 1 and
  the screen is 1,024 rows high. Otherwise it is filtered linearly;
- one call draws at most 170 glyphs.

Measuring a text (`00461680`) and fitting it to a width (`004616d0`) add up the same widths.

## What this engine does

`engine/formats/font.h` reads the files as they are:

- `BitmapFont::parse` gives the header and the pixels of each glyph. It refuses a glyph that is wider than its cell,
  which the game does not check. `BitmapFont::sheet` draws every glyph into one image, 16 to a row, in the colours of
  the drawn row of a palette. The outline is black or left out, and the pixels of a mask font are white.
- `FontPalette::parse` reads a `.p16`, and `FontPalette::shades_of` makes the 32 rows from `DEEP6.PAL`. Neither
  brightens the colours. `FontPalette::replace_drawn` puts colours in the drawn row. The colours that
  [the import](#font-data-imported-from-the-executable) has for a font go from entry 1 on.
- `AtlasFont::parse` gives the glyphs and the image. It refuses a glyph that is not inside
  the image.

```sh
dltool font DAKFNT08.FNT                  # the header, and the width of each glyph
dltool font DAKFNT08.FNT sheet.tga        # also the sheet, with dakfnt08.p16 or DEEP6.PAL from beside the font
dltool font Fonts/DLII_Font37.FNT a.tga   # the glyphs of an atlas font, and its image
```

`engine/ui/text.h` lays out a line of text as sprites of the sheet or of the atlas, and measures it: see
[the text of the UI](../systems/ui/drawing.md#text). With it, the game program draws the name on
[the status bar](../systems/ui/player-frame.md#the-status-bar), and the name and the level on
[the player frame](../systems/ui/player-frame.md#the-player-frame).

### Font data imported from the executable

`odl::importer::extract_fonts` takes from the executable everything that the executable gives to the loaders of the
fonts:

- it finds the routine that loads the fonts by the name of one of the font files, `DAKFNT11.FNT`. It runs that routine
  in the emulator, with a stand-in for each loader that the routine calls;
- a call that is given the file of a bitmap font loads that font. The routine keeps the return value of the call in the
  entry of the font's slot, in a table of four-byte entries. A later call that is given the file of a palette, together
  with a slot, gives that palette to the font of the slot. A font that gets no palette has
  [the shades of `DEEP6.PAL`](#palettes);
- for a bitmap font, the stand-in returns the address of some memory. At `0x12`, where a font of the game holds the
  address of its palette, this memory holds the address of a palette of one colour, pure magenta. Every other routine
  that the loader calls runs as it is, on this memory. Those routines make [the colours of text](#the-colours-of-text),
  as on an RGB565 screen, which is what the executable starts with. Afterwards, the entries 1 to 64 of the drawn row are
  the colours that the game draws the font in, if they are no longer magenta;
- a call that is given the file of an atlas font also gets the width of a space, the spacing and whether the font is
  filtered. The number of the font is the two digits in the name. The routine keeps the return value of the call in the
  entry of that number in another table;
- the import stops at a routine that does not keep its fonts in this way. That is the case with:
  - a bitmap font that is not kept, or not kept where the slots named with the palettes put the table;
  - two fonts in one slot or with the same number;
  - an atlas font that is not kept under its number;
  - a spacing, a width or a filtering that does not fit the file described below;
  - a drawn row in which only some of those entries have changed.

An executable in which no routine loads a bitmap font is not imported. The Collector's Edition has no atlas fonts in its
table. The program that writes the [item table](tables/item-table.md#getting-the-table) also writes this table to
`fonts.odl`, and `odl::data::FontTable` reads it.

```sh
dltool import <game-dir> <out-dir>   # writes <out-dir>/fonts.odl among others
dltool fonts <out-dir>/fonts.odl     # a line for each atlas font, then one for each bitmap font
```

`fonts.odl` is little-endian. It holds, in this order:

- a 28-byte header;
- the atlas fonts, in the order of their numbers;
- the number of bitmap fonts as a u32, at most 32;
- the bitmap fonts, in the order of their slots.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLF` |
| 0x04 | u32 | Format version, 3. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of atlas fonts, at most 100; 0 for the Collector's Edition |

An atlas font:

| Type | Meaning |
|---|---|
| u8 | Number, below 100: the game's text routines are given this number to name the font |
| u8, chars | Length of the file's name, then the name: the path from the folder of the game, with `/` between its parts |
| i8 | Spacing, in pixels of the font |
| u8 | Width of a space, in pixels of the font |
| u8 | 1 if the font is filtered at its own size, 0 if not |

A bitmap font:

| Type | Meaning |
|---|---|
| u8 | Slot, below 32: the game's text routines are given this number to name the font |
| u8, chars | Length of the file's name, then the name. The file is in the folder of the game |
| u8, chars | The same for the file of the font's palette. The length is 0 for a font with the shades of `DEEP6.PAL` |
| u8 | Number of colours that the program puts in the drawn row of the palette: 64, or 0 for a font that is drawn in the colours of its palette |
| u16 each | Those colours as RGB565, for the entries 1 to 64 of the drawn row |

## Open points

- Which font each screen of the game uses, and which colour of `DEEP6.PAL` each screen uses for a text in the mask font.
- What the character codes below 15 are for. The bitmap fonts have glyphs for some of them, arrows among them. Drawing
  treats these codes like any other code, and measuring gives them no width.
- The Steam addresses of the routines for which only the 1.5C address is given.
