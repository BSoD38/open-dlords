# Icon table

An [item record](item-table.md#record-layout-in-the-executable) names its icons by number. One icon is shown on the
page with the things the player carries, and another while the item is worn.

No data file says which file an icon number stands for. The program of the Collector's Edition holds the file names as
initialised data. In the same way it holds the file names for the icons of the classes, the skills and the heraldries,
and for [the small icons](#the-small-icons-of-the-quick-keys).

| | Collector's Edition (1.5C) | Steam |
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

## Item icons in the Collector's Edition

When the game starts, a loop goes through the table once. For each icon it:

- builds the path from the pattern and the name;
- loads the bitmap with the loader for interface art that treats pure green as transparent (1.5C `004027e0`);
- keeps the loaded icon under its icon number.

Nothing scales an icon when it is loaded.

- Every name ends in `.bmp`. 667 of the 671 names are different: one file is the icon of four numbers, and another file
  is the icon of two.
- A name is made of letters, digits, `_`, `.` and, in six names, `&`.
- 626 of the icons are 66 × 66 pixels, 28 are 33 × 33, and 17 are 66 wide and 33 high.
- - The icon numbers of the item records all lie in the table: 0 to 670. For a number outside the table, [the lock
  screen](../../systems/ui/lock-screen.md#in-the-collectors-edition) shows icon 34 (1.5C `0043f424`). Its file,
  `iconequipUNKNOWN.bmp`, is the one that four numbers share.
- Icon 35, `iconequipgoldframe.bmp`, is not an item. It is the frame that
  [the pack](../../systems/ui/pages-collectors.md#the-pack) puts over an item that is worn (1.5C `004e1fa0`).
- The three lockpicks have two icons each. One is 66 × 66. The other is 66 × 33 and is named in the field for the icon
  of a worn item.

## The icons of classes, skills and heraldries

[The character page](../../systems/ui/pages-collectors.md#the-character-page) draws these icons. Their names are stored
without `.bmp`.

- The first name in each table belongs to class 1, skill 0 and heraldry 0.
- The last name in the class table and the last name in the skill table are an empty golden frame. No character has it
  as a class or a skill.
- Every other class and skill has a second icon in grey. The file of the grey icon has `_bw` after the name.
- A class icon is 41 × 39 pixels, a skill icon 35 × 35, and a heraldry icon 25 × 36. Pure green is transparent.

Steam has none of the three tables. Its window has the icons of classes and skills in an atlas, at places that
[follow from the number](../../systems/ui/pages-steam.md#the-class-and-skill-window).

## The small icons of the quick keys

The Collector's Edition has eight quick keys for items and spells, and a panel that shows what is on them (1.5C
`004de9d0`). An item record names the small icon that stands for the item on that panel, at 0x26. The names are stored
without `.bmp`.

- Each number has a pair of names. The first is the icon in colour. The second is the icon in grey, which is shown for
  an item that has no charge left (1.5C `004dc7f0`).
- The two names of a pair differ at the end, `_clr` and `_bw`. Icon 0 is the exception: `magic_unknown_clr` is also its
  own grey icon.
- A small icon is 25 × 25 pixels. Its loader is the one without transparency (1.5C `004024e0`), so green is a colour
  like any other.
- The small icon numbers of the item records all lie in the table: 0 to 153. For a number outside the table the panel
  shows icon 0.

Steam has neither the pattern nor the names. Its action bar shows the large icons from its atlases instead.
Its install still has the folder `interface/spellicons`.

## Item icons in Steam

Steam has neither the pattern nor the names. It draws its item icons from three atlases of 1,024 × 768,
`interface_DL2012/ICONS_DL2012_MASTER_V0_Page_1.bmp` to `_Page_3.bmp`. Green areas of an atlas are transparent. The
three atlases are textures 1 to 3 in the Steam table of interface textures at `007881e8`. The Steam install still has
a folder `interface/icons`, but the program does not name it.

One routine draws an icon by its number (steam `004f8050`):

- An atlas has 252 icons, 18 in a row. Icon *n* is in atlas *n* / 252, counted from 0, in cell *n* mod 252 of that
  atlas.
- The cells are 54 pixels apart, both across and down. The icon is a square of 52 × 52 pixels that starts 2 pixels
  across and 2 pixels down in its cell.
- If the number gives an atlas that is not one of the three, the routine draws cell 0 of the first atlas.
- The icon numbers are the same as in the Collector's Edition: icon 503 is the Lockpicks in both. The atlases have no
  icons for worn items. Cell 34 shows a question mark, and so do cells 636 to 638, which in the Collector's Edition are
  the worn icons of the three lockpicks.
- [The lock screen](../../systems/ui/lock-screen.md#in-steam) draws the icon of the item record. For a number outside
  0 to 670 it draws icon 0 (steam `0044dc56`).

None of this is imported. `ui::SteamItemIcons` (`engine/ui/item_icons.h`) has the names of the atlases and the position
of each icon.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes this one, to `icons.odl`.

```sh
dltool import <game-dir> <out-dir>   # writes <out-dir>/icons.odl among others
dltool icons <out-dir>/icons.odl     # the path of each icon, by its number
```

The importer (`extract_icons`) finds the five tables without fixed addresses, each by the
pattern of its paths:

1. It looks for the string of the pattern. If an executable does not have the string, its table has no icons of that
   kind.
2. The code holds the address of that string in one or more places. For each place, the importer looks in the 32 bytes
   of code before it for the address of a table in the data. The table has to start with a pointer to a file name.
3. The loop ends with a compare and a jump back, in the 96 bytes of code after that place. The compare gives the number
   of names:
   - the loops over items, heraldries and small icons compare their offset into the table with the size of the table;
   - the loops over classes and skills compare their pointer with the end of the table.
4. The loop over the small icons holds the address of its pattern twice, once for the icon in colour and once for the
   grey icon. Before the second, the code names the table 4 bytes further on.
5. The import fails in these cases:
   - a loop names no such table, or does not end in that way;
   - two loops name two different tables;
   - a pointer in the table does not point to a file name;
   - for the small icons, the loop does not name the grey icons in that way, or the names do not come in pairs.

`odl::data::IconTable` reads the imported file.

### The imported file

`icons.odl` is little-endian. It has a 24-byte header, then six lists of names, each in the order of the numbers:

- the icons of the items;
- the icons of the classes;
- the icons of the skills;
- the icons of the heraldries;
- the small icons in colour;
- the small icons in grey.

The last two lists are equally long.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLO` |
| 0x04 | u32 | Format version, 3. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |

A list:

| Type | Meaning |
|---|---|
| u32 | Number of names, 4,096 at the most; 0 for Steam |
| names | Each name is a u8 with its length, then the name as the executable spells it, 64 characters at the most. The name of an item's icon has `.bmp`, the other names do not. The game's files differ from the names in letter case |

Imported files are original data and stay out of the repository.
