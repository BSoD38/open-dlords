# Moon Bridges

A Moon Bridge is a platform that takes a player to another Moon Bridge. The game has six of them: one in Fargrove and
five on the overworld. The player uses the platform with the Moonstone in the pack, picks three runes on a page, and
arrives at the bridge that has these three runes. The last bridge, in the Vale of Ruin, is where the story ends.

**Source:** the code of the Collector's Edition (1.5C) and of Steam, which were both read. The table of the bridges has
the same six rows in both versions. Where the props stand was read from the files of the levels and of the overworld.
Nothing on this page was seen in play. What is inferred is marked.

## What happens

1. The player uses the prop of a bridge. Without item 118, the Moonstone, the player is told ITEM REQUIRED (string
   5000) and nothing else happens.
2. With the Moonstone the page of the Moon Bridge opens, if the player is within 3,584 world units of the prop's
   position. Further away nothing happens, and no message is shown.
3. Opening the page teaches the player the bridge that the player is at. A player who carries item 327 also learns the
   bridge of the Vale of Ruin.
4. The page offers the runes of the bridges that the player knows. There are nine runes, and each bridge has three of
   them in an order. The player picks three runes.
5. The player departs. The departure lasts 3 seconds, with an effect and two sounds at the bridge.
6. Then the game looks for the bridge that has the three picked runes in the order of the picks, and the player
   arrives there, or is told why not.

## The six bridges

A bridge is a row of a table of the executable. The prop of a bridge is of kind 126 of
[`D6PROP.DAT`](../formats/tables/data-tables.md), the only kind with the flag `0x1000000`. No other prop of that
kind is placed in either version.

| Row | Where | Segment, level | Prop | Runes | Blocked by | Name |
|---|---|---|---|---|---|---|
| 0 | Fargrove | 40, level 2 | object 200046 | 4, 3, 0 | flag 60 | 8900 |
| 1 | Arindale | overworld | placement 111 | 2, 0, 5 | flag 60 | 8901 |
| 2 | Talendor | overworld | placement 325 | 6, 2, 5 | nothing | 8902 |
| 3 | The Northlands | overworld | placement 326 | 5, 3, 2 | flag 60 | 8903 |
| 4 | The Forbidden Lands | overworld | placement 328 | 0, 7, 1 | flag 60 | 8904 |
| 5 | The Vale of Ruin | overworld | placement 327 | 8, 6, 7 | flag 60 | 8905 |

- The runes are numbered from 0 to 8. The page calls them MOON GLYPHS (string 5067).
- The flag is a [state flag](scene-logic.md) of segment 0. While the flag is set, nobody can arrive at the bridge.
- The name is a string of `D6STRING.DAT`.
- Row 5 also names item 327. No other row names an item.
- Each row has the place where a player arrives, in units of 1,024 world units from the origin of the level. The place
  of Fargrove's row is 518 units above its prop.

The player's record has one byte for the bridges that the player knows, with a bit for each row. The byte is number 122
of the 256 bytes of the player's [quests](ui/quests.md), so the game keeps it in its
[saved games](../formats/saved-games.md).

## The page

Both versions show the destination: a bridge that the player knows, with its name and its three runes. It is the bridge
at hand when the page opens. Two buttons turn to the next and to the previous bridge that the player knows, and go
round at the ends. The destination is only a reminder of the runes: it chooses nothing.

Both versions show the nine runes in three rows of three. A rune is shown and can be pressed only when it is a rune of
a bridge that the player knows. Each rune can be picked once.

| | Collector's Edition | Steam |
|---|---|---|
| Also shown | The bridge at hand with its three runes | The runes picked so far, in three slots |
| The third rune | Departs at once. A pick cannot be taken back | Stays picked. No fourth rune can be picked |
| Buttons | A cross that closes | ACTIVATE (string 5263), which departs and works only with three runes picked; CLEAR (5264), which takes all picks back; LEAVE (5265); a cross that closes |
| Keys | Escape and the key that jumps close the page | None |

During a departure the page stays open and reads no press and no key. The page of the Collector's Edition is drawn
as before, with its three runes lit. The page of Steam is drawn as before too, with its three picked runes, and
nothing is lit under the pointer.

[The page of the Moon Bridge](ui/moon-bridge.md) has where everything is on the page of each version, its art, and
what each click does.

## The departure

- The game takes the place of the bridge at hand from the table, sets the place down on the ground and raises it by
  512. It launches effect 121 from there to a point 1,024 higher, and plays sound 63 at the higher point, as an event
  [launches an effect](effects/launching.md).
- Once less than 1 second is left, the game plays sound 60 at the higher point.
- The game takes the place as the table has it, without adding the origin of the level. On the overworld that is the
  bridge. In Fargrove it is a point about 229,000 units away from the bridge, so the player there neither sees the
  effect nor hears the sounds: *inferred from the code*.

After the 3 seconds the game goes by the three runes:

| The three runes are | What happens |
|---|---|
| Those of no bridge in that order | Nothing |
| Those of a bridge whose flag is set | The player is told string 5070 and stays |
| Those of the bridge at hand | Nothing |
| Those of a bridge that the player knows | The player is told string 5068 with the name of the bridge, and arrives there |
| Those of a bridge that the player does not know | The player is told string 5069 and stays |

The rows are checked from the top, so a set flag counts first, also for the bridge at hand. Strings 5069 and 5070 have
the same English text. A player can pick the runes of a bridge that the player does not know when each of them is also
a rune of a bridge that the player knows.

A player who arrives in another segment changes segment as through a door, and is put at the place of the row. In the
same segment the player is moved to the place at once.

