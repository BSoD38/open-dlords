# The viewer

`dlview` shows a model of the game the way the game draws it: the textures from the model's
file or from the game's image files, alpha-tested, alpha-blended, double-sided, unlit and
scrolling as their names ask. How the game does that is in
[systems/model-drawing.md](systems/model-drawing.md).

It plays a model's animation as Granny samples it, looping, which is what the game has a
model do that it has just made. Other animations of the model can be played on it, once at
a time if asked.

With `--level` it shows a [level](#levels) instead, its walls and its props, to fly through,
and with `--overworld` the ground, the water, the ground cover and the props of
[the overworld](#the-overworld).

## Building

The viewer is built with the rest when CMake finds what it needs:

- the Vulkan headers and loader, and `glslc` to compile the shaders
- SDL 3.2.12 or newer
- GLM

CMake fetches the Vulkan Memory Allocator itself, unless one is installed, and Dear ImGui.

Without them CMake says that the viewer is left out and builds everything else. Pass
`-DODL_BUILD_VIEWER=OFF` to leave it out on purpose. On macOS, Vulkan is MoltenVK.

## Running

```sh
dlview "/path/to/Dungeon Lords" chest
```

The first argument is the folder of a game install. The second is the name of a file in its
`grn_model` folder, with or without `.gr2`; without it the first model is shown. `--body`
names a model by a creature's body type instead.

| Option | Does |
|---|---|
| `--shot <out.png>` | Renders one frame, writes it as a screenshot and exits, without opening a window |
| `--size <W>x<H>` | Size of the window or the screenshot; 1280x720 if not given |
| `--yaw <degrees>`, `--pitch <degrees>`, `--zoom <factor>` | Where the camera starts |
| `--body <number>` | Shows the model of a creature's [body type](#body-types), with the animations the game gives it |
| `--style <0-6>` | Gives the body type the animations of a weapon stance |
| `--skin <0-2>`, `--hair-style <0-6>`, `--hair-colour <0-3>` | Give the body type the [looks](#body-types) that the player picks for their character |
| `--action <number>` | Has the body do an [action](#actions) of the game |
| `--animation <file>` | Plays the animation of another file of `grn_model` on the model |
| `--once` | Plays the animation once and holds its last pose, instead of looping |
| `--seconds <s>` | With `--shot`: how long the animation and the scrolling textures have run, 3,600 at most |
| `--back-to-front` | Sorts alpha-blended triangles back to front, as blending needs, not the way the game does |
| `--clear-undefined` | Skips the textures whose alpha the game reads from uninitialised memory |
| `--import-dir <dir>` | Where the data imported from the game's executable is kept |
| `--device <name>` | Part of the name of the GPU to use. Without it, of those that can present to the window, a discrete GPU before an integrated one. The viewer says which it draws with when the window opens |
| `--devices` | Lists the GPUs and exits |
| `--validate` | Has Vulkan's validation layer check every call and the synchronization between them; the viewer ends with status 3 if it finds fault |
| `--frames <n>` | Exits after showing n frames. With `--shot`, [times](#timing) n frames once the screenshot is written |
| `--crowd <n>` | Shows n instances of the model, in rows, each at its own time in the animation |

In the window:

| Input | Does |
|---|---|
| Drag with the left button | Orbits the camera around the model |
| Wheel | Zooms |
| Left, Right | The model before, the model after, past the files that hold nothing to draw |
| Page Up, Page Down | 25 files back, 25 on |
| Up, Down | The animation before, the animation after, of those that go with the model |
| B | The next body type that is made of the model |
| S | The next weapon stance: none, then each of the seven |
| A, Shift+A | The body does the next [action](#actions) of the game, the one before |
| D | It does the action again |
| F | It stands in a fight, or at ease |
| O | Plays the animation once at a time, or looping |
| R | Puts the camera back |
| L | Lighting on and off |
| T | The order of alpha-blended triangles: the game's, or back to front |
| U | Textures of undefined alpha: drawn opaque, or skipped |
| Space | Stops and starts the time |
| Escape | Leaves |

The viewer prints what each model holds: its meshes, whether it has an animation of its own,
and for every texture its dimensions, where its image comes from and the traits its name
gives it. It also prints each animation as it starts.

A tree or a bush is shown with its leaves when the [model
table](formats/model-table.md#leaves) or a [body type](#body-types) gives its file some. They are
billboards, camera-facing quads with a texture of the game's `sprites` folder, and they
sway in the wind ([systems/model-drawing.md](systems/model-drawing.md#leaves)). The wind
starts with the viewer, so a screenshot taken with `--shot` has it at rest unless
`--seconds` advances it.

## Animations

Nearly half the files of `grn_model` hold an animation and no model. They are for a model
of another file, and the viewer shows nothing for them.

The animations that go with a model, for Up and Down, are:

- its own, which is the first;
- for a model of the [model table](formats/model-table.md#animations), those of its chain.
  The viewer then starts with the first of the chain;
- for the model of a [body type](#body-types), those the game gives the body type;
- for any other file with `_basemodel` in its name, every other file whose name starts the
  same up to there. That is the viewer's guess from the names, not what the game does.

An animation of another file does not apply to a model unless it has a track group of the
model's name; the viewer says so and the model stays in the rest pose of its skeleton.

An animation played once at a time starts and ends where its curves do, and the viewer starts
it again a second after its end. The game can play an animation a number of times instead of
looping it without end; which ones it plays so was not read. One that leads from one state to
another, as the opening of a chest does, only looks right played once.

## Body types

A creature or an NPC is drawn as a body type: a model with the animations the game keeps for
it, each under a number ([formats/body-table.md](formats/body-table.md)).

```sh
dlview "/path/to/Dungeon Lords" --body 41
dlview "/path/to/Dungeon Lords" --body 30 --style 2
dlview "/path/to/Dungeon Lords" --body 30 --skin 1 --hair-style 3 --hair-colour 1
```

- `--body` shows the model of a body type. Going to a model with Left and Right shows it as
  a body type as well, when a body type is made of it. The viewer prints the body type and
  how many animations it has, and starts the one with the number 0, the idle animation
  of a new creature.
- Up and Down go through the body type's animations in the order of their numbers. The title
  and the output name the number with the file.
- Three models are each made into several body types, which differ in their scale or their
  animations. B goes to the next body type of the model.
- A body type starts in the style the game sets it up in, if any. `--style` and S give it
  another: the style's animations take the place of those under the same numbers, and the
  viewer starts the one with the number 9, the stance with the weapon in hand. The styles
  are those of people. On an animal they are animations with nothing for its model.
- `--skin`, `--hair-style` and `--hair-colour` give a body type the looks that the player picks for their character ([systems/monsters-and-items.md](systems/monsters-and-items.md#the-looks-of-a-player-character)).
  Each that is left out is 0. The body gets the textures of a player that wears no armour: its skin
  on every part, and its head by the skin and the colour of the hair. It gets the hair of the look
  as well, in the pose of the body. The viewer prints how many textures were replaced and which item
  the hair is. A body type that no player has keeps its looks. The viewer takes each of the seven
  ways to wear the hair for every body type, where the game offers most body types three.
- Four numbers are no body type, and three body types name a model that the game has no file for.
  For those `--body` ends with a message.

The viewer shows what the files hold, not what the game makes of them:

- An animation for the upper body alone, with `UTP` in its name, leaves the legs in the rest
  pose of the skeleton. The game plays it over the animation the body is in
  ([systems/creature-animation.md](systems/creature-animation.md#four-playback-modes)).
- The model is not drawn at the body type's scale: the camera frames every model the same.
- The models of the player's body types are shown without what an NPC wears, and with the
  textures inside the model unless a look is asked for.

### Actions

The game asks a creature for an action by its number, and a table says which animation that
is and how it is played ([formats/action-table.md](formats/action-table.md)).

```sh
dlview "/path/to/Dungeon Lords" --body 41 --action 12
```

- `--action` has the body do an action once it stands. A goes to the next action that the
  body has an animation for, Shift+A to the one before, and D does the same again. The body
  goes from one into the other as in the game: eased, and an attack over the upper body while
  the legs walk on.
- Action 0 is standing, 1 walking, 2 running, 11 being hit and 12 dying, in one of two ways
  at random; from 26 on there are attacks. The viewer prints the animations that a body
  plays for each.
- F has the body stand in a fight, where it has the animation for that. The attacks lead
  back there.
- Up and Down go back to the single animations.

With `--crowd` every body does the action, each a little further into it than the last.

## Levels

```sh
dlview "/path/to/Dungeon Lords" --level Inn21
```

`--level` names a level by its `.bsp` file in the install, with or without `.bsp` and
case-insensitively. The viewer shows the walls of the level with their textures and the light
of the level's lightmaps, both mapped as the game maps them
([systems/level-drawing.md](systems/level-drawing.md)), the props that the level's object
file places in it, each with the transform the game gives it
([systems/model-drawing.md](systems/model-drawing.md#the-transform-of-a-prop)) and lit by all
the lights of the level that reach it
([systems/model-drawing.md](systems/model-drawing.md#what-the-code-here-does)), the level's
monsters and items, and a camera that flies through them. The walls have the light that props
such as torches paint on them
([systems/level-drawing.md](systems/level-drawing.md#the-light-that-props-paint)). The props
need [the import](#the-import); with `--no-props` the viewer needs nothing of it, and shows
the walls as the level's files light them. Of a level that is in several
[segments](formats/segment-table.md#the-segments) the viewer shows the one with
the object file of the same name, or else the first.

The level's doors are shut, as its files have them, until F opens them: each then slides or
rotates the way the game moves it
([systems/level-drawing.md](systems/level-drawing.md#doors)), and a prop is lit by a light
that an open door no longer occludes. In the game an event moves a door, each at the speed
its trigger gives it, and the events that the viewer runs do so too, as the camera sets them
off. F moves all those of a level together, at the speed that most of the game's triggers
give, and a door that rotates without end rotates for as long as the doors are open.

A prop is off as the game makes it, a chest shut and a lever up, and loops the animation it
starts in ([systems/prop-animation.md](systems/prop-animation.md)): the blades of a trap
swing, a water wheel turns. U uses the prop ahead of the camera, which turns it on, and off
again: a chest opens, a lever goes down and comes back up, and a crate or a barrel falls
apart as its second model. It sets off what the game's [scene logic](systems/scene-logic.md)
makes of it: other levers move with the first, and creatures wake. A switch that has nothing
to show for it, or is not drawn at all, as the lock of a door, works too. No switch needs its
key. A prop that nothing comes of in the game, or that is done with, such as an open chest,
turns on and off all the same. K turns on every prop of the level that can be, and
`--props-on` shows a level with all of them on; both only show the props that way, and
nothing comes of it. The viewer puts a broken crate back whole, which the game never does.

Water and lava are drawn as the game's shaders draw them
([systems/level-drawing.md](systems/level-drawing.md#water)): a reflection of the environment
map that the level's segment names in the install's `waterart` folder, perturbed by a bump
map of waves that scrolls and rotates, lit by the level's lightmap and alpha-blended over
what is under it. Which segment a level is in comes from [the import](#the-import); with
`--no-props`, which imports nothing, the water reflects the sky image the game starts with.
If an image cannot be read the viewer says so and shows the level without its water.

The camera carries the light that a player character carries
([systems/level-drawing.md](systems/level-drawing.md#the-light-the-player-carries)), as if it
were the eyes of one who looks where the camera looks: a warm light on the walls and the
water a little ahead, which a wall stops, and one over the head for the props. It flickers
as the game's does, sixty times a second. The level lies in its fog
([systems/level-drawing.md](systems/level-drawing.md#fog)), black in a closed level and the
colour of the hour in one under the sky, and where nothing is drawn the window has the
colour of the fog. The light's colour and the end of the walls' fog range are those of the
release shown: the Steam release where the install has `DLSteamEdition.exe`, a file the
viewer looks for and does not open. The fog comes from [the import](#the-import): with
`--no-props` there is none.

A level under the sky has [the sky](#the-sky) over it, where its walls leave the view open.
Which levels those are comes from the import too.

The monsters that the level's object file places are where the game puts them
([systems/monsters-and-items.md](systems/monsters-and-items.md)): each as the body type of its
kind, with the heading it is placed with, and set down on the floor under it unless its record
keeps it where it is. A monster plays the animation that the game starts a creature in, all
those of one body type in the same pose. One that is awake then wanders by the level's
waypoints, or goes where its script sends it, as an innkeeper does behind the counter
([systems/creature-behaviour.md](systems/creature-behaviour.md)). It goes [around the props
and the others](systems/creature-behaviour.md#a-way-around) on its way. The light on it
changes smoothly as it goes. What it does is the same each time a level is shown first, and
with a `--shot` after the same `--seconds`. The items lie at their stored positions, each as
the model of its item. Both are lit by the level's lights as a prop without light factors of
its own is. A monster that the game spawns unseen is skipped until it comes out.

The creatures take the camera for a player character who stands under it, with the camera 144
level units over the feet. A monster that [notices](systems/creature-behaviour.md#noticing)
the camera comes after it, stops where it could strike, and stays with it. It does nothing
else: there is no fighting yet. The camera can fly and go through walls, so a monster may
have no way to it. Dormant ones [wake as in the game](systems/creature-behaviour.md#waking):
by the events that the camera sets off as it enters an area or uses a prop, out of the ground
as it comes near, or by their scripts. Characters greet it as far as they do without words,
and U speaks to the one ahead, which turns a chest that is a mimic into what it is. 0, or
`--unnoticed`, has all of them go about as if nobody were there.

A monster has what it wears and holds
([systems/monsters-and-items.md](systems/monsters-and-items.md#what-a-monster-wears-and-holds)):
the pieces that the gear of its record gives it, each at the bone of its body that the game
attaches it to, and a head piece worn in place of hair on the body's own skeleton. A body that
the game dresses as the player has the hair of its body type, and the textures of the armour it
wears in place of its own; an ogre in hair has a head with hair, and a marked man his scar.
Every second monster is drawn mirrored, as the game draws it. The game rolls for each piece of
gear; the viewer's rolls are its own and the same each time, so a monster may wear another of
the items its record allows than it does in a given game.

| Option | Does |
|---|---|
| `--waypoint <number>` | Places the camera at that waypoint of the level, a little above it, looking along its first link. Without it the viewer takes the first waypoint that leads to another; some levels begin with waypoints outside their walls that lead nowhere |
| `--at <x>,<y>,<z>` | Places the camera at that position, in the level's units |
| `--yaw <degrees>`, `--pitch <degrees>` | Looks that way: from the level's Z towards its X, and above the horizon |
| `--fov <degrees>` | The vertical field of view of [the camera](#the-camera), from 1 to 179. Without it, the game's |
| `--unlit` | Shows the walls without their light, and the props in one distant light of the viewer's own |
| `--light-alone` | Shows the light on white walls |
| `--light-where-taken` | Offsets the lightmap by a quarter of a sample, to where the level compiler computed it ([systems/level-drawing.md](systems/level-drawing.md#coordinates)). The game draws it without that |
| `--no-props` | Shows the walls alone, and imports nothing |
| `--no-monsters`, `--no-items` | Shows every level without its monsters, without its items |
| `--no-gear` | Shows the monsters without what they wear and hold, their bodies as the models have them |
| `--unnoticed` | Has the creatures go about as if nobody were there |
| `--doors <0-1>` | Shows every level with its doors that far open: 0 for shut, 1 for open |
| `--props-on` | Shows every level with the props that can be turned on turned on as it is shown: chests open, levers go down, crates break |
| `--no-water` | Shows every level without its water |
| `--no-player-light` | Shows every level without the light the player carries |
| `--launch <effect>` | Launches an [effect](#effects) from the camera as the level is shown: `fire`, `bolt`, `shadow`, `orb` or `swirl`, or the game's number of a kind. Not with `--no-props`: an effect needs [the import](#the-import) |
| `--emit <kind>` | Makes a [particle emitter](#effects) of a kind of the effect table ahead of the camera as the level is shown. Not with `--no-props` |
| `--no-fog` | Shows every level without its fog, on the viewer's own background |
| `--no-sky` | Shows a level under the sky without its sky |
| `--hour <0-24>` | The hour that a level under the sky colours its fog by, and that its sky goes by. Noon without it |
| `--weather <0-3>` | The weather of the Steam release's [sky](#the-sky), from fair to overcast. Fair without it |
| `--seconds <s>` | With `--shot`: how long the level has run, for its water, the animations and the scrolling textures of its props, the clouds over it, an effect of `--launch` and, with `--doors`, a door that rotates without end. 3,600 at most |

`--shot`, `--size`, `--device`, `--devices`, `--validate` and `--frames` work as for a model.

| Input | Does |
|---|---|
| The keys where W, A, S and D are on a QWERTY keyboard | Forwards, left, backwards, right, whatever the keyboard's layout |
| Those of Q and E | Down, up |
| Shift | Four times as fast |
| Wheel | Faster, slower |
| Drag with the left button, the arrows | Looks around |
| N, P | Moves the camera to the next waypoint, the one before |
| Page Up, Page Down | The level before, the level after, past those that cannot be shown |
| R | Back to where the level was entered |
| L | The walls with their light, without it, the light alone. Without it the props are lit by one distant light of the viewer's own |
| M | Offsets the lightmap to where it was computed, and back |
| O | The props, shown and hidden |
| X | The monsters, shown and hidden |
| J | What the monsters wear and hold, with the texture swaps on their bodies, shown and hidden |
| I | The items, shown and hidden |
| F | Opens the level's doors, or shuts them |
| 0 | The creatures no longer notice the camera, and notice it again |
| U, Enter | Uses the nearest prop that the camera looks at from within 640 level units, which turns it on or off, or speaks to an NPC that is nearer |
| K | Turns on every prop that can be, or turns them all off once they are all on |
| H | The water, hidden and shown |
| T | The light the player carries, off and on |
| 1, 2, 3, 4, 5 | Launches an [effect](#effects) from the camera: a fire missile, a bolt, a shadow missile, an orb, a swirl |
| G | The fog, off and on |
| Y | The sky of a level under it, hidden and shown |
| Home, End | The weather before, the weather after, of the Steam release |
| Escape | Leaves |

The window's title has the level's name, the number of faces drawn, what is shown of the
light when that is not the game's, how many of the props were visible in the last frame, how
many of those that can be are turned on, the number of monsters and of items and whether they
are hidden, how many monsters have noticed the camera or that none does, whether the monsters
are without their gear, the number of doors and whether they are open, whether the level has
water, whether the player's light or the fog is off, how many effects are alight and how many
particles there are, whether the level is under the sky and, with the Steam release, in which
weather, and the camera position, which `--at` takes.

What is not there yet:

- The gamma that the game sets on the display. Away from the player's light a level is as
  dark as its lightmaps make it.
- The lights of the objects that the game's events set circling.
- What is in a door's way: the viewer's doors go through anything.
- What a chest holds, what a trap does, and most of what events do: of the scene logic the
  viewer runs what [wakes creatures and moves switches and
  doors](systems/scene-logic.md#what-the-code-here-does).
- The sprites that go with a prop. Its flame is drawn, as the [emitter](#effects) it
  carries, and so are the leaves of a tree in a pot.
- What a monster does once it has reached somebody, what an NPC has to say, and creatures
  that notice each other.

Props the game makes without drawing them, or switched off, are not drawn, but for the
emitter of one that is switched off. An [event](systems/carried-emitters.md#an-event-changes-a-prop)
shows one of the first sort, and hides it again. A prop whose model the install has no file for is
skipped, and the viewer says how many: the Steam release has such props in its level
`BSP_BLANK`.

The monsters and the items that the viewer cannot make or draw are left out and counted the
same way.

## The overworld

```sh
dlview "/path/to/Dungeon Lords" --overworld
```

`--overworld` shows the land between the levels: its ground with the textures, the shade
and the roads of its tiles, in the light of the hour, and its water, both in the fog, as
the game draws them ([systems/terrain-drawing.md](systems/terrain-drawing.md)). The camera
flies over it. It starts where the player arrives by the first of the game's [entries to
the overworld](formats/segment-table.md#where-the-player-arrives), a little above the
ground, and looks along the entry's heading, the way a player character faces by its own
in a level
([systems/level-drawing.md](systems/level-drawing.md#the-light-the-player-carries)).

On the ground are the props of its scenery: the trees and the bushes with their leaves, which
sway in the wind, the boulders and the rocks. Each is lit by the day as the game lights an
object outdoors: from one side, lower the larger the object is, and dimmed by the shade of
the ground under it ([systems/model-drawing.md](systems/model-drawing.md#the-sun)). Each is
in the fog. A prop is drawn up to the game's fade end, a little short of the view distance,
and opaque up to there. The props need the models and the light factors of [the
import](#the-import).

With them are the props that are placed by hand
([systems/terrain-drawing.md](systems/terrain-drawing.md#what-is-placed-by-hand)): the walls,
gates and houses of the towns, bridges, palisades and tents, and the chests, tables, signs
and lanterns in and around them, lit and culled by distance as the scenery is. One loops the
animation it starts in as in a level, so that a flag waves, and nothing turns one on.

The monsters and the items that the same list places are there as well
([systems/monsters-and-items.md](systems/monsters-and-items.md)): a monster on the ground or
at the height its record keeps it at, an item where it is stored. They are lit, fogged and
culled by distance as the props are. A monster is animated as in a level, wears and holds
what one in a level does, and every second one is mirrored. The NPCs go about there too
([systems/creature-behaviour.md](systems/creature-behaviour.md#on-the-overworld)): patrols
walk their rounds, and people walk about in their houses. They go around each other and
around what stands there, and stop at water. All of them do so from the start, near the
camera or not. They take the camera for a player character as those of a level do: a few come
after it from the start, and Enter speaks to the one ahead. The events of the overworld run
as well, but its switches cannot be used.

Between them grow the grass, the scrub and the flowers
([systems/terrain-drawing.md](systems/terrain-drawing.md#the-ground-cover)): vertical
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
[the import](#the-import). Over the land is [the sky](#the-sky).

The camera carries the light that a player character carries where there is terrain
([systems/terrain-drawing.md](systems/terrain-drawing.md#the-light-the-player-carries)), as if
the player stood as far under it as the camera starts over the ground, facing the way the
camera looks: one light on the ground, the ground cover and, in the Collector's Edition, the
water, and one on the props, the monsters and the items. It shows by night: in the
Collector's Edition it lifts what is near out of the dark, in the Steam release it tints the
ground a pale blue. The props near a lantern, a torch or a camp fire are lit by it as well
([systems/model-drawing.md](systems/model-drawing.md#the-lights-that-props-carry)).

| Option | Does |
|---|---|
| `--arrival <number>` | Places the camera where the player arrives by that entry to the overworld. Without it, by the first |
| `--at <x>,<y>,<z>` | Places the camera at that position, in world units: 1,024 to a cell of the terrain. The camera then looks along the world's Z, horizontally, until `--yaw` and `--pitch` rotate it |
| `--yaw <degrees>`, `--pitch <degrees>` | Looks that way: from the world's Z towards its X, and above the horizon |
| `--fov <degrees>` | The vertical field of view of [the camera](#the-camera), from 1 to 179. Without it, the game's |
| `--hour <0-24>` | The hour that lights the ground and colours the fog. Noon without it |
| `--weather <0-3>` | The weather of the Steam release's [sky](#the-sky), from fair to overcast. Fair without it |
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
| `--launch <effect>` | Launches an [effect](#effects) from the camera: `fire`, `bolt`, `shadow`, `orb` or `swirl`, or the game's number of a kind |
| `--emit <kind>` | Makes a [particle emitter](#effects) of a kind of the effect table ahead of the camera |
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
| 1, 2, 3, 4, 5 | Launches an [effect](#effects) from the camera: a fire missile, a bolt, a shadow missile, an orb, a swirl |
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
  game](systems/terrain-drawing.md#fog) there, and sees the surface from below.

## The sky

Over the overworld, and over a level of one of the eight segments the game gives a sky,
the viewer draws the sky as the game does
([systems/sky-drawing.md](systems/sky-drawing.md)), before everything else of a frame and
behind it:

- With the Steam release, a model of the sky: a dome around the camera, textured with the sky
  of the day, of the dusk, of the night or of the red sky in one of four kinds of weather.
- The stars, from when the daylight falls under four fifths: 1,024 points that twinkle, each
  a grey blended with the colour of the fog.
- The moon, which rises in the east after half past five in the evening, is overhead at
  midnight and sets before half past six.
- 24 clouds that drift north, in the light of the day: bright at noon, dark at night.

`--hour` sets the hour for all of them, and over the overworld Page Up and Page Down change
it. Under the overworld's red sky there are neither moon nor stars, and the clouds are that
sky's own.

`--weather` sets the weather of the Steam release, and Home and End change it. When the
hour or the weather asks for another model of the sky, it fades in over the one in place
within five seconds, as in the game. Under an overcast sky, weather 3, the dome is lit grey
and the fog of the day is a grey of its own. The game draws the weather anew one hour in
twelve; here it stays as it was set. A view opens under the sky of its hour and weather,
where the game starts every segment under the fair sky of the day and fades from it. The
Collector's Edition has neither models of the sky nor weather, and the option and the keys
do nothing with it.

The two releases differ over a level. The Steam release shows its levels the moon and the
stars. The Collector's Edition shows them neither, and lights their clouds red at every
hour: it takes each of these levels to lie under the red sky
([systems/sky-drawing.md](systems/sky-drawing.md#where-there-is-a-sky)). The viewer does
as the release shown does.

The textures are those of the install's `sky` folder. One that cannot be read is reported and
skipped. Where the game scatters its stars and its clouds at random, the viewer scatters them
the same way in every run. In a frame of 1,440 lines or more a star is more than one pixel,
so that the stars show as well as on a screen of the game's time.

The models are those the imported [table](formats/sky-model-table.md) names, read from the
install's `grn_model` folder. One that the install lacks or that cannot be read is reported
and skipped, and the sky behind the stars is then the colour of the fog, as the Collector's
Edition's is.

## Effects

In a level and over the overworld the viewer launches the game's effects from its camera:
five by a key or a name, and any of [the 120 kinds that the game
has](systems/effect-drawing.md#every-kind-of-effect) by its number, as
`--launch 98`. It draws their models, their sprites, their glows, their trails, their rings,
their beams, their lightning, their streams and the particles of their emitters
([systems/effect-drawing.md](systems/effect-drawing.md)), and the light that they give the walls, the ground and the models around them
([systems/effect-lights.md](systems/effect-lights.md)).

| Key | `--launch` | Launches |
|---|---|---|
| 1 | `fire` | A fire missile with a trail of smoke, of a warm light, which ends in a burst |
| 2 | `bolt` | A bolt, of a warm light, which ends in a flare |
| 3 | `shadow` | A shadow missile of a violet light, which leaves no trail and ends in a shadow flare |
| 4 | `orb` | An orb between two jets of sparks that turn about it, which flies slowly for five seconds at most and ends in a flare |
| 5 | `swirl` | A swirl, a column of large particles which stays for three seconds and leaves a flare above itself |

The viewer also makes the emitter that a prop carries, the flame of a torch or a fire or a
column of shadow, for the props of a level and for those of the overworld's loaded blocks
([formats/prop-lights.md](formats/prop-lights.md#the-emitter-of-a-kind)). A level's emitters
are run for 3 seconds before its first frame, and those of a block of the overworld as it is
loaded, as the game runs each when it makes its prop. A prop that starts switched off shows
its emitter without its model, and one that its level's record hides has its emitter stopped
until an event starts it. An item that lies in a level or on the overworld has the emitter
that the game gives it, stars or smoke
([systems/carried-emitters.md](systems/carried-emitters.md#an-item-that-lies-in-the-world)).
The emitters stay when the props are hidden with their key; `--no-props` leaves them out
with the props.

`--emit` with the number of a kind of the [effect table](formats/effect-table.md), 0 to 89,
makes an emitter of that kind 2,048 world units ahead of the camera, or where something
stops the way there, with the textures of its kind. It emits for as long as its kind says,
and the key 6 makes it again where the camera then looks. It is there to look at the kinds
that little or nothing in the viewer makes yet: those whose particles circle their emitter,
the one drawn as rings, which sends its rings to the right of the camera, and those that are
lit. A lit particle takes the lights of the level around its emitter, the player's among
them, and over the overworld the light of the hour.

The textures, the kinds of particle emitter and the models are those of the imported
[table](formats/effect-table.md); a texture or a model is read from the install when an
effect first shows it. One that the install lacks or that cannot be read is reported once,
and what it would show is left out.

What flies goes the way the camera looks, until a solid of the level stops it, its doors
where they stand, or the ground of the overworld. A kind that stays, as the swirl does, is
put 2,048 world units ahead of the camera, or where something stops the way there. The rings
of kinds 27 to 29 lie around what launched them, which is the camera. A beam, or a bolt of
lightning, starts 256 units under the camera, which would see nothing of one that it looked
straight along, and is aimed at the point 16,384 units ahead. The beam of kind 104 has no
end of its own and stays for as long as the level or the overworld is shown. A [stream or a
cloud](systems/effect-drawing.md#streams-and-clouds) starts under the camera as a beam does
and is aimed at the point 4,096 units ahead. Kind 135 sends its sprites straight up from
there, which a camera that looks level does not see. Any number can be alight at once: the
title counts them, and the particles. The flicker of a light is drawn anew 60 times a second
and the particles take 60 steps a second, both from the same sequence of random numbers in
every run, so `--shot` with `--launch` and `--seconds` gives the same image each time. The
particles that bounce or end on a hit are stopped by what stops the effects.

A kind that is on a creature or goes for one is launched on the creature that the camera
looks at, or on the nearest one when it looks at none: `--launch 50` puts the rings of a
status on it, `--launch 30` the vines about its feet, and `--launch 32` sends a swarm at it
from the camera. The effect is at the socket where the game puts the effect of a status:
over the head, on the right hand, at the shield or on the chest
([systems/effect-launching.md](systems/effect-launching.md#statuses-and-conditions)). It
goes with the creature, and one that the game holds for as long as a status lasts stays
until the creature dies. Where there is no creature these kinds stand where a kind that
stays is put. [The bubbles](systems/effect-drawing.md#bubbles) of kind 43 show only under
water, around a creature that is in it or around that place.

A level's walls take a moving light only where it is brighter than their lightmap, so an
effect shows little in a room that is lit and much in a dark one. On the overworld it shows
by night, `--hour 0`. Both show it best with the player's light off.

What is not there yet:

- The emitters of creatures, and the other changes that an event makes to a prop.
- Props and creatures stopping what flies, which goes through them: only the creature that
  an effect goes for stops it.

## The camera

In a level and over the overworld the camera has the game's field of view
([systems/camera.md](systems/camera.md)). The game takes the larger dimension of its screen,
divided by a zoom, as the focal length in pixels: with the Collector's Edition's zoom of 1.6
the horizontal field of view is 77.3°, with the Steam release's 1.3 it is 66.0°, and the
vertical one follows from the aspect ratio of the frame. The viewer takes the zoom of the
release it shows.

A frame of 4 to 3 so shows what the game showed on the screens of its time. A wider one has
the same horizontal field of view, and a smaller vertical one: 48.5° at 16 to 9 with the
Collector's Edition's zoom where 4 to 3 has 61.9°, and 40.2° with the Steam release's where 4
to 3 has 52.0°. That is the game's own rule, and what the Steam release does on a wide
desktop. `--fov` sets the vertical field of view in degrees instead, whatever the aspect
ratio: `--fov 62` on a wide frame shows the height of the Collector's Edition at 4 to 3, and
more at the sides.

The camera of [a model](#running) is the viewer's own.

## The import

The viewer needs the names that the executable lists for its textures
([formats/texture-rules.md](formats/texture-rules.md#getting-the-rules)), the table of
body types and that of their [actions](formats/action-table.md), and for the props of a level or
of the overworld the table of models, the lights that props carry and paint, and how much a
prop takes of the light on it ([formats/prop-lights.md](formats/prop-lights.md)), and for
the items the table of items and that of their models
([formats/item-model-table.md](formats/item-model-table.md)), and for what the monsters wear
the bones and the rules of [formats/attachment-table.md](formats/attachment-table.md) and
the texture swaps of [formats/body-texture-table.md](formats/body-texture-table.md), and for
the Steam release's sky the names of its models
([formats/sky-model-table.md](formats/sky-model-table.md)), and for the effects their
textures, the kinds of particle emitter and their models
([formats/effect-table.md](formats/effect-table.md)). Before it shows the first model or
level, or the overworld, which needs the segments' settings
([formats/segment-table.md](formats/segment-table.md)), it has the importer write them, with
the rest of what the importer takes out of the executable. Without `--import-dir` the
imported files go into `imported/collectors` or `imported/steam`, by the version of the game, in
the per-user data folder that SDL gives for `open-dlords`. They are written again only when the
executable is another one or the formats have changed.

## Parts

| Part | Does |
|---|---|
| `odl::formats::Image`, `read_image`, `encode_png` | Reads the BMP and TGA image files, writes a PNG |
| `odl::model::Drawable` | What the game draws of a Granny file: meshes, the bones they are bound to, batches of triangles, and each texture with its image and traits, and the leaves that the model table gives it. Gives the pose at a time of an animation, the skinning matrices of its bones, and the skinned vertices of a mesh and the positions of its leaves in a pose |
| `odl::model::Animation`, `sample` | An animation tied to a model's bones as Granny ties it, and the value of a curve at a time |
| `odl::model::AnimationSet`, `Playback`, `pose_at` | The animations that a model has by the game's numbers, those it plays at once with their weights and their easing, and the pose they blend to at a time |
| `odl::simulation::act`, `update` | Have a creature do one of the game's actions, or a prop one of its own |
| `odl::simulation::ActingCreature`, `NpcScript` | What a creature does while nobody is near, and the script of an NPC as far as it bears on that |
| `odl::simulation::Paths`, `Walk` | The waypoints of a level as creatures use them, or the open ground of the overworld, and a creature that turns and walks there |
| `odl::simulation::Obstacles`, `solid_prop`, `body_of` | What the creatures collide with: each other and the props of a level or of the overworld |
| `odl::level::solid_triangles`, `surface_at` | The triangles of a prop that creatures collide with, and the highest surface among them at a point |
| `odl::model` draw rules | The order of the alpha-blended pass and of a batch's triangles, and the UV scrolling |
| `odl::model::wind_at`, `leaf_sway_at` | The wind in the leaves at a time: how far they roll and the phase of their sway |
| `odl::formats::alpha_tested_mip_levels` | The mip levels of an alpha-tested texture, each passing the alpha test over as large a share as the base level |
| `odl::render::Device`, `OffscreenTarget`, `WindowTarget` | Vulkan: a device, an offscreen render target, a window's swapchain. GPU memory is sub-allocated from large blocks by the Vulkan Memory Allocator. Uploads are recorded and submitted with the next frame, without a wait, and a buffer or an image that is released lives until the GPU has finished with it. Depth is reversed: 1 at the near plane and 0 at the far one, so that a float depth buffer stays precise far away. The projection of `ModelRenderer::perspective` has it so |
| `odl::platform::Overlay` | Dear ImGui over what a window shows: its context, fed with SDL's events and drawn in the render pass of a frame. For debug windows, and for [what the game shows the player](systems/player-movement.md#the-windows) until it has an interface |
| `odl::render::ModelRenderer` | Draws one `Drawable` or many, any number of instances of each with their world transforms, with the game's passes and states, and each in its own lights or in the view's sun, summed as the game's shaders sum them. Skins on the GPU, each instance in a pose of its own. Culls the instances outside a `Frustum`, draws the others front to back by their `DepthSlices`, and instances the rigid meshes and the leaves of a model |
| `odl::assets::Install`, `Tables` | The files of an installed game, found without regard to case, and its tables, those that the importer writes and those of its own files |
| `odl::assets::ModelLibrary`, `LevelLibrary`, `EffectTextures` | The models of a game with their textures and animations, its levels as a segment has them or by name, and the textures of its effects. `ModelLibrary::load_resident` keeps in memory what the game needs at once or often: the body types of player characters, the models and the textures of effects, and the props and body types that `frequent_models` counts in five or more levels or blocks of the overworld, each with its animations. The game calls it when it starts; the viewer does not |
| `odl::assets::scene_logic`, `npc_script`, `scenery_source` | What happens in a segment and what an NPC does, by the game's files, and all that the overworld's scenery is made by |
| `odl::model::world_transform` | The world transform the game gives an object of a model, from the object's position, angles and scale |
| `odl::level::placed_props`, `in_open_space` | The props of a level's object file, each with its model and its world transform, set down on the floor where the game sets it down |
| `odl::level::placed_creatures`, `placed_items`, `resting_position` | The monsters and the items of a level's object file, each with what it is drawn as and where the game puts it, and where an object that the game sets down comes to rest |
| `odl::level::bounding_sphere_of` | The bounding sphere the game computes for a placed model, by which it chooses the model's lights |
| `odl::level::point_lights`, `has_line_of_sight`, `lighting_of` | The lights of a level's files, whether a wall occludes one point from another, and the lights the game chooses for an object in the level |
| `odl::level::trace`, `NearbyTrace` | Where a solid of a level or a door stops a line, and the same for many lines near one another, as those of an emitter's particles are |
| `odl::level::carried_lights`, `carried_emitter`, `bone_world_position` | The lights and the particle emitter that the game gives a placed prop, and the world-space position of a bone of its model |
| `odl::level::wall_lights`, `paint` | The lights that a placed prop paints on the walls, and their painting on a level's lightmap |
| `odl::level::LevelMesh` | The walls of a level as triangles with texture and lightmap coordinates, in batches by door and texture, its water, and the level's lightmap as one atlas |
| `odl::formats::read_bmp_with_alpha`, `read_indexed_bmp` | The images of the water as the game takes them: one with the alpha of its fourth bytes, one as a raw height map |
| `odl::level::WaveBumpMap`, `WaterMotion` | The bump map of the water's waves from a height map, and its scroll offset and rotation at a time |
| `odl::level::doors_of`, `Door`, `placements` | The doors of a level, how far each opens and the transform of its model at a position between shut and open |
| `odl::render::LevelRenderer` | Draws a `LevelMesh` with its textures times its lightmap, each of the level's models with its transform, and then its water with the game's arithmetic |
| `odl::terrain::build_ground`, `GroundMesh` | A block of the overworld: the vertices of its grid with their height, shade and noise, what covers each tile on the vertex at its centre, and a quad for each tile with water |
| `odl::terrain::BlockLoader`, `ground_mip_levels` | Reads and builds the blocks wanted on a worker thread, with the mip levels of the textures they bring, and hands them over when they are ready |
| `odl::terrain::day_colours`, `under_red_sky`, `fog_of` | The light of the day on the overworld by the release's numbers, where the red sky lies, and the overworld's fog |
| `odl::terrain::scenery_of`, `placed_scenery_of`, `height_at`, `shade_under` | The props of a block's scenery and those placed on it by hand: the world transform of each, on the ground or at a height of its own, its bounding sphere and the shade under it |
| `odl::level::rolled_gear`, `attachments_of`, `texture_swaps_of`, `mirrored` | The items a monster's record gives it, what it shows of them and at which bones, the texture swaps on its body by them, and whether the game draws it mirrored |
| `odl::model::Drawable::swap_textures` | Replaces each texture of a model that a swap names by its substitute |
| `odl::terrain::placed_monsters_of`, `placed_items_of` | The monsters and the items placed on a block, likewise, and what the monsters wear and hold |
| `odl::terrain::placed_creatures_of`, `smooth_shade_under` | Every creature of the overworld with the block it is placed on, and the shade under one that moves |
| `odl::terrain::sun_of`, `sunlight` | The light of the day outdoors: the part that is the same for every object, and the light one object gets from it by its bounding sphere and its shade |
| `odl::terrain::cover_of`, `cover_draw_distance`, `cover_sway_at` | The ground cover of a block: its sprites as the game makes them, their draw distance, and the wind in them at a time |
| `odl::render::SceneryRenderer` | Draws the props of the blocks it is given, the scenery's and the placed ones, their monsters and their items, camera-relative, in the sun of the day, through `ModelRenderer`, and their ground cover through `CoverRenderer` |
| `odl::render::CoverRenderer` | Draws the ground cover of the blocks it is given: each sprite expanded into its quad, swayed, lit, fogged and faded on the GPU |
| `odl::render::TerrainRenderer` | Draws blocks of the overworld camera-relative: the ground with its textures from one texture array, its roads and its colour, and the water. Culls the blocks that `outside_frustum` finds outside the view frustum |
| `odl::sky::stars`, `star_colour`, `moon_direction`, `Clouds` | The sky as the game makes it: the directions of its stars and the colour of each, the direction of the moon at an hour, and its clouds as they drift and fade |
| `odl::sky::under_red_sky`, `over_level` | Where each release leaves out the moon and the stars, and which levels have a sky |
| `odl::render::SkyRenderer` | Draws the stars as pixels, then the moon and the clouds, camera-relative and without depth, before the rest of a frame |
| `odl::effects::light_of`, `ActiveEffects` | The light of an effect that is lit, and the effects alive: how each flies, ends and what it leaves |
| `odl::effects::Emitters`, `EffectSystem` | The particle emitters and their particles as the game runs them, and the effects with what they show: the models of a frame, and its billboards in the order to draw them |
| `odl::render::BillboardRenderer` | Draws billboards on the view plane with a frame of a texture array each, blended by alpha, added or multiplied, depth-tested without writing depth |
| `odl::scene::LevelScene` | A level with all that is in it: has it go on, places and poses what moves, lights it by the level, the player and the effects, and draws it with its water, its fog and its sky |
| `odl::scene::OverworldScene` | The overworld likewise, with the blocks around the camera loaded and dropped as it goes |
| `odl::scene::Fitting` | The outfit that the player changes into in mid-play, whose models another thread loads. The player keeps its look and its weapon stance until they are there |
| `odl::scene::ItemModels` | The models of items that a scene has added to its renderer. Those of a level or a saved game are read as it loads. During play other threads read the model of an item that is dropped, and the item is drawn a few frames later, once its model is there |
| `odl::scene::Effects`, `Sky` | What a scene shows of its effects and the lights they give, and of the sky at a place and an hour |
| `odl::camera::vertical_field_of_view` | The vertical field of view of the game's camera, by the zoom of a release and the frame's aspect ratio |
| `tools/dlview` | The window, the cameras, the command line and the choice of what to show |

`odl::model`, `odl::level` and `odl::simulation` need no GPU, and neither do their tests.
`odl_render_tests` renders made-up models and walls offscreen and checks the colours of the
pixels, and with an install of the game a level and the overworld as `odl::scene` draws them;
on a machine without a Vulkan device it checks nothing. `ODL_RENDER_TEST_DEVICE` names the
device it should use.

## Timing

`--shot` with `--frames <n>` draws n frames more, of a model, a level or the
overworld, a sixtieth of a second apart, and prints the median and the 95th percentile
of the time taken by:

- update: animations with the skinning matrices of their bones, doors, the effects and every
  particle
- recording: culling, the lights of a level's props, the sorting of alpha-blended triangles,
  the particles of the emitters in view, and the command buffer
- GPU: the GPU time, by its own timestamps
- total: all of it, one after the other, which a game that lets the GPU work on one frame
  while it prepares the next does not wait for

Half a second of frames goes before, so that an idle GPU raises its clock frequency. A frame
is not read back, and nothing is presented. `--crowd` makes a scene of many creatures: one
model on the GPU, and a pose for each instance.

## Limits

- There is no root motion to move a model along with its animation.
- The creatures of a level only stand, walk and run, besides the poses of statues and what
  scripts ask for, and so do those of the overworld; a single body does all of the game's
  actions.
- A model shown by itself is lit by one distant light of the viewer's own.
- An instance of a model in a pose of its own is drawn even when it is outside
  the view frustum.
- Each file is shown by itself: not in a level, no attachments, none of the texture swaps
  on an NPC. A body with the looks of a player character is the exception.
- What a level is shown without is listed [above](#levels), and what the overworld is
  shown without [there](#the-overworld).
- The rest is listed in [systems/model-drawing.md](systems/model-drawing.md#what-the-code-here-does-not-do).
