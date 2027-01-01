# The encounter table

The executables hold the tables from which the game spawns [creatures around the player at
random](../../systems/random-encounters.md): which table of monsters a place has, the
monsters of each table, the boxes that keep such creatures out, and the order in which
they take their places. No file of the install has them.

| Table | 1.5C | Steam | Read by (1.5C, Steam) |
|---|---|---|---|
| [The order of the cells](#the-order-of-the-cells) | `006145c0` | `00757d18` | `00464540`, `0047a870` |
| [The boxes where none is put](#the-boxes) | `00614fc8` | `00758720` | `00463540`, `004796a0` |
| [The boxes where no encounter starts](#the-boxes) | `00615028` | `00758780` | `00463690`, `00479840` |
| [The table of each block of the overworld](#the-table-of-a-place) | `006150c8` | `00758820` | `00463350`, `00479430` |
| [The table of each level](#the-table-of-a-place) | `006154c8` | `00758c20` | `00463350`, `00479430` |
| [The tables of monsters](#the-tables) | `00615ef0` | `00759648` | `00464540`, `0047a870` |
| [The tables of monsters of the water](#the-tables) | `0061467c` | `00757dd8` | `00464540`, `0047a870` |

## The boxes

Two lists of boxes, of the same layout. A list ends at a record whose segment is −1.

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | Segment |
| 4 | i32 | Level, counted from 1; −1 for a place outside every level |
| 8 | 3 floats | The low corner: x, y, z |
| 20 | 3 floats | The high corner |

The corners are in cells of 1024 world units from the origin of the level, or of the world
outside every level. A position is in the box from the low corner on and below the high
one, on each axis.

- **No encounter starts** while the player is in a box of the first list: four boxes, all
  on the overworld.
- **None is put** at a spot in a box of the second: one on the overworld, one in level 1 of
  segment 45.

## The table of a place

A table has a number, and 0 stands for none.

**On the overworld**, segment 0, each of the 16 × 16
[blocks of the terrain](../terrain.md#units-and-axes) has its table: 256 numbers of four bytes,
row after row from the highest z down, each row from the lowest x up, which is the way the
map of the world is drawn. The game divides the position by 1024 and then by 128, both
towards zero. Nine blocks have no table.

**Elsewhere**, and on the overworld past its blocks, a list gives it: 64 records of 40
bytes, ending at one whose segment is −1.

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | Segment |
| 4 | i32 | Level, counted from 1; −1 for every level of the segment and the outside of them |
| 8 | i32 | Table |
| 12 | i32 | Not 0 where the record counts only inside the box that follows. 0 in every record |
| 16 | 6 × i32 | That box, in cells: the low corner, then the high one |

The last record that fits the place counts, so a segment's record for every level comes
first and those of single levels after it.

- Segments 1, 2, 3 and 34 have [encounters turned on](segment-table.md#the-random-encounters)
  and no table: the Collector's Edition spawns no creatures at random there, and the Steam
  release only [those of the water](../../systems/random-encounters.md#the-steam-release) of
  segment 1.
- The list names a level 1 of segments 32 and 33 and two levels of segment 39. The game
  [loads no level](segment-table.md#the-segments) of those three.
- No place has table 13. [Opcode 104](scene-tables.md#event-scripts-eventsdcl-and-eventscod)
  of an event writes a table into the records of the player's segment (`00463310`, Steam
  `004793d0`), and events of segment 49 give tables 12 and 13 that way.

A saved game holds the whole list as it stands (`00516dc0`, Steam `0053c540`). The routines
that read one back (`005177e0` and `00518aa0`, Steam `0053afa0` and `0053cec0`) take record
after record up to the third of segment 50, which ends the list, and put back the tables of
segments 45 and 49 alone (`00517760`, Steam `0053a3f0`).

## The tables

46 tables of the land, numbered from 0, each of six rows of three monsters: the common one,
the uncommon one and the rare one, as two-byte numbers of
[`D6MONS.DAT`](data-tables.md#d6monsdat) with 0 for none. Then, apart, three tables of the
water with four rows each. [How a row and a column are drawn](../../systems/random-encounters.md#which-monster)
is with the routine.

- Tables 0, 2 and 3 are empty. The game never draws from table 0; 2 and 3 are those of
  segments 32 and 33.
- Table 12 has no common monster, so six encounters in ten come to nothing there.
- A monster's number is also that of its name in `mname.dat`.

The Steam release has the same tables but for 14 to 17 and 20, where it has others in place
of seven monsters. One row of table 15 keeps monster 523.

| 1.5C | Steam |
|---|---|
| 445 | 406 |
| 457 | 485 |
| 523 | 398 |
| 539 | 392 |
| 540 | 391 |
| 707 | 401 |
| 763 | 395 |

Everything else on this page is the same in both.

## The order of the cells

25 numbers of four bytes: the cells of a square of five by five, in the order the creatures
of an encounter take them. A cell's number is its column plus five times its row. The order
is a spiral that starts at the middle, cell 12, goes to 13 and turns through 18, 17, 16, 11,
6, 7, 8, 9 and so on outwards, to end at 4.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these tables, to
`encounters.odl`.

```sh
dltool import <game-dir> <out-dir>                      # writes <out-dir>/encounters.odl among others
dltool encounters <out-dir>/encounters.odl [mname.dat]  # the cells, the boxes, the tables of the places and of monsters
```

With `mname.dat` each monster is printed with its name.

The importer (`extract_encounters`) finds the tables without fixed addresses:

1. It looks through the whole executable for 25 numbers of four bytes in a row that name
   each cell from 0 to 24 once. That is the order of the cells.
2. It takes the routines that name the address of that order, or of its second entry as
   the Steam release does.
3. The routine that spawns the creatures is the one of them that reads two tables of
   two-byte entries by an index, and that calls a routine which goes through a list of
   boxes, and one which goes through a list of places and reads a grid of 256 tables by an
   index. Those are the boxes where none is put, the list of the levels and the tables of
   the blocks.
4. The boxes where no encounter starts are the one other list of boxes that the routines
   called by a caller of that routine go through.
5. Of the two tables of two-byte entries, the one that starts with an empty table is that
   of the land, and the other that of the water. The tables of the land are one more than
   the highest number that the blocks and the list name.

An executable where this finds nothing stops the import, and so does a record of the list
with a box of its own, which the importer does not know.

`odl::data::EncounterTable` reads the imported file. [What it
answers](../../systems/random-encounters.md#what-the-code-here-does) is with the routine.

### The imported file

`encounters.odl` is little-endian: a 24-byte header, then the tables.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLN` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the tables came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |

Then, in this order:

| Type | Meaning |
|---|---|
| 25 × u8 | The cells in the order they are taken |
| u32, boxes | Number of boxes where no encounter starts, 256 at the most, then the boxes |
| u32, boxes | The same for the boxes where none is put |
| 256 × u8 | The table of each block of the overworld |
| u32 | Number of records of the list of levels, 1024 at the most |
| u32 | Number of tables of the land, 256 at the most |
| records | The list of levels |
| tables | The tables of the land, 18 × u16 each: row after row, three monsters to a row |
| 3 tables | The tables of the water, 12 × u16 each |

A box:

| Type | Meaning |
|---|---|
| u8 | Segment |
| u8 | Level, 0 for a place outside every level |
| 6 × f32 | The low corner and the high corner, in cells |

A record of the list of levels:

| Type | Meaning |
|---|---|
| u8 | Segment |
| u8 | Level, 0 for every level of the segment |
| u8 | Table |

Imported files are original data and stay out of the repository.
