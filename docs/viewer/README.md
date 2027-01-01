# The viewer

`dlview` shows the models, levels and effects of the game, drawn the way the game draws them
([how that works](../systems/model-drawing.md)). A model plays its animations in a loop, and other animations can be
played on top, once or repeatedly.

With `--level` it shows [a level](levels.md) to fly through, and with `--overworld` [the
overworld](overworld.md).

| Page | What it covers |
|---|---|
| [Levels](levels.md) | `--level`: walls, props, creatures, and flying through them |
| [The overworld](overworld.md) | `--overworld`: the ground, the water, the scenery and the towns |
| [Effects](effects.md) | Showing and trying the effects of spells |
| [The parts of the code](../code-parts.md) | What each part of the engine is for |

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
table](../formats/tables/model-table.md#leaves) or a [body type](#body-types) gives its file some. They are
billboards, camera-facing quads with a texture of the game's `sprites` folder, and they
sway in the wind ([systems/model-drawing.md](../systems/model-drawing.md#leaves)). The wind
starts with the viewer, so a screenshot taken with `--shot` has it at rest unless
`--seconds` advances it.

## Animations

Nearly half the files of `grn_model` hold an animation and no model. They are for a model
of another file, and the viewer shows nothing for them.

The animations that go with a model, for Up and Down, are:

- its own, which is the first;
- for a model of the [model table](../formats/tables/model-table.md#animations), those of its chain.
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
it, each under a number ([formats/body-table.md](../formats/tables/body-table.md)).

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
- `--skin`, `--hair-style` and `--hair-colour` give a body type the looks that the player picks for their character ([systems/monsters-and-items.md](../systems/monsters-and-items.md#the-looks-of-a-player-character)).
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
  ([systems/creature-animation.md](../systems/creature-animation.md#four-playback-modes)).
- The model is not drawn at the body type's scale: the camera frames every model the same.
- The models of the player's body types are shown without what an NPC wears, and with the
  textures inside the model unless a look is asked for.

### Actions

The game asks a creature for an action by its number, and a table says which animation that
is and how it is played ([formats/action-table.md](../formats/tables/action-table.md)).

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

## The sky

Over the overworld, and over a level of one of the eight segments the game gives a sky,
the viewer draws the sky as the game does
([systems/sky-drawing.md](../systems/sky-drawing.md)), before everything else of a frame and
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
([systems/sky-drawing.md](../systems/sky-drawing.md#where-there-is-a-sky)). The viewer does
as the release shown does.

The textures are those of the install's `sky` folder. One that cannot be read is reported and
skipped. Where the game scatters its stars and its clouds at random, the viewer scatters them
the same way in every run. In a frame of 1,440 lines or more a star is more than one pixel,
so that the stars show as well as on a screen of the game's time.

The models are those the imported [table](../formats/tables/sky-model-table.md) names, read from the
install's `grn_model` folder. One that the install lacks or that cannot be read is reported
and skipped, and the sky behind the stars is then the colour of the fog, as the Collector's
Edition's is.

## The camera

In a level and over the overworld the camera has the game's field of view
([systems/camera.md](../systems/camera.md)). The game takes the larger dimension of its screen,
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
([formats/texture-rules.md](../formats/tables/texture-rules.md#getting-the-rules)), the table of
body types and that of their [actions](../formats/tables/action-table.md), and for the props of a level or
of the overworld the table of models, the lights that props carry and paint, and how much a
prop takes of the light on it ([formats/prop-lights.md](../formats/tables/prop-lights.md)), and for
the items the table of items and that of their models
([formats/item-model-table.md](../formats/tables/item-model-table.md)), and for what the monsters wear
the bones and the rules of [formats/attachment-table.md](../formats/tables/attachment-table.md) and
the texture swaps of [formats/body-texture-table.md](../formats/tables/body-texture-table.md), and for
the Steam release's sky the names of its models
([formats/sky-model-table.md](../formats/tables/sky-model-table.md)), and for the effects their
textures, the kinds of particle emitter and their models
([formats/effect-table.md](../formats/tables/effect-table.md)). Before it shows the first model or
level, or the overworld, which needs the segments' settings
([formats/segment-table.md](../formats/tables/segment-table.md)), it has the importer write them, with
the rest of what the importer takes out of the executable. Without `--import-dir` the
imported files go into `imported/collectors` or `imported/steam`, by the version of the game, in
the per-user data folder that SDL gives for `open-dlords`. They are written again only when the
executable is another one or the formats have changed.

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
- What a level is shown without is listed [there](levels.md), and what the overworld is
  shown without [on its own page](overworld.md).
- The rest is listed in [systems/model-drawing.md](../systems/model-drawing.md#what-the-code-here-does-not-do).
