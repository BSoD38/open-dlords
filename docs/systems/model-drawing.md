# Drawing a model

How the game draws a model: its pose, its textures and its light. What the name of a texture changes is in [the texture
rules](../formats/tables/texture-rules.md), and how models are stored is in [the Granny format](../formats/gr2.md).

`odl::model` and `odl::render` implement this page, and [the viewer](../viewer/README.md) shows the result.

**Source:** the code of the Collector's Edition (1.5C) and its `granny2.dll`. Addresses belong to 1.5C unless they say
`granny`. From Steam only the light on [its sky models](sky-drawing.md#the-steam-releases-sky-of-models) was read.

## From a file to an object

The game makes an object of a model's file in `0046d100`.

- Every model of the file becomes a Granny model instance, and every one is drawn. A file of
  several models has each tested against the view frustum on its own.
- Unless the caller asks for an object without animation, the game starts the file's own
  animation on it at once (`0046f6a0`: animation number 0, looping without end), with
  `GrannyPlayControlledAnimation` at the game's clock. An object whose animation cannot be
  started is discarded.
- The object of a prop then plays the first animation that the model table lists for its
  model, in place of the file's own ([prop-animation.md](prop-animation.md#a-new-prop)), as
  a creature plays the [idle animation](creature-animation.md#the-idle-animation) of its
  body.

So the game does not show a model in the rest pose of its skeleton, the bones' own
transforms. It shows an animation, from its start. That matters: in 364 of the 4,964 files
the bones' own transforms move a mesh away from its bind pose, by more than a hundredth of
the mesh's size, and the start of the file's animation brings 157 of them back. A building of
several parts whose bones rest apart is whole once its animation poses it.

## Playing an animation

All but three of the files with a model have an animation of their own, and a model can have
more in other files. An object keeps them by number: the [model
table](../formats/tables/model-table.md#animations) lists those of a prop, the [body
table](../formats/tables/body-table.md#the-numbers) those of a creature. Four routines start one
(`0046f6a0`, `004701e0`, `004704e0`, `00470770`). Each takes the animation's number and a
loop count, 0 for looping without end, and each plays it on the instance of the file's
**first model**. The other models of a file get no animation and stay in the rest pose of
their skeletons. 72 files hold several models; in 10 of them the file's animation has curves
that would move a later one.

The routines differ in the weight they give the animation and in how they ease it in and
out, which [creature-animation.md](creature-animation.md#four-playback-modes) has with the
blending of several animations. This section is about one.

Granny ties the animation to the model by names (granny `50016330`):

- Of the animation's track groups it takes the first whose name is the model's,
  case-insensitively (granny `50007890`). Without one nothing is played.
- Each bone takes the track of exactly its own name (granny `500362a0`). When the track
  group's `AccumulationFlags` have the bit of value 2, the tracks are sorted by name and
  Granny finds one by binary search; otherwise it takes the first of that name.
- A bone without a track keeps its own transform (granny `50025050`).

Each frame the game gives every model instance its clock, which counts seconds
(`GrannySetModelClock`, `00470ef0`), and has Granny sample the animations.

### The time

The time in an animation is the clock since it was started, times the speed the game
gave it, 1 unless the object has its own. Each time it passes the animation's duration,
Granny subtracts a duration and counts a loop, until the last loop, where the time is
clamped to the duration (granny `500157f0`, `50015640`). An animation that loops without
end has no last loop.

### A track at a time

Granny works out each of a track's three curves by itself (granny `50038660`):

| Curve | Gives |
|---|---|
| Without knots | Identity: no translation, no rotation, a scale of 1. Not the bone's own transform |
| One knot | Its control |
| More | A B-spline of the curve's degree over its knots and controls (granny `50038720`) |

For a time t, Granny finds the first knot, from the second on, that t has not passed (granny
`500112b0`). Call it knot i, and the degree d. The value is the B-spline of the d + 1
controls from i − d to i, over the 2d knots from i − d to i + d − 1 (granny `500113a0`, and
`50010560`, `500107a0`, `50010bd0` for the degrees 1 to 3). Degree 0 gives control i itself,
and degree 1 a linear interpolation from control i − 1 to control i.

Near an end of the curve some of those knots and controls do not exist. What stands in for
them depends on whether a loop of the animation comes before this one, and whether one
follows (granny `50015450`). Looping without end, both are so.

| End | No loop beyond it | A loop beyond it |
|---|---|---|
| Start | The first knot and control, repeated | The knots and controls before the last, one duration earlier |
| End | The last knot and control, repeated | The first knots and controls, one duration later. The last knot stands for the first of the next loop, and above degree 0 the last control is not read |

So an animation played once starts at the first control of each curve and ends at the last.
Looped, a curve of degree 1 ends each loop at its first control, and one of degree 2 or 3
goes from one loop to the next between the controls on both sides of the seam, touching
neither the first nor the last.

A quaternion is the weighted sum of its controls, not a spherical interpolation. Where the
controls were gathered across an end, each is first given the sign that puts it in the
hemisphere of the one before. Granny brings the sum near unit length, by the factor (3 −
length²) / 2, and normalises it when the pose is done (granny `50025050`).

In the game's files the knots of a curve increase, the last is the duration of its
animation, and a curve of several knots has more of them than its degree. The Steam
release's nine [sky domes](../formats/gr2.md#the-curves-of-the-newest-tag) are the exception:
the first two knots of their one curve are equal. A B-spline has nothing between two equal
knots, and the arithmetic above divides by the time between them; `odl::model::sample`
counts such a span for nothing, so that the time at those knots gives the control before
them. 2,205 files
have meshes and an animation for their first model. In every one a loop ends where it
began, to within a thousandth of the mesh's size, and in 474 the animation moves a mesh
by more than a hundredth.

## The pose

Each frame the game samples the animations into a local pose and builds the world pose
from it with `GrannyBuildWorldPose`, without an offset matrix (`00470ef0`). Two things
follow:

- `InitialPlacement` of a model is not applied.
- The files stay in their own coordinate system. The game imports neither
  `GrannyComputeBasisConversion` nor `GrannyTransformFile`, and what `ArtToolInfo` says about
  a file's axes is not read. The files are all authored with Z up, also those whose
  `ArtToolInfo` claims otherwise.

Granny's composite matrix of a bone is the bone's `InverseWorldTransform`, its inverse bind
matrix, times its world matrix in the pose. It is the skinning matrix: it takes a vertex from
its bind pose to its posed position in model space.

- A mesh that is bound to fewer than two bones is rigid (Granny's own test, granny
  `50027c60`). The game draws its vertices unskinned and multiplies the composite matrix of
  the first bound bone in front of the object's world transform.
- Every other mesh is skinned on the CPU with `GrannyDeformVertices`: each vertex is
  transformed by the composite matrices of its bones, blended by its weights.

### What the code here does

`odl::model::Drawable::pose` gives the composite matrices of a moment, the skinning matrices
of the pose, and no vertices. `odl::render::ModelRenderer` draws a rigid mesh as the game
does and skins every other mesh on the GPU:

- The GPU holds each vertex once, in its bind pose, with its bone indices and weights. The
  vertex buffer never changes.
- Each frame the skinning matrices of every visible pose are uploaded to the GPU, and
  the vertex shader computes the weighted sum that `GrannyDeformVertices` computes,
  in the same order.
- Each instance of a model can have a pose of its own.
- A vertex has eight bone influences at most. No vertex of the game's files has more than six
  non-zero weights, and all but 35 have four at most.
- The CPU still skins vertices for two things. The bounding sphere of a model is computed in
  the pose set for the model as a whole, not in that of each instance. And the triangles of
  an [alpha-blended batch](#the-second-pass) are sorted by depth, for which the vertices of
  such batches are skinned for each instance.

## The world transform

`004735d0` builds the world matrix of an object:

1. The object's three axes and its position make a matrix. A mirrored object has its
   first axis negated.
2. For a rigid mesh the bone's composite matrix is multiplied in front.
3. A 90-degree rotation about X is multiplied behind: (x, y, z) becomes (x, z, -y).

The last step takes Granny's Z-up files into the game's world, which is left-handed with Y
up.

### The transform of a prop

An object of the world has a position and three angles, 1024 to the turn. The game gives the
two to the model of a prop (`0052e880`, which calls `00470130`), and from them the model gets
the axes and the position of step 1, in model space, the file's coordinate system:

1. The axes start as those of model space.
2. They are rotated about the model's X by the object's X angle (`0048b0f0`), then about the
   model's Z by its Y angle (`0048b1f0`), then about the model's Y by its Z angle
   (`0048b170`). The model's Z is the world's up axis, so the Y angle is the prop's heading.
   Each angle is wrapped into one turn first. A 90-degree rotation about X takes Y to Z, one
   about Z takes X to Y, and one about Y takes Z to X.
3. Each axis is multiplied by the model's scale. The scale is the
   [model table's](../formats/tables/model-table.md#scale), kept with the model's file when it is
   loaded (`0050e610`) and copied to every object made of it.
4. The position (x, y, z) of the object becomes (x, −z, y), which the 90-degree rotation of
   the world matrix takes back to (x, y, z).

A creature's model is placed by the same routine: at the creature's position, by its
angles, of which a placed monster has only its heading, and at the scale of its body
([monsters-and-items.md](monsters-and-items.md#a-monster)).

`odl::model::world_transform` builds the matrix of these steps, and `odl::model::mirrored`
negates its first axis.

### The transform of an attached object

An object can have others attached, each to a bone of its model
([monsters-and-items.md](monsters-and-items.md#where-a-piece-is-drawn)). The game takes the
bone's transform in the object's pose and multiplies it by the object's world transform,
with the first axis negated for a mirrored object (`0048dad0`, `00472fa0`). The attached
object keeps the bone's axes at its own scale: the game divides them by the scale of the
object it is attached to and multiplies them by the scale of its own model. The division is
skipped for a scale of 0.

`odl::render::ModelRenderer::attached` gives the instance of a model attached to a bone of a
body's instance, from the body's world transform, its pose and
`odl::model::size_against_body`.

## The light

The game lights a model by the lights around its position, chosen anew for each object before
it is drawn (`0048d480`). It draws models with vertex and pixel shaders of Direct3D 8 that it
loads, compiled, from its `shaders` folder. The seven it uses for models are the same files
in both releases. A GPU without such shaders gets Direct3D's fixed-function lighting
(`004832a0`), which is not described here.

### The lights of an object

Every light is kept with its position, its range and its colour in a grid over the world: 256
cells each way, 8,192 world units to the cell (`0048a930`). The lights of a level's files are
put there when the level is loaded (`00412010`), with a range of 20 world units for each unit
of radius in the file ([level.md](../formats/level.md#lights-lgt-rgb-int)). The routine that
makes a prop gives props of some kinds [a light of their own](#the-lights-that-props-carry).

For an object the game looks through the cells around it, one cell each way and one more
for every 8,192 units of the object's radius (`0048a9c0`). It takes a light when

- the distance from the light to the object's centre, less the object's radius, is below
  the light's range, and
- no solid of the level occludes the light from that centre (`0044e3a0`). Only the lights of
  a level's files are tested for this, not the lights that props carry.

Centre and radius are those of the bounding sphere the game keeps for every object, the one
it also tests against the view frustum (`0048d990`). The game computes the sphere from the
object's model each time it places the object (`0052e880`, `004691e0`): it transforms every
vertex of the model to world space, in the pose the model has at that moment, takes their
axis-aligned bounding box in world space, and makes the centre of the box the centre and half
the box's diagonal the radius. A mesh whose name starts with `NOCOLL_`, or whose model's name
does, is excluded from the box; no prop that a level places has such a mesh.

Until its bounds are computed, an object has a bounding sphere made from the radius and
height of its kind (`00483350`; [data-tables.md](../formats/tables/data-tables.md#d6propdat)), and
an object without a model keeps that. One kind of prop, a large bush that no level places,
has its radius set to twice the larger of the two afterwards (`0050e7e0`).

Whether a light sees the centre is tested against every model of the level's `.bsp` whose
bounding box, expanded by 8 level units, intersects the bounding box of the two points
(`0044df10`). The line segment between the points is traced down the model's BSP tree and
split at each plane it crosses; a point within 0.001 of a plane is on neither side, and a
piece with no point behind a plane goes to its front. The light is occluded when a piece ends
in a solid leaf (`0044e0e0`, `0044e190`). A [door](level-drawing.md#doors) is tested where it
is at that moment: the two points are transformed back into the space of the file, by the
translation of a door that has slid and by the rotation of one that has rotated (`0044df80`).

The lights taken are ranked by their attenuated colour at the centre: the colour times
`(range - distance) / range`, zero beyond the range, a range below one world unit counting as
one (`00412500`). The two brightest are kept, the brighter as the main light. A light can be
registered as a special one; such a light is kept besides the two however dim it is at the
centre, and is then the main light. Of several special lights the brightest at the centre is
the one so kept, and the others are ranked with the lights that are not special. None of a
level's files is special: [the light the player
carries](level-drawing.md#the-light-the-player-carries) is, and the light of an
[effect](effects/lights.md#what-it-lights). That makes three lights at most.

The lights are chosen anew for each frame and nothing is kept of the last one, so the light
on a creature that walks changes at once when another lamp becomes the brighter or a wall
comes between.

Outdoors the game puts [the sun](#the-sun) before these, as one more light. The lights
there are those that props carry and what a frame registers: the terrain has no lights of
a file.

### The lights that props carry

The routine that makes a prop has a case for each of 64 kinds in which it hands a light to
the routine that keeps one (`0048ab20`, from 17 places in `0050e7e0`): a position, a colour
and a range of 2,560 to 32,768 world units. [prop-lights.md](../formats/tables/prop-lights.md) has
what the cases do. The torches, braziers, lanterns, candles and fire stones carry such a
light, and so do windows, tapestries, thrones and the islands of the shadow realm.

- The position is that of the prop or of a bone of its model, offset by a fixed amount, by
  the height of the prop's kind, and ahead of the prop or to its side according to the prop's
  heading. The game takes the bone's position in the pose the model has as the prop is made.
- About half of the lights are made only for a kind whose record names an emitter, in the
  case that also makes the flame.
- A light of a level's file is put into the grid with the level it is in, and the game tests
  against that level whether the light sees an object. A prop's light is put there without a
  level and is never tested: it lights through walls.
- None is a special light, so none gives a specular highlight.
- Such a light does nothing to the walls. 36 of the kinds paint theirs into the level's
  lightmaps besides ([level-drawing.md](level-drawing.md#the-light-that-props-paint)).

The 56 object files of the Collector's Edition place 623 props that carry a light, 756
lights in all. The 40 levels with walls have 567 of them beside the 6,265 lights of their
own files.

The props that the [overworld's list](terrain-drawing.md#a-placed-prop) places carry 89
lights in the Collector's Edition, in 24 of its blocks, and 109 in 39 blocks in the Steam
release, where a camp fire has one. Their ranges are 2,560 to 8,192 units. Nothing of the
overworld's scenery carries one.

### The sums

There is a vertex shader for no light, one, two and three, and a pixel shader for no
light, one, and more (`00482d40`). With `N` the surface normal, `L` the direction to a
light, `f` the light's attenuation there, `max(range - distance, 0) / range`, and `V` the
direction to the camera:

```
main     = min(colour of the main light x a x f, 1) x max(N.L, 0)
others   = sum over the other lights of colour x a x f x max(N.L, 0)
ambient  = 0.33 x c x the strongest light's attenuated colour at the object's centre
diffuse  = min(main + min(others + ambient, 1), 1)
pixel    = diffuse x texture + g x specular colour
```

`a` and `c` are the first and third of the object's three light factors, and the second, `b`,
is in the specular colour: `b` times the main light's attenuated colour at the object's
centre when the main light is a special one, zero otherwise (`00482b50`, `00482cd0`).

The strongest light is the main light unless that is a special one. A special main light
leaves the ambient term to the stronger of the two others and adds 0.7 of what its own would
be; on the player's own character it adds all of it, and it is the light's colour that is
multiplied by 0.7 instead.

The specular factor is `g = max(N.H, 0)` with the half vector `H = (L + V) / 2` for
the main light, sharpened twice by `g = max(g x (2g - 1), 0)` and then squared.

The factors are 1.33, 0.5 and 0.5 in the Collector's Edition and 1.33, 0.5 and 0.65 in the
Steam release, which so has everything take more of the ambient light. In a level, a prop of
one of 46 kinds that the code lists (`0048d480`) takes the three numbers of its model
instead, and a prop of one of 11 more has its `b` set to 0
([prop-lights.md](../formats/tables/prop-lights.md#the-light-factors-of-a-kind)). Bushes are of the
46: with 0.6 for `a` and 1.9 for `c` a bush is lit more evenly than an object beside it.

A model that no light reaches is black, whatever its texture. A texture with the unlit trait
is drawn without the shaders ([below](#the-first-pass)). The alpha of a pixel is the
texture's times what the object has left of its opacity, 1 unless it
[fades](#the-second-pass). An alpha-blended group is drawn later with the
lights and factors its object had (`00466ae0`, `00466600`).

The game's shaders compute the main light per pixel and the others per vertex, and they
interpolate `N`, `L` and `H` from the vertices to the pixels without renormalising them.
They also compute the [fog](level-drawing.md#fog) per vertex, by the vertex's distance
from the camera.

### The sun

In a segment with terrain the routine that chooses an object's lights (`0048d480`, Steam
`004a4800`) makes one more light for the object alone and puts it before the others
(`00412820`), of which two at most stay. It is the main light, unless a special light reaches
the object: that one is then the main light, with its specular highlight, and the sun and the
strongest of the others follow it. With `c` and `r` the centre and the radius of the object's
bounding sphere, in world units:

- The light is at `(c.x − 4r, c.y + 4,096, c.z − 4r)` and has a range of `32r`, one unit at
  the least. So the larger the object, the lower the light: on a tree of the overworld it
  falls almost horizontally, on a mushroom from above, and always from the same side.
- Its colour is the [colour of the day](terrain-drawing.md#the-light-of-the-day) times
  `s / 255`, with `s` the [shade of the ground](terrain-drawing.md#the-light-on-a-prop)
  under the centre.
- It is not a special light, so it gives no specular highlight.
- The ambient term of [the sums](#the-sums) takes the light's colour as its attenuated colour
  at the centre, and an ambient boost is added to each of its three channels. With `B` the
  blue channel of the day's colour, between 0 and 1:

```
ambient = 0.33 x c x colour + boost
boost   = 0.5 x B x B x (0.25 s + 32) / 255, between 0 and 1
```

The Steam release blends a blue of the sky, (81, 91.8, 255.75), into the colour by the hour.
With `w` going linearly from 0 at midnight to 0.5 at noon and back:

```
colour = (w x day + (1 − w) x 0.5 x (day + sky)) x s / 255
boost  = B x (0.8 + 0.2 x (1 − w)) x (0.25 s + 32) / 255, between 0 and 1
```

Under a special main light the ambient term is the sun's, with its boost, and 0.7 of what
the special light's own would be, as [the sums](#the-sums) have it for any object.

Outdoors the object's three factors are the usual ones whatever its model, but for nine kinds
of prop, pieces of Fargrove's wall and its gates, which take those of their models. A list of
kinds, the trees among them, has `b` set to 0: the sun gives no specular highlight, and the
[light the player carries](terrain-drawing.md#the-light-the-player-carries) then gives them
none either. For one of the nine, a gate, the light is then dimmed by the player's distance
from the gate, while the player is at a lower z than it.

### What the code here does

`odl::terrain::sun_of` computes the part of the sun that is the same for every object, for
either release, and `odl::terrain::sunlight` the light that one object gets from it.
`odl::level::bounding_sphere_of` computes the bounding sphere of a placed model,
`odl::level::lights_in_reach` finds the lights of an object in a level, with
`odl::level::has_line_of_sight` for the occlusion by walls, `odl::level::fade` eases a light
that a wall cuts off or lets through, and `odl::level::lighting_by` weights the lights for
the object. `odl::level::lighting_of` is the first and the last of these at once, for an
object that keeps nothing between frames. `odl::level::point_lights` makes the lights of a
level's files. `odl::level::carried_lights` makes the lights of a placed prop from the
imported table ([prop-lights.md](../formats/tables/prop-lights.md#getting-the-table)), with
`odl::level::bone_world_position` for the world-space position of a bone.
`PropLightTable::factors_of` of that table gives the factors of a prop, by its kind and its
model, as the game has them where there is no terrain.
`odl::render::ModelRenderer` takes a list of lights, an ambient colour
and a specular highlight for each instance and sums them as above, the first light of the
list being the main one, and applies fog by distance from the camera. A view can have a sun,
and an instance drawn in it carries only its bounding sphere and its shade: the vertex shader
computes the instance's light from the two, and the pixel shader sums it as a main light
without a highlight. The factors of that sun are the usual ones. A prop of the overworld
whose kind takes the factors of its model is given a lighting of its own instead, with its
sun as the one light ([terrain-drawing.md](terrain-drawing.md#what-the-code-here-does)).

`odl::terrain::lights_beside_the_sun` gives what else lights an object outdoors: every light
in reach of its bounding sphere, the special one that is the most intense at its centre
first. An instance in the sun is given them as a lighting beside the sun, and the shaders
sum them with the sun's light as above: the sun as the main light, or after a special one.

`odl::level::share_of_special_light` has what an object takes of a special main light, and
what the player's own character takes of it. A level and the overworld ask for the second
for the player character, and so does [the
portrait](ui/player-frame.md#the-portrait-on-the-player-frame).

- All of it is computed per pixel, with `N`, `L` and `V` normalised there. A surface of few
  triangles is lit more evenly than in the game. [Leaves](#leaves) are lit per vertex.
- **Every light in reach lights an object**, not the two brightest, and one that a wall cuts
  off or lets through fades over 0.4 seconds. So the light on whatever moves changes
  smoothly. Along the walks of the 43 creatures that go about in the levels of the
  Collector's Edition, 2,017 seconds in all, the light on one jumps by more than a tenth of
  full from a frame to the next 98 times, where two lights and no fade give 572. A walking
  creature is typically a tenth brighter for it.
- The ambient light takes in each channel the most that one light leaves at the object's
  centre, where the game takes the colour of the brightest light there: that one changes at
  once.
- The grid is not kept. A light whose range is larger than a cell reaches an object here that
  the game's search around the object would miss: 897 of the 6,265 lights of the Collector's
  Edition have such a range.
- A prop's bounding sphere is computed once, in the pose at the start of its model's own
  animation, and so is the position of the bone that a light is at.
- A light at a bone that the model does not have is skipped. The game's files
  have no such prop.
- The lights of a level that reach an object are found once, and anew when it or a door
  moves. Those of a frame, the player's and the effects', join them as each frame is
  drawn.
- Outdoors a light is searched for among those whose range reaches the bounding box of a
  block's props, and no count limits the lights of a frame or of the props.
- The fog is computed per pixel, and for a leaf per vertex.

## The first pass

`00471930` sets the render states for a model and `00471bd0` restores them:

- Triangles wound counter-clockwise on the screen are culled; for a mirrored object
  the clockwise ones.
- The colour is the texture times the light, by [the shaders' sums](#the-sums). For a
  GPU without shaders the material is white, with a white specular highlight of power
  2.5 (`00473540`).
- Depth is tested and written.

A model is drawn one triangle group after the other (`00470ef0`), each by the traits of its
texture (`00472380`):

| Texture | Drawn |
|---|---|
| Plain | Opaque. The alpha of the texture is not used |
| Masked | Alpha-tested: opaque where the alpha is 40 or more of 255 |
| Blended | Not here: the group is queued for the second pass |
| Two-sided | Without back-face culling |
| Unlit | With lighting off (`00483300`) |
| None found | Without a texture, in the material's white |

A group can name a material that its mesh does not have: 1,437 meshes have no materials at
all. The game then sets no texture, and the group is drawn with whatever texture the group
before it left bound. The code here draws such a group without a texture.

### What the code here does

`odl::render::ModelRenderer` draws the same groups with the same states, but not object by
object as they come:

- An instance in the pose of its model is culled when the bounding sphere of all the model's
  vertices lies outside one plane of the view frustum (`odl::render::Frustum`). An instance
  in a pose of its own is always drawn: its bounds are not computed.
- An instance whose world transform mirrors its model is drawn with pipelines of its
  own, which cull the clockwise triangles. Such instances are sorted and instanced apart
  from the others.
- The remaining instances are sorted into 32 slices of the view's depth, each deeper than
  the one before it by the same factor (`odl::render::DepthSlices`), and drawn front to
  back, from the nearest slice to the farthest, so that the depth test spares the GPU most
  of what is occluded.
- Within a slice, the rigid meshes of a model are instanced. One draw call covers every
  instance that uses the lighting of the view, each from a per-instance record with its
  world transform and the offset of its pose's skinning matrices. Instances in poses of
  their own are drawn eight to a draw call, so that the skinning matrices a draw call reads
  lie close together.
- An instance with a lighting of its own, as each prop of a lit level has, gets draw calls of
  its own: the index of the lighting is the same for all instances of a draw call. An index
  that changed from instance to instance made an integrated AMD GPU fetch the lighting from
  memory for every pixel, and 10,000 barrels took it 2.5 ms where they now take 1.5 ms.
- Instances in the sun are instanced together all the same, as their light is not fetched
  from memory: an instance's bounding sphere and shade are in its per-instance record, and
  its light reaches the pixel shader from the vertex shader, constant over the instance.
  These draw calls have pipelines of their own, built from the same shaders with a
  specialisation constant set, so that a draw call without a sun does none of that work. The
  whole overworld, 36,760 visible props, takes an RTX 4090 2.6 ms that way, and 9.7 ms with a
  lighting and draw calls for each prop.
- An instance in the sun that a light reaches besides is a draw call of its own, with the
  index of what is beside the sun in its push constants. They are the few props near a
  lantern or near the player.
- A skinned mesh is drawn instance by instance, with its world transform and the offset of
  its skinning matrices in the push constants of the draw call. Fetched per instance
  instead, they cost that GPU a fifth more time for a crowd, and a draw call that covered
  many instances read skinning matrices from all over the frame's poses, which doubled the
  time of an RTX 4090.

The vertex shader of a rigid mesh applies the bone's matrix and then the world transform,
where the game applies their product. Only the rounding differs: in screenshots of all 82
levels, 123 pixels of 18.9 million have another shade, 93 of them by one step of 255.

## The second pass

Alpha-blended groups are queued in 128 lists by the distance of their model (`00466ae0`,
`00466540`). After everything else, `00466a60` draws them:

- The lists are drawn back to front. Inside a list the groups are in order of distance, and
  groups at one distance in the order they were queued.
- Depth is tested but **not written**.
- The colour is alpha-blended over what is behind it by the texture's alpha. Pixels of alpha
  0 are discarded.
- The triangles of a group are sorted before they are drawn (`00467240`). The game transforms
  every vertex to screen space and sorts the triangles by the depth of each one's nearest
  vertex, the **nearest triangle first** (`00467150`).

An object fades in two ways, each with a transparency out of 255: an effect fades its model,
and any object fades with its distance (`0048df40`). The larger of the two counts, and an
object at 255 is not drawn. The alpha of a pixel is then the texture's × (255 − transparency)
/ 255 (`00466600`), and the opaque and alpha-tested groups of a fading object are
alpha-blended as well.

Front to back is the reverse of what alpha blending needs: a far triangle drawn late covers a
near one, since the near one wrote no depth. That is what the comparison in the code does.
`ModelRenderer` follows it and can sort back to front for comparison.

## Leaves

A model that the [model table](../formats/tables/model-table.md#leaves) gives leaves has a
billboard, a quad with the texture of a [sprite kind](../formats/tables/sprite-kinds.md), at each of
its leaf bones. The game draws them after the meshes of the object (`0052b670`, Steam
`005504b0`), each quad by itself (`0052b280`, Steam `005500e0`):

- Its centre is the bone's position in the object's pose. It is culled when a sphere of half
  its size in radius about that point is outside the view frustum.
- It faces the camera. With `d` the direction from the camera to its centre, its right is
  `up × d` and its top `d × right`, `up` being the world's up axis. Seen from nearly above or
  below, where the squared horizontal part of `d` is under 0.1, which is within 18.4° of the
  vertical, its top is `d × x` instead, `x` being the world's X axis, and its right
  `top × d`. The quad rotates in its own plane where the one rule takes over from the other.
- The wind rolls it about `d` and offsets it along its own right and top, by the two numbers
  of [the wind](../formats/tables/model-table.md#leaves).
- The first row of its texture is at its top.
- It is drawn with the shaders and the lights of its object, as a surface whose normal points
  from its centre to the camera. So a whole leaf takes the object's main light by how the
  direction to the camera faces that light, and a tree seen against its light is dark.
- It is alpha-tested: only the pixels whose alpha is 40 of 255 or more are drawn. They write
  their depth, and the quad is double-sided. While its object fades, the leaf is
  alpha-blended as well.
- Its texture has one mip level: the loader of the sprites fills the first mip level of a
  texture and no other (`0050e4f0`, `00414630`).

### What the code here does

`Drawable::add_leaves_of` gives a drawable the leaves of its table entry: for each, its model
and bone, its texture, its size in model units, and its phase lead on the wind.
`ModelRenderer` draws them as part of the model. A leaf is four vertices in a vertex buffer
of their own, each with the bind position of its bone, the size, and the index of the bone's
skinning matrix; a vertex shader (`model_leaf.vert`) builds the camera-facing quad, rolls and
offsets it, and computes the light and the fog at the vertex with [the sums](#the-sums) of
the meshes, for a surface that faces the camera. A pixel is the texture times the light
interpolated between the vertices, plus their highlight, in their fog (`model_leaf.frag`).
The leaves of all the instances of a model that are instanced together are then one draw call
for each texture, in the lighting of the instance or in [the sun](#the-sun), and they follow
a pose as the meshes do. An instance is culled by a bounding sphere around its meshes and its
leaves, not each leaf by its own.

The light of a mesh is computed per pixel and that of a leaf per vertex, which is what the
game's shaders do for the fog and for all but the main light of anything, and on a flat quad
as small as a leaf comes to all but the same for the main light too. It is also what leaves
need: they overlap many layers deep, so a pixel of a tree is shaded many times over. A potted
tree that fills a quarter of a frame of 1920 by 1080 takes the integrated AMD GPU 0.5 ms a
frame so, and took it 2.3 ms with the light computed per pixel. The leaves of the whole
overworld, 36,780 visible props, add 0.3 ms to the 2.6 ms of an RTX 4090 and 4 ms to the 17
ms of the integrated GPU.

Two things are not the game's way:

- **The wind is a function of the time** (`model::wind_at`), where the game integrates it
  frame by frame with a random step. The gust advances by the mean of the game's steps, 26.6
  units a second, and the phase is the exact integral of its rate up to the moment. A moment
  then has one frame whatever the frames before it, and the leaves sway as fast and as far as
  the game's on average. They do not gust at random.
- **The texture has mip levels** (`formats::alpha_tested_mip_levels`). With the game's one
  level, a far leaf is drawn from single texels of a texture 256 wide and shimmers as the
  camera moves.
  The plain averages that other textures have as mip levels would not do: a pixel passes the
  alpha test from a low alpha up, so an average draws more of the leaf the smaller the mip
  level, and a far tree would be fuller than a near one. So the alpha of each mip level is
  scaled until as large a share of the level passes the alpha test as of the base level, and
  its colour is the mean of the texels that pass alone. Of the 16 textures of leaves, every
  mip level down to 16 pixels wide passes within a hundredth of the base level's share. A far
  tree is then as full as the game has it on average, without the shimmer.

An object does not fade with its distance here, so neither do its leaves. The opacity of an
`Instance` is that of its alpha-blended batches alone, which is what the
[models of the effects](effects/kinds.md#models) that fade are made of.

## Scrolling

A texture named to scroll scrolls the texture coordinates of the mesh it is on, all of them,
whatever the textures of the other groups. Only rigid meshes scroll, and a mesh scrolls once
a frame, by its first group that has a scrolling texture. A coordinate advances by a fifth of
a texture a second for each unit of the name's amount. The game adds the step to the stored
coordinates and subtracts a whole texture again when the first vertex has gone past 2. A
frame's time step is a tenth of a second at most.

## The texture of a group

The game asks Granny for the colour texture of the group's material
(`GrannyGetMaterialTextureByType` with type 2). Granny goes through the material's `Maps`
in order (granny `50041fc0`, `50001fa0`):

1. It finds the first texture under the map's material: that material's own `Texture`, or
   else the first found the same way under its maps (granny `50002060`).
2. If there is one and the map's `Usage` means colour, that is the answer. The words for
   colour are `Diffuse Color`, `color` and `BaseColor`, case-insensitively.

The asked material's own `Texture` is not looked at.

The game then goes by the name alone, `FromFileName` without its folders (`0046f420`). It
takes the first of the file's textures with exactly that name. If that one has pixels, they
are the texture, with one mip level. If it has none, or no texture has the name, the game
loads the image file of that name from `CacheTex/` with D3DX and has it generate the full mip
chain (`0040c6b0`). The image files are 24-bit BMP files and 32-bit TGA files with alpha.

## Texture swaps

The game can replace a texture of one object by a texture from a loose file
([monsters-and-items.md](monsters-and-items.md#texture-swaps-on-a-body)). It keeps a
list of swaps for the object: the start of a texture's name, and the substitute texture
(`004741d0`, `00474000`).

- The substitute is a 24-bit BMP, `<folder><name>.bmp` in the game's folder.
- The game looks for a texture it has loaded whose name starts with the swap's,
  case-insensitively (`00472ee0`), and creates a new texture with that one's dimensions
  and format (`00472e10`). So the substitute is drawn with the traits of the texture it
  replaces.
- It copies the image into the new texture in 16-bit colour (`00472990`), and refuses
  one of other dimensions. In a masked texture, black is the colour key: a pixel that is
  black in 16-bit colour becomes transparent.
- As it draws each group of the object, it goes through the object's swaps and binds the
  texture of the first whose name the group's texture starts with (`00472900`).

`Drawable::swap_textures` does this to the textures of a model that has been built: a
texture is replaced by the substitute of the first swap that names it and keeps its
traits, and one whose substitute is missing or of other dimensions stays as it is. The
conversion to 16-bit colour is left out on purpose: the substitute keeps the full colour
of its file, and the colour key of a masked texture is exact black. No swap of a placed
monster replaces a masked texture, so the key shows nowhere yet. The viewer loads a body
with its swaps as a model of its own.

The substitutes of a player character go into the model's textures another way
([monsters-and-items.md](monsters-and-items.md#the-textures-of-a-player)). For those
`swap_textures` takes the colours alone of a substitute and leaves the texture its alpha.

## Textures drawn by an alpha they do not have

29 textures in the files of 1.5C have a name that makes them masked or blended, and no alpha
channel. All are compressed. What the game draws of them is not defined:

- Granny's decompressor allocates four planes and fills three when the texture has no alpha
  (granny `5000a320`). It then builds every pixel from all four, alpha from the fourth
  (granny `50009c70`).
- The allocation comes from the Windows heap uninitialised (granny `50027050`).

So the alpha is whatever the memory held. Fresh memory is zero, which makes the whole texture
transparent. Reused memory holds what an earlier texture left there. Windows gives an
allocation the size of a plane of a 512 by 512 texture pages of its own, which are fresh, so
those textures should be invisible on Windows; that is reasoned from how the heap works, not
seen in the game.

`ModelRenderer` draws such a texture opaque and can skip it instead. A texture that is not
compressed gets an alpha of 0 from Granny's conversion (granny `500032c0`); the game has none
with such a name.

## What the code here does not do

- Outdoors: the dimming of one gate's light by the player's position.
- One more thing the game draws for each group of an object that has a light (`0046a490`).
  It was not read; it may be the object's shadow.
- A model shown by itself is lit by one distant light of the viewer's own.
- The speed the game gives an animation.
- Root motion, which moves an object along with its animation: `LoopTranslation` and the
  first bit of `AccumulationFlags`.
- Fading with the distance, and shadows.
- Culling an instance in a pose of its own that is outside the view frustum: an animation
  has no bounds yet.

## Open points

- How Direct3D samples the textures: the filtering and the addressing outside 0 to 1. The
  code here filters linearly and wraps.
- Whether the Steam release draws the same way.
- What the two distances are that an alpha-blended group is listed by.
- Whether front to back is what the game was meant to do. A screenshot of the game with an
  alpha-blended model would settle how it looks.
- The curves were compared with Granny's on made-up curves alone
  ([gr2.md](../formats/gr2.md#how-the-reader-was-checked)). A whole pose of the game's has
  not been set beside one of the code here.
