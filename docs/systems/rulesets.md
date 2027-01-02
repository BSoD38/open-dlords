# Mixing the rules of both versions

The Collector's Edition and Steam have different rules. A game uses the rules of the version that is played, but the
player can take eight groups of rules from the other version. The groups are under `rules` in
[`settings.json`](../formats/configuration.md#what-this-engine-does), and the window that Pause opens has a list for
each group.

| Group | What it covers | What it needs from the other version |
|---|---|---|
| `movement` | [The speeds, the jumps, the rolls, the swimming and the way the keys turn the player](player-movement.md#the-steam-version), the fall with Levitation and the [downdraft](force-areas.md#the-six-kinds) | Nothing |
| `survival` | [What a fall costs](statuses.md#falls), and [how long the player can hold the breath](statuses.md#under-water) | Nothing |
| `healing` | [The hit points that a player gets back by itself](statuses.md#healing-by-itself), and what stops that | Nothing |
| `encounters` | [How many creatures a random encounter brings, how strong they are and of which monsters](random-encounters.md#the-steam-version) | Its folder, for the rules of the Collector's Edition in a game of Steam |
| `locks` | [The attempt at a lock or a trap, the button BASH, and what an attempt comes to](scene-logic.md#the-steam-version) | Nothing |
| `loot` | [What the dead leave, on the ground or on the body, and how long the body lies there](treasure.md#what-the-dead-leave) | Nothing |
| `conversation` | [Whether the player and the creatures stand still during a conversation, whether walking away ends it, and which reply is picked when it is closed at a question](ui/conversation.md#what-this-engine-does) | Nothing |
| `music` | [The music](audio.md#music): Steam's tracks in play, or the theme of the menu alone | Its folder, for Steam's music in a game of the Collector's Edition |

A change applies at once. Changing the rules for locks closes the lock screen if it is open. Saved games do not store
the rules, so a loaded game uses the current settings.

## Giving the game both folders

```sh
open-dlords "/path/to/the version that is played" "/path/to/the other version"
```

You can also choose both folders and the main game on [the start screen](../playing.md#the-start-screen).

On the command line, the order of the folders says which version is played: the first folder gives the levels, items, monsters, saved games
and characters. The program tells the versions apart by their executables, and refuses two folders of the same version.

The program [imports](../viewer/README.md#data-imported-from-the-game) the other folder as it does the first, into a folder of its own,
and reads only its tables, its music, and for a game of the Collector's Edition the art and the texts of [the parts of
Steam's UI](ui/README.md#what-this-engine-does). If a rule needs the other folder and the program does not have it, the rule of the version in
play is used instead. The setting stays as it is, and the window of the settings says that it is not in use.

**Monsters have other numbers in the two versions.** Steam put new monsters in the place of old ones. For example, 391
is an Occult Adept in the Collector's Edition and a Deadly Asp in Steam, and 398 is a Town Guard and a Venom Stinger. So
the encounter tables cannot simply be exchanged:

- The tables of the Collector's Edition name monsters that a game of Steam has too, under the same numbers. With both
  folders, a game of Steam draws the encounters of the Collector's Edition from these tables.
- [Five tables](../formats/tables/encounter-table.md#the-tables-of-monsters) of Steam name its new monsters. A game of the
  Collector's Edition keeps its own tables under the rules of Steam, with or without the other folder.

## What the settings do not change

- A character keeps the skills of the version that it was made in, by their numbers in that version. The Collector's
  Edition has no Bash. So under the rules of Steam, its character forces a lock like a character without the skill: with
  10 % at level 1 and 5 % from level 2 on. Both versions have Athletics, so a character keeps its level in that skill
  under either rules of `movement` and `survival`.
- Gear that helps the healing does what it does in its own version, under either rules of `healing`. An item of the
  Collector's Edition gives one hit point every so many seconds. An item of Steam multiplies the healing.
- The number of hit points does not change with `healing`. At level 1 with a Vitality of 20, Steam's rules give back
  about 2 hit points a second, and those of the Collector's Edition 1 every 9 seconds.
- [How a find is made](treasure.md#quality-and-bonuses-of-found-items) belongs to the items of the version in play. The items of the
  Collector's Edition have no quality to roll.

**Not to choose yet**: the fight, the spells, the statuses, the growth of a character and what a character can wear.
These rules rest on the character sheet and on the tables of the items and the monsters, and the two versions number and
fill in these tables differently. For example, a point buys a skill in Steam, but a skill costs thousands of points in
the Collector's Edition. A character would have to be converted, or keep the rules that it was made by.

## What this engine does

`odl::data::RuleChoice` is what the player asks for. `rules_of` (`game/rulesets.h`) says which version a group follows,
and `can_use_rules` whether it can. `Play::set_rules` passes the result to every scene that is loaded:
`Simulation::set_rulesets` for the movement, the falls and the breath, the healing, the locks and the loot, and
`Simulation::set_encounter_rules` with the tables. `Play` itself follows the rules of the conversations, and `Ui` does
for the keys. `GameAudio` asks `Play::is_steam_ruled` for the music. `Game::other_version` holds the install and the
tables of the other version. Without these calls a simulation follows the version of its combat rules, as it does in
the viewer.
