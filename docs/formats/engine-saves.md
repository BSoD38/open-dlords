# Saved games of this engine

The engine saves games in a format of its own. It can load the [saved games of the original](saved-games.md). The
original cannot read the engine's saved games, and making it do so is not a goal.

`odl::data::Save` reads and writes the file, which is JSON as `settings.json` is:

```json
{
  "version": 3,
  "release": "collectors",
  "name": "By the gate",
  "saved_at": 1798761600,
  "segment": 7,
  "level": 2,
  "day": 3,
  "hour": 21.25,
  "players": [
    {
      "position": { "x": 3584.0, "y": -300.0, "z": 1024.0 },
      "heading": 256.0,
      "character": {
        "id": "0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3",
        "name": "Adventurer",
        "race": 0,
        "is_female": false,
        "look": { "skin": 0, "hair_style": 0, "hair_colour": 0 },
        "is_right_handed": false,
        "classes": [1, 0, 0, 0, 0],
        "heraldries": [0],
        "attributes": [15, 12, 13, 12, 14, 10],
        "skills": [{ "skill": 2, "level": 1 }],
        "level": 1,
        "experience": 0,
        "points": 10000,
        "attribute_points": 0,
        "hit_points": 48,
        "mana": 0,
        "gold": 0,
        "under_water_for": 0.0,
        "carried": [{ "item": 120, "amount": 1, "worn": false }],
        "quests": [{ "quest": 83, "value": 1 }],
        "dialogue_states": [
          { "script": 37, "flags": 2, "topics": [{ "word": "Letter", "asked": true }] }
        ]
      }
    }
  ],
  "flags": [
    { "segment": 7, "number": 12, "value": 1 }
  ],
  "npc_bits": [{ "script": 26, "bits": 24 }],
  "global_flags": [{ "number": 1, "value": 1 }],
  "world_timers": [{ "number": 0, "seconds": 12.5 }],
  "segments": [
    {
      "number": 7,
      "triggers": [{ "number": 3, "active": true, "last_seen": 1, "arguments": [] }],
      "switches": [{ "number": 1, "on": true, "enabled": true }],
      "levels": [
        {
          "number": 2,
          "doors": [{ "door": 4, "position": 320.0, "left": null }],
          "creatures": [
            {
              "object": 9,
              "position": { "x": 100.0, "y": 0.0, "z": -200.0 },
              "heading": 256.0,
              "corpse_seconds": 0.0
            }
          ]
        }
      ]
    }
  ]
}
```