## What the world does behind the page

The page runs like [a page of the game](ui/message-box.md#what-pauses-while-a-box-or-page-is-open): the creatures are
held and the random encounters are paused, and everything else goes on. In the Collector's Edition the player stands,
because the keys work the page. The page closes without a departure when the game leaves play or a change of segment is
under way.

## In a network game

These parts were read but concern a game with several players only:

- The request to open the page goes to the host. While one player has the page open, another player who uses a bridge
  is told string 5010.
- Every player of the party has to be within the 3,584 units. Otherwise a party of more than one player is told string
  5153.
- In Steam the page also counts the bridges that any player of the party knows.

## What this engine does

- The importer reads the six rows from the executable into
  [`scene_rules.odl`](../formats/tables/scene-tables.md#tables-of-the-executable) (`data::MoonBridge`), and
  `dltool scenerules` prints them.
- The bridges that the player knows are in `data::Character::quests[122]`, as in the game. A
  [saved game](../formats/engine-saves.md) keeps the quests.
- `Simulation::use` ([`moon_bridge.cpp`](../../engine/simulation/moon_bridge.cpp)) asks for the Moonstone and the
  distance. `Play` then opens a `rules::MoonBridgeChoice`
  ([`moon_bridge.h`](../../engine/rules/moon_bridge.h)), which teaches the bridges and holds the picks, the departure
  and its outcome.
- Picking a rune, taking the picks back and departing are three calls of `Play`, and the page says when the player
  departs. `Play::activate_moon_bridge` starts the departure with its effect and its first sound, and `Play` plays the
  second sound.
- While the choice is open, `Play` holds the creatures and pauses the random encounters, and time passes. The role is
  not one of the pages that [stop the world](ui/message-box.md#pausing-in-this-engine). At the end of the departure
  `Play` tells the player and moves the player, in the same segment or to another.
- The [role](ui/README.md) `MoonBridge` of the UI shows the choice, with [the page of either
  version](ui/moon-bridge.md#what-this-engine-does) or with the plain window. The plain window has the bridge at
  hand, the destination with its two buttons, the nine runes by their numbers from 1, and LEAVE. In a game of the
  Collector's Edition the plain window departs with the third rune. In a game of Steam it has ACTIVATE and CLEAR.
- Escape leaves the page, as LEAVE does. The key that jumps leaves the page too, unless the skin of Steam shows it.
- The three messages are [notices](ui/notices.md).

Not as in the game:

- A prop of kind 126 that is in no row does nothing. In the game the Collector's Edition reads outside the table for
  such a prop, and Steam takes row 0. No such prop is placed.
- The engine teaches every bridge whose item the player carries. The game looks at row 5 alone, which is the only row
  with an item.
- The player stands behind the page in a game of Steam too. The frame of Steam's page reads the keys that walk as play
  does: *inferred from the code*.
- The page closes when the player dies. What the game does then was not read.
- Escape leaves the page of Steam too, which reads no key in the game: [a fault that is not
  copied](../original-faults.md#already-better-here).
- In a level the effect and the two sounds are at the bridge, as on the overworld: the engine counts the place from
  the origin of the level. The game has them out of sight and hearing in Fargrove: [a fault that is not
  copied](../original-faults.md#already-better-here).
- On the overworld the foot of the effect is 512 above the floor that is nearest to the player's height, which can be
  the top of the prop. The game sets the point down from far under the ground.
- The messages 5010 and 5153 and the shared knowledge of a party are not built, as the engine has one player.
- A saved game of the original brings none of its quests yet, and so not the bridges that its player knows.

## Open points

- What sets and clears flag 60 of segment 0.
- Whether a player of Steam can walk away from the bridge behind the page, and what then happens at the end of the
  departure.
- Whether the effect and the sounds in Fargrove are really out of reach: the place was computed, not seen.

## Addresses

| What | 1.5C | Steam |
|---|---|---|
| The table: 6 rows of 68 bytes, in Steam of 36 bytes without the name | `00658f90` | `007899c0` |
| The use of a prop, at the flag `0x1000000` | `00443640` at `0044387a` | `00453920` at `00453c35` |
| The search for item 118 | `0044c3a0` | `0045ec50` |
| The request, and its answer | `004ad150`, `004ad0b0`, `004ad010` | `004c71f0`, `004c7110`, `004c7060` |
| The distance of a player to the prop | `0045f9e0` | `0046ec60` |
| The page | `004ea740` | `0050c740`, drawn by `00506c90` |
| The byte of the known bridges, in the player's record | `0x41A` | `0x434` |
| The row of a prop | `004ea270` | `00506b70` |
| The next known bridge | `004ea2c0` | `00506bc0` |
| The row of three runes | `004ea330` | `00506c30` |
| The second sound | `004ea922` | `0050c94d` |
| The move of the player | `004a7540`, `0045f830` | `004c0dc0` |
| The end of the use | `004ad1f0` | `004c7290` |

A row of the table holds:

| Offset in 1.5C | In Steam | Holds |
|---|---|---|
| 0 | 0 | The segment, as an i32 |
| 4 | 4 | The number of the level in the segment, −1 on the overworld |
| 8 | 8 | The state flag of segment 0 that blocks the bridge, 0 for none |
| 12 | 12 | The prop: an object id in a level, the number of a placement on the overworld |
| 16 | – | The name, 32 bytes of text. The message of an arrival takes the name from `D6STRING.DAT` in both versions |
| 48 | 16 | The three runes, as an i16 each |
| 54 | 22 | The item that teaches the bridge, as an i16, 0 for none |
| 56 | 24 | The place of arrival: three floats, in units of 1,024 |
