# Fonts

Two unrelated formats share the extension `.FNT`:

- **Bitmap fonts**, `DAKFNTnn.FNT` and `D6FNT49.FNT` in the game's folder, with a palette
  beside most of them (`dakfntnn.p16`). Both releases have the same 22 fonts and 23
  palettes, byte for byte. The Collector's Edition draws all its text with them.
- **Atlas fonts**, `Fonts/DLII_Fontnn.FNT`, which only the Steam release has. It draws
  nearly all its text with them and still loads the bitmap fonts for the rest: its routine
  that draws text in a bitmap font is called from 17 places, the one for an atlas font from
  193.

## Bitmap fonts

A 14-byte header, then one record of the same size for each character code from 0 on.
Every file is exactly 14 + count × record size bytes.

| Offset | Type | Meaning |
|---|---|---|
| 0 | u16 | Width of a cell: no glyph is wider |
| 2 | u16 | Height of every glyph |
| 4 | u16 | Kind: 0 mask, 1 indexed |
| 6 | u16 | Number of glyphs, 128 or 256 |
| 8 | i16 | Spacing: added to the width of a glyph to get to the next one. From −3 to 0 |
| 10 | u16 | 0 in every file |
| 12 | u16 | Size of a record: 2 + cell width × height |

A record:

| Type | Meaning |
|---|---|
| u16 | Width of the glyph |
| bytes | Pixels, rows top to bottom, each row as wide as the glyph and not as the cell. The rest of the record is not read |

A pixel of 0 is the background and one of `0xFF` the outline of the glyph. Any other value is
the glyph itself:

- in a font of the **mask** kind it only says so, and the pixel takes the colour of the text.
  `D6FNT49.FNT` is the one such font;
- in a font of the **indexed** kind it is the index of a colour in the font's palette.

The routines that draw and measure text (1.5C `00460030` to `00460440`) read the height, the
kind, the spacing and the record size. None of them reads the cell width, the number of
glyphs or the field at 10, and none checks a character code against the number of glyphs.

