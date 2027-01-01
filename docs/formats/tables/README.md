# Tables

The game looks most things up by number: which model a prop has, what an item weighs, which animation belongs to an
action. This folder has a page for each of those tables.

Most of them are not in any file of the install. They are part of the game's executable, as data or as code. The importer
reads them from there with `odl::importer::import_game` and writes them to files of this engine, which the classes below
read. All of them are in `odl::data`, unless the table says otherwise.

## Tables in the executables

**Items**

| Page | What it has | Read with |
|---|---|---|
| [Items](item-table.md) | Every item | `ItemTable`, `ItemRecord` |
| [Item models](item-model-table.md) | The model file and the scale of each item that lies in the world | `ItemModelTable` |
| [Icons](icon-table.md) | The icon files of items, classes, skills, heraldries and quick keys in the Collector's Edition | `IconTable` |

**Creatures and characters**

| Page | What it has | Read with |
|---|---|---|
| [Body types](body-table.md) | The model, the scale and the animations of each body type, and the animations of each weapon stance | `BodyTable` |
| [Body textures](body-texture-table.md) | The textures that armour, hair and skin put on a body | `BodyTextureTable` |
| [Attachments](attachment-table.md) | The bones that items, shields, shoulders and hair are attached to, and which body types are never mirrored | `AttachmentTable` |
| [Actions](action-table.md) | The animation for each action of a creature, and how it is played and eased in | `ActionTable` |
| [Races, skills, classes and spells](character-tables.md) | The numbers that a player character is made with and grows by, and the spells | `CharacterRules`, `SpellTable` |
| [Sounds of animations](animation-sounds.md) | The footsteps, and the dust that they raise, by body type and animation | `AnimationSoundTable` |
| [Random encounters](encounter-table.md) | Which monsters appear where on the overworld and in the levels, and where none do | `EncounterTable` |

**The world**

| Page | What it has | Read with |
|---|---|---|
| [Segments](segment-table.md) | The levels, arrivals, view distance, fog and daylight of each segment | `SegmentTable` |
| [Prop models](model-table.md) | The file, scale, light factors, animations and leaves of each model that a prop can have | `ModelTable` |
| [Prop lights](prop-lights.md) | The lights and the particle emitters that some kinds of props carry | `PropLightTable` |
| [Sprite kinds](sprite-kinds.md) | The texture, size and sway of grass, flowers and leaves | `SpriteKindTable` |
| [Sky models](sky-model-table.md) | Steam's sky model for each weather and time of day | `SkyModelTable` |

**Textures and effects**

| Page | What it has | Read with |
|---|---|---|
| [Texture rules](texture-rules.md) | How a model's texture is drawn, which the game reads from the texture's name | `TextureRules` |
| [Effects](effect-table.md) | The effect textures, the 90 kinds of particle emitter and the 30 effect models | `EffectTable` |

## Tables in files

| Page | What it has | Read with |
|---|---|---|
| [Data tables](data-tables.md) | The files `D6*.DAT` and `MONSOUND.DAT`: NPCs, monsters, props, treasure and sounds | `formats::RecordTable` and a type for each table, `formats::SoundTable` |
| [Scene tables and event scripts](scene-tables.md) | The areas, conditions, switches, traps and triggers of each segment, and the scripts of events | `formats::SceneBounds` and the others, `formats::EventScripts` |

The page on scene tables also covers [the tables of the executable](scene-tables.md#tables-of-the-executable) that the
events need: pools, fires, beams of light, door sounds, ladders and the names of passages (`SceneRules`).
