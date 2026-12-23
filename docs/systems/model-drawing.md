# How the game draws a model

Read in the executable of the Collector's Edition (1.5C) and in its `granny2.dll`. Addresses
are those of 1.5C unless they say `granny`. The Steam release was not read.

What a texture's name changes is in [texture-rules.md](../formats/texture-rules.md), and what
a model's file holds in [gr2.md](../formats/gr2.md). `odl::model` and `odl::render` follow
this page; [the viewer](../viewer.md) shows the result.

## From a file to an object

The game makes an object of a model's file in `0046d100`.

- Every model of the file becomes a Granny model instance, and every one is drawn. A file
  of several models has each tested against the view on its own.
- Unless the caller asks for an object without animation, the game starts the file's own
  animation on it at once (`0046f6a0`: animation number 0, repeating without end), with
  `GrannyPlayControlledAnimation` at the game's clock. An object whose animation cannot be
  started is thrown away.

So the game does not show a model in the pose of its skeleton's own transforms. It shows
an animation, from its start. That matters: in 364 of the 4,964 files the bones' own
transforms put a mesh somewhere else than its vertices are stored, by more than a hundredth
of the mesh's size, and the start of the file's animation brings 157 of them back. A
building of several parts whose bones rest apart is whole once its animation holds it.

## Playing an animation

