# The model viewer

`dlview` shows a model of the game the way the game draws it: the textures from the model's
file or from the game's loose pictures, masked, blended, two-sided, unlit and scrolling as
their names ask. How the game does that is in
[systems/model-drawing.md](systems/model-drawing.md).

It plays a model's animation as Granny works it out, round and round, which is what the
game has a model do that it has just made. Other animations of the model can be played on
it, once at a time if asked.

## Building

The viewer is built with the rest when CMake finds what it needs:

- the Vulkan headers and loader, and `glslc` to compile the shaders
- SDL 3
- GLM

Without them CMake says that the viewer is left out and builds everything else. Pass
`-DODL_BUILD_VIEWER=OFF` to leave it out on purpose. On macOS, Vulkan is MoltenVK.

## Running

```sh
dlview "/path/to/Dungeon Lords" chest
```

The first argument is the folder of a game install. The second is the name of a file in its
`grn_model` folder, with or without `.gr2`; without it the first model is shown.

| Option | Does |
|---|---|
| `--shot <out.png>` | Draws one picture, writes it and leaves, without opening a window |
| `--size <W>x<H>` | Size of the window or the picture; 1280x720 if not given |
| `--yaw <degrees>`, `--pitch <degrees>`, `--zoom <factor>` | Where the camera starts |
| `--animation <file>` | Plays the animation of another file of `grn_model` on the model |
| `--once` | Plays the animation once and holds its end, not round and round |
| `--seconds <s>` | With `--shot`: how long the animation and the scrolling textures have run |
| `--farthest-first` | Sorts blended triangles the way blending wants, not the way the game does |
| `--clear-undefined` | Leaves out the textures whose alpha the game reads from memory nothing wrote |
| `--import-dir <dir>` | Where the data imported from the game's executable is kept |
| `--device <name>` | Part of the name of the graphics device to use |
| `--devices` | Lists the graphics devices and leaves |
| `--validate` | Has Vulkan's validation layer check every call; the viewer ends with status 3 if it finds fault |
| `--frames <n>` | Leaves after showing n frames |

In the window:

| Input | Does |
|---|---|
| Drag with the left button | Turns the camera around the model |
| Wheel | Zooms |
| Left, Right | The model before, the model after, past the files that hold nothing to draw |
| Page Up, Page Down | 25 files back, 25 on |
| Up, Down | The animation before, the animation after, of those that go with the model |
| O | Plays the animation once at a time, or round and round |
| R | Puts the camera back |
| L | Lighting on and off |
| T | The order of blended triangles: the game's, or farthest first |
| U | Textures of undefined alpha: drawn whole, or left out |
| Space | Stops and starts the time |
| Escape | Leaves |

The viewer prints what each model holds: its meshes, whether it has an animation of its
own, and for every texture its size, where its picture comes from and how its name has it
drawn. It also prints each animation as it starts.

## Animations

Nearly half the files of `grn_model` hold an animation and no model. They are for a model
of another file, and the viewer shows nothing for them.

The animations that go with a model, for Up and Down, are:

- its own, which is the first;
- for a model of the [model table](formats/model-table.md#animations), those of its chain.
  The viewer then starts with the first of the chain;
- for a file with `_basemodel` in its name, as creatures and characters have, every other
  file whose name starts the same up to there. That is the viewer's guess from the names,
  not what the game does.

An animation of another file says nothing to a model unless it has a track group of the
model's name; the viewer says so and the model stays as its bones have it.

An animation played once at a time starts and ends where its curves do, and the viewer
starts it again a second after its end. The game can play an animation a number of times
and not without end; which ones it plays so was not read. One that leads from one state
to another, as the opening of a chest does, only looks right played once.

## The import

The viewer needs the names that the executable lists for its textures
([formats/texture-rules.md](formats/texture-rules.md#getting-the-rules)). Before it shows the
first model, it has the importer write them, with the rest of what the importer takes out
of the executable. Without `--import-dir` the imported files go into a folder `imported` in
the per-user data folder that SDL gives for `open-dlords`. They are written again only when
the executable is another one or the formats have changed.

## Parts

| Part | Does |
|---|---|
| `odl::formats::Picture`, `read_picture`, `encode_png` | Reads the loose BMP and TGA pictures, writes a PNG |
| `odl::model::Drawable` | What the game draws of a Granny file: meshes, the bones they follow, batches of triangles, and each texture with its picture and traits. Gives the posture of the meshes at a time of an animation |
| `odl::model::Animation`, `sample` | An animation tied to a model's bones as Granny ties it, and the value of a curve at a time |
| `odl::model` draw rules | The order of the blended pass and of a batch's triangles, and the scrolling |
| `odl::render::Device`, `PictureTarget`, `WindowTarget` | Vulkan: a device, drawing into memory, drawing to a window |
| `odl::render::ModelRenderer` | Draws a `Drawable` with the game's passes and states |
| `tools/dlview` | The window, the camera and the command line |

`odl::model` needs no graphics device, and neither do its tests. `odl_render_tests` draws
made-up models into memory and checks the colours of the pixels; on a machine without a
Vulkan device it checks nothing. `ODL_RENDER_TEST_DEVICE` names the device it should use.

## Limits

- One animation at a time, at full weight: nothing is blended or eased, and nothing moves
  a model along with its animation.
- The viewer does not know which animations the game gives a creature or a character.
- The light is the viewer's own.
- Each file is shown by itself: no level, no attachments, none of the pictures that take the
  place of a character's textures.
- The rest is listed in [systems/model-drawing.md](systems/model-drawing.md#what-the-code-here-does-not-do).
