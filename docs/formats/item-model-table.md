# The item-model table

The models that items lie in the world as are not in the [model table](model-table.md) of
the props. The executable holds a table of their own for them, and an item's record names
one by its number ([item-table.md](item-table.md#record-layout-in-the-executable)).

In the Collector's Edition the table is at `00622800`: 1,216 records of 84 bytes.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[80] | File name of the model, in the install's `grn_model` folder |
| 0x50 | f32 | Scale |

Record 0 is empty: it stands for no model. Every other record names a file that both
installs have. The scales go from 2 to 65.5. The table is the same in both releases.

The game loads a model of the table the first time something asks for it (`0050e000`) and
reads its scale by the address of that field in record 0 (`0050e190`). The routine that
makes an item lie in the world (`0050e1b0`) refuses a number of 1,216 or more.

Every item that exists has a model here, and 618 of the models are used by an item of the
Collector's Edition, 619 by one of the Steam release.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these models, to
`item_models.odl`.

```sh
dltool import <game-dir> <out-dir>              # writes <out-dir>/item_models.odl among others
dltool itemmodels <out-dir>/item_models.odl     # every model: its number, file and scale
```

The importer (`extract_item_models`) finds the table as it finds the
[model table](model-table.md#getting-the-table), without fixed addresses:

1. It looks for the string `DAKGRANNY_MAX_ITEMMODELS EXCEEDED`, which the loader reports
   when a number is past the room it has, and for the routine that references it.
2. It runs that routine in the importer's x86 interpreter for one number after another and
   notes the file name each is loaded by. The first number after 0 without a name ends the
   table; so does the loader's report that it is out of room.
3. A routine that calls the loader has to compare a number with the number of models found,
   as the routine that makes an item does.
4. It looks for the name of model 1 in the executable and takes the place where all the
   names lie 84 bytes apart. The code has to name the address of the scale of record 0
   there.
5. Each model has to have a plain file name and a scale above 0. The import then checks
   that every item's model is one of the table.

`odl::data::ItemModelTable` reads the imported file.

### The imported file

`item_models.odl` is little-endian: a 28-byte header, then the models in order of their
number.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLW` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of models |

A model:

| Type | Meaning |
|---|---|
| u8 | Length of the file name, 0 for a number without a model |
| chars | File name as the executable spells it |
| f32 | Scale |

Imported files are original data and stay out of the repository.
