# The sky-model table

In Steam the game draws [a model of the sky](../../systems/sky-drawing.md#steams-sky-models) behind the
stars, the moon and the clouds. The clock and the weather decide which model it draws. The Steam executable holds the
names of those models in a separate table. The Collector's Edition has no such table and no such models.

In Steam the table is at `0078b080`. It has 20 pointers to file names in the install's `grn_model` folder: four for each
of five skies. The routine that chooses a model reads the pointer at `weather + 4 × sky` (`00533680`).

| Sky | Shown |
|---|---|
| 0 | By day |
| 1 | At dusk |
| 2 | At night |
| 3 | Never: the routine cannot choose it. Its four names are the same as for dusk |
| 4 | Under [the red sky](../../systems/terrain-drawing.md#the-red-sky) |

The weather goes from 0, fair, to 3, overcast. The 20 entries name eight files. The folder has a ninth dome that no
entry names. Under the red sky every weather uses the same model.

The table ends where the next value in the executable is not a pointer to a name.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these names, to `sky_models.odl`.

```sh
dltool import <game-dir> <out-dir>              # writes <out-dir>/sky_models.odl among others
dltool skymodels <out-dir>/sky_models.odl       # a line for each sky: its number and its four files
```

The importer (`extract_sky_models`) finds the table without fixed addresses:

1. It looks through the code for the number 1,800, and for the routines around each place that names this number. 1,800
   is the time on the clock at which dusk starts, written as hours times 100 plus minutes.
2. It follows each of these routines and keeps the one that also compares with 600 and 2,000, the times at which day and
   night start.
3. That routine reads several tables by an index. The first of them whose entries point to plain file names of models is
   the sky table. The table ends at the first entry that does not.
4. There have to be four names for each sky. Anything else stops the import.

An executable without such a routine gives an empty table. The Collector's Edition does.

`odl::data::SkyModelTable` reads the imported file, and `odl::sky` holds [the rules that
choose among its models](../../systems/sky-drawing.md#what-this-engine-does).

### The imported file

`sky_models.odl` is little-endian: a 28-byte header, then the file names sky by sky. Each sky has four names, in the
order of the weather.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLY` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of skies, 64 at the most; 0 for the Collector's Edition, which has no models of the sky |

A name:

| Type | Meaning |
|---|---|
| u8 | Length of the file name |
| chars | File name as the executable spells it |

Imported files are original data and stay out of the repository.
