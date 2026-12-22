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
- Unless the caller asks for an object without animation, the game starts the file's first
  animation on it at once (`0046f6a0`: animation 0, repeating without end), with
  `GrannyPlayControlledAnimation` at the game's clock. An object whose animation cannot be
  started is thrown away.

So the game does not show a model in the pose of its skeleton's own transforms. It shows
the first animation, from its start. That matters: in 364 of the 4,964 files the bones' own
transforms put a mesh somewhere else than its vertices are stored, by more than a hundredth
of the mesh's size, and 362 of those files have an animation that moves the bone. A
building of several parts whose bones rest apart is whole once its animation holds it.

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

- Lighting. The game's lights belong to its levels. The viewer has one light of its own.
- A pose later than the start of the first animation. The value of a curve at the start is
  taken to be its first control, and a curve without knots to leave its part of the
  transform out. Neither was checked against Granny. 233 files start their animation in
  another pose than their vertices are stored in.
- Animations kept in other files than the model's, as those of the characters are.
- Mirrored objects, fading, shadows, and the pictures of `grn_texture/` that take the place
  of a character's textures.

## Open points

- How Direct3D samples the textures: filtering and what happens outside 0 to 1. The code
  here filters linearly and repeats.
- Whether the Steam release draws the same way.
- What the two distances are that a blended group is listed by.
- Whether nearest first is what the game was meant to do. A screen capture of the game
  with a blended model would settle how it looks.
- What a curve without knots stands for, and the value of a curve at its start, from
  Granny's own code.
