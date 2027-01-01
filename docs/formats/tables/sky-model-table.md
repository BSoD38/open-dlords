# The sky-model table

The Steam release draws [a model of the sky](../../systems/sky-drawing.md#the-steam-releases-sky-of-models)
behind the stars, the moon and the clouds, and chooses it by the clock and the weather. Its
executable holds the names of those models in a table of their own. The Collector's Edition
has no such table and no such models.

In the Steam release the table is at `0078b080`: 20 pointers to file names of the install's
`grn_model` folder, four for each of five skies. The routine that chooses a model
(`00533680`) reads the pointer at `weather + 4 × sky`.

| Sky | Shown |
|---|---|
| 0 | By day |
| 1 | At dusk |
| 2 | At night |
| 3 | Never: the routine has no way to it. Its four names are those of the dusk |
| 4 | Under [the red sky](../../systems/terrain-drawing.md#the-red-sky) |

The weather goes from 0, fair, to 3, overcast. The 20 entries name eight files; a ninth dome
of the folder is in no entry. Under the red sky every weather has the same model.

What follows the table in the executable is not a pointer to a name, which is how its end is
known.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these names, to `sky_models.odl`.

```sh
dltool import <game-dir> <out-dir>              # writes <out-dir>/sky_models.odl among others
dltool skymodels <out-dir>/sky_models.odl       # a line for each sky: its number and its four files
```

The importer (`extract_sky_models`) finds the table without fixed addresses:

1. It looks through the code for the number 1,800, the clock at which the dusk starts, as
   hours times 100 plus minutes, and for the routines around each place it is named.
2. It follows each such routine and keeps the one that also compares with 600 and 2,000,
   where the day and the night start.
3. Of the tables which that routine reads by an index, the first whose entries point to
   plain file names of models is the table. It ends at the first entry that does not.
4. The names have to be four for each sky; anything else stops the import.

An executable without such a routine gives an empty table: the Collector's Edition does.

`odl::data::SkyModelTable` reads the imported file, and `odl::sky` holds [the rules that
choose among its models](../../systems/sky-drawing.md#what-the-code-here-does).

### The imported file

`sky_models.odl` is little-endian: a 28-byte header, then the file names sky by sky, four to
a sky in the order of the weather.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLY` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of skies, 64 at the most; 0 for a release without models of the sky |

A name:

| Type | Meaning |
|---|---|
| u8 | Length of the file name |
| chars | File name as the executable spells it |

Imported files are original data and stay out of the repository.
