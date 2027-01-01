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
| `DAKFNTnn.FNT`, `D6FNT49.FNT`, `dakfntnn.p16`, `DEEP6.PAL`, `Fonts/DLII_Fontnn.FNT` | Fonts and their palettes, and what the executables give each font: its slot and its palette, or the spacing of an atlas font | [fonts.md](fonts.md) | `BitmapFont`, `FontPalette`, `AtlasFont`; the last imported with `odl::importer::import_game`, read with `odl::data::FontTable` |
| `interface/icons/*.bmp`, `interface/ClassIcons/*.bmp`, `interface/skills/*.bmp`, `interface/heraldry/*.bmp`, `interface/spellicons/*.bmp` | The icons of the items, the classes, the skills and the heraldries and the small icons of the quick keys of the Collector's Edition, and which file each number is, which its executable says | [icon-table.md](icon-table.md) | `read_art`; the file names imported with `odl::importer::import_game`, read with `odl::data::IconTable` |
| `interface/MPointers/*.PTR`, with their `*.bmp` | The animated pointers of the mouse | [the mouse pointer](../systems/ui/hud.md#the-mouse-pointer) | `ui::PointerFile` |
| `gameopt.dat`, `config.dat`, `*.kbd`, `SSPATH.DAT`, `language.txt` | The player's options and keys, and the console scripts that bind them | [configuration.md](configuration.md) | `GameOptions`, `KeyScript` |
| `D6NPC.DAT`, `D6MONS.DAT`, `D6TREAS.DAT`, `D6TRLIST.DAT`, `D6MONSND.DAT` | NPCs, monsters, treasure and monster sounds | [data-tables.md](data-tables.md) | `RecordTable` and one type per table |
| `MONSOUND.DAT` | The file and the rate of each sound effect | [data-tables.md](data-tables.md#monsounddat) | `SoundTable` |
| `*.bsp` | Level geometry, collision, visibility, entities | [level.md](level.md#geometry-bsp) | `LevelBsp` |
| `*.twd` | Level textures | [level.md](level.md#textures-twd) | `LevelTextures` |
| `*.lf`, `*.ls` | Level lightmaps | [level.md](level.md#lightmaps-lf-and-ls) | `LevelLightmaps` |
| `*.lgt`, `*.rgb`, `*.int` | Level lights | [level.md](level.md#lights-lgt-rgb-int) | `LevelLights` |
| `*.nvs`, `*.l2n` | Level waypoints | [level.md](level.md#waypoints-nvs-and-l2n) | `LevelNavigation` |
| `*.bol` | Props, monsters and items placed in a level | [level.md](level.md#objects-bol) | `LevelObjects` |
| `D6BOUNnn.DAT`, `D6SPECnn.DAT`, `D6SWITnn.DAT`, `D6TRAPnn.DAT`, `D6TRIGnn.DAT` | Areas, conditions, switches, traps and triggers of each segment | [scene-tables.md](scene-tables.md) | `SceneBounds`, `SceneSpecials`, `SceneSwitches`, `SceneTraps`, `SceneTriggers` |
| `EVENTS.DCL`, `EVENTS.COD` | Event scripts that triggers call | [scene-tables.md](scene-tables.md#event-scripts-eventsdcl-and-eventscod) | `EventScripts` |
| `TERRDATA.GRD`, `TERRDATA.QAD` | Overworld: heights, water, level of detail, and the texture and road of each tile | [terrain.md](terrain.md) | `TerrainGrid`, `TerrainQuadtree` |
| `TERRDATA.TEX` | Overworld ground textures | [terrain.md](terrain.md#textures-terrdatatex) | `TerrainTextureIndex`, `TerrainTexture` |
| `TERRDATA.OBJ`, `TERRDATA.LST` | Overworld scenery and placed props, items and monsters | [terrain.md](terrain.md#scenery-terrdataobj) | `TerrainObject`, `TerrainPlacement` |
| `roadway/roadway.al8`, `terrmap/RGBBUMPMAP.BMP` | Overworld: the pieces of road, and the grain of colour on the ground | [terrain-drawing.md](../systems/terrain-drawing.md) | `AlTexture`, `read_indexed_bmp` |
| `save/*.sav`, `save/*.svg` | Saved games: the player, the state of the world and of every segment it has been in. The engine's own are in [another format](engine-saves.md) | [saved-games.md](saved-games.md) | `SavedGame` |
| `*.gr2` | Models and animations: meshes, skeletons, materials, animation curves and the compressed textures inside | [gr2.md](gr2.md) | `Gr2File`, `Gr2Object`, `Gr2Scene` |
| `CacheTex/*.bmp`, `CacheTex/*.tga` | The textures of models that do not carry their own: 24-bit BMP, 32-bit TGA with alpha, neither compressed | [model-drawing.md](../systems/model-drawing.md#the-texture-of-a-group) | `read_image` |

Decoded in part:

| Data | Document |
|---|---|
| Item table, built inside the executables | [item-table.md](item-table.md); imported with `odl::importer::import_game`, read with `odl::data::ItemTable` and `ItemRecord` |
| Segment table, held as code inside the executables: the levels, settings and arrivals of each segment, the settings of single levels, the colours of the fog and the daylight | [segment-table.md](segment-table.md); imported with `odl::importer::import_game`, read with `odl::data::SegmentTable` |
| Sprite kinds, a table inside the executables: the texture, size and sway of each kind of sprite | [sprite-kinds.md](sprite-kinds.md); imported with `odl::importer::import_game`, read with `odl::data::SpriteKindTable` |
| Model table, inside the executables: the file, scale, light factors, animations and leaves of each model that props are drawn with | [model-table.md](model-table.md); imported with `odl::importer::import_game`, read with `odl::data::ModelTable` |
| Item-model table, inside the executables: the file and the scale of each model that an item lies in the world as | [item-model-table.md](item-model-table.md); imported with `odl::importer::import_game`, read with `odl::data::ItemModelTable` |
| Body table, held as code inside the executables: the model, scale and animations of each body type that a creature or a character is drawn as, and the animations of each weapon stance | [body-table.md](body-table.md); imported with `odl::importer::import_game`, read with `odl::data::BodyTable` |
| Action table, held as code inside the executables: the animation that a creature plays for each action the game asks of it, the way it is played and its easing | [action-table.md](action-table.md); imported with `odl::importer::import_game`, read with `odl::data::ActionTable` |
| Texture rules, inside the executables: how a model's texture is drawn, which the game reads from the texture's name | [texture-rules.md](texture-rules.md); the listed names are imported with `odl::importer::import_game`, a name is read with `odl::data::TextureRules` |
| Prop lights, held as code inside the executables: the position, colour and range of the light that a prop of some kinds carries, and of the one it paints on the walls; how much a prop takes of the light on it; the particle emitter that a prop of some kinds carries, and where | [prop-lights.md](prop-lights.md); imported with `odl::importer::import_game`, read with `odl::data::PropLightTable` |
| Attachment table, held as code and small tables inside the executables: the bones that items are attached to on a body, the bones of each body type's shield and shoulders, the hair of a body type and of each look of a player character, the body types that are never mirrored, and the models a body type shows in place of an item's | [attachment-table.md](attachment-table.md); imported with `odl::importer::import_game`, read with `odl::data::AttachmentTable` |
| Body-texture table, held as code and tables of names inside the executables: the textures that replace a body's own by the armour and the hair a creature wears, and by the skin and the colour of the hair of a player character | [body-texture-table.md](body-texture-table.md); imported with `odl::importer::import_game`, read with `odl::data::BodyTextureTable` |
| Sky-model table, a table of names inside the Steam release's executable: the model of the sky for each weather by day, at dusk, at night and under the red sky | [sky-model-table.md](sky-model-table.md); imported with `odl::importer::import_game`, read with `odl::data::SkyModelTable` |
| Encounter table, tables inside the executables: the table of monsters of each block of the overworld and of each level, the monsters of each table, the boxes that keep random encounters out and the order in which their creatures take their places | [encounter-table.md](encounter-table.md); imported with `odl::importer::import_game`, read with `odl::data::EncounterTable` |
| Scene rules, tables inside the executables: the pools, the fires, the beams of light, the sounds of doors and the places of the chessmen that the instructions of the events go by, the symbols that each kind of trap asks for, the ladders, and the names of passages | [scene-tables.md](scene-tables.md#tables-of-the-executable); imported with `odl::importer::import_game`, read with `odl::data::SceneRules` |
| Character rules, tables inside the executables: the attributes, the affinities and the resistances of the races, the prices and the groups of the skills, and what each class may learn and asks for | [character-tables.md](character-tables.md); imported with `odl::importer::import_game`, read with `odl::data::CharacterRules` |
| Spells, tables inside the executables: the school, the level and the time of each spell, what a creature casts it for, and the reagents and the stones that it takes | [character-tables.md](character-tables.md#spells); imported with `odl::importer::import_game`, read with `odl::data::SpellTable` |
| Effect table, held as code inside the executables: the file of each effect texture by its number, the 90 kinds of particle emitter and the 30 models of the effects | [effect-table.md](effect-table.md); imported with `odl::importer::import_game`, read with `odl::data::EffectTable` |
| `grn_texture/*/*.bmp` | The substitute textures of a body, 24-bit BMP: [body-texture-table.md](body-texture-table.md#a-swap); read with `read_bmp` |
| `D6PROP.DAT` | [data-tables.md](data-tables.md) |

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