| Key | Meaning |
|---|---|
| `version` | 3. Versions 1 and 2 are read as well. Version 1 has no `character`, and up to version 2 the `amount` of a crystal and of a rune stone is the number of its charges. A key that had another name in an older file is read by that name too. A file of any other version is refused |
| `release` | `collectors` or `steam`: a game continues with the files of the version it was begun with |
| `name` | What the player typed as the name of the saved game, or as the tag in Steam. An autosave has the tag that the game gives it. Empty for a quick save and in a file without the key |
| `saved_at` | When it was saved, in seconds since the start of 1970 in UTC. In a file without the key it is not known, and a list shows the time of the file |
| `segment`, `level` | Where the player is. Levels count from 1, and 0 is the overworld |
| `day` | The day of the game, from 1. 1 in a file without the key |
| `hour` | Time of the day, 0 to 24 |
| `players` | The players. The player who is played comes first. `position` is in world units, measured from the origin of the level, or on the overworld from its corner. `heading` has 1024 to a full turn |
| `character` | [What the player is, has and knows](#the-character-of-a-player). A player without this key gets the character that a new game starts with |
| `flags` | The [state flags](../systems/scene-logic.md) that are not 0 |
| `npc_bits`, `global_flags`, `world_timers` | [What the scripts of NPCs keep for the world](../systems/npc-scripts.md#what-the-world-keeps), each entry that is not 0: the `mbits` of the NPCs with the script of a number, a `globalflag` by its number, and the seconds that a `wtimer` has left. A key without entries is left out, and a file without a key has none |
| `segments` | [What became of each segment](#what-became-of-a-segment) that the player has been in. Every other segment is as the game's files have it. In a file without the key, that is true of all segments |

## The character of a player

`odl::data::Character` holds a character. [The page on how a character grows](../systems/character-growth.md) says where
the numbers come from.

| Key | Meaning |
|---|---|
| `id` | A random UUID in lower case. The character gets it the first time that it is saved, and keeps it. [The character's saved games](#the-files-of-the-saved-games) are kept by it. A file without the key is of a character that has none yet |
| `name` | In UTF-8, as is all text in the file |
| `race`, `is_female` | The race, 0 to 7, and the sex |
| `look`, `is_right_handed` | [The skin, the hair style and the hair colour](../systems/monsters-and-items.md#the-looks-of-a-player-character), each from 0, and the hand. In a file without the keys all three are 0 and the character is left-handed |
| `classes` | The five [slots for a class](../systems/character-growth.md#the-classes): 0 for none, and below 0 while the quest for the class is open |
| `heraldries` | The numbers of the heraldries that the character has |
| `heraldry_offer` | The rank of [the offer of heraldries](../systems/ui/new-character.md#the-heraldry-in-play) that an NPC has made and the player has not chosen from yet. None in a file without the key |
| `attributes` | Strength, intellect, dexterity, agility, vitality and honor, without what gear adds |
| `skills` | The level of each skill that the character has |
| `skill_experience` | For each skill that has any, the experience that the character has towards its next level. None in a file without the key |
| `level`, `experience` | |
| `points` | Points to spend: on anything in the Collector's Edition, on skills in Steam |
| `relic_awards` | The [awards of Talendor](../systems/scene-logic.md#the-relics-of-talendor) that the character has had. 0 in a file without the key |
| `attribute_points`, `mana` | Used by Steam, 0 in the Collector's Edition |
| `mana_clock` | The seconds that count towards [the next point of mana](../systems/spells.md#learning-mana-and-cooldowns). 0 in a file without the key |
| `bank` | Used by Steam: experience that has not bought a skill point yet. 0 in a file without the key |
| `hit_points`, `gold` | |
| `under_water_for` | The seconds for which the character has [held its breath](../systems/statuses.md#under-water). 0 in a file without the key |
| `carried` | Each item by its [number](tables/item-table.md), how many of it there are, and whether it is worn. An item that has wear has `condition`, what is left of its durability. An item that is not made as its record says has `make`: its `quality`, its `grade` and its `bonuses`, each bonus with its [kind](tables/item-table.md#item-instances) and amount. An item that was [used](../systems/inventory.md#using-an-item) has `cooldown`, the seconds until it can be used again. An item that has lost [charges](../systems/spells.md#what-a-cast-takes) has `spent`, the number of lost charges. An item that gets charges back has `recharging`, the seconds that count towards the next charge. `learned` is `true` for a spell or an ability in the book of a Steam player. `identified` is `false` for an item that has yet to be [identified](../systems/inventory.md#identifying). `duplicate` is `true` for an item that a Collector's Edition player [has already](../systems/inventory.md#duplicate-items). `slot` is the item's [slot in the pack](../systems/inventory.md#steams-inventory-slots) in Steam. An item without a slot (as in an older file), or with a slot that it cannot have, gets the slot of a new item once the game goes on |
| `quick_slots` | What is on the quick slots: the `slot`, counted from 0, and the number of the `item`, which the player need not carry any more. Steam has 24 quick slots, in two rows of twelve. The Collector's Edition has the first 8, its quick keys. An empty slot has no entry, and an older file has no `quick_slots` |
| `identify_fatigue`, `repair_fatigue` | How tired [identifying](../systems/inventory.md#identifying) and [mending](../systems/inventory.md#mending) have made a Collector's Edition player: the `points`, and in `clock` the seconds that count towards the next point that goes away. A rested player has neither key |
| `ranged_in_hand` | Whether the character holds [its ranged weapon](../systems/inventory.md#the-melee-and-the-ranged-weapon) rather than the melee weapon. `false` in a file without the key |
| `ready_spell`, `spell_is_ready` | In the Collector's Edition, the number of the item whose spell [is ready](../systems/ui/quick-slots.md#the-quick-keys-of-the-collectors-edition-here) or was ready last, and whether it still is. Neither is in the file of a character that has made no spell ready |
| `status_effects` | [The character's status effects](#status-effects). Nothing in a file without the key |
| `quests` | The values that are not 0, of 256 |
| `dialogue_states` | For the NPCs of each [script](../systems/npc-scripts.md) that has had to do with the player: the 32 bits that the script keeps about the player (`pflag`), and the topics that the player can ask the NPCs about, in the order learned, with whether the player has asked |

The engine refuses a race, a skin, a hair style, a hair colour, a heraldry, a skill, a quest, a status or a quick slot
that the game has no number for. It also refuses an `id` that is not a UUID, because the `id` becomes the name of a
folder.

### Status effects

`odl::data::StatusEffects` holds the status effects of a player or a creature. All times are in seconds. Anything that a
file leaves out is 0 or none. A time or a number beyond what can happen in play is changed to the nearest value that the
rules can work with: 0 to 1,000,000, 16 for the level of a poison and 3 for a `count`.

| Key | Meaning |
|---|---|
| `statuses` | Each [status](../systems/statuses.md#the-statuses) by its number, and the time `left` |
| `conditions` | The time left of each of the 14 [conditions](../systems/statuses.md#the-conditions), by their numbers |
| `held`, `rooted` | For how long the creature cannot act, and cannot walk |
| `hold_action` | The action that the creature's body plays while it is held |
| `poison`, `next_poison`, `poison_wanes` | The level of the [poison](../systems/statuses.md#poison), the time to its next damage and until it may lose a level |
| `diseased`, `stone` | |
| `owner`, `owned_seconds` | The player that the creature fights for, and for how long. 0 means for good |
| `flees`, `aura` | Used by Steam: how long the creature runs away in fear, and the points left of Divine Aura |
| `burn` | [The creature's fire or wound](../systems/statuses.md#fire-and-wounds): the time `left` out of the `total_seconds`, the time to the `next` damage, the `strength`, and the `sprite` of the flames with their `place` from the creature's feet, their `size` and their `growth` per second |
| `enchantment` | The `spell` on the creature's melee weapon, and the time `left` |
| `holds`, `frosts` | Used by Steam: how often a player was held or frozen lately (`count`), and when that is forgotten (`forget_seconds`) |

## What became of a segment

`odl::data::SegmentState`, in `engine/data/segment_state.h`, holds the state of a segment. The file leaves out empty
lists, and values that are the same as in a fresh object. The records of the [scene tables](tables/scene-tables.md) are
named by their numbers, from 1. The file has only the records that differ from the tables.

| Key | Meaning |
|---|---|
| `number` | The number of the segment, 0 for the overworld |
| `triggers` | Whether the trigger is on, the value of its flag when the flag was last looked at, and its arguments if an event has changed them. A flag value that was already seen does not fire anything again |
| `areas` | Whether the area is on, and whether the player is in it |
| `switches` | The position of the switch, whether it can be used, and in `unlocked` whether it [no longer needs its key](../systems/scene-logic.md#switches) |
| `specials`, `traps` | The numbers of the specials and traps that are over. Traps count from 0. The prop of a finished special or trap is open |
| `rolled_traps` | The locks and traps that [wait for an attempt](../systems/scene-logic.md#traps): the `trap`, counted from 0; the `effect`, which is the one of the record's effects that the first use has kept, 0 for a lock; whether the lock is `jammed`; and the `times_sprung` of a trap that wears out. An entry is skipped if its trap is over or the record does not have its effect |
| `props` | What an event has done to a prop, or to an item that lies in the world: whether it is `shown`, `on` and `usable`, how far it is from where it was placed (`offset`), where its walk ends (`target_offset`) and how fast it goes (`speed`). `in_place_of` is the prop that it was [swapped](../systems/event-instructions.md#props) with; the two distances then count from there. It is 0 for none. `circle` describes the path of a prop that [goes round a point](../systems/event-instructions.md#objects-that-move): the `centre`, the `radius`, the `angle`, the `speed`, and in `launch_order` how many objects were already moving before it. `light` is the [light](../systems/event-instructions.md#effects-sounds-and-lights) that a prop with an emitter was given: its `radius` and its `colour`. `is_passable` says that nothing collides with it any more, `transparency` is how far an event has [faded](../systems/effects/carried-emitters.md#the-changes-to-a-prop) it, from 0 for opaque to 255 for not drawn, and `fade_target` is the transparency that a fade under way ends at |
| `beams` | The [beams of light](../systems/event-instructions.md#effects-sounds-and-lights) between props: the `kind`, a row of the table of beams, the `number` that an event ends it by, the props `from` and `to` with the sockets `from_socket` and `to_socket`, and how far both ends are `raised_by` |
| `waiting` | The events that go on later: the trigger, the instruction, who set it off, and what it waits for |
| `woken` | Creatures that an event woke on a level that the player has not visited since |
| `vulnerabilities` | Creatures of such a level that an event has made [impossible to hurt](../systems/event-instructions.md#making-a-creature-invulnerable), or possible to hurt again: the `creature` and `can_be_hurt`, in the order in which the events said it |
| `attached` | Items that an event or a switch has [put at a prop](../systems/event-instructions.md#items) of such a level: the `prop`; the `item`, where 0 takes away what the prop holds; and `held` for an item that nobody can pick up |
| `placed_items` | Items that events have [placed over props](../systems/event-instructions.md#items) and that nobody has taken: the `slot`, the `item`, the `prop`, the `offset` from it, the `heading`, and whether the item is `usable`, that is, can be picked up |
| `chessmen` | The four [chessmen](../systems/event-instructions.md#the-chessmen): the `direction` each one goes, 1 or -1, and the `square` he is on, from 0, or -1 before his first move |
| `spawners` | The [spawners](../systems/event-instructions.md#spawners) that are still running: the kind that comes `next`, what the trigger says of the place, the effect, the two sounds and the times, the `seconds_left` until the spawner goes on, whether its effect has been shown, how many creatures it has `spawned` and how many are `left_in_group`, and the numbers of the creatures that are `living` |
| `encounters_on` | Whether the game starts [random encounters](tables/segment-table.md#the-random-encounters) there, once an event or a pick-up has said so |
| `stops_healing` | Whether [nothing heals](../systems/event-instructions.md#showing-a-text-and-ending-the-game) there |
| `encounter_tables` | The [tables](tables/encounter-table.md#which-table-a-place-has) that events have given the levels: the `table`, and the `level` counted from 1. Without a `level`, the table is for every level |
| `levels` | The levels that the player has been on, and 0 for the overworld |

| Key of a level | Meaning |
|---|---|
| `doors` | The doors that are not shut: how far each is open, and how far it still goes if it stops before its end |
| `waypoints` | The waypoints at a door that differ from how they are with every door shut |
| `creatures` | All creatures, by their numbers among the objects: place, heading, hit points, what the creature does, [how it behaves](../systems/creature-behaviour.md) and how far [its script](../systems/npc-scripts.md) has come (`script`, [below](#the-script-of-a-creature)). A dead creature has `corpse_seconds`, the seconds until it is gone, and `holds`, the numbers of the [items on its body](../systems/treasure.md#what-the-dead-leave), with 0 in the place of one that is taken. A creature whose shield has wear has `shield_condition`, 0 for a broken shield. A creature whose weapons have wear has `weapon_condition` and `second_weapon_condition`. A creature without a script that an event has made impossible to hurt has `cannot_be_hurt`; for a creature with a script, the `orders` of the script say so. A creature of a kind that both walks and [flies](../systems/creature-behaviour.md#flying) has `flies`, which says whether it is in the air. `status_effects` is [the same as for a player](#status-effects) |
| `broken` | The [props in pieces](../systems/prop-animation.md#a-prop-that-breaks), by their numbers among the objects |
| `spawned` | The living creatures that [an encounter spawned](../systems/random-encounters.md#what-this-engine-does): the monster, its [spawn flags](../systems/monsters-and-items.md#a-monster), its number among the objects, the same keys as an entry of `creatures`, and `stronger`, the tenths that the encounter or the spell added to its [strength](../systems/statuses.md#difficulty-and-monster-strength). A creature that a [spell has summoned](../systems/spells.md#summoning) has `summoned`: its `owner` (0 for the player, and none once it has broken free), the `seconds_left` until it leaves, and `loyal_seconds`, the seconds until it may break free |
| `taken` | The same for the items placed there that somebody has picked up |
| `spinners` | The [props that spin](../systems/effects/carried-emitters.md#a-prop-that-spins): the `prop` by its number among the objects, its `heading` and its `speed` in units of angle and in those a second, the `seconds_left` until it slows down or shuts, whether it `is_open`, and whether it `is_stopping`, that is, slow enough to stop before the next quarter turn |
| `thrown_by`, `pull_seconds` | What a [force area](../systems/force-areas.md) is doing to the player: the row of the area that throws the player, from 0, or nothing; and the seconds for which an area has pulled the player. A file without them has no throw and no pull under way |
| `dropped` | What a prop, a creature or the player has [dropped](../systems/treasure.md#how-long-an-item-lies-there): the number of the item, its place and its `angles` (an older file has the `heading` alone); for an item that does not stay, the seconds until it is gone; whether stars rise from it; its `make`, as for a carried item; in `held_by` the number of the prop that holds it, 0 for none; and in `carried` the item as [the player had it](#the-character-of-a-player), for an item that comes from the pack or is not identified |

The engine skips a record, a door, a creature, a prop or an item that the game's files do not have. It refuses a
creature or an item that is nowhere near the world.

A saved game does not keep:

- an attack that is on its way;
- the walk of a creature from waypoint to waypoint, which the creature plans anew;
- an [area that an event has moved](../systems/event-instructions.md#an-area-that-goes-with-a-prop), which the original
  does not keep either;
- what a creature has used up by casting: it has its whole pool again.

### The script of a creature

`script` has the state of the interpreter: what the script waits for, its handlers, flags and timers, its orders, its
gold, and the conversation. Values that are still as at the start are left out.

`lines` are the lines of the conversation that nobody has taken yet. A game that is saved in play has none. Each line
has its `text`, whether it is a remark (`overhead`), and the number of its `message`. A line of the game itself has a
`kind` and a `number`, and a `value` for an attribute, which a file without the key has as 0. `offered` are the
ready-made topics of the conversation.

An older file does not have these keys:

| Key | Meaning | Without it |
|---|---|---|
| `withheld` | The topics in `offered` that are switched off | None are |
| `kind` of a line | 0 for a line of the NPC, 1 for a line of the player. The other kinds come from the game: 2 and 3 for an item given and taken, 4 and 5 for gold given and taken, 6 for experience. 7 empties the conversation | 0 |
| `number` of a line | The number of the item, or the amount | 0 |
| `equipped` of `orders` | The numbers of the items that the script has [put on its NPC](../systems/npc-scripts.md#what-a-script-puts-on-its-npc), in the order in which it did | None |
| `collides` of `orders` | Whether the script has made its NPC solid (`true`) or passable (`false`) | As the record of the monster says |

## Rules

- **Only what differs.** A saved game does not repeat what the game's own files say: no name of a file, no record of a
  table, no flag that is 0.
- **What belongs to a player is stored under that player**, whoever plays it. This is true of the quick slots. It will
  be true of what a player has seen of the maps as soon as the engine has that. This way the host's file has them for
  [every player of a network game](saved-games.md#what-the-other-players-of-a-network-game-lose).
- **The program ignores a key that it does not know.** So an addition that an older program can do without needs no new
  version. An addition that an older program cannot do without does need one.
- **A file is never half written.** The new file is written beside the old one and takes its place once it is complete
  (`odl::formats::replace_file`).
- **`segments` comes last.** It is over 95 % of a file, even early in the game, and
  [a list of saved games](#the-files-of-the-saved-games) reads only what is before it.

## A saved game of the original

`Save::from_original` takes these things from a saved game of the original:

- the player who is played, with the position and the heading;
- the day and the time of day;
- the state flags;
- what the scripts of NPCs keep for the world: `mbits`, `globalflag` and `wtimer`.

The level is the first level of the segment [whose footprint](tables/segment-table.md) holds the position.

From the player's character sheet it takes:

- the name, the race and the sex, and the classes;
- the hand, the skin, the hair style and the hair colour;
- the attributes without gear, and the skills with their experience;
- the level, the experience, the points, and the Steam bank;
- the hit points, the mana and the gold;
- what the player carries, with the condition, the make, the charges and the cooldown of each item, and whether it is
  identified.

It also takes what is on the quick slots, and leaves out a number that no item has. In the Collector's Edition the quick
slots are the quick keys, and it takes only those whose item is still at its place. From the Collector's Edition it also
takes how tired the player is, and which items are duplicates.

The player's heraldries and quests, and what the characters know about the player, are left out.
[The reader](saved-games.md) does not give them yet. So when you load a game of the original, its quests do not continue
where they were. The other players and what became of the segments are left out too.

A game in segments 1 to 3 is refused. These segments are terrain with coordinates of their own, and the engine has only
segment 0.

## The files of the saved games

Each character has a folder for its saved games, named by its `id`. These folders are in the folder `saves`, beside the
folder of the import:

```
saves/collectors/0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3/quick.json
saves/collectors/0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3/quick.bmp
saves/collectors/0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3/4.json
saves/collectors/0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3/4.bmp
saves/steam/0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3/autosave.json
saves/steam/…
```

`engine/data/save_files.h` lists, writes and deletes saved games. A `SaveSlot` says which saved game is meant: the `id`
of the character, and the quick save, the autosave or a number. The menu decides what a number means: a slot in the
Collector's Edition, or a number in Steam, which keeps counting up.

- **The names of the files come from the slot alone.** What a player types is stored in the JSON and is never part of a
  path. An `id` that is not a UUID is refused.
- **The picture** is a BMP of 24 bits per pixel. The game program takes it from the scene without the UI, at 400 × 320.
  That is twice the size of the preview in [Steam's menu](../systems/ui/menus.md), whose sides are 5 to 4. The
  Collector's Edition draws the picture into a square. A saved game is still complete without a picture, or with a
  picture that cannot be read.
- **Writing** replaces the JSON first. If that fails, the old game and its picture stay as they were. The old picture is
  removed as soon as the new JSON is there, and then the new picture is written.
- **Deleting** removes the JSON and the picture of that one slot. The folder stays.
- **A list** shows the newest game first. For each game it has the name, when it was saved, the day and the hour, the
  segment, and each player with the level (`SaveSummary`).
  - A file that cannot be read is reported and left out. `has_save` says whether a slot has a file all the same, and is
    asked before anything is written there.
  - A file whose name is not the name of a slot, such as `07.json`, is skipped.
  - A file that is damaged in its `segments` is listed, and refused when it is loaded.

## What the game program does

Insert saves the game and Home loads it. These are the keys of the actions `quick_save` and `quick_load`, which
[`settings.json`](configuration.md#what-this-engine-does) can change. [The
menu](../systems/ui/menus.md#the-menu-in-play-here) of the Collector's Edition writes the numbered games 0 to 9 of the
character that is played, one for each slot, and shows their names and pictures. That of Steam gives each new game a
number above all others, and can also load and delete the games of all characters. In Steam the program also writes
[the autosave](../systems/ui/menus.md#the-autosave-here) of the character by itself. So far the clock of the engine
stands still, so the day and the hour stay those of the file that was loaded.

Home loads the quick save of the character that is played. If the character has none, [the load
screen](../systems/ui/menus.md#the-load-screen-here) lists the saved games of all characters, newest first. Load Game of
the main menu opens the same list. `--load <file>` starts from any file of either format, wherever it is.

A character without an `id`, such as a character of the original, gets one when it is saved. So if you load the same
file again and save, you get another folder.

When a game cannot be loaded or saved, [the message
box](../systems/ui/message-box.md#what-this-engine-does-with-a-box) says so, and the current game stays as it is.

A game that was saved on the map where the player is loads in a few milliseconds. The walls or the blocks of the
overworld and the models stay (`LevelScene::restart`, `OverworldScene::restart`). What lives and lies there is made
again from the file. The whole map is loaded if the saved game is on another map, or if the player has another body
type.

A loaded segment is as it was, just like [a segment that the player comes back to](../playing.md). On the overworld the
player is put on the ground, or on a prop that is under the saved height and no more than 4,096 units below it. Such a
prop is the floor of a building that stands over the ground. A player who was saved with their feet in water stays where
they were.
