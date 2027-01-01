# The overworld in the viewer

```sh
dlview "/path/to/Dungeon Lords" --overworld
```

`--overworld` shows the land between the levels, and the camera flies over it. It shows the ground with the textures,
the shade and the roads of its tiles, in the light of the hour, and the water, both in the fog, as the game draws them
([systems/terrain-drawing.md](../systems/terrain-drawing.md)). The camera starts a little above the ground where the
player arrives by the first of the game's
[entries to the overworld](../formats/tables/segment-table.md#where-the-player-arrives). It looks along the entry's
heading, which a player character faces in the same way as a heading in a level
([systems/level-drawing.md](../systems/level-drawing.md#the-light-the-player-carries)).

The props of the scenery stand on the ground: the trees and the bushes with their leaves, which sway in the wind, the
boulders and the rocks. The day lights each prop as the game lights an object outdoors: from one side, from lower down
the larger the object is, and dimmed by the shade of the ground under it
([systems/model-drawing.md](../systems/model-drawing.md#the-sun)). The props are in the fog. A prop is drawn, opaque, up
to the game's fade end, which is a little short of the view distance. The props need the models and the light factors of
[the import](README.md#data-imported-from-the-game).

The props that are placed by hand are there too
([systems/terrain-drawing.md](../systems/terrain-drawing.md#placed-objects)): the walls, gates and houses of the
towns, bridges, palisades and tents, and the chests, tables, signs and lanterns in and around them. They are lit and
culled by distance as the scenery is. Such a prop loops the animation that it starts in, as in a level, so that a flag
waves. Nothing turns one of these props on.

The monsters and the items that the same list places are there as well
([systems/monsters-and-items.md](../systems/monsters-and-items.md)). A monster is on the ground or at the height that
its record keeps it at, and an item is where it is stored. Monsters and items are lit, fogged and culled by distance as
the props are. A monster is animated as in a level, and wears and holds what a monster in a level does. Every second
monster is mirrored.

The NPCs go about there too ([systems/creature-behaviour.md](../systems/creature-behaviour.md#on-the-overworld)):
patrols walk their rounds, and people walk about in their houses. They go around each other and around what stands
there, and stop at water. All of them do this from the start, whether or not they are near the camera. They treat the
camera as a player character, as the creatures of a level do: a few come after it from the start, and Enter speaks to
the character ahead. The events of the overworld run as well, but its switches cannot be used.

The grass, the scrub and the flowers grow between all of these
([systems/terrain-drawing.md](../systems/terrain-drawing.md#the-ground-cover)). They are vertical billboard sprites,
perpendicular to the camera's view direction. They have the light of the day on the ground and the ground's shade, sway
in a wind of their own, and fade out from two thirds of the view distance on. The viewer reads their kinds together with
the models, so `--no-props` leaves them out as well.

The viewer draws the ground at its finest level of detail everywhere, up to the game's view distance. It does not
simplify far ground as the game does.

Blocks of terrain are streamed as the camera comes near them. A worker thread reads and builds them, so that no frame
waits for the disk. A frame takes in the blocks that are ready, four at most, and releases the blocks that the camera
has left behind. A block appears when it is ready, so when flying fast the far ground, and the props on it, can pop in a
moment late. A block that cannot be read is left out, and the viewer says why. A screenshot of the overworld waits for
every block of its view.

The view distance can be set longer than the game's. That is a feature of the viewer and not how the game looks.
`--view-distance`, and V and C in the window, set how far the ground is drawn. The fog's start and end are then scaled
by the ratio of this view distance to the game's, so that the same share of what is seen is clear as in the game. No
point of the land is more than 2,897 cells from another. Blocks within the view distance that are wholly outside the
view frustum are culled. The other blocks are drawn at their finest level of detail however far away they are. The props
are drawn as far as the ground, with the props of one model instanced together, and the ground cover up to 0.85 of the
view distance.

The light of the day, the range of the fog and how far a tile's texture coordinates are inset from the texture's edge
are those of the version being shown. The viewer tells the version by `DLSteamEdition.exe`, as for a level. In the
south-west of the land the ground is lit red and the fog is that of the game's red sky. The fog, the hours and the
arrival points come from [the import](README.md#data-imported-from-the-game). [The sky](README.md#the-sky) is over the land.

Where there is terrain, the camera carries the light that a player character carries
([systems/terrain-drawing.md](../systems/terrain-drawing.md#the-light-the-player-carries)). The light is placed as if
the player faced the way the camera looks and stood as far below the camera as the camera starts above the ground. One
light falls on the ground, the ground cover and, in the Collector's Edition, the water. A second light falls on the
props, the monsters and the items. The light shows by night: in the Collector's Edition it lifts what is near out of the
dark, and in the Steam version it tints the ground a pale blue. The props near a lantern, a torch or a camp fire are
also lit by that ([systems/model-drawing.md](../systems/model-drawing.md#the-lights-that-props-carry)).

| Option | Does |
|---|---|
| `--arrival <number>` | Places the camera where the player arrives by that entry to the overworld. Without it, by the first |
| `--at <x>,<y>,<z>` | Places the camera at that position, in world units: 1,024 to a cell of the terrain. The camera then looks along the world's Z, horizontally, until `--yaw` and `--pitch` rotate it |
| `--yaw <degrees>`, `--pitch <degrees>` | Looks that way: from the world's Z towards its X, and above the horizon |
| `--fov <degrees>` | The vertical field of view of [the camera](README.md#the-camera), from 1 to 179. Without it, the game's |
| `--hour <0-24>` | The hour that lights the ground and colours the fog. Noon without it |
| `--weather <0-3>` | The weather of the Steam version's [sky](README.md#the-sky), from fair to overcast. Fair without it |
| `--view-distance <cells>` | Draws the ground that far from the camera, in cells, at most 4,096, with the fog scaled by the same factor. Without it, the game's view distance: 70 cells in the Collector's Edition, 104 in the Steam version |
| `--no-vsync` | In the window, presents frames as fast as they are drawn where the window system lets it, not at the display's refresh rate, and prints the frame rate on exit |
| `--unlit` | Shows the ground's textures without its shade and the light of the day |
| `--light-alone` | Shows the shade and the light on white ground |
| `--no-roads` | Leaves the roads out |
| `--no-water` | Leaves the water out |
| `--no-props` | Leaves out everything that stands on the ground: the scenery's props, the placed props, the monsters, the items and the ground cover |
| `--no-cover` | Hides the ground cover, until its key shows it |
| `--no-placed` | Hides the props that are placed by hand, until their key shows them |
| `--no-monsters`, `--no-items` | Hides the monsters or the items, until their key shows them |
| `--no-gear` | Shows the monsters without what they wear and hold, their bodies as the models have them |
| `--unnoticed` | Has the creatures go about as if nobody were there |
| `--no-player-light` | Shows the overworld without the light the player carries |
| `--launch <effect>` | Launches an [effect](effects.md) from the camera: `fire`, `bolt`, `shadow`, `orb` or `swirl`, or the game's number of a kind |
| `--emit <kind>` | Makes a [particle emitter](effects.md) of a kind of the effect table ahead of the camera |
| `--no-fog` | Shows the overworld without its fog, on the viewer's own background |
| `--no-sky` | Leaves out the sky |
| `--seconds <s>` | With `--shot`: how long the water has run, the wind has blown, the clouds have drifted and an effect of `--launch` has lived, 3,600 at most |

`--shot`, `--size`, `--device`, `--devices`, `--validate` and `--frames` work as for a model.

| Input | Does |
|---|---|
| The keys where W, A, S and D are on a QWERTY keyboard | Forwards, left, backwards, right, whatever the keyboard's layout |
| Those of Q and E | Down, up |
| Shift | Four times as fast |
| Wheel | Faster, slower |
| Drag with the left button, the arrows | Looks around |
| N, P | Moves the camera to the next or the previous arrival point |
| Page Up, Page Down | An hour earlier, an hour later |
| R | Back to the start |
| L | The ground with its light, without it, the light alone |
| K | The roads, hidden and shown |
| H | The water, hidden and shown |
| O | The scenery's props, hidden and shown |
| U | The ground cover, hidden and shown |
| B | The placed props, hidden and shown |
| 0 | Makes the creatures stop noticing the camera, or notice it again |
| Enter | Speaks to the nearest NPC that the camera looks at. The NPC hears it from within 4,096 world units |
| X | The monsters, hidden and shown |
| J | What the monsters wear and hold, with the texture swaps on their bodies, hidden and shown |
| I | The items, hidden and shown |
| T | The light the player carries, off and on |
| 1, 2, 3, 4, 5 | Launches an [effect](effects.md) from the camera: a fire missile, a bolt, a shadow missile, an orb, a swirl |
| G | The fog, off and on |
| Y | The sky, hidden and shown |
| Home, End | The previous or the next weather of the Steam version |
| V, C | Makes the view distance a quarter longer or shorter, between 8 and 4,096 cells |
| Escape | Leaves |

The window's title shows:

- how many of the held blocks were visible in the last frame, and how many of their props, monsters and items;
- how many sprites of ground cover the visible blocks hold;
- the view distance in cells, and the hour;
- what is hidden, and whether the player's light is off;
- how many effects are alight and how many particles there are;
- the weather, with the Steam version;
- whether the camera is under the red sky;
- the camera position, which `--at` takes;
- the frame rate over the last half second.

What is not there yet:

- Monsters that hide, monsters that wait to be woken, and what a monster does about somebody it has seen, as in a level.
- The fading of a prop, a monster or an item near the view distance: it is either drawn or not.
- The camera goes through the ground. Under the water it has [the fog of the game](../systems/terrain-drawing.md#fog)
  for that case, and sees the surface from below.
