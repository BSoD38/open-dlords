# The item-model table

Items that lie in the world have models. These models are not in the [model table](model-table.md), which is for props.
The executable holds a separate table for them, and the record of an item names its model by number
([item-table.md](item-table.md#record-layout-in-the-executable)).

In the Collector's Edition the table is at `00622800`: 1,216 records of 84 bytes.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[80] | File name of the model, in the install's `grn_model` folder |
| 0x50 | f32 | Scale |

Record 0 is empty and means "no model". Every other record names a file that both installs have. The scales go from 2 to
65.5. The table is the same in the Collector's Edition and in Steam.

The game loads a model the first time something asks for it (`0050e000`). It reads the model's scale through the address
of the scale field in record 0 (`0050e190`). The routine that puts an item into the world refuses a model number of
1,216 or more (`0050e1b0`).

Every item that exists has a model in this table. The items of the Collector's Edition use 618 of the models, and the
items of Steam use 619.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these models, to `item_models.odl`.

```sh
dltool import <game-dir> <out-dir>              # writes <out-dir>/item_models.odl among others
dltool itemmodels <out-dir>/item_models.odl     # every model: its number, file and scale
```

The importer (`extract_item_models`) finds the table as it finds the
[model table](model-table.md#getting-the-table), without fixed addresses:

1. It looks for the string `DAKGRANNY_MAX_ITEMMODELS EXCEEDED`. The loader reports this string when a model number is
   past the room it has. The importer then looks for the routine that references the string.
2. It runs that routine in the importer's x86 interpreter for one number after another, and notes the file name that
   each number is loaded by. The table ends at the first number after 0 that has no name, or where the loader reports
   that it is out of room.
3. A routine that calls the loader has to compare a number with the number of models found. The routine that makes an
   item does this.
4. It looks for the name of model 1 in the executable, and takes the place where all the names lie 84 bytes apart. The
   code has to name the address of the scale of record 0 there.
5. Each model has to have a plain file name and a scale above 0. The import then checks that the model of every item is
   in the table.

`odl::data::ItemModelTable` reads the imported file.

### The imported file

`item_models.odl` is little-endian: a 28-byte header, then the models in order of their number.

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
