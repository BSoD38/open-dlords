# Survey of formats not yet decoded

This page has only first observations. Anything marked *guess* comes from file sizes and hex dumps, and still needs to
be confirmed in Ghidra.

## Levels

The files that make up a level (`.bsp`, `.twd`, `.lf`, `.ls`, `.lgt`, `.rgb`, `.int`, `.nvs`,
`.l2n`, `.bol`) are decoded, see [level.md](level.md).

The scene tables numbered by segment (`D6BOUNnn`, `D6LINKnn`, `D6SPECnn`, `D6SWITnn`, `D6TRAPnn`, `D6TRIGnn`) and the
event scripts (`EVENTS.DCL`, `EVENTS.COD`) are decoded too, see [scene-tables.md](tables/scene-tables.md). The
executables say which levels make up a segment, and this is imported from them, see
[segment-table.md](tables/segment-table.md).

## Overworld

`TERRDATA.TEX`, `.GRD`, `.OBJ`, `.QAD` and `.LST` hold the outdoor terrain, about 205 MiB.
They are decoded: see [terrain.md](terrain.md), which also lists the files beside them that
the game does not read.

The original game's engine calls a region of the world a "spoke" (`Spoke0/`, `maps/spoke%03d.map`), and loads the
terrain in segments. In the original, play freezes for about a second when a player runs across a segment boundary, and
a "Loading" tooltip is shown (string 3027 of `D6STRING.DAT`). The log strings of the `NewSpokeSegment` routine in the
Steam executable (`steam` `00452730`) describe a sequence that blocks the game:

1. hold all players;
2. save the current segment;
3. unload it;
4. load the new segment;
5. resume.

The terrain itself is read a block at a time while the player walks. It is not confirmed yet what exactly stalls. The
engine here must stream segments in the background instead.

## Game data tables

The record tables (`D6NPC`, `D6MONS`, `D6TREAS`, `D6TRLIST`, `D6MONSND`, `D6PROP`),
`MONSOUND.DAT` and the unused `D6ITEM.DAT` and `D6HELM.DAT` are described in
[data-tables.md](tables/data-tables.md). Still only surveyed:

| File | Size (1.5C / Steam) | Notes |
|---|---|---|
| `D6WORLD.DAT` | 19,656 | Steam only |
| `ROSTER.DAT` | 95,732 | Steam only |
| `ROADBRID.DAT` | 3,101 | Plain text describing road and bridge pieces |

## Caches written by the game

The game produces these files while it runs, so they need no reader:

- `PathMap/M<model>Y<n>S<n>.PTH` (Steam): per-monster footprint grids. Layout: u32 width,
  u32 height, two more u32, then width × height bytes.
- `cachetex/`: converted textures.

## Other

- `.m3d` (6 files), `.vso`/`.pso` compiled shaders in `shaders/`, `.fx` effects in Steam.
- Audio is `.wav` and `.mp3`; video is Bink `.bik`.
- [Saved games](saved-games.md) are files in `save/`: `.svg` files in Steam, and `.sav` files in the Collector's
  Edition. `savegfx/` has the images of the screens that list them.
