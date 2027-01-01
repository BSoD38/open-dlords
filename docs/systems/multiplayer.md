# Multiplayer

None of this is built yet. It is the plan for playing together with copies of this engine: first over a direct
connection and on a local network, later perhaps through Steam. Playing with people who run the original game is not
a goal.

## Saved games

- The host's saved game holds everything about every player, including their maps and quick keys. So a
  player can join from any computer, and loading an older saved game takes everyone back.
- Only the host can save and load.
- A player gets the character whose [`id`](../formats/engine-saves.md) matches theirs. A character whose player
  is away stays in the file but does not appear in the world. A player without a character in the file joins as a new one.

## Joining and loading

Joining and loading are the same step. The host sends the whole state as a saved game (`odl::data::Save`), and the
player starts from it with `Play::load`: one player does so when somebody joins, and all players do when the host loads.
The host can load in the middle of a session, and everyone follows without being asked.

- The host checks the file first. If it cannot be used, the session simply goes on.
- Each load gives the session a new number, and every message carries it. Messages with an old number are
  dropped, so an attack or a pick-up from before the load has no effect afterwards.
- The game pauses, with a notice, until everyone has loaded. It does not wait forever: a player who takes too long
  comes in later, like someone who joins.
- A player who is already on the right map keeps the walls and models of that map.

## Who decides

The host decides everything that happens in the world, including the dice. The players' computers never have to roll
the same numbers.

## Size of the maps

The explored maps must stay cheap to send: one bit per cell, compressed, sent once when a player joins or
enters a segment. After that only newly explored cells are sent, every few seconds.

The map of the overworld takes 1.2 MB the way Steam stores it and 140 KB at one bit per cell, as in the Collector's
Edition. Compressed, it is under 1 KB in the saved games that were looked at.
