# The model viewer

`dlview` shows a model of the game the way the game draws it: the textures from the model's
file or from the game's loose pictures, masked, blended, two-sided, unlit and scrolling as
their names ask. How the game does that is in
[systems/model-drawing.md](systems/model-drawing.md).

It shows a model as its first animation starts. It does not play the animation yet.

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
| `--seconds <s>` | With `--shot`: how long the scrolling textures have run |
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
| Left, Right | The model before, the model after |
| Page Up, Page Down | 25 models back, 25 on |
| R | Puts the camera back |
| L | Lighting on and off |
| T | The order of blended triangles: the game's, or farthest first |
| U | Textures of undefined alpha: drawn whole, or left out |
| Space | Stops and starts the scrolling |
| Escape | Leaves |

The viewer prints what each model holds: its meshes, and for every texture its size, where
its picture comes from and how its name has it drawn.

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
| `odl::model::Drawable` | What the game draws of a Granny file: meshes posed at the start of the first animation, batches of triangles, and each texture with its picture and traits |
| `odl::model` draw rules | The order of the blended pass and of a batch's triangles, and the scrolling |
| `odl::render::Device`, `PictureTarget`, `WindowTarget` | Vulkan: a device, drawing into memory, drawing to a window |
| `odl::render::ModelRenderer` | Draws a `Drawable` with the game's passes and states |
| `tools/dlview` | The window, the camera and the command line |

`odl::model` needs no graphics device, and neither do its tests. `odl_render_tests` draws
made-up models into memory and checks the colours of the pixels; on a machine without a
Vulkan device it checks nothing. `ODL_RENDER_TEST_DEVICE` names the device it should use.

## Limits

- No animation beyond its start, and none from other files, so a character stands in the
  pose its own file starts with.
- The light is the viewer's own.
- Each file is shown by itself: no level, no attachments, none of the pictures that take the
  place of a character's textures.
- The rest is listed in [systems/model-drawing.md](systems/model-drawing.md#what-the-code-here-does-not-do).
