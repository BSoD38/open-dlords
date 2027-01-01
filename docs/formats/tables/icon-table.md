# Icon table

An [item record](item-table.md#record-layout-in-the-executable) names its icons by number:
the icon on the page of what is carried, and another for while the item is worn. Which file
an icon number is, no data file says. The program of the Collector's Edition holds the file
names as initialised data. It holds those of the icons of the classes, the skills and the
heraldries, and those of [the small icons](#the-small-icons-of-the-quick-keys) in the same way.

| | Collector's Edition (1.5C) | Steam Edition |
|---|---|---|
| File names of the icons of the items | `00606bb4`, 671 pointers to names | none |
| Pattern of their paths | `interface/icons/%s`, at `0060ff5c` | none |
| Loads them when the game starts | the loop at `00446ec4`, in `00446630` | |
| Keeps the loaded icons | `006a3924`, by icon number | |
| Draws an icon from an atlas | | `004f8050` |

| Collector's Edition (1.5C) | Classes | Skills | Heraldries |
|---|---|---|---|
| File names | `00607634`, 35 pointers | `006076c0`, 46 pointers | `00607c48`, 40 pointers |
| Pattern of their paths, `interface/` and | `ClassIcons/%s.bmp` | `skills/%s.bmp` | `heraldry/%s.bmp` |
| Loop in `00446630` | `00446d97` | `00446e04` | `00446d49` |

| Collector's Edition (1.5C) | Small icons |
|---|---|
| File names | `00607778`, 154 pairs of pointers |
| Pattern of their paths | `interface/spellicons/%s.bmp`, at `0060ff70` |
| Loop in `00446630` | `00446e69` |
| Keeps the loaded icons | `006aa888`, in the same pairs |

## The icons of the items in the Collector's Edition

The loop goes through the table once, when the game starts. It builds the path of each icon
from the pattern and the name, loads the bitmap with the loader of the interface art that
takes pure green for nothing shown (1.5C `004027e0`), and keeps it under the icon number.
Nothing scales an icon when it is loaded.

- Every name ends in `.bmp`, and 667 of the 671 are different: one file is the icon of four
  numbers, and another of two.
- A name is made of letters, digits, `_`, `.` and, in six names, `&`.
- 626 of the icons are 66 × 66 pixels, 28 are 33 × 33, and 17 are 66 wide and 33 high.
- The icon numbers of the item records all lie in the table: 0 to 670. For a number outside
  it, [the lock screen](../../systems/ui/lock-screen.md#in-the-collectors-edition) shows icon 34 (1.5C
  `0043f424`), whose file is the one that four numbers share, `iconequipUNKNOWN.bmp`.
- Icon 35, `iconequipgoldframe.bmp`, is no item but the frame that [the
  pack](../../systems/ui/pages-collectors.md#the-pack) puts over what is worn (1.5C `004e1fa0`).
- The three lockpicks have two icons: one of 66 × 66, and one of 66 × 33 in the field of
  the icon of an item that is worn.

## The icons of classes, skills and heraldries

[The character page](../../systems/ui/pages-collectors.md#the-character-page) draws them. The names lack
their `.bmp`.

- The first name is that of class 1, of skill 0 and of heraldry 0.
- The last name of the classes and that of the skills are an empty golden frame, and
  nothing that a character has. Every other class and skill has a second icon in grey, whose
  file has `_bw` after the name.
- An icon of a class is 41 × 39 pixels, one of a skill 35 × 35, and one of a heraldry
  25 × 36. Pure green shows nothing.

The Steam Edition has none of the three tables. Its window has the icons of classes and
skills in an atlas, at places that
[follow from the number](../../systems/ui/pages-steam.md#the-class-and-skill-window).

## The small icons of the quick keys

The Collector's Edition has eight quick keys for items and spells, and a panel that shows what
is on them (1.5C `004de9d0`). An item record names the small icon that stands for it there, at
0x26. The names lack their `.bmp`.

- Each number has a pair of names: the first is the icon in colour, and the second the one in
  grey, for an item that has no charge left (1.5C `004dc7f0`).
- The two names of a pair differ in their end, `_clr` and `_bw`, but for icon 0,
  `magic_unknown_clr`, which is its own grey one.
- An icon is 25 × 25 pixels. The loader is the one that lets nothing show through (1.5C
  `004024e0`), so green is a colour like the others.
- The small icon numbers of the item records all lie in the table: 0 to 153. For a number
  outside it the panel shows icon 0.

The Steam Edition has neither the pattern nor the names, and shows the large icons of its
atlases on its action bar. Its install still has the folder `interface/spellicons`.

## The icons of the items in the Steam Edition

The Steam Edition has neither the pattern nor the names. It draws the icons of its items
from three atlases of 1,024 × 768, `interface_DL2012/ICONS_DL2012_MASTER_V0_Page_1.bmp` to
`_Page_3.bmp`, green where they show nothing: the textures 1 to 3 of its table of interface
textures at `007881e8`. Its install still has a folder `interface/icons`, which its program
does not name.

One routine draws an icon by its number (steam `004f8050`):

- An atlas has 252 icons, 18 in a row. Icon *n* is in atlas *n* / 252, counted from 0, in
  cell *n* mod 252 of it.
- A cell is 54 pixels from the next, across and down. The icon is the 52 × 52 pixels from 2
  across and 2 down in its cell.
- For a number whose atlas is none of the three, the routine draws cell 0 of the first.
- The icon numbers are those of the Collector's Edition: icon 503 is the Lockpicks in both.
  The atlases have no icon for an item that is worn. The cells 636 to 638, the worn icons
  of the three lockpicks in the Collector's Edition, and cell 34 show a question mark.
- [The lock screen](../../systems/ui/lock-screen.md#in-steam) draws the icon of the item record, and icon
  0 for a number outside 0 to 670 (steam `0044dc56`).

Nothing of this is imported: `ui::SteamItemIcons` (`engine/ui/item_icons.h`) has the names
of the atlases and where an icon is.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes this one, to `icons.odl`.

```sh
dltool import <game-dir> <out-dir>   # writes <out-dir>/icons.odl among others
dltool icons <out-dir>/icons.odl     # the path of each icon, by its number
```

The importer (`extract_icons`) finds the five tables without fixed addresses, each by the
pattern of its paths:

1. It looks for the string of the pattern. An executable without it has no such icons in its
   table.
2. For each place where the code holds the address of that string, it looks in the 32 bytes
   of code before it for the address of a table in the data: one that starts with a pointer
   to the name of a file.
3. In the 96 bytes of code after that place, the loop ends with a compare and a jump back.
   The loops over items, heraldries and small icons compare their offset into the table with
   its size, and those over classes and skills compare their pointer with the end of the
   table. That gives the number of names.
4. The loop over the small icons holds the address of its pattern twice, for the icon in
   colour and the grey one. Before the second it names its table 4 bytes further on.
5. The import fails when a loop names no such table or does not end like that, when two
   loops name two tables, and when a pointer of the table is none to the name of a file. For
   the small icons it also fails when the loop does not name the grey ones like that, and
   when the names are no pairs.

`odl::data::IconTable` reads the imported file.

### The imported file

`icons.odl` is little-endian: a 24-byte header, then six lists of names: the icons of the
items, the classes, the skills and the heraldries, the small icons in colour and the grey
ones, each in the order of the numbers. The last two are equally long.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLO` |
| 0x04 | u32 | Format version, 3. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |

A list:

| Type | Meaning |
|---|---|
| u32 | Number of names, 4,096 at the most; 0 for the Steam Edition |
| names | Each a u8 with the length of the name, then the name as the executable spells it, 64 characters at the most. A name of an item's icon has its `.bmp`, the others do not. The game's files differ from the names in letter case |

Imported files are original data and stay out of the repository.