All but three of the files with a model have an animation of their own, and a model can
have more in other files. An object keeps them by number: the
[model table](../formats/model-table.md#animations) lists those of a prop, the
[body table](../formats/body-table.md#the-numbers) those of a creature. Four routines
start one (`0046f6a0`, `004701e0`, `004704e0`, `00470770`). Each takes the animation's
number and how many times to play it, 0 for without end, and each plays it on the instance
of the file's **first model**. The other models of a file get no animation and stay as
their bones' own transforms have them. 72 files hold several models; in 10 of them the
file's animation has curves that would move a later one.

The routines differ in the weight they give the animation and in how they ease it in and
out, which [creature-animation.md](creature-animation.md#four-ways-to-play) has. The code
here plays one animation at full weight and eases nothing.

Granny ties the animation to the model by names (granny `50016330`):

- Of the animation's track groups it takes the first whose name is the model's, in any
  letter case (granny `50007890`). Without one nothing is played.
- Each bone takes the track of exactly its own name (granny `500362a0`). When the track
  group's `AccumulationFlags` have the bit of value 2, the tracks are in the order of
  their names and Granny finds one by halving the group; otherwise it takes the first of
  that name.
- A bone without a track keeps its own transform (granny `50025050`).

Each frame the game gives every model instance its clock, which counts seconds
(`GrannySetModelClock`, `00470ef0`), and has Granny sample the animations.

### The time

The time in an animation is the clock since it was started, times the speed the game gave
it, 1 unless the object has its own. Each time it passes the animation's duration, Granny
takes a duration off and counts a round, until the last round, where the time stops at the
duration (granny `500157f0`, `50015640`). Without end there is no last round.

### A track at a time

Granny works out each of a track's three curves by itself (granny `50038660`):

| Curve | Gives |
|---|---|
| Without knots | Nothing: no movement, no turn, a scale of 1. Not the bone's own transform |
| One knot | Its control |
| More | A B-spline of the curve's degree over its knots and controls (granny `50038720`) |

For a time t, Granny finds the first knot, from the second on, that t has not passed
(granny `500112b0`). Call it knot i, and the degree d. The value is the B-spline of the
d + 1 controls from i − d to i, over the 2d knots from i − d to i + d − 1 (granny
`500113a0`, and `50010560`, `500107a0`, `50010bd0` for the degrees 1 to 3). Degree 0 gives
control i itself, and degree 1 a straight line from control i − 1 to control i.

Near an end of the curve some of those knots and controls do not exist. What stands in for
them depends on whether a round of the animation comes before this one, and whether one
follows (granny `50015450`). Without end both are so.

| End | No round beyond it | A round beyond it |
|---|---|---|
| Start | The first knot and control, repeated | The knots and controls before the last, one duration earlier |
| End | The last knot and control, repeated | The first knots and controls, one duration later. The last knot stands for the first of the next round, and above degree 0 the last control is not read |

So an animation played once starts at the first control of each curve and ends at the
last. Played round and round, a curve of degree 1 ends each round at its first control,
and one of degree 2 or 3 goes from one round to the next between the controls on both
sides of the seam, touching neither the first nor the last.

A quaternion is the weighted sum of its controls, not a turn along the sphere. Where the
controls were gathered across an end, each is first given the sign that puts it on the side
of the one before. Granny brings the sum near length 1, by the factor (3 − length²) / 2,
and normalises it when the pose is done (granny `50025050`).

In the game's files the knots of a curve rise, the last is the duration of its animation,
and a curve of several knots has more of them than its degree. 2,205 files have meshes and
an animation for their first model. In every one a round ends where it began, to within a
thousandth of the mesh's size, and in 474 the animation moves a mesh by more than a
hundredth.

## The pose

Each frame the game samples the animations into a local pose and builds the world pose
from it with `GrannyBuildWorldPose`, without an offset matrix (`00470ef0`). Two things
follow:

- `InitialPlacement` of a model is not applied.
- The files stay in their own axes. The game imports neither
  `GrannyComputeBasisConversion` nor `GrannyTransformFile`, and what `ArtToolInfo` says
  about a file's axes is not read. The files are all made with Z up, also those whose
  `ArtToolInfo` claims otherwise.

Granny's composite matrix of a bone is the bone's `InverseWorldTransform` times its world
matrix in the pose. It takes a vertex from where the file stores it to where the pose puts
it.

- A mesh that is bound to fewer than two bones is rigid (Granny's own test, granny
  `50027c60`). The game draws its vertices as they are stored and puts the composite matrix
  of the first bound bone in front of the object's placement.
- Every other mesh is deformed on the processor with `GrannyDeformVertices`: each vertex is
  moved by the composite matrices of its bones, weighted by its weights.

## The placement

`004735d0` builds the world matrix of an object:

1. The object's three axes and its position make a matrix. A mirrored object has its first
   axis turned round.
2. For a rigid mesh the bone's composite matrix is multiplied in front.
3. A turn of a quarter about X is multiplied behind: (x, y, z) becomes (x, z, -y).

The last step takes Granny's Z-up files into the game's world, which is left-handed with Y
up.

### Where a prop stands

An object of the world has a position and three angles, 1024 to the turn. The game gives
the two to the model of a prop (`0052e880`, which calls `00470130`), and from them the model
gets the axes and the position of step 1, in the axes of its file:

1. The axes start as the file's own.
2. They turn about the file's X by the object's X angle (`0048b0f0`), then about the
   file's Z by its Y angle (`0048b1f0`), then about the file's Y by its Z angle
   (`0048b170`). The file's Z is the world's upright, so the Y angle is the way the prop
   faces. Each angle is brought into one turn first. A quarter turn about X takes Y to Z,
   one about Z takes X to Y, and one about Y takes Z to X.
3. Each axis is multiplied by the model's scale. The scale is the
   [model table's](../formats/model-table.md#scale), kept with the model's file when it is
   loaded (`0050e610`) and copied to every object made of it.
4. The position (x, y, z) of the object becomes (x, −z, y), which the quarter turn of the
   world matrix takes back to (x, y, z).

A creature's model is placed by other code, which was not read.

`odl::model::placement` makes the matrix of these steps.

## The first pass

`00471930` sets the states for a model and `00471bd0` puts them back:

- Faces that turn counter-clockwise on the screen are culled; for a mirrored object the
  clockwise ones.
- The colour is the texture times the lit colour of the vertex. The material is white, with
  a white highlight of power 2.5 (`00473540`).
- Depth is tested and written.

A model is drawn one triangle group after the other (`00470ef0`), each by the traits of its
texture (`00472380`):

| Texture | Drawn |
|---|---|
| Plain | Covering. The alpha of the texture is not used |
| Masked | Covering, where the alpha is 40 or more of 255 |
| Blended | Not here: the group is put in a list for the second pass |
| Two-sided | Without culling |
| Unlit | With lighting off (`00483300`) |
| None found | Without a texture, in the material's white |

A group can name a material that its mesh does not have: 1,437 meshes have no materials at
all. The game then sets no texture, and the group is drawn with whatever the group before
it left. The code here draws such a group without a texture.

## The second pass

Blended groups wait in 128 lists by the distance of their model (`00466ae0`, `00466540`).
After everything else, `00466a60` draws them:

- The lists go from the farthest to the nearest. Inside a list the groups are in order of
  distance, and groups at one distance in the order they were met.
- Depth is tested but **not written**.
- The colour is mixed with what is behind it by the texture's alpha. Pixels of alpha 0 are
  left out.
- The triangles of a group are sorted before they are drawn (`00467240`). The game takes
  every vertex to the screen and orders the triangles by the depth of each one's nearest
  corner, the **nearest triangle first** (`00467150`).

Nearest first is the reverse of what mixing by alpha asks for: a far triangle drawn late
goes over a near one, since the near one wrote no depth. That is what the comparison in the
code does. `ModelRenderer` follows it and can sort the other way for comparison.

## Scrolling

A texture named to scroll moves the texture coordinates of the mesh it is on, all of them,
whatever the textures of the other groups. Only rigid meshes scroll, and a mesh moves once
a frame, by its first group that has a scrolling texture. A coordinate grows by a fifth of
a texture a second for each unit of the name's amount. The game adds the step to the stored
coordinates and takes a whole texture off again when the first vertex has gone past 2. A
frame counts for a tenth of a second at most.

## The texture of a group

The game asks Granny for the colour texture of the group's material
(`GrannyGetMaterialTextureByType` with type 2). Granny goes through the material's `Maps`
in order (granny `50041fc0`, `50001fa0`):

1. It finds the first texture under the map's material: that material's own `Texture`, or
   else the first found the same way under its maps (granny `50002060`).
2. If there is one and the map's `Usage` means colour, that is the answer. The words for
   colour are `Diffuse Color`, `color` and `BaseColor`, in any letter case.

The asked material's own `Texture` is not looked at.

The game then goes by the name alone, `FromFileName` without its folders (`0046f420`). It
takes the first of the file's textures with exactly that name. If that one has pixels, they
are the texture, with one level. If it has none, or no texture has the name, the game loads
the picture of that name from `CacheTex/` with D3DX and has it make every smaller level
(`0040c6b0`). The loose pictures are BMP files of 24 bits and TGA files of 32 bits with
alpha.

## Textures drawn by an alpha they do not have

29 textures in the files of 1.5C have a name that makes them masked or blended, and no
alpha. All are packed. What the game draws of them is not defined:

- Granny's unpacker makes room for four planes and fills three when the texture has no
  alpha (granny `5000a320`). It then builds every pixel from all four, alpha from the fourth
  (granny `50009c70`).
- The room comes from the Windows heap as it is, not cleared (granny `50027050`).

So the alpha is whatever the memory held. Fresh memory is zero, which leaves the whole
texture out. Reused memory holds what an earlier texture left there. Windows gives a
block the size of a plane of a 512 by 512 texture pages of its own, which are fresh, so
those textures should be invisible on Windows; that is reasoned from how the heap works,
not seen in the game.

`ModelRenderer` draws such a texture whole and can leave it out instead. A texture that is
not packed gets an alpha of 0 from Granny's conversion (granny `500032c0`); the game has
none with such a name.

## What the code here does not do

- Lighting. The game's lights belong to its levels: before it draws an object, the game
  chooses up to three of the lights near it (`0048d480`, `00412500`). The viewer has one
  light of its own.
- More than one animation at a time: weights, easing in and out, and the speed the game
  gives an animation.
- What moves an object along with its animation: `LoopTranslation` and the first bit of
  `AccumulationFlags`.
- Several animations at once. The game plays one over another on a creature and eases
  them in and out ([creature-animation.md](creature-animation.md)).
- Mirrored objects, fading, shadows, and the pictures of `grn_texture/` that take the place
  of a character's textures.

## Open points

- How Direct3D samples the textures: filtering and what happens outside 0 to 1. The code
  here filters linearly and repeats.
- Whether the Steam release draws the same way.
- What the two distances are that a blended group is listed by.
- Whether nearest first is what the game was meant to do. A screen capture of the game
  with a blended model would settle how it looks.
- The routine that makes an object starts animation number 0, and the model table's page
  has a new prop play the first animation of its chain. How the two follow each other was
  not read, nor which animations the game plays once.
- The curves were compared with Granny's on made-up curves alone
  ([gr2.md](../formats/gr2.md#how-the-reader-was-checked)). A whole pose of the game's has
  not been set beside one of the code here.