Nine fonts, `DAKFNT12` to `DAKFNT19` and `DAKFNT21`, have glyphs above 127: 53 of them, at
their places in Windows-1252. They are ¡, ¨, ª, º, ¿ and the letters from À to ü without Å,
Æ, Ï, Ð, ×, Ø, Ý, Þ and the small letters of those. 255 has the glyph bitmap of 223, ß,
which is what the 0x20 that [Steam adds to a
capital](../systems/ui/player-frame.md#the-player-frame-of-steam) makes of 223. `DAKFNT18` has 175 and
239 in place of 191 and 255. The other 13 fonts have nothing above 127, and no font has
anything from 128 to 160. The record of a character without a glyph has a width and shows
nothing.

## Palettes

A `.p16` file is 16,384 bytes: 32 rows of 256 colours, each a u16 in RGB565. The rows hold
the same 256 colours from dark, in row 0, to full, in row 31. Text is always drawn with row
31, called the drawn row below.

The loader (1.5C `004d31a0`) changes the colours as it reads them:

- it brightens each one by the brightness setting `b` (1.5C `0077b428`): a channel `c`,
  widened to 8 bits, becomes `c + min(c × b / 128, b)`, kept between 0 and 255 (`004d3430`);
- on a screen that is not RGB565 it packs them the screen's way (`004d3230`).

A font that the game loads without a `.p16` shares one palette made of `DEEP6.PAL` (1.5C
`004d3350`). That file starts with 256 colours of three bytes, red, green and blue; the 8,192
bytes after them are not read for this. Row `r` holds each colour times `(r + 1) / 32`,
packed as RGB565 with the low bits dropped, and then gets the same two changes.

`jfont00.p16` and `mfont00.p16` have the same layout and the same content as each other.
Neither executable names them.

### The colours of text

A routine changes the colour of a font by copying another row over the drawn row: colour `c`
is row `31 − c`. Only the entries 0 to 64 are copied (1.5C `0045fef0`, steam `004763c0`), so
only a font whose pixels stay below 65 changes colour as a whole.

Only the loader of the fonts calls that routine, twice, in both versions. So a font keeps
the colour that the loader leaves it in, and of all the colours below the game draws one:

- `DAKFNT11` is drawn in colour 1, a ramp from a pale blue, 224, 252, 255, down to black. Its
  pixels stay below 65;
- `DAKFNT01` is put back to colour 31, the colours of its file. The other colours made for
  it are never drawn;
- every other font is drawn in the colours of its palette.

For two fonts, `DAKFNT01` and `DAKFNT11`, the loader fills rows with colours of its own
after reading the palette (1.5C `0045fdc0`):

- the entries 0 to 64 of the drawn row go to row 0, so colour 31 is the file's own;
- colours 1 to 13 are ramps of thirteen colours that the executable holds as triples of red,
  green and blue, each a 32-bit number (1.5C `0061273c`, steam `007565bc`, the same in
  both). Entry `k`, from 1 to 65, is the colour times `(65 − k) / 64`, rounded down and
  packed as RGB565 with the low bits dropped, or the screen's way on a screen that is not
  RGB565 (1.5C `0045fb30`, steam `00475ff0`): entry 1 is the full colour and entry 65 is
  black.

`DAKFNT01` then gets seven of its own, four of them in place of those, each with its red,
green and blue in the code: colours 3, 5 and 12 as ramps of the same shape (`0045fe20`);
colours 28, 29 and 30 as ramps of which no channel goes below a floor, also in the code
(`0045fe60`); and colour 13 as a ramp the other way round, entry `k` being the colour times
`(k − 1) / 64` (`0045feb0`). It is left at colour 31, and `DAKFNT11` at colour 1.

## How the game loads and draws the bitmap fonts

One routine loads every font at startup (1.5C `00445dd0`, steam `00457c30`) into a table of
17 slots (1.5C `0315e500`, steam `0347a3a0`). The text routines take the number of a slot.

| Slot | Font | Palette |
|---|---|---|
| 0 | `DAKFNT17` | its `.p16` |
| 1 | `DAKFNT16` | of `DEEP6.PAL` |
| 3 | `DAKFNT01` | its `.p16` |
| 4 | `D6FNT49` | of `DEEP6.PAL` |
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

Text is drawn onto the 16-bit screen a glyph at a time (1.5C `00460110`, steam `00476500`):

- the glyph of a character is the record with its code. Its top left corner goes to the pen,
  and the pen moves right by the width of the glyph plus the spacing of the font;
- drawing stops at the first character that would pass the right edge of the screen;
- a slot holds a mode and three indices into the drawn row, for the text, the background and
  the outline, at first 255, 0 and 255. In mode 0 the background and the outline are not
  drawn. Mode 1 draws the background, mode 2 the outline and mode 3 both, each in its
  colour. The routine nearly all text goes through (1.5C `004603f0`, 227 callers) sets mode
  0 and, if asked, the index of the text;
- a pixel of a mask font is drawn in the colour of the text (1.5C `00551eeb`), a pixel of an
  indexed font in the colour of the drawn row that it names (`0055206c`). In the modes
  other than 0 the routine for indexed fonts stores indices where it should store colours,
  a leftover of 8-bit screens.

The routine that measures a text (1.5C `00460220`, steam `00476620`) adds up width plus
spacing and counts nothing for the codes below 15. The one that tells how many characters
fit a width (1.5C `00460260`, steam `00476660`) does the same.

## Atlas fonts

A 20-byte header, a 24-byte record for each glyph, then one image that holds all the glyphs.
Every file is exactly that long.

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Width of the image |
| 4 | u32 | Height of the image |
| 8 | u32 | Number of glyphs |
| 12 | u32 | 0 in every file. The loader puts the font's spacing here once the file is read |
| 16 | u32 | 0 in every file. Read and not used |

A glyph:

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Character code, at most 255 |
| 4 | u32 | Left edge in the image |
| 8 | u32 | Top edge in the image |
| 12 | u32 | Width |
| 16 | u32 | Height |
| 20 | i32 | Ascent: how many rows the top of the glyph is above the line the text is drawn at. Negative for a glyph that starts below it |

The image is 4 bytes per pixel in B, G, R, A order (Direct3D `A8R8G8B8`), rows top to
bottom, and becomes one texture.

The images of the 53 files go from 512 × 64 pixels to 2,048 × 256. 30 files hold 92 glyphs,
the letters, digits and signs from 33 to 125, and 23 hold 145: those and 53 accented letters
and signs from 161 to 255, the 53 of [`DAKFNT12`](#bitmap-fonts). The glyphs are not in the
order of their codes, and no file has one for the space.

### How the game loads and draws them

The routine that loads the bitmap fonts loads these first, with `00461080` for each, into a
table that the number in the file's name indexes (`007e4338`). It loads 46 of them: `00` to
`04`, `10` and `14` are not named in the executable. With each file name the code gives
three numbers that the file does not hold:

- the **spacing**, from −15 to −1, added to the width of a glyph to get to the next one;
- the **width of a space**, from 2 to 12;
- whether the font is **filtered** when it is drawn at its own size: 0 or 1.

Text is drawn as two triangles for each glyph (`00461580`, and `004612a0` for one glyph):

- positions are on a screen of 1,280 × 1,024, whatever the size of the real one. A screen
  wider than 4:3 keeps that area 4:3: one global (`007ec410`) places it from the left, −1,
  through the middle, 0, to the right, 1;
- the caller gives a position, a colour and a scale. Nothing is drawn at a scale of 0.05 or
  less;
- a space moves the pen by the font's width of a space, without the spacing. A character
  without a glyph is skipped. Any other moves the pen by the width of its glyph plus the
  spacing;
- the top of a glyph is at the caller's height minus the ascent;
- every vertex has the colour of the text, opaque. It multiplies the colour of the texture,
  and the alpha of the texture blends the glyph over the screen (`004156f0`);
- the texture is sampled without filtering only if the font is not filtered, the scale is 1
  and the screen is 1,024 rows high. Otherwise it is filtered linearly;
- one call draws 170 glyphs at the most.

Measuring (`00461680`) and fitting to a width (`004616d0`) add up the same widths.

## What the code here does

`engine/formats/font.h` reads the files as they are:

- `BitmapFont::parse` gives the header and the pixels of each glyph. It refuses a glyph wider
  than its cell, which the game does not check. `BitmapFont::sheet` draws every glyph into
  one image, 16 to a row, in the colours of a palette's drawn row; the outline is black, or
  left out, and the pixels of a mask font white.
- `FontPalette::parse` reads a `.p16`, and `FontPalette::shades_of` makes the 32 rows of
  `DEEP6.PAL`. Neither brightens the colours. `FontPalette::replace_drawn` puts colours in
  the drawn row: those that [the import](#what-the-programs-give-the-fonts) has for a font
  go from entry 1 on.
- `AtlasFont::parse` gives the glyphs and the image. It refuses a glyph that is not inside
  the image.

```sh
dltool font DAKFNT08.FNT                  # the header, and the width of each glyph
dltool font DAKFNT08.FNT sheet.tga        # also the sheet, with dakfnt08.p16 or DEEP6.PAL from beside the font
dltool font Fonts/DLII_Font37.FNT a.tga   # the glyphs of an atlas font, and its image
```

`engine/ui/text.h` lays a line of text out as sprites of the sheet or of the atlas, and
measures it: [the text of the UI](../systems/ui/drawing.md#text). The game program draws the name
on [the status bar](../systems/ui/player-frame.md#the-status-bar) with it, and the name and the level on
[the player frame](../systems/ui/player-frame.md#the-player-frame).

### What the programs give the fonts

`odl::importer::extract_fonts` takes from the executable what it gives the loaders of the
fonts:

- it finds the routine that loads the fonts by the name of one of their files,
  `DAKFNT11.FNT`, and runs it in the emulator with a stand-in for each loader that it
  calls;
- a call that is given the file of a bitmap font loads that font. The routine keeps what
  the call returns in the entry of the font's slot, in a table of four-byte entries. A later
  call that is given the file of a palette, with a slot, gives the font of that slot its
  palette. A font that gets none has [the shades of `DEEP6.PAL`](#palettes);
- what a stand-in returns for a bitmap font is the address of memory that holds a palette
  of one colour, pure magenta, and the address of that palette where a font of the game
  holds it, at `0x12`. Every other routine that the loader calls runs as it is, on that
  memory: those make [the colours of text](#the-colours-of-text), as on an RGB565 screen,
  which is what the executable starts with. The entries 1 to 64 of the drawn row are then
  the colours that the game draws the font in, if they are no longer magenta;
- a call that is given the file of an atlas font also gets the width of a space, the
  spacing and whether the font is filtered. The number of the font is the two digits in
  the name, and the routine keeps what the call returns in the entry of that number of
  another table;
- it stops at a routine that does not keep its fonts so: a bitmap font that is not kept, or
  not where the slots named with the palettes put the table; two fonts in one slot or of
  one number; an atlas font that is not kept under its number; a spacing, a width or a
  filtering that does not fit the file below; a drawn row of which only some of those
  entries have changed.

An executable in which no routine loads a bitmap font is not imported. The Collector's
Edition has no atlas fonts in its table. The program that writes the [item
table](tables/item-table.md#getting-the-table) writes this one to `fonts.odl`, and
`odl::data::FontTable` reads it.

```sh
dltool import <game-dir> <out-dir>   # writes <out-dir>/fonts.odl among others
dltool fonts <out-dir>/fonts.odl     # a line for each atlas font, then one for each bitmap font
```

`fonts.odl` is little-endian: a 28-byte header and the atlas fonts in the order of their
numbers, then the number of bitmap fonts as a u32, 32 at the most, and the bitmap fonts in
the order of their slots.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLF` |
| 0x04 | u32 | Format version, 3. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of atlas fonts, 100 at the most; 0 for the Collector's Edition |

An atlas font:

| Type | Meaning |
|---|---|
| u8 | Number, below 100: what the game's text routines are given to name the font |
| u8, chars | Length of the file's name, then the name, from the folder of the game with `/` between its parts |
| i8 | Spacing, in pixels of the font |
| u8 | Width of a space, in pixels of the font |
| u8 | 1 if the font is filtered at its own size, 0 if not |

A bitmap font:

| Type | Meaning |
|---|---|
| u8 | Slot, below 32: what the game's text routines are given to name the font |
| u8, chars | Length of the file's name, then the name. The file is in the folder of the game |
| u8, chars | The same for the file of its palette. A length of 0 for a font with the shades of `DEEP6.PAL` |
| u8 | Number of colours that the program puts in the drawn row of the palette: 64, or 0 for a font that is drawn in the colours of its palette |
| u16 each | Those colours as RGB565, for the entries 1 to 64 of the drawn row |

## Open points

- Which font each screen of the game uses, and which colour of `DEEP6.PAL` for a text in
  the mask font.
- What the character codes below 15 are for. The bitmap fonts have glyphs for some, arrows
  among them. Drawing treats them as any other code, and measuring gives them no width.
- The Steam addresses of the routines that are given for 1.5C only.
