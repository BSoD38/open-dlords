# Survey of formats not yet decoded

First observations only. Anything marked *guess* comes from file sizes and hex dumps and still
needs confirming in Ghidra.

## Levels

A level is a set of files sharing one stem in the install root, for example `moors79.*`. The
The Collector's Edition has 40 levels; the Steam release has the same 40, byte-identical, plus `bsp_blank` and
`camtestA01`.

| Extension | Largest | Notes |
|---|---|---|
| `.bsp` | 11.2 MiB | Geometry. Starts with a table of u32 offsets, so probably a lump directory |
| `.twd` | 17.3 MiB | The largest file of most levels |
| `.lf`, `.lfs` | 1.5 MiB | Always the same size as each other |
| `.ls`, `.lss` | 2.9 MiB, 0.6 MiB | |
| `.lgt` | 16 KiB | Lights (*guess* from the name) |
| `.nvs` | 26 KiB | |
| `.bol` | 25 KiB | Starts with a u32 count |
| `.int` | 12 KiB | Descending u32 ids at the start |
| `.l2n` | 59 KiB | |
| `.rgb` | 4 KiB | |
| `.db` | 3 KiB | Not present for every level; most differ between the releases |

`bsp_blank` is the smallest possible level (a 2,788-byte `.bsp`), which makes it a good first
target for working out each header.

Each level also has scene tables numbered by level slot, `D6BOUNnn`, `D6LINKnn`, `D6SPECnn`,
`D6SWITnn`, `D6TRAPnn`, `D6TRIGnn` (`.DAT`, 64 slots each; boundaries, links, specials,
switches, traps, triggers by name). They sit in the install root in the Collector's Edition and in
`SceneData/` in the Steam release.

## Overworld

`TERRDATA.TEX`, `.GRD`, `.OBJ`, `.QAD`, `.LST`, `.NFO`, `.TOB` hold the outdoor terrain, about
205 MiB. They are in the install root in the Collector's Edition and in `Spoke0/` in the Steam release, which
adds `TERRGRID.RAW` and `TREELIST.DAT`. `terrtex_tf/`, `terrtex_blend/`, `terrmap/` and
`roadway/` hold the matching textures.

The engine calls a world region a "spoke" (`Spoke0/`, `maps/spoke%03d.map`), and loads the
terrain in segments. In the original, running across a segment boundary freezes play for
about a second under a "Loading" tooltip (string 3027 of `D6STRING.DAT`). The log strings of
the Steam executable's `NewSpokeSegment` routine (`steam` `00452730`) describe a blocking
sequence: hold all players, save the current segment, unload it, load the new one, resume.
The Collector's Edition executable opens the `TERRDATA.*` files in `1.5C` `005320b0`. Whether that routine is
the cause of the stall is not confirmed yet; the engine here must stream segments in the
background instead.

## Game data tables

The record tables (`D6NPC`, `D6MONS`, `D6TREAS`, `D6TRLIST`, `D6MONSND`, `D6PROP`),
`MONSOUND.DAT` and the unused `D6ITEM.DAT` and `D6HELM.DAT` are described in
[data-tables.md](data-tables.md). Still only surveyed:

| File | Size (1.5C / Steam) | Notes |
|---|---|---|
| `D6WORLD.DAT` | 19,656 | Steam only |
| `ROSTER.DAT` | 95,732 | Steam only |
| `ROADBRID.DAT` | 3,101 | Plain text describing road and bridge pieces |

## Fonts

`DAKFNTnn.FNT` with a matching `dakfntnn.p16`, and `D6FNT49.FNT`. The `.FNT` starts with u16
fields (cell sizes and glyph count by the look of them); the `.p16` is 16,384 bytes of 16-bit
pixels. The Steam release adds `Fonts/DLII_Fontnn.FNT`, much larger and without `.p16` files.
One function in the Steam executable loads all of them, at `00457c30`.

## Configuration

- `*.kbd` are text console scripts in the Quake style: `bind <key> "<command>"`, `exec <file>`,
  `#` comments. `autoexec.kbd` runs first and executes `cheats.kbd`.
- `gameopt.dat` (1.5C, 84 bytes) and `config.dat` (Steam, 100 bytes) are arrays of u32 options.
- `SSPATH.DAT` is text mapping `SPEECH`, `MUSIC`, `MOVIE` and `CD-ROM` to directories.
- `language.txt` (Steam) names the language, for example `FRENCH`.

## Caches written by the game

These are produced at run time and need no reader:

- `PathMap/M<model>Y<n>S<n>.PTH` (Steam): per-monster footprint grids. Layout: u32 width,
  u32 height, two more u32, then width × height bytes.
- `cachetex/`: converted textures.

## Other

- `.m3d` (6 files), `.vso`/`.pso` compiled shaders in `shaders/`, `.fx` effects in the Steam
  release.
- Audio is `.wav` and `.mp3`; video is Bink `.bik`.
- Saves are `.svg` files in `save/`, with thumbnails in `savegfx/`.
