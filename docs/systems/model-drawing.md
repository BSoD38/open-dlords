# Drawing a model

This page describes how the game draws a model: its pose, its textures and its light. Two other pages cover related
subjects: [the texture rules](../formats/tables/texture-rules.md) say what the name of a texture changes, and [the
Granny format](../formats/gr2.md) says how models are stored.

`odl::model` and `odl::render` implement this page, and [the viewer](../viewer/README.md) shows the result.

**Source:** the code of the Collector's Edition (1.5C) and its `granny2.dll`. Addresses belong to 1.5C unless they say
`granny`. The only thing read from Steam is the light on [its sky
models](sky-drawing.md#steams-sky-models).

## Loading a model

The game turns a model's file into an object (`0046d100`).

- Every model of the file becomes a Granny model instance, and the game draws every one of them. In a file with several
  models, each model is tested against the view frustum on its own.
- The game starts the file's own animation on the object at once, unless the caller asks for an object without
  animation (`0046f6a0`: animation number 0, looping without end). It uses `GrannyPlayControlledAnimation` at the game's
  clock. An object whose animation cannot be started is discarded.
- The object of a prop then plays the first animation that the model table lists for its model, in place of the file's
  own ([prop-animation.md](prop-animation.md#how-a-prop-starts)). In the same way, a creature plays the [idle
  animation](creature-animation.md#the-idle-animation) of its body.

So the game does not show a model in the rest pose of its skeleton, which is given by the bones' own transforms. It
shows an animation, from its start. This matters:

- In 364 of the 4,964 files, the bones' own transforms move a mesh away from its bind pose by more than a hundredth of
  the mesh's size.
- The start of the file's animation brings 157 of those files back.

For example, a building of several parts whose bones rest apart is whole once its animation poses it.

## Playing an animation

All but three of the files with a model have an animation of their own, and a model can have more animations in other
files. An object keeps its animations by number. The [model table](../formats/tables/model-table.md#animations) lists
those of a prop, and the [body table](../formats/tables/body-table.md#animation-numbers) those of a creature.

Four routines start an animation (`0046f6a0`, `004701e0`, `004704e0`, `00470770`). Each takes the animation's number and
a loop count, where 0 means looping without end. Each plays the animation on the instance of the file's **first model**.
The other models of a file get no animation and stay in the rest pose of their skeletons. 72 files hold several models.
In 10 of them, the file's animation has curves that would move a later model.

The routines differ in the weight they give the animation and in how they ease it in and out.
[creature-animation.md](creature-animation.md#ways-to-play-an-animation) describes that, and the blending of several
animations. This section is about a single animation.

Granny ties the animation to the model by names (granny `50016330`):

- From the animation's track groups, Granny takes the first one whose name is the model's name, ignoring case (granny
  `50007890`). If there is none, nothing is played.
- Each bone takes the track with exactly its own name (granny `500362a0`). If the `AccumulationFlags` of the track group
  have the bit of value 2, the tracks are sorted by name and Granny finds the track by binary search. Otherwise Granny
  takes the first track of that name.
- A bone without a track keeps its own transform (granny `50025050`).

Each frame the game gives every model instance its clock, which counts seconds
(`GrannySetModelClock`, `00470ef0`), and has Granny sample the animations.

### The time

The time in an animation is the clock since the animation was started, times the speed that the game gave it. The speed
is 1 unless the object has its own. Each time the time passes the animation's duration, Granny subtracts one duration
and counts a loop. In the last loop, the time is instead clamped to the duration (granny `500157f0`, `50015640`). An
animation that loops without end has no last loop.

### Evaluating a track

Each track has three curves, and Granny evaluates each curve on its own (granny `50038660`):

| Curve | Gives |
|---|---|
| Without knots | Identity: no translation, no rotation, a scale of 1. This is not the bone's own transform |
| One knot | Its control |
| More | A B-spline of the curve's degree over its knots and controls (granny `50038720`) |

To get the value of a curve at a time t:

1. Granny finds the first knot, from the second knot on, that t has not passed (granny `500112b0`). Call it knot i, and
   call the degree of the curve d.
2. The value is the B-spline of the d + 1 controls from i − d to i, over the 2d knots from i − d to i + d − 1 (granny
   `500113a0`, and `50010560`, `500107a0`, `50010bd0` for the degrees 1 to 3).

So degree 0 gives control i itself, and degree 1 gives a linear interpolation from control i − 1 to control i.

Near an end of the curve, some of those knots and controls do not exist. What replaces them depends on whether another
loop of the animation comes before the current one, and whether another one follows it (granny `50015450`). For an
animation that loops without end, both are true.

| End | No loop beyond it | A loop beyond it |
|---|---|---|
| Start | The first knot and control, repeated | The knots and controls before the last, one duration earlier |
| End | The last knot and control, repeated | The first knots and controls, one duration later. The last knot stands for the first of the next loop, and above degree 0 the last control is not read |

So an animation that is played once starts at the first control of each curve and ends at the last control. In a looped
animation it is different:

- A curve of degree 1 ends each loop at its first control.
- A curve of degree 2 or 3 goes from one loop to the next between the controls on both sides of the seam. It touches
  neither the first nor the last control.

A quaternion is the weighted sum of its controls, not a spherical interpolation. Where the controls were gathered across
an end of the curve, each control is first given the sign that puts it in the hemisphere of the control before it.
Granny brings the sum near unit length by the factor (3 − length²) / 2, and normalises it when the pose is done (granny
`50025050`).

In the game's files, the knots of a curve increase, the last knot is the duration of the animation, and a curve with
several knots has more knots than its degree. The exception is the nine [sky
domes](../formats/gr2.md#the-curves-of-the-newest-tag) of Steam: the first two knots of their one curve are equal. A
B-spline has nothing between two equal knots, and the arithmetic above divides by the time between them.
`odl::model::sample` ignores such a span, so that the time at those knots gives the control before them.

2,205 files have meshes and an animation for their first model. In every one of them, a loop ends where it began, to
within a thousandth of the mesh's size. In 474 of them, the animation moves a mesh by more than a hundredth.

## The pose

Each frame, the game samples the animations into a local pose. It then builds the world pose from the local pose with
`GrannyBuildWorldPose`, without an offset matrix (`00470ef0`). Two things follow from this:

- `InitialPlacement` of a model is not applied.
- The files stay in their own coordinate system. The game imports neither `GrannyComputeBasisConversion` nor
  `GrannyTransformFile`, and it does not read what `ArtToolInfo` says about a file's axes. All the files are authored
  with Z up, including those whose `ArtToolInfo` claims otherwise.

For each bone, Granny computes a composite matrix: the bone's `InverseWorldTransform`, which is its inverse bind matrix,
times the bone's world matrix in the pose. The composite matrix is the skinning matrix: it takes a vertex from its bind
pose to its posed position in model space.

- A mesh that is bound to fewer than two bones is rigid (Granny's own test, granny
  `50027c60`). The game draws its vertices unskinned and multiplies the composite matrix of
  the first bound bone in front of the object's world transform.
- Every other mesh is skinned on the CPU with `GrannyDeformVertices`: each vertex is
  transformed by the composite matrices of its bones, blended by its weights.

### What this engine does

`odl::model::Drawable::pose` gives the composite matrices of a moment, which are the skinning matrices of the pose. It
gives no vertices. `odl::render::ModelRenderer` draws a rigid mesh as the game does, and skins every other mesh on the
GPU:

- The GPU holds each vertex once, in its bind pose, with its bone indices and weights. The vertex buffer never changes.
- Each frame the skinning matrices of every visible pose are uploaded to the GPU, and
  the vertex shader computes the weighted sum that `GrannyDeformVertices` computes,
  in the same order.
- Each instance of a model can have a pose of its own.
- A vertex has eight bone influences at most. No vertex of the game's files has more than six
  non-zero weights, and all but 35 have four at most.
- The CPU still skins vertices for two things:
  - The bounding sphere of a model is computed in the pose set for the model as a whole, not in the pose of each
    instance.
  - The triangles of an [alpha-blended batch](#drawing-transparent-groups) are sorted by depth, so the vertices of such batches are
    skinned for each instance.

## The world transform

The game builds the world matrix of an object in these steps (`004735d0`):

1. The object's three axes and its position make a matrix. For a mirrored object, the first axis is negated.
2. For a rigid mesh, the bone's composite matrix is multiplied in front.
3. A 90-degree rotation about X is multiplied behind: (x, y, z) becomes (x, z, -y).

The last step takes Granny's Z-up files into the game's world, which is left-handed with Y up.

### The transform of a prop

An object of the world has a position and three angles, with 1024 units to a full turn. The game passes the position and
the angles to the model of a prop (`0052e880`, which calls `00470130`). From them, the model gets the axes and the
position used in step 1. Both are in model space, which is the file's coordinate system:

1. The axes start as the axes of model space.
2. The axes are rotated about the model's X by the object's X angle (`0048b0f0`), then about the model's Z by its Y
   angle (`0048b1f0`), then about the model's Y by its Z angle (`0048b170`).
   - The model's Z is the world's up axis, so the Y angle is the prop's heading.
   - Each angle is wrapped into one turn first.
   - A 90-degree rotation about X takes Y to Z, one about Z takes X to Y, and one about Y takes Z to X.
3. Each axis is multiplied by the model's scale. The scale comes from the [model
   table](../formats/tables/model-table.md#scale). It is kept with the model's file when the file is loaded (`0050e610`)
   and copied to every object made from the file.
4. The position (x, y, z) of the object becomes (x, −z, y). The 90-degree rotation of the world matrix takes it back to
   (x, y, z).

The same routine places a creature's model. It uses the creature's position, its angles and the scale of its body. A
placed monster has only its heading as an angle ([monsters-and-items.md](monsters-and-items.md#a-monster)).

`odl::model::world_transform` builds the matrix of these steps, and `odl::model::mirrored`
negates its first axis.

### The transform of an attached object

Other objects can be attached to an object, each to a bone of its model
([monsters-and-items.md](monsters-and-items.md#where-a-piece-is-drawn)). To place an attached object, the game takes the
bone's transform in the object's pose and multiplies it by the object's world transform. For a mirrored object, the
first axis is negated (`0048dad0`, `00472fa0`).

The attached object follows the bone's axes but keeps its own scale. To get this, the game divides the axes by the scale
of the object it is attached to and multiplies them by the scale of the attached object's own model. The division is
skipped for a scale of 0.

`odl::render::ModelRenderer::attached` gives the instance of a model attached to a bone of a
body's instance, from the body's world transform, its pose and
`odl::model::size_against_body`.

## The light

The game lights a model by the lights around its position. It chooses the lights anew for each object before it draws
the object (`0048d480`). It draws models with vertex and pixel shaders of Direct3D 8, which it loads already compiled
from its `shaders` folder. The seven shader files that it uses for models are the same in both versions. A GPU without
such shaders gets Direct3D's fixed-function lighting (`004832a0`), which is not described here.

### The lights of an object

The game keeps every light, with its position, range and colour, in a grid over the world. The grid has 256 cells each
way, with 8,192 world units to a cell (`0048a930`). The lights of a level's files are put into the grid when the level
is loaded (`00412010`). Their range is 20 world units for each unit of radius in the file
([level.md](../formats/level.md#lights-lgt-rgb-int)). The routine that makes a prop gives props of some kinds [a light
of their own](#the-lights-that-props-carry).

To find the lights of an object, the game looks through the grid cells around it: one cell each way, and one more for
every 8,192 units of the object's radius (`0048a9c0`). It takes a light when both of these are true:

- the distance from the light to the object's centre, less the object's radius, is below the light's range,
- no solid of the level occludes the light from that centre (`0044e3a0`). Only the lights of a level's files are tested
  for this, not the lights that props carry.

The centre and the radius are those of a bounding sphere that the game keeps for every object. The game also tests this
sphere against the view frustum (`0048d990`). It computes the sphere from the object's model each time it places the
object (`0052e880`, `004691e0`):

1. It transforms every vertex of the model to world space, in the pose that the model has at that moment.
2. It takes the axis-aligned bounding box of these vertices in world space.
3. The centre of the box is the centre of the sphere, and half the box's diagonal is the radius.

A mesh is left out of the box if its name, or the name of its model, starts with `NOCOLL_`. No prop that a level places
has such a mesh.

Until its bounds are computed, an object has a bounding sphere made from the radius and height of its kind (`00483350`;
[data-tables.md](../formats/tables/data-tables.md#props-d6propdat)). An object without a model keeps that sphere. One kind of
prop, a large bush that no level places, afterwards has its radius set to twice the larger of the two values
(`0050e7e0`).

To test whether a light sees the centre, the game checks every model of the level's `.bsp` whose bounding box, expanded
by 8 level units, intersects the bounding box of the two points (`0044df10`):

- The line segment between the points is traced down the model's BSP tree and split at each plane that it crosses.
- A point within 0.001 of a plane is on neither side. A piece of the segment with no point behind a plane goes to the
  front of the plane.
- The light is occluded when a piece ends in a solid leaf (`0044e0e0`, `0044e190`).

A [door](level-drawing.md#doors) is tested where it is at that moment. The two points are transformed back into the
space of the file, by the translation of a door that has slid and by the rotation of a door that has rotated
(`0044df80`).

The game then ranks the lights that it took by their attenuated colour at the centre (`00412500`). The attenuated colour
is the colour times `(range - distance) / range`. It is zero beyond the range, and a range below one world unit counts
as one. The two brightest lights are kept, and the brighter one is the main light.

A light can be registered as a special one:

- A special light is kept in addition to the two others, however dim it is at the centre, and is then the main light.
- If there are several special lights, only the one that is brightest at the centre is kept this way. The others are
  ranked with the lights that are not special.
- No light from a level's files is special. [The light that the player
  carries](level-drawing.md#the-light-the-player-carries) is special, and so is the light of an
  [effect](effects/lights.md#what-it-lights).

That makes three lights at most.

The lights are chosen anew for each frame, and nothing is kept from the last frame. So the light on a walking creature
changes at once when another lamp becomes the brighter one or a wall comes between.

Outdoors the game puts [the sun](#the-sun) before these, as one more light. The lights
there are those that props carry and what a frame registers: the terrain has no lights of
a file.

### The lights that props carry

The routine that makes a prop has a case for each of 64 kinds of prop. In such a case it hands a light to the routine
that keeps lights (`0048ab20`, called from 17 places in `0050e7e0`): a position, a colour and a range of 2,560 to 32,768
world units. [prop-lights.md](../formats/tables/prop-lights.md) lists what the cases do. Torches, braziers, lanterns,
candles and fire stones carry such a light, and so do windows, tapestries, thrones and the islands of the shadow realm.

- The position of the light is the position of the prop or of a bone of its model. It is offset by a fixed amount, by
  the height of the prop's kind, and ahead of the prop or to its side according to the prop's heading. The game takes
  the bone's position in the pose that the model has when the prop is made.
- About half of the lights are made only for a kind whose record names an emitter, in the case that also makes the
  flame.
- A light of a level's file is put into the grid together with its level, and the game tests against that level whether
  the light sees an object. A prop's light is put into the grid without a level and is never tested, so it shines
  through walls.
- No light of a prop is a special light, so none gives a specular highlight.
- A prop's light does nothing to the walls. But 36 of the kinds also paint their light into the level's lightmaps
  ([level-drawing.md](level-drawing.md#the-light-that-props-paint)).

The 56 object files of the Collector's Edition place 623 props that carry a light, 756
lights in all. The 40 levels with walls have 567 of them beside the 6,265 lights of their
own files.

The props that the [overworld's list](terrain-drawing.md#a-placed-prop) places carry 89 lights in the Collector's
Edition, in 24 of its blocks. In Steam they carry 109 lights in 39 blocks, and there a camp fire has one. Their ranges
are 2,560 to 8,192 units. None of the overworld's scenery carries a light.

### Lighting formulas

There is a vertex shader for no light, one, two and three lights, and a pixel shader for no light, one, and more
(`00482d40`). The formulas below use these names:

- `N` is the surface normal,
- `L` is the direction to a light,
- `f` is the light's attenuation there, `max(range - distance, 0) / range`,
- `V` is the direction to the camera.

```
main     = min(colour of the main light x a x f, 1) x max(N.L, 0)
others   = sum over the other lights of colour x a x f x max(N.L, 0)
ambient  = 0.33 x c x the strongest light's attenuated colour at the object's centre
diffuse  = min(main + min(others + ambient, 1), 1)
pixel    = diffuse x texture + g x specular colour
```

`a` and `c` are the first and third of the object's three light factors. The second factor, `b`, is part of the specular
colour. When the main light is a special one, the specular colour is `b` times the main light's attenuated colour at the
object's centre. Otherwise it is zero (`00482b50`, `00482cd0`).

The strongest light is the main light, unless the main light is a special one. With a special main light, the ambient
term comes from the stronger of the two other lights, and 0.7 of what the special light's own ambient term would be is
added to it. On the player's own character, all of it is added, and the light's colour is multiplied by 0.7 instead.

The specular factor is `g = max(N.H, 0)` with the half vector `H = (L + V) / 2` for
the main light, sharpened twice by `g = max(g x (2g - 1), 0)` and then squared.

The factors `a`, `b` and `c` are 1.33, 0.5 and 0.5 in the Collector's Edition, and 1.33, 0.5 and 0.65 in Steam. So in
Steam everything takes more of the ambient light.

In a level there are exceptions (`0048d480`;
[prop-lights.md](../formats/tables/prop-lights.md#the-light-factors-of-a-kind)):

- A prop of one of 46 kinds that the code lists takes the three numbers of its model instead.
- A prop of one of 11 more kinds has its `b` set to 0.

Bushes are among the 46 kinds. With 0.6 for `a` and 1.9 for `c`, a bush is lit more evenly than an object beside it.

A model that no light reaches is black, whatever its texture. A texture with the unlit trait is drawn without the
shaders ([below](#drawing-opaque-groups)). The alpha of a pixel is the texture's alpha times the object's remaining opacity,
which is 1 unless the object [fades](#drawing-transparent-groups). An alpha-blended group is drawn later, with the lights and
factors that its object had (`00466ae0`, `00466600`).

The game's shaders compute the main light per pixel and the others per vertex, and they
interpolate `N`, `L` and `H` from the vertices to the pixels without renormalising them.
They also compute the [fog](level-drawing.md#fog) per vertex, by the vertex's distance
from the camera.

### The sun

In a segment with terrain, each object gets one more light of its own, the sun. The routine that chooses an object's
lights makes it and puts it before the other lights, of which two at most stay (`0048d480`, `00412820`; Steam
`004a4800`). The sun is the main light, unless a special light reaches the object. Then the special light is the main
light, with its specular highlight, and the sun and the strongest of the other lights follow it.

The sun is defined by the centre `c` and the radius `r` of the object's bounding sphere, in world units:

- The light is at `(c.x − 4r, c.y + 4,096, c.z − 4r)` and has a range of `32r`, one unit at the least. So the larger the
  object, the lower the light. On a tree of the overworld the light falls almost horizontally, on a mushroom it falls
  from above, and it always comes from the same side.
- Its colour is the [colour of the day](terrain-drawing.md#the-light-of-the-day) times `s / 255`, where `s` is the
  [shade of the ground](terrain-drawing.md#the-light-on-a-prop) under the centre.
- It is not a special light, so it gives no specular highlight.
- The ambient term of [the sums](#lighting-formulas) takes the light's colour as its attenuated colour at the centre, and an
  ambient boost is added to each of its three channels. With `B` the blue channel of the day's colour, between 0 and 1:

```
ambient = 0.33 x c x colour + boost
boost   = 0.5 x B x B x (0.25 s + 32) / 255, between 0 and 1
```

Steam blends a blue of the sky, (81, 91.8, 255.75), into the colour according to the hour. Here `w` goes linearly from 0
at midnight to 0.5 at noon and back:

```
colour = (w x day + (1 − w) x 0.5 x (day + sky)) x s / 255
boost  = B x (0.8 + 0.2 x (1 − w)) x (0.25 s + 32) / 255, between 0 and 1
```

Under a special main light, the ambient term is the sun's, with its boost, plus 0.7 of what the special light's own
ambient term would be. This is the same rule as for any object in [the sums](#lighting-formulas).

Outdoors, an object has the usual three factors whatever its model. The exception is nine kinds of prop, which are
pieces of Fargrove's wall and its gates: they take the factors of their models. A list of kinds, the trees among them,
has `b` set to 0. For these the sun gives no specular highlight, and then the [light that the player
carries](terrain-drawing.md#the-light-the-player-carries) gives them none either.

One of the nine kinds is a gate with one more rule: its light is dimmed by the player's distance from the gate, while
the player is at a lower z than the gate.

### What this engine does

These functions and classes compute the light:

- `odl::terrain::sun_of` computes the part of the sun that is the same for every object, for either version.
  `odl::terrain::sunlight` computes the light that one object gets from it.
- `odl::level::bounding_sphere_of` computes the bounding sphere of a placed model.
- `odl::level::lights_in_reach` finds the lights of an object in a level, with `odl::level::has_line_of_sight` for the
  occlusion by walls.
- `odl::level::fade` eases a light in or out when a wall cuts it off or lets it through.
- `odl::level::lighting_by` weights the lights for the object.
- `odl::level::lighting_of` does what `odl::level::lights_in_reach` and `odl::level::lighting_by` do in one call, for an
  object that keeps nothing between frames.
- `odl::level::point_lights` makes the lights of a level's files.
- `odl::level::carried_lights` makes the lights of a placed prop from the imported table
  ([prop-lights.md](../formats/tables/prop-lights.md#getting-the-table)), with `odl::level::bone_world_position` for the
  world-space position of a bone.
- `PropLightTable::factors_of` of that table gives the factors of a prop, by its kind and its model, as the game has
  them where there is no terrain.

`odl::render::ModelRenderer` takes a list of lights, an ambient colour and a specular highlight for each instance, and
sums them as above. The first light of the list is the main light. The renderer also applies fog by distance from the
camera.

A view can have a sun. An instance that is drawn in such a view carries only its bounding sphere and its shade: the
vertex shader computes the instance's light from these two, and the pixel shader sums it as a main light without a
highlight. The factors of that sun are the usual ones. A prop of the overworld whose kind takes the factors of its model
is given a lighting of its own instead, with its sun as the one light
([terrain-drawing.md](terrain-drawing.md#what-this-engine-does)).

`odl::terrain::lights_beside_the_sun` gives what else lights an object outdoors: every light in reach of its bounding
sphere, with the special light that is the most intense at the object's centre first. An instance in the sun is given
these lights as a second lighting beside the sun. The shaders sum them with the sun's light as above: the sun is the
main light, or comes after a special one.

`odl::level::share_of_special_light` gives the share of a special main light that an object takes, and the share that
the player's own character takes. A level and the overworld ask for the character's share for the player character, and
so does [the portrait](ui/player-frame.md#the-portrait-on-the-player-frame).

- All of the light is computed per pixel, with `N`, `L` and `V` normalised there. A surface with few triangles is lit
  more evenly than in the game. [Leaves](#leaves) are lit per vertex.
- **Every light in reach lights an object**, not only the two brightest. A light that a wall cuts off or lets through
  fades over 0.4 seconds, so the light on anything that moves changes smoothly. This was measured along the walks of the
  43 creatures that go about in the levels of the Collector's Edition, 2,017 seconds in all. The light on a creature
  jumps by more than a tenth of full from one frame to the next 98 times, where two lights and no fade give 572 jumps. A
  walking creature is typically a tenth brighter because of this.
- For the ambient light, each colour channel takes the most that any one light leaves at the object's centre. The game
  instead takes the colour of the brightest light there, and that colour changes at once when another light becomes the
  brightest.
- The grid is not kept. A light whose range is larger than a cell reaches an object here that the game's search around
  the object would miss: 897 of the 6,265 lights of the Collector's Edition have such a range.
- A prop's bounding sphere is computed once, in the pose at the start of its model's own animation. The same is true for
  the position of a bone that a light is at.
- A light at a bone that the model does not have is skipped. The game's files
  have no such prop.
- The lights of a level that reach an object are found once, and found again when the object or a door moves. The lights
  of a single frame, those of the player and of the effects, are added to them as each frame is drawn.
- Outdoors a light is searched for among those whose range reaches the bounding box of a
  block's props, and no count limits the lights of a frame or of the props.
- The fog is computed per pixel, and for a leaf per vertex.

## Drawing opaque groups

The game sets the render states for a model in one routine (`00471930`) and restores them in another (`00471bd0`):

- Triangles wound counter-clockwise on the screen are culled. For a mirrored object, the clockwise ones are culled.
- The colour is the texture times the light, by [the shaders' sums](#lighting-formulas). For a GPU without shaders, the material
  is white, with a white specular highlight of power 2.5 (`00473540`).
- Depth is tested and written.

The game draws a model one triangle group after the other (`00470ef0`). The traits of the group's texture decide how a
group is drawn (`00472380`):

| Texture | Drawn |
|---|---|
| Plain | Opaque. The alpha of the texture is not used |
| Masked | Alpha-tested: opaque where the alpha is 40 or more of 255 |
| Blended | Not here: the group is queued for the second pass |
| Two-sided | Without back-face culling |
| Unlit | With lighting off (`00483300`) |
| None found | Without a texture, in the material's white |

A group can name a material that its mesh does not have: 1,437 meshes have no materials at all. The game then sets no
texture, and the group is drawn with whatever texture the previous group left bound. The code here draws such a group
without a texture.

### What this engine does

`odl::render::ModelRenderer` draws the same groups with the same states, but not object by object in the order they
come:

- An instance in the pose of its model is culled when the bounding sphere of all the model's vertices lies outside one
  plane of the view frustum (`odl::render::Frustum`). An instance in a pose of its own is always drawn, because its
  bounds are not computed.
- An instance whose world transform mirrors its model is drawn with pipelines of its own, which cull the clockwise
  triangles. Such instances are sorted and instanced apart from the others.
- The remaining instances are sorted into 32 slices of the view's depth, each deeper than the one before it by the same
  factor (`odl::render::DepthSlices`). They are drawn front to back, from the nearest slice to the farthest, so that the
  depth test spares the GPU most of the occluded pixels.
- Within a slice, the rigid meshes of a model are instanced. One draw call covers every instance that uses the lighting
  of the view. Each instance has a per-instance record with its world transform and the offset of its pose's skinning
  matrices. Instances in poses of their own are drawn eight to a draw call, so that the skinning matrices that a draw
  call reads lie close together.
- An instance with a lighting of its own, as each prop of a lit level has, gets draw calls of its own. The reason is
  that the index of the lighting is the same for all instances of a draw call. When the index changed from instance to
  instance, an integrated AMD GPU fetched the lighting from memory for every pixel, and 10,000 barrels took it 2.5 ms
  where they now take 1.5 ms.
- Instances in the sun are instanced together all the same, because their light is not fetched from memory. An
  instance's bounding sphere and shade are in its per-instance record, and its light goes from the vertex shader to the
  pixel shader, constant over the instance. These draw calls have pipelines of their own, built from the same shaders
  with a specialisation constant set, so that a draw call without a sun does none of that work. The whole overworld,
  36,760 visible props, takes an RTX 4090 2.6 ms that way, and 9.7 ms with a lighting and draw calls for each prop.
- An instance in the sun that another light also reaches is a draw call of its own, with the index of the lighting
  beside the sun in its push constants. Only a few props are like this: those near a lantern or near the player.
- A skinned mesh is drawn instance by instance, with its world transform and the offset of its skinning matrices in the
  push constants of the draw call. Fetching them per instance instead cost the integrated AMD GPU a fifth more time for
  a crowd. Also, a draw call that covered many instances read skinning matrices from all over the frame's poses, which
  doubled the time of an RTX 4090.

The vertex shader of a rigid mesh applies the bone's matrix and then the world transform, where the game applies their
product. Only the rounding differs: in screenshots of all 82 levels, 123 pixels of 18.9 million have another shade, and
93 of them differ by one step of 255.

## Drawing transparent groups

Alpha-blended groups are not drawn at once. The game queues them in 128 lists by the distance of their model
(`00466ae0`, `00466540`). It draws them after everything else (`00466a60`):

- The lists are drawn back to front. Inside a list, the groups are in order of distance, and groups at the same distance
  are in the order they were queued.
- Depth is tested but **not written**.
- The colour is alpha-blended over what is behind it by the texture's alpha. Pixels with an alpha of 0 are discarded.
- The triangles of a group are sorted before they are drawn (`00467240`). The game transforms every vertex to screen
  space and sorts the triangles by the depth of each triangle's nearest vertex, with the **nearest triangle first**
  (`00467150`).

An object fades in two ways, each with a transparency out of 255: an effect fades its model, and any object fades with
its distance (`0048df40`). The larger of the two transparencies counts, and an object at 255 is not drawn. The alpha of
a pixel is then the texture's × (255 − transparency) / 255 (`00466600`). The opaque and alpha-tested groups of a fading
object are alpha-blended as well.

Drawing front to back is the reverse of what alpha blending needs. A far triangle that is drawn late covers a near one,
because the near one wrote no depth. The comparison in the code does exactly that. `ModelRenderer` follows it and can
also sort back to front for comparison.

## Leaves

The [model table](../formats/tables/model-table.md#leaves) gives some models leaves. Such a model has a billboard at
each of its leaf bones: a quad with the texture of a [sprite kind](../formats/tables/sprite-kinds.md). The game draws
the leaves after the meshes of the object (`0052b670`, Steam `005504b0`), each quad by itself (`0052b280`, Steam
`005500e0`):

- The centre of the quad is the bone's position in the object's pose. The quad is culled when a sphere around that
  point, with a radius of half the quad's size, is outside the view frustum.
- The quad faces the camera. With `d` the direction from the camera to its centre and `up` the world's up axis, its
  right is `up × d` and its top is `d × right`.
- Seen from nearly above or below, its top is `d × x` instead, with `x` the world's X axis, and its right is `top × d`.
  "Nearly" means that the squared horizontal part of `d` is under 0.1, which is within 18.4° of the vertical. The quad
  rotates in its own plane where one rule takes over from the other.
- The wind rolls the quad about `d` and offsets it along its own right and top, by the two numbers of [the
  wind](../formats/tables/model-table.md#leaves).
- The first row of its texture is at its top.
- It is drawn with the shaders and the lights of its object, as a surface whose normal points from its centre to the
  camera. So the object's main light lights a whole leaf according to the angle between the direction to the light and
  the direction to the camera, and a tree seen against its light is dark.
- It is alpha-tested: only the pixels with an alpha of 40 of 255 or more are drawn. They write their depth, and the quad
  is double-sided. While its object fades, the leaf is alpha-blended as well.
- Its texture has one mip level: the loader of the sprites fills the first mip level of a texture and no other
  (`0050e4f0`, `00414630`).

### What this engine does

`Drawable::add_leaves_of` gives a drawable the leaves of its table entry. For each leaf it gives the model and bone, the
texture, the size in model units, and the phase lead on the wind. `ModelRenderer` draws the leaves as part of the model:

- A leaf is four vertices in a vertex buffer of their own, each with the bind position of its bone, the size, and the
  index of the bone's skinning matrix.
- A vertex shader (`model_leaf.vert`) builds the camera-facing quad, rolls and offsets it, and computes the light and
  the fog at the vertex with [the sums](#lighting-formulas) of the meshes, for a surface that faces the camera.
- A pixel is the texture times the light interpolated between the vertices, plus their highlight, in their fog
  (`model_leaf.frag`).
- The leaves of all the instances of a model that are instanced together are one draw call for each texture, in the
  lighting of the instance or in [the sun](#the-sun). The leaves follow a pose as the meshes do.
- An instance is culled by one bounding sphere around its meshes and its leaves. Leaves are not culled one by one.

The light of a mesh is computed per pixel, and the light of a leaf per vertex. The game's shaders also work per vertex
for the fog and for all but the main light of anything. On a flat quad as small as a leaf, the main light per vertex
looks almost the same too. Leaves also need the cheaper way: they overlap many layers deep, so a pixel of a tree is
shaded many times over.

- A potted tree that fills a quarter of a frame of 1920 by 1080 takes the integrated AMD GPU 0.5 ms a frame this way. It
  took 2.3 ms with the light computed per pixel.
- The leaves of the whole overworld, 36,780 visible props, add 0.3 ms to the 2.6 ms of an RTX 4090, and 4 ms to the 17
  ms of the integrated GPU.

Two things are not the game's way:

- **The wind is a function of the time** (`model::wind_at`). The game instead integrates it frame by frame with a random
  step. Here the gust advances by the mean of the game's steps, 26.6 units a second, and the phase is the exact integral
  of its rate up to the moment. So a given moment always gives the same frame, whatever the frames before it, and the
  leaves sway on average as fast and as far as in the game. They do not gust at random.
- **The texture has mip levels** (`formats::alpha_tested_mip_levels`). With the game's one level, a far leaf is drawn
  from single texels of a texture 256 wide and shimmers as the camera moves.
  - The plain averages that other textures have as mip levels would not work. A pixel passes the alpha test from a low
    alpha up, so an average draws more of the leaf the smaller the mip level, and a far tree would be fuller than a near
    one.
  - So the alpha of each mip level is scaled until the same share of that level passes the alpha test as of the base
    level. Its colour is the mean of the texels that pass, and of no others.
  - Of the 16 textures of leaves, every mip level down to 16 pixels wide passes within a hundredth of the base level's
    share. A far tree is then as full as the game has it on average, without the shimmer.

An object does not fade with its distance here, so its leaves do not either. The opacity of an `Instance` applies to its
alpha-blended batches only, which is what the [models of the effects](effects/kinds.md#models) that fade are made of.

## Scrolling

A texture whose name says that it scrolls moves the texture coordinates of the mesh it is on. All of the mesh's
coordinates move, whatever the textures of its other groups. Only rigid meshes scroll, and a mesh scrolls once a frame,
by its first group that has a scrolling texture. A coordinate advances by a fifth of a texture a second for each unit of
the amount in the name. The game adds the step to the stored coordinates, and subtracts a whole texture again when the
first vertex has gone past 2. A frame's time step is a tenth of a second at most.

## The texture of a group

The game asks Granny for the colour texture of the group's material (`GrannyGetMaterialTextureByType` with type 2).
Granny goes through the material's `Maps` in order (granny `50041fc0`, `50001fa0`):

1. It finds the first texture under the map's material. That is the material's own `Texture`, or else the first texture
   found the same way under its maps (granny `50002060`).
2. If there is a texture and the map's `Usage` means colour, that texture is the answer. The words for colour are
   `Diffuse Color`, `color` and `BaseColor`, ignoring case.

The `Texture` of the material that was asked is not looked at.

The game then goes by the name alone, which is `FromFileName` without its folders (`0046f420`):

1. It takes the first of the file's textures with exactly that name.
2. If that texture has pixels, they are used, with one mip level.
3. If it has no pixels, or no texture has the name, the game loads the image file of that name from `CacheTex/` with
   D3DX and has D3DX generate the full mip chain (`0040c6b0`). The image files are 24-bit BMP files and 32-bit TGA files
   with alpha.

## Texture swaps

The game can replace a texture of one object by a texture from a loose file
([monsters-and-items.md](monsters-and-items.md#texture-swaps-on-a-body)). It keeps a list of swaps for the object. Each
swap is the start of a texture's name and the substitute texture (`004741d0`, `00474000`).

- The substitute is a 24-bit BMP, `<folder><name>.bmp` in the game's folder.
- The game looks for a texture it has loaded whose name starts with the name in the swap, ignoring case (`00472ee0`). It
  creates a new texture with the dimensions and format of that texture (`00472e10`). So the substitute is drawn with the
  traits of the texture that it replaces.
- It copies the image into the new texture in 16-bit colour (`00472990`), and refuses an image of other dimensions. In a
  masked texture, black is the colour key: a pixel that is black in 16-bit colour becomes transparent.
- As it draws each group of the object, it goes through the object's swaps. It binds the texture of the first swap whose
  name the group's texture starts with (`00472900`).

`Drawable::swap_textures` applies swaps to the textures of a model that has been built. A texture is replaced by the
substitute of the first swap that names it, and keeps its traits. A texture whose substitute is missing or has other
dimensions stays as it is. The conversion to 16-bit colour is left out on purpose: the substitute keeps the full colour
of its file, and the colour key of a masked texture is exact black. No swap of a placed monster replaces a masked
texture, so the key shows nowhere yet. The viewer loads a body with its swaps as a model of its own.

The substitutes of a player character get into the model's textures in another way
([monsters-and-items.md](monsters-and-items.md#the-textures-of-a-player)). For those, `swap_textures` takes only the
colours of a substitute and leaves the texture its alpha.

## Textures drawn by an alpha they do not have

29 textures in the files of 1.5C have a name that makes them masked or blended, but no alpha channel. All of them are
compressed. What the game draws for them is not defined:

- Granny's decompressor allocates four planes and fills three when the texture has no alpha
  (granny `5000a320`). It then builds every pixel from all four, alpha from the fourth
  (granny `50009c70`).
- The allocation comes from the Windows heap uninitialised (granny `50027050`).

So the alpha is whatever the memory held before. Fresh memory is zero, which makes the whole texture transparent. Reused
memory holds what an earlier texture left there. Windows gives an allocation the size of a plane of a 512 by 512 texture
pages of its own, which are fresh. So those textures should be invisible on Windows. This is reasoned from how the heap
works, not seen in the game.

`ModelRenderer` draws such a texture opaque and can skip it instead. A texture that is not
compressed gets an alpha of 0 from Granny's conversion (granny `500032c0`); the game has none
with such a name.

## What this engine does not do

- Outdoors: the dimming of one gate's light by the player's position.
- One more thing that the game draws for each group of an object that has a light (`0046a490`). The option
  [SHADOWS](ui/options.md#every-option) turns it off, so it is most likely the object's shadow. How it is drawn was not
  read.
- A model shown by itself is lit by one distant light of the viewer's own.
- The speed the game gives an animation.
- Root motion, which moves an object along with its animation: `LoopTranslation` and the
  first bit of `AccumulationFlags`.
- Fading with the distance, and shadows.
- Culling an instance in a pose of its own that is outside the view frustum: an animation has no bounds yet.

## Open points

- How Direct3D samples the textures: the filtering and the addressing outside 0 to 1. The
  code here filters linearly and wraps.
- Whether Steam draws the same way.
- What the two distances are that an alpha-blended group is listed by.
- Whether front to back is what the game was meant to do. A screenshot of the game with an
  alpha-blended model would settle how it looks.
- How a whole pose of the game's compares with one of the code here. Only the curves were compared with Granny's, and
  only on made-up curves ([gr2.md](../formats/gr2.md#how-the-reader-was-checked)).
