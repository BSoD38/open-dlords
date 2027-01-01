# The overworld in the viewer

```sh
dlview "/path/to/Dungeon Lords" --overworld
```

`--overworld` shows the land between the levels: its ground with the textures, the shade
and the roads of its tiles, in the light of the hour, and its water, both in the fog, as
the game draws them ([systems/terrain-drawing.md](../systems/terrain-drawing.md)). The camera
flies over it. It starts where the player arrives by the first of the game's [entries to
the overworld](../formats/tables/segment-table.md#where-the-player-arrives), a little above the
ground, and looks along the entry's heading, the way a player character faces by its own
in a level
([systems/level-drawing.md](../systems/level-drawing.md#the-light-the-player-carries)).

On the ground are the props of its scenery: the trees and the bushes with their leaves, which
sway in the wind, the boulders and the rocks. Each is lit by the day as the game lights an
object outdoors: from one side, lower the larger the object is, and dimmed by the shade of
the ground under it ([systems/model-drawing.md](../systems/model-drawing.md#the-sun)). Each is
in the fog. A prop is drawn up to the game's fade end, a little short of the view distance,
and opaque up to there. The props need the models and the light factors of [the
import](README.md#the-import).

With them are the props that are placed by hand
([systems/terrain-drawing.md](../systems/terrain-drawing.md#what-is-placed-by-hand)): the walls,
gates and houses of the towns, bridges, palisades and tents, and the chests, tables, signs
and lanterns in and around them, lit and culled by distance as the scenery is. One loops the
animation it starts in as in a level, so that a flag waves, and nothing turns one on.

The monsters and the items that the same list places are there as well
([systems/monsters-and-items.md](../systems/monsters-and-items.md)): a monster on the ground or
at the height its record keeps it at, an item where it is stored. They are lit, fogged and
culled by distance as the props are. A monster is animated as in a level, wears and holds
what one in a level does, and every second one is mirrored. The NPCs go about there too
([systems/creature-behaviour.md](../systems/creature-behaviour.md#on-the-overworld)): patrols
walk their rounds, and people walk about in their houses. They go around each other and
around what stands there, and stop at water. All of them do so from the start, near the
camera or not. They take the camera for a player character as those of a level do: a few come
after it from the start, and Enter speaks to the one ahead. The events of the overworld run
as well, but its switches cannot be used.

Between them grow the grass, the scrub and the flowers
([systems/terrain-drawing.md](../systems/terrain-drawing.md#the-ground-cover)): vertical
billboard sprites perpendicular to the camera's view direction, in the light of the day on
the ground and its shade, swaying in a wind of their own and fading out from two thirds of
the view distance. The viewer reads their kinds with the models, so `--no-props` leaves
them out as well.

The ground is drawn at its finest level of detail everywhere, as far as the game's view
distance: the viewer does not simplify far ground as the game does. Blocks of terrain are
streamed as the camera comes near them, read and built on a worker thread, so that no frame
waits for the disk. A frame takes those that are ready, four at most, and releases those the
camera has left behind. A block shows when it is ready, so that flying fast the far ground
can pop in a moment late, and its props with it. A block that cannot be read is left out,
and the viewer says why. A screenshot of the overworld waits for every block of its view.

The view distance can be longer than the game's, which is the viewer's own and not the game's
look: `--view-distance`, and V and C in the window, set how far the ground is drawn. The
fog's start and end are then scaled by the ratio of the view distance to the game's, so that
as much of what is seen is clear as in the game. No point of the land is more than 2,897
cells from another. Of the blocks within the view distance, those that are wholly outside the
view frustum are culled; the others are drawn at their finest level of detail however far
they are. The props are drawn as far as the ground, those of a model instanced together, and
the ground cover to 0.85 of the view distance.

The light of the day, the range of the fog and how far a tile's texture coordinates are inset
from the texture's edge are those of the release shown, which the viewer tells by
`DLSteamEdition.exe` as for a level. In the south-west of the land the ground is lit red and
the fog is that of the game's red sky. The fog, the hours and the arrival points come from
[the import](README.md#the-import). Over the land is [the sky](README.md#the-sky).

The camera carries the light that a player character carries where there is terrain
([systems/terrain-drawing.md](../systems/terrain-drawing.md#the-light-the-player-carries)), as if
the player stood as far under it as the camera starts over the ground, facing the way the
camera looks: one light on the ground, the ground cover and, in the Collector's Edition, the
water, and one on the props, the monsters and the items. It shows by night: in the
Collector's Edition it lifts what is near out of the dark, in the Steam release it tints the
ground a pale blue. The props near a lantern, a torch or a camp fire are lit by it as well
([systems/model-drawing.md](../systems/model-drawing.md#the-lights-that-props-carry)).

| Option | Does |
|---|---|
| `--arrival <number>` | Places the camera where the player arrives by that entry to the overworld. Without it, by the first |
| `--at <x>,<y>,<z>` | Places the camera at that position, in world units: 1,024 to a cell of the terrain. The camera then looks along the world's Z, horizontally, until `--yaw` and `--pitch` rotate it |
| `--yaw <degrees>`, `--pitch <degrees>` | Looks that way: from the world's Z towards its X, and above the horizon |
| `--fov <degrees>` | The vertical field of view of [the camera](README.md#the-camera), from 1 to 179. Without it, the game's |
| `--hour <0-24>` | The hour that lights the ground and colours the fog. Noon without it |
| `--weather <0-3>` | The weather of the Steam release's [sky](README.md#the-sky), from fair to overcast. Fair without it |
| `--view-distance <cells>` | Draws the ground that far from the camera, in cells, at most 4,096, with the fog scaled by the same factor. Without it, the game's view distance: 70 cells in the Collector's Edition, 104 in the Steam release |
| `--no-vsync` | In the window, presents frames as fast as they are drawn where the window system lets it, not at the display's refresh rate, and prints the frame rate on exit |
| `--unlit` | Shows the ground's textures without its shade and the light of the day |
| `--light-alone` | Shows the shade and the light on white ground |
| `--no-roads` | Leaves the roads out |
| `--no-water` | Leaves the water out |
| `--no-props` | Leaves out all that stands on the ground: the scenery's props, the placed props, the monsters, the items and the ground cover |
| `--no-cover` | Hides the ground cover, until its key shows it |
| `--no-placed` | Hides the props that are placed by hand, until their key shows them |
| `--no-monsters`, `--no-items` | Hides the monsters, the items, until their key shows them |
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
| N, P | Moves the camera to the next arrival point, the one before |
| Page Up, Page Down | An hour earlier, an hour later |
| R | Back to the start |
| L | The ground with its light, without it, the light alone |
| K | The roads, hidden and shown |
| H | The water, hidden and shown |
| O | The scenery's props, hidden and shown |
| U | The ground cover, hidden and shown |
| B | The placed props, hidden and shown |
| 0 | The creatures no longer notice the camera, and notice it again |
| Enter | Speaks to the nearest NPC that the camera looks at, who hears it from within 4,096 world units |
| X | The monsters, hidden and shown |
| J | What the monsters wear and hold, with the texture swaps on their bodies, hidden and shown |
| I | The items, hidden and shown |
| T | The light the player carries, off and on |
| 1, 2, 3, 4, 5 | Launches an [effect](effects.md) from the camera: a fire missile, a bolt, a shadow missile, an orb, a swirl |
| G | The fog, off and on |
| Y | The sky, hidden and shown |
| Home, End | The weather before, the weather after, of the Steam release |
| V, C | The view distance a quarter longer, and as much shorter, between 8 and 4,096 cells |
| Escape | Leaves |

The window's title has how many of the blocks held were visible in the last frame, how many
of their props, of their monsters and of their items, how many sprites of ground cover the
visible blocks hold, the view distance in cells, the hour, what is hidden, whether the
player's light is off, how many effects are alight and how many particles there are, the
weather with the Steam release, whether the camera is under the red sky, the camera
position, which `--at` takes, and the frame rate over the last half second.

What is not there yet:

- Monsters that hide, those that wait to be woken, and what a monster does about somebody it
  has seen, as in a level.
- The fading of a prop, a monster or an item near the view distance: it is drawn or not.
- The camera goes through the ground. Under the water it has [the fog of the
  game](../systems/terrain-drawing.md#fog) there, and sees the surface from below.
