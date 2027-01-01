# Reverse-engineering guide

## Rules

- Study the original executables to learn **what** the data means and **how** the game
  behaves. Write that down in `docs/` in your own words, then implement from the notes.
- Never paste decompiler output, disassembly or original data into the repository. Scratch
  output belongs in `local/`, which is git-ignored.
- Record addresses with the executable they belong to (`1.5C` or `steam`), since the two
  differ.

## The executables

| Name | Release | File | Built | Notes |
|---|---|---|---|---|
| `1.5C` | Collector's Edition, version 1.5 | `dlords.exe` | February 2006 | 32-bit, Direct3D 9, not packed |
| `steam` | Steam Edition, version 1.6M.2 | `DLSteamEdition.exe` | March 2016 | 32-bit, Direct3D 9, not packed; adds RakNet and Steamworks |

The original release exists in several versions and only the Collector's Edition was
studied, so the docs always name it. Where a name cannot hold `1.5C`, as in script
arguments, environment variables and identifiers, it is `collectors`.

Both keep many log and error strings, which make good anchors for finding code.

One library that comes with the game was studied too, under the same rules, in the build
of each release:

| Name | File | Notes |
|---|---|---|
| `granny` | `granny2.dll` of the Collector's Edition, version 2.4.0.11 | For the textures compressed in the [Granny files](formats/gr2.md#compressed-textures) and for [how a curve is evaluated](systems/model-drawing.md#a-track-at-a-time). Loads at `50000000` |
| `granny-steam` | `granny2.dll` of the Steam release, 494,592 bytes | For [the curves of the newest tag](formats/gr2.md#the-curves-of-the-newest-tag), which the older build does not read. Loads at `50000000` too |

## Setup

1. Install a JDK (21 or newer) and [Ghidra](https://github.com/NationalSecurityAgency/ghidra/releases).
   Set `GHIDRA_HOME` if it is not in `~/.local/opt/ghidra_12.2_PUBLIC`.
2. Import and analyse both executables once, into `local/ghidra`:

   ```sh
   "$GHIDRA_HOME/support/analyzeHeadless" local/ghidra dlords \
       -import "$DLORDS_COLLECTORS_DIR/dlords.exe" "$DLORDS_STEAM_DIR/DLSteamEdition.exe"
   ```

   This takes a few minutes. The project can also be opened in the Ghidra GUI.
3. Only for work on the Granny files, import the Granny library the same way. The two
   builds have the same file name, so the Steam release's goes in a folder of its own:

   ```sh
   "$GHIDRA_HOME/support/analyzeHeadless" local/ghidra dlords \
       -import "$DLORDS_COLLECTORS_DIR/granny2.dll"
   "$GHIDRA_HOME/support/analyzeHeadless" local/ghidra dlords/steam \
       -import "$DLORDS_STEAM_DIR/granny2.dll"
   ```

## Querying from the command line

`tools/ghidra/ghidra.sh <collectors|steam|granny|granny-steam> <Script> [args...]` runs a
script read-only against the analysed program and prints only the script's output. Each call
takes a few seconds. Only one call can use the project at a time: a second one prints
nothing.

| Script | Arguments | Output |
|---|---|---|
| `StringRefs` | regex | Matching strings and the functions that reference them |
| `Xrefs` | addresses or function names | References to each |
| `Decompile` | addresses or function names | Decompiled C, for local reading only. An address that the analysis has no function at, a routine reached only through a pointer, is made one for the run |
| `Disasm` | start and end address | The instructions in that range |
| `Emulate` | function, start address, length, output file | Runs the function in Ghidra's emulator and saves that memory range, for local use only |
| `TableRefs` | start address, length | For a table the game indexes with a register: each function that addresses record 0, with the offsets it uses |
| `CallTree` | function, depth | The functions it calls and those they call, each once with its size |
| `DecodeTexture` | width, height, flags, compressed file, output file | `granny` only: runs the library's own routine on the bytes of a compressed texture in Ghidra's emulator and saves the pixels, for comparing with the reader's. For local use only |
| `EmulateCalls` | function, address of a block, file of the block, file of calls, output file | Puts the block in memory and calls the function once for each line of the calls file, which holds the words the function finds on its stack, in hexadecimal. Saves the block afterwards. For comparing code of our own with a routine of the game on inputs of our making; the results are for local use only |

```sh
tools/ghidra/ghidra.sh steam StringRefs '\.PTH'
tools/ghidra/ghidra.sh steam Decompile 00533420 > local/re/pathmap.c
```

## Known pitfalls

- Many functions take arguments in registers with a custom convention, so the decompiler
  often shows calls with missing parameters. Check the disassembly around the call with
  `Disasm`.
- Steam functions with local buffers end in a stack-cookie check, which hides their return
  values from the decompiler. `Decompile` tells Ghidra to treat that check as a no-op.
- Some tables are not loaded from files but built by very long routines of constant stores,
  which the decompiler gives up on. Read them with `Disasm` and get their result with
  `Emulate`. The importer must then be able to get the same result without Ghidra, as it
  does for the item table; see [formats/item-table.md](formats/tables/item-table.md).
- Other tables exist only as the arguments of calls, spread over the cases of a switch,
  such as the levels of each segment. Do not read them out of the decompiler's text: run the
  routine once for each case with every call replaced by a stub that notes its arguments.
  The importer's interpreter does this; see
  [formats/segment-table.md](formats/tables/segment-table.md#getting-the-table). The stub has to
  take the arguments off the stack when the real routine would, which the operand of that
  routine's `RET` tells, and has to answer what keeps the caller on the path of interest.
- `Xrefs` knows the references of analysed functions alone. A routine that is reached only
  through a pointer, such as the handler of a console command, is not one, and what it reads
  and writes is missing from the list. Decompile those before saying that nothing writes a
  value.
- Two routines that follow each other closely can both seem to use a string when code is
  searched by distance from an entry. Read instruction by instruction and stop at the
  first `RET`.
- A string is not always preceded by a zero byte. Constants and strings lie side by side,
  and the Steam executable has a number right up against `LOAD SEGMENT: %d TERRAIN BEGIN`.
  Strings start on four-byte boundaries, which is the other way to tell a whole string
  from the end of a longer one.
- A routine without strings cannot be told by the size of the numbers it is given: the Steam
  loader passes 1024 to the routine that reads the model of the sky, a number as good as a
  view distance. Tell it by something it has to do, such as the routines it calls; see step
  7 in [formats/segment-table.md](formats/tables/segment-table.md#getting-the-table).
- A routine that works from the game's objects can still be run without them. Point what it
  loads at unmapped addresses: the address of the read that fails tells which object it
  wanted and which field. Put the value there and run it again. To learn which global a
  result goes to, feed in numbers that cannot be mistaken for each other. The importer finds
  where the player arrives this way; see steps 8 to 12 in
  [formats/segment-table.md](formats/tables/segment-table.md#getting-the-table).
- What a routine hands to Direct3D can be read without a device. Leave the device's pointer
  at zero and map the first page of memory: the pointers the routine follows all read as
  zero, and the call of the device's method names a routine at address 0. Take that call
  for the method and read its arguments from the stack; a method of a COM object takes them
  off itself. The importer reads the colour of the fog this way; see steps 13 to 16 in
  [formats/segment-table.md](formats/tables/segment-table.md#getting-the-table).
- An executable has no list of where its routines start. To find the routine around an
  instruction, take the addresses below it that some `CALL` targets and run from each: the
  first of them from which a run arrives at the instruction is the entry. An address inside
  the routine also arrives there, so do not take the nearest. The importer finds the frame
  routine this way from its call of the colour routine; see step 17 in
  [formats/segment-table.md](formats/tables/segment-table.md#getting-the-table).
- Text from `D6STRING.DAT` does not show up as strings in the code. The loader (1.5C
  `004450e0`) keeps one pointer per string in arrays, a block of string numbers each, and
  code refers to those pointers. To name one, find its array in the loader. Strings 5000
  onwards, which hold most labels and messages, start at 1.5C `031171a0` and steam
  `0334eca0`, four bytes apart. A routine that prints a field next to such a label is the
  quickest way to learn what the field means.
- Fields of a structure reached through a pointer have no cross-references, so `Xrefs`
  cannot find their readers. Disassemble the code section with `objdump` and search for the
  field's offset next to the offsets of its neighbours.
- A file can be larger than what its loader reads. The rest is often what the developers'
  editor kept beside the data: `EVENTS.DCL` goes on with a description of every event and a
  name for every argument, which say more than the code does. Compare the bytes a loader
  reads with the file size.
- A loader is easiest to find from the extension it appends to a name. Extensions are too
  short for Ghidra to define as strings, so `StringRefs` misses them: find the bytes in the
  executable and give `Xrefs` their address.
- The same routine rarely decompiles to the same shape in both releases. To compare them,
  split both by switch case, replace addresses and variable names with placeholders and diff
  the result; struct sizes differ between the releases and have to be mapped first.
