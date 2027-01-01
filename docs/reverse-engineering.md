# Reverse-engineering guide

## Rules

- Study the original executables to learn **what** the data means and **how** the game behaves. Write that down in
  `docs/` in your own words, then implement from your notes.
- Never paste decompiler output, disassembly or original data into the repository. Put scratch output in `local/`,
  which git ignores.
- With every address, say which executable it belongs to (`1.5C` or `steam`), because the addresses differ between
  the two.

## The executables

| Name | Release | File | Built | Notes |
|---|---|---|---|---|
| `1.5C` | Collector's Edition, version 1.5 | `dlords.exe` | February 2006 | 32-bit, Direct3D 9, not packed |
| `steam` | Steam, version 1.6M.2 | `DLSteamEdition.exe` | March 2016 | 32-bit, Direct3D 9, not packed; adds RakNet and Steamworks |

The original release of the game exists in several versions. Only the Collector's Edition was studied, so the docs
always name it. Script arguments, environment variables and identifiers cannot hold the name `1.5C`. There the name
is `collectors`.

Both executables contain many log and error strings. These strings are a good starting point for finding code.

One library that comes with the game was studied too, under the same rules. Each version of the game has its own
build of it:

| Name | File | Notes |
|---|---|---|
| `granny` | `granny2.dll` of the Collector's Edition, version 2.4.0.11 | For the textures compressed in the [Granny files](formats/gr2.md#compressed-textures) and for [how a curve is evaluated](systems/model-drawing.md#evaluating-a-track). Loads at `50000000` |
| `granny-steam` | `granny2.dll` of Steam, 494,592 bytes | For [the curves of the newest tag](formats/gr2.md#the-curves-of-the-newest-tag), which the older build does not read. Loads at `50000000` too |

## Setup

1. Install a JDK (21 or newer) and [Ghidra](https://github.com/NationalSecurityAgency/ghidra/releases). If Ghidra is
   not in `~/.local/opt/ghidra_12.2_PUBLIC`, set `GHIDRA_HOME` to its folder.
2. Import and analyse both executables once, into `local/ghidra`:

   ```sh
   "$GHIDRA_HOME/support/analyzeHeadless" local/ghidra dlords \
       -import "$DLORDS_COLLECTORS_DIR/dlords.exe" "$DLORDS_STEAM_DIR/DLSteamEdition.exe"
   ```

   This takes a few minutes. You can also open the project in the Ghidra GUI.
3. If you work on the Granny files, import the Granny library the same way. The two builds have the same file name,
   so put the Steam build in a folder of its own:

   ```sh
   "$GHIDRA_HOME/support/analyzeHeadless" local/ghidra dlords \
       -import "$DLORDS_COLLECTORS_DIR/granny2.dll"
   "$GHIDRA_HOME/support/analyzeHeadless" local/ghidra dlords/steam \
       -import "$DLORDS_STEAM_DIR/granny2.dll"
   ```

## Running scripts from the command line

`tools/ghidra/ghidra.sh <collectors|steam|granny|granny-steam> <Script> [args...]` runs a script on the analysed
program and prints only the script's output. The script cannot change the program. Each call takes a few seconds.
Only one call can use the project at a time. A second call prints nothing.

| Script | Arguments | Output |
|---|---|---|
| `StringRefs` | regex | Matching strings and the functions that reference them |
| `Xrefs` | addresses or function names | References to each |
| `Decompile` | addresses or function names | Decompiled C, for local reading only. The analysis has no function at the address of a routine that is reached only through a pointer. The script creates a function there for the run |
| `Disasm` | start and end address | The instructions in that range |
| `Emulate` | function, start address, length, output file | Runs the function in Ghidra's emulator and saves that memory range, for local use only |
| `TableRefs` | start address, length | For a table that the game indexes with a register: each function that addresses record 0, with the offsets that the function uses |
| `CallTree` | function, depth | The functions that the given function calls, and the functions that those call, each listed once with its size |
| `DecodeTexture` | width, height, flags, compressed file, output file | `granny` only: runs the library's own routine on the bytes of a compressed texture in Ghidra's emulator and saves the pixels. Use them to compare with the pixels of our reader. For local use only |
| `EmulateCalls` | function, address of a block, file of the block, file of calls, output file | Puts the block in memory and calls the function once for each line of the calls file. A line holds the words that the function finds on its stack, in hexadecimal. Saves the block afterwards. Use it to compare our own code with a routine of the game on inputs that we make up. The results are for local use only |

```sh
tools/ghidra/ghidra.sh steam StringRefs '\.PTH'
tools/ghidra/ghidra.sh steam Decompile 00533420 > local/re/pathmap.c
```

## Known pitfalls

- Many functions take arguments in registers, by a custom calling convention. The decompiler therefore often shows
  calls with missing parameters. Check the disassembly around the call with `Disasm`.
- Steam functions with local buffers end in a stack-cookie check. This check hides their return values from the
  decompiler. `Decompile` tells Ghidra to treat the check as a no-op.
- Some tables are not loaded from files. Very long routines of constant stores build them, and the decompiler gives up
  on such a routine. Read the routine with `Disasm` and get its result with `Emulate`. The importer must then be able
  to get the same result without Ghidra, as it does for the item table (see
  [formats/item-table.md](formats/tables/item-table.md)).
- Other tables, such as the levels of each segment, exist only as the arguments of calls that are spread over the cases
  of a switch. Do not read them out of the decompiler's text. Instead, run the routine once for each case, with every
  call replaced by a stub that notes its arguments. The importer's interpreter does this (see
  [formats/segment-table.md](formats/tables/segment-table.md#getting-the-table)). A stub has two jobs:
  - It has to take the arguments off the stack if the real routine would. The operand of the real routine's `RET` says
    whether it does.
  - It has to return an answer that keeps the caller on the path you are interested in.
- `Xrefs` only knows the references of analysed functions. A routine that is reached only through a pointer, such as
  the handler of a console command, is not an analysed function. What such a routine reads and writes is missing from
  the list. Decompile these routines before you say that nothing writes a value.
- If you search code by distance from an entry, two routines that follow each other closely can both seem to use a
  string. Read instruction by instruction and stop at the first `RET`.
- A string does not always have a zero byte before it. Constants and strings lie side by side, and the Steam
  executable has a number right up against `LOAD SEGMENT: %d TERRAIN BEGIN`. Strings start on four-byte boundaries.
  This is another way to tell a whole string from the end of a longer one.
- You cannot recognise a routine without strings by the size of the numbers it is given. For example, the Steam loader
  passes 1024 to the routine that reads the model of the sky, and 1024 could just as well be a view distance.
  Recognise the routine by something it has to do, such as the routines it calls (see step 7 in
  [formats/segment-table.md](formats/tables/segment-table.md#getting-the-table)).
- You can run a routine that works from the game's objects without having those objects. Point the things it loads at
  unmapped addresses. The address of the read that fails tells you which object the routine wanted and which field. Put
  the value there and run the routine again. To learn which global a result goes to, feed in numbers that cannot be
  mistaken for each other. The importer finds where the player arrives this way (see steps 8 to 12 in
  [formats/segment-table.md](formats/tables/segment-table.md#getting-the-table)).
- You can read what a routine passes to Direct3D without a device. Leave the device's pointer at zero and map the first
  page of memory. The pointers that the routine follows then all read as zero, so the call of a method of the device
  goes to address 0. Take that call for the method and read its arguments from the stack. A method of a COM object
  takes its arguments off the stack itself. The importer reads the colour of the fog this way (see steps 13 to 16 in
  [formats/segment-table.md](formats/tables/segment-table.md#getting-the-table)).
- An executable has no list of where its routines start. To find the routine around an instruction, take the addresses
  below the instruction that some `CALL` targets, and run from each of them. The entry of the routine is the first of
  these addresses from which a run arrives at the instruction. A run from an address inside the routine also arrives
  there, so do not take the nearest address. The importer finds the frame routine this way, from the frame routine's
  call of the colour routine (see step 17 in
  [formats/segment-table.md](formats/tables/segment-table.md#getting-the-table)).
- Text from `D6STRING.DAT` does not show up as strings in the code. The loader (1.5C `004450e0`) keeps one pointer per
  string in arrays, with one array for each block of string numbers. The code refers to those pointers. To name a
  pointer, find its array in the loader. Strings 5000 onwards hold most labels and messages. Their pointers start at
  1.5C `031171a0` and steam `0334eca0`, four bytes apart. To learn what a field means, the quickest way is to find a
  routine that prints the field next to such a label.
- Fields of a structure that is reached through a pointer have no cross-references, so `Xrefs` cannot find the code
  that reads them. Disassemble the code section with `objdump` and search for the field's offset next to the offsets of
  the neighbouring fields.
- A file can be larger than what its loader reads. The rest is often what the developers' editor kept beside the data.
  For example, `EVENTS.DCL` goes on with a description of every event and a name for every argument, which say more
  than the code does. Compare the number of bytes a loader reads with the file size.
- The easiest way to find a loader is from the extension that it appends to a name. Extensions are too short for Ghidra
  to define them as strings, so `StringRefs` misses them. Find the bytes in the executable and give `Xrefs` their
  address.
- The same routine rarely decompiles to the same shape in both versions. To compare the two, split both by switch case,
  replace addresses and variable names with placeholders and diff the result. Struct sizes differ between the versions,
  so you have to map them first.
