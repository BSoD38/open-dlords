# File formats

All multi-byte values are little-endian. Text is in a legacy code page that depends on the
language of the file; nothing is UTF-8.

The engine is Heuristic Park's "Deep 6" engine (`D6` prefixes, `DEEP6 Config File` in the key
binding files), first used for *Wizards & Warriors* (2000).

"Verified" means a reader exists in `engine/formats` and parses every such file of both
installs under test.

## Decoded

| Files | Purpose | Document | Reader |
|---|---|---|---|
| `D6STRING.DAT`, `iname.dat`, `mname.dat`, `pname.dat` | UI, item, monster and prop names | [text-and-scripts.md](text-and-scripts.md#string-table) | `StringTable` |
| `TEXTPAK.000`, `QUESTTEXT.PAK` | Books, letters, quest log text | [text-and-scripts.md](text-and-scripts.md#text-pak) | `TextPak` |
| `NPCDATA.PAK` | Compiled NPC scripts and dialogue | [text-and-scripts.md](text-and-scripts.md#npc-pak) | `NpcPak` |
| `npccode/CODEFILE.NNN` | Script source listings with bytecode offsets | [text-and-scripts.md](text-and-scripts.md#code-file) | `CodeFile` |
| Bytecode inside `NPCDATA.PAK` | NPC behaviour and dialogue logic | [npc-script.md](npc-script.md) | `disassemble_npc_script` |
| `*.al8`, `*.al4` | Effect, sprite and sky textures | [al-texture.md](al-texture.md) | `AlTexture` |
| `DAKFNTnn.FNT`, `D6FNT49.FNT`, `dakfntnn.p16`, `DEEP6.PAL`, `Fonts/DLII_Fontnn.FNT` | Fonts and their palettes, and what the executables set for each font: its slot and its palette, or the spacing of an atlas font | [fonts.md](fonts.md) | `BitmapFont`, `FontPalette`, `AtlasFont`; the last imported with `odl::importer::import_game`, read with `odl::data::FontTable` |
| `interface/icons/*.bmp`, `interface/ClassIcons/*.bmp`, `interface/skills/*.bmp`, `interface/heraldry/*.bmp`, `interface/spellicons/*.bmp` | The icons of the items, classes, skills and heraldries, and the small icons of the quick keys of the Collector's Edition. The executable says which file each number stands for | [icon-table.md](tables/icon-table.md) | `read_art`; the file names imported with `odl::importer::import_game`, read with `odl::data::IconTable` |
| `interface/MPointers/*.PTR`, with their `*.bmp` | The animated pointers of the mouse | [the mouse pointer](../systems/ui/hud.md#the-mouse-pointer) | `ui::PointerFile` |
| `gameopt.dat`, `config.dat`, `*.kbd`, `SSPATH.DAT`, `language.txt` | The player's options and keys, and the console scripts that bind them | [configuration.md](configuration.md) | `GameOptions`, `KeyScript` |
| `D6NPC.DAT`, `D6MONS.DAT`, `D6TREAS.DAT`, `D6TRLIST.DAT`, `D6MONSND.DAT` | NPCs, monsters, treasure and monster sounds | [data-tables.md](tables/data-tables.md) | `RecordTable` and one type per table |
| `MONSOUND.DAT` | The file and the rate of each sound effect | [data-tables.md](tables/data-tables.md#sound-list-monsounddat) | `SoundTable` |
| `*.bsp` | Level geometry, collision, visibility, entities | [level.md](level.md#geometry-bsp) | `LevelBsp` |
| `*.twd` | Level textures | [level.md](level.md#textures-twd) | `LevelTextures` |
| `*.lf`, `*.ls` | Level lightmaps | [level.md](level.md#lightmaps-lf-and-ls) | `LevelLightmaps` |
| `*.lgt`, `*.rgb`, `*.int` | Level lights | [level.md](level.md#lights-lgt-rgb-int) | `LevelLights` |
| `*.nvs`, `*.l2n` | Level waypoints | [level.md](level.md#waypoints-nvs-and-l2n) | `LevelNavigation` |
| `*.bol` | Props, monsters and items placed in a level | [level.md](level.md#objects-bol) | `LevelObjects` |
| `D6BOUNnn.DAT`, `D6SPECnn.DAT`, `D6SWITnn.DAT`, `D6TRAPnn.DAT`, `D6TRIGnn.DAT` | Areas, conditions, switches, traps and triggers of each segment | [scene-tables.md](tables/scene-tables.md) | `SceneBounds`, `SceneSpecials`, `SceneSwitches`, `SceneTraps`, `SceneTriggers` |
| `EVENTS.DCL`, `EVENTS.COD` | Event scripts that triggers call | [scene-tables.md](tables/scene-tables.md#event-scripts-eventsdcl-and-eventscod) | `EventScripts` |
| `TERRDATA.GRD`, `TERRDATA.QAD` | Overworld: heights, water, level of detail, and the texture and road of each tile | [terrain.md](terrain.md) | `TerrainGrid`, `TerrainQuadtree` |
| `TERRDATA.TEX` | Overworld ground textures | [terrain.md](terrain.md#textures-terrdatatex) | `TerrainTextureIndex`, `TerrainTexture` |
| `TERRDATA.OBJ`, `TERRDATA.LST` | Overworld scenery and placed props, items and monsters | [terrain.md](terrain.md#scenery-terrdataobj) | `TerrainObject`, `TerrainPlacement` |
| `roadway/roadway.al8`, `terrmap/RGBBUMPMAP.BMP` | Overworld: the pieces of road, and the grain of colour on the ground | [terrain-drawing.md](../systems/terrain-drawing.md) | `AlTexture`, `read_indexed_bmp` |
| `save/*.sav`, `save/*.svg` | Saved games: the player, the state of the world and of every segment it has been in. The engine's own are in [another format](engine-saves.md) | [saved-games.md](saved-games.md) | `SavedGame` |
| `*.gr2` | Models and animations: meshes, skeletons, materials, animation curves and the compressed textures inside | [gr2.md](gr2.md) | `Gr2File`, `Gr2Object`, `Gr2Scene` |
| `CacheTex/*.bmp`, `CacheTex/*.tga` | The textures of models that do not carry their own: 24-bit BMP, 32-bit TGA with alpha, neither compressed | [model-drawing.md](../systems/model-drawing.md#the-texture-of-a-group) | `read_image` |

The tables that are part of the executables, such as the items, the models and the segments, are decoded as far as the engine
needs them. They have [a folder of their own](tables/README.md).

Two more kinds of file belong to those tables:

| Files | Purpose | Document | Reader |
|---|---|---|---|
| `grn_texture/*/*.bmp` | The substitute textures of a body, 24-bit BMP | [body-texture-table.md](tables/body-texture-table.md#how-a-texture-swap-works) | `read_bmp` |
| `D6PROP.DAT` | Props, decoded in part | [data-tables.md](tables/data-tables.md#props-d6propdat) | `RecordTable` |

Language variants carry a one-letter prefix, for example `fnpcdata.pak` or `gd6string.dat`.
The encodings were confirmed by decoding every message of each script pak.

| Prefix | Language | Encoding | Release |
|---|---|---|---|
| none | English | Windows-1252 | both |
| `f` | French | Windows-1252 | both |
| `g` | German | Windows-1252 | Steam |
| `j` | Japanese | Shift-JIS | Steam |
| `m` | Traditional Chinese | Big5 | Steam |
| `r` | Russian | Windows-1251 | Steam |

## Surveyed, not yet decoded

| Files | Document |
|---|---|
| Everything else | [survey.md](survey.md) |
