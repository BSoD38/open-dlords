# The encounter table

The game spawns [creatures around the player at random](../../systems/random-encounters.md). The tables it does this
from are in the executables, and no file of the install has them. They say:

- which table of monsters a place has;
- the monsters of each table;
- the boxes that keep such creatures out;
- the order in which the creatures take their places.

| Table | 1.5C | Steam | Read by (1.5C, Steam) |
|---|---|---|---|
| [The order of the cells](#where-creatures-stand) | `006145c0` | `00757d18` | `00464540`, `0047a870` |
| [The boxes where none is put](#areas-without-encounters) | `00614fc8` | `00758720` | `00463540`, `004796a0` |
| [The boxes where no encounter starts](#areas-without-encounters) | `00615028` | `00758780` | `00463690`, `00479840` |
| [The table of each block of the overworld](#which-table-a-place-has) | `006150c8` | `00758820` | `00463350`, `00479430` |
| [The table of each level](#which-table-a-place-has) | `006154c8` | `00758c20` | `00463350`, `00479430` |
| [The tables of monsters](#the-tables-of-monsters) | `00615ef0` | `00759648` | `00464540`, `0047a870` |
| [The tables of monsters of the water](#the-tables-of-monsters) | `0061467c` | `00757dd8` | `00464540`, `0047a870` |

## Areas without encounters

There are two lists of boxes with the same layout. A list ends at a record whose segment is −1.

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | Segment |
| 4 | i32 | Level, counted from 1; −1 for a place outside every level |
| 8 | 3 floats | The low corner: x, y, z |
| 20 | 3 floats | The high corner |

The corners are in cells of 1024 world units. They are measured from the origin of the level, or, outside every level,
from the origin of the world. On each axis, a position is in the box if it is at or above the low corner and below the
high corner.

- **No encounter starts** while the player is in a box of the first list. The list has four boxes, all on the overworld.
- **No creature is put** at a spot in a box of the second list. The list has one box on the overworld and one in level 1
  of segment 45.

## Which table a place has

Each table of monsters has a number, and the number 0 stands for no table. A place gets its table number in one of two
ways.

**On the overworld**, segment 0, each of the 16 × 16 [blocks of the terrain](../terrain.md#units-and-axes) has its own
table. The executables hold 256 numbers of four bytes, one per block:

- The rows go from the highest z down.
- Each row goes from the lowest x up. This is the way the map of the world is drawn.

To find the block, the game divides the position by 1024 and then by 128, both times rounding towards zero. Nine blocks
have no table.

**Elsewhere**, and on the overworld outside its blocks, a list gives the table. The list has 64 records of 40 bytes and
ends at a record whose segment is −1.

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 | Segment |
| 4 | i32 | Level, counted from 1; −1 for every level of the segment and the outside of them |
| 8 | i32 | Table |
| 12 | i32 | Not 0 if the record counts only inside the box that follows. 0 in every record |
| 16 | 6 × i32 | That box, in cells: the low corner, then the high one |

The last record that fits the place counts. For this reason a segment's record for every level comes first, and the
records for single levels come after it.

- Segments 1, 2, 3 and 34 have [encounters turned on](segment-table.md#the-random-encounters) but no table. The
  Collector's Edition spawns no creatures at random in these segments. Steam spawns only
  [creatures of the water](../../systems/random-encounters.md#the-steam-version), in segment 1.
- The list names a level 1 of segments 32 and 33, and two levels of segment 39. The game
  [loads no level](segment-table.md#the-segments) of these three segments.
- No place has table 13 from the start. An event can write a table into the records of the player's segment with
  [opcode 104](scene-tables.md#event-scripts-eventsdcl-and-eventscod) (`00463310`, Steam `004793d0`). Events of
  segment 49 give tables 12 and 13 in this way.

A saved game holds the whole list as it is at that moment (`00516dc0`, Steam `0053c540`). On loading, the game reads
record after record up to the third record of segment 50, which ends the list (`005177e0` and `00518aa0`, Steam
`0053afa0` and `0053cec0`). It puts back only the tables of segments 45 and 49 (`00517760`, Steam `0053a3f0`).

## The tables of monsters

There are 46 tables of the land, numbered from 0. Each table has six rows of three monsters: the common one, the
uncommon one and the rare one. A monster is a two-byte number of a record of [`D6MONS.DAT`](data-tables.md#monsters-d6monsdat),
with 0 for no monster. Apart from these there are three tables of the water, with four rows each.
[Which monster](../../systems/random-encounters.md#which-monster) describes how the game draws a row and a column.

- Tables 0, 2 and 3 are empty. The game never draws from table 0. Tables 2 and 3 are those of segments 32 and 33.
- Table 12 has no common monster, so six encounters in ten produce nothing there.
- A monster's number is also that of its name in `mname.dat`.

Steam differs only in tables 14 to 17 and 20, where it has other monsters in place of seven of the Collector's Edition.
One row of table 15 keeps monster 523.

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

## Where creatures stand

This is a list of 25 numbers of four bytes. They are the cells of a square of five by five, in the order in which the
creatures of an encounter take them. The number of a cell is its column plus five times its row. The order is a spiral:
it starts at the middle, cell 12, goes to 13, turns through 18, 17, 16, 11, 6, 7, 8, 9 and so on outwards, and ends
at 4.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these tables, to
`encounters.odl`.

```sh
dltool import <game-dir> <out-dir>                      # writes <out-dir>/encounters.odl among others
dltool encounters <out-dir>/encounters.odl [mname.dat]  # the cells, the boxes, the tables of the places and of monsters
```

With `mname.dat`, the tool prints the name of each monster.

The importer (`extract_encounters`) finds the tables without fixed addresses:

1. It searches the whole executable for 25 numbers of four bytes in a row that name each cell from 0 to 24 once. These
   numbers are the order of the cells.
2. It takes the routines that name the address of that order, or the address of its second entry, as the Steam routines
   do.
3. Among these routines, the one that spawns the creatures is the one that does all of this:
   - it reads two tables of two-byte entries by an index;
   - it calls a routine that goes through a list of boxes;
   - it calls a routine that goes through a list of places and reads a grid of 256 tables by an index.

   The boxes are those where no creature is put. The list of places is the list of the levels, and the grid holds the
   tables of the blocks.
4. A routine that calls the spawning routine also calls other routines. The only other list of boxes that these go
   through is the list of boxes where no encounter starts.
5. The importer has two tables of two-byte entries. The one that starts with an empty table is that of the land, and the
   other is that of the water. The number of tables of the land is one more than the highest number that the blocks and
   the list name.

The import stops if this finds nothing in an executable. It also stops if a record of the list has a box of its own,
which the importer does not know.

`odl::data::EncounterTable` reads the imported file.
[What this engine does](../../systems/random-encounters.md#what-this-engine-does) describes what this class
answers.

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
| u32, boxes | The same for the boxes where no creature is put |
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
