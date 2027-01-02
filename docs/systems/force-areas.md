# Force areas

A force area is a box that moves the player who is in it. It carries the player to a waypoint, throws the player
across a chasm, cuts a jump short, whirls the player round, pulls a swimmer along or pushes a swimmer away. The game has
19 of them, in the sewer of Fargrove, in the Shadow Ruins, in the chamber of the Naga and in a strait of the overworld.
"Force area" is the name that this engine gives them. The game's files have no name for them.

[Player movement](player-movement.md) explains walking, jumps, falls and swimming, which these areas change.

**Source:** the code of the Collector's Edition (1.5C), compared with Steam. The two versions have the same 19 rows
and the same numbers in the code. They differ in one thing, the [downdraft](#the-six-kinds). Where each area is was
read from the files of the levels: their walls and floors, their waypoints and their scene tables. None of them was seen
in play.

## Who is moved

- A force area moves **players only**. The game goes through the areas in the routine that steers a player, once a
  frame for each player. No creature is moved.
- A player who is petrified is moved too. A dead player is not.
- A player is in an area while the player's feet are in its box. The faces of the box count as inside.
- The game checks every row of the segment and the level that the player is in, in the order of the table. Two areas
  that overlap both act.
- A force area is not one of [the areas of a segment](scene-logic.md#areas). It has no state flag and no trigger, and
  nothing switches it on or off.

## The six kinds

Lengths are in world units and angles in units of 1,024 to the full turn, as on the page about movement.

**1. Carry.** The area moves the player towards a waypoint of the level, at 8,192 a second in every row.

- The move goes from the middle of the player's body, so the middle ends at the waypoint.
- While an area carries a player, the player does not move by the keys, and does not fall. The player turns towards
  where the area carries them, at up to 1,536 a second. The turn takes a second to reach that speed.
- The height of a later fall counts from where the carry ends. So a carry takes away the cost of a fall.
- The time that the player has been in the air goes on during the carry. A fall after the carry is therefore fast from
  its first moment.
- The carry ends when the feet leave the box. An area whose waypoint is inside the box holds the player at the waypoint.
- It does nothing on the overworld, and nothing to a player who is being thrown.

**2. Throw.** When a player steps into the area, the game remembers the row for that player and plays sound 66 of
`MONSOUND.DAT` at the player.

- From then on the game carries the player to the waypoint as a carry does, also outside the box.
- The throw ends once the player is nearer to the waypoint than 1,024 over the ground, or further than 8,192.
- At its end the player cannot walk, jump or roll for one second. A knockback of 2,560 a second takes the player on
  towards the waypoint.
- A player who is being thrown starts no other throw, and no carry and no downdraft act on them.
- The game writes the row to its saved game, so a throw goes on after a load.

**3. Downdraft.** In each frame the area adds 4 times the length of the frame to the time that the player has been in
the air. The drop of a jump and of a fall grows with that time.

- The clock of the Collector's Edition counts twice the length of a frame anyway. So in the area the time runs 3 times
  as fast, and a standing jump reaches about a third of its height.
- The clock of Steam counts the length of a frame. So there the time runs 5 times as fast, and a jump reaches about a
  fifth.
- On the ground the area does nothing.

**4. Whirl.** The area acts within a radius of the middle of its box. With `d` the distance of the player from that
middle over the ground and `t = (radius − d) / radius`:

- The player goes round the middle at `t × (t + 1) × 768` a second, and at 4 a second at least. That is one and a half
  turns a second at the middle.
- A player who is nearer to the middle than 512 is put 512 from it.
- The area knocks the player outwards at `t × 4,096 + 128` a second.
- The player's heading turns by 1.5 × `t` times the angle that the player went round.
- In the whirl a fall and the way down of a jump have a `C` of 409.6, in place of 12,288 and 3,277. A standing jump
  rises about 2,100 there, and a jump from a run about 3,000. These two heights are worked out from the formula.
- The height of a fall counts from where the player leaves the whirl. On leaving, the time that the player has been in
  the air drops to a third (0.33).
- The player keeps the keys.

**5. Pull.** The area moves the player towards a point that is 8,192 below the player, at a speed that grows by 512 a
second for as long as the player is in such an area. The speed starts again from nothing once the player has been
outside.

- The game does not lift a swimmer in the area to the surface.
- The player keeps the keys. The pull is faster than a player swims after about three and a half seconds in the
  Collector's Edition, and after five in Steam.

**6. Repel.** The area acts within a radius of a point. With `d` and `t` as for the whirl, it moves the player away
from the point at `t × (t + 1) × 8,192` a second, and at 4 a second at least. The player keeps the keys.

A ladder or a ledge inside a force area was not looked for.

## Where the 19 are

| Rows | Place | Kind | What it does there |
|---|---|---|---|
| 0 to 2 | Segment 44, level 1: the sewer of Fargrove, at its entry | Carry | Three boxes, one under the other, in the shaft below the room where the player arrives. They hand the player down from waypoint to waypoint (752, 751, 750) and let go over the water of the sewer |
| 3 | Segment 45, level 1: the Shadow Ruins | Carry | A pit shaped like a funnel under the two isles of shadow. The waypoint (231) is inside the box, so the area holds the player there. Area 199 around it takes the player to level 3 |
| 4 to 12 | The same level | Throw | Nine pads in a hall with three lanes across two chasms. Each pad throws the player east to the next platform of a lane: from the first column to the same lane, the lower lane and the upper lane; from the other two columns the two upper lanes swap and the lower lane goes straight on |
| 13, 14 | The same hall | Downdraft | Two strips over the chasms between the lanes. A jump from lane to lane falls short |
| 15 | The same level | Whirl | A room under a dome, around the Shadow Crystal (item 212) that floats 5,230 over its floor. Radius 5,120 |
| 16, 17 | The overworld | Pull | Two boxes side by side in a strait of the sea in the east, at the prop "SeaOWoe Vortex". The first pulls towards the vortex, the second on past it, both downwards |
| 18 | Segment 47, level 2: the chamber of the Naga | Repel | Under the water of the pool, south of the platform with the Horn Altar. Radius 10,240 around a point on the middle line of the platform |

What this means for the way of the story:

- **The sewer (rows 0 to 2) is on the way.** The player enters the sewer in a room whose floor is 13,400 above the
  bottom of the shaft beside it, and the waypoints lead on through the shaft alone. Without the three areas the fall
  would cost far more hit points than a new character has. With them the player falls 9,000 into the first box, is
  carried to the end of the shaft and drops the last 2,200 to the floor of the sewer, which is under water.
- **The Shadow Ruins.** The hall of the pads lies behind a Shadow Gate (object 42), and the chasm has a gate (object
  43) that takes a player who fell back to the start of the hall. Whether the story needs the hall, the pit or the
  crystal in the whirl was not traced.
- **The strait.** Whether the way to the Isle of the Damned crosses the two boxes is not known.
- **The chamber of the Naga.** The platform can be walked onto from the north, so the area only keeps a swimmer from
  coming at it from the south.

The rows are in [a table of the executable](../formats/tables/scene-tables.md#tables-of-the-executable).

## What this engine does

`Simulation::apply_forces_to_player` ([`force_areas.cpp`](../../engine/simulation/force_areas.cpp)) goes through
`SceneRules::force_areas` in every update, before the player moves. A level and the overworld use the same code. The
importer reads the rows from the executable into `scene_rules.odl`, and `dltool scenerules` prints them.

All six kinds are built as above, by the numbers of the table. The downdraft goes by the
[movement rules](rulesets.md) that are played. A saved game keeps the row of a throw that is under way and the time that
a pull has lasted ([engine saves](../formats/engine-saves.md)).

Not as in the game:

- A carried player turns at 1,536 a second at once, without the second that the turn takes to reach that speed.
- A carried player is shown standing. In the game the player runs on the spot while the key is held. What the game
  shows with no key held was inferred, not read.
- The whirl knocks the player straight outwards. The game adds each frame's knockback to the one before, so its
  direction lags behind a little.
- The whirl, the pull and the push move a player up a step of 768. In the game the whirl and the push climb 256.
- The game moves the body a second time in a frame with a pull or a push, which also counts the time in the air twice
  there. The engine moves it once.
- The engine keeps the time of a pull in the saved game. Whether the game does was not read.

## Open points

- What a force area looks and sounds like. The game plays one sound, at the start of a throw. Everything else the
  player sees there is a prop or an emitter of the level.
- Whether the areas of the Shadow Ruins and of the strait work as described: they were not seen in play.

| Routine or table | 1.5C | Steam |
|---|---|---|
| The force areas of a player, each frame | `0045d520` | `0046c640` |
| The table of 19 rows | `00611948` | `00755df8` |
| Moving a body towards a point | `00456ca0` | `0046aea0` |
| Moving a body by a vector | `0045d3a0` | `0046c4c0` |
| The sound of a throw | `0045d4c0` | `0046c5f0` |
| The rows of the throws under way, one for each player | `030b8aa0` | `032fe1a0` |
| The fall, with the whirl's `C` | `005419f0` | `00575b10` |
