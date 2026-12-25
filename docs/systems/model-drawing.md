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

### What the code here does

`odl::model::Drawable::posture` gives the composite matrices of a moment, the skin matrices
of the posture, and nothing of the vertices. `odl::render::ModelRenderer` draws a rigid
mesh as the game does and skins every other mesh on the graphics card:

- The card has each vertex once, as the file stores it, with the bones it follows and
  their weights. It never changes.
- Each frame the card is given the skin matrices of every posture in sight, and the vertex
  shader makes the sum that `GrannyDeformVertices` makes, in the same order.
- Each placed copy of a model can stand in a posture of its own.
- A vertex follows eight bones at most. No vertex of the game's files has more than six
  weights that are not zero, and all but 35 have four at most.
- The processor still works out where vertices are for two things. The ball of a model is
  measured in the posture the model is stood in as a whole, not in that of each copy. And
  the triangles of a [blended batch](#the-second-pass) are ordered by depth, for which the
  vertices of such batches are skinned for each copy.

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

A creature's model is placed by the same routine: at the creature's position, by its
angles, of which a placed monster has only its heading, and at the scale of its body
([monsters-and-items.md](monsters-and-items.md#a-monster)).

`odl::model::placement` makes the matrix of these steps, and `odl::model::mirrored` turns
its first axis round.

### Where a thing is that an object holds

An object can have others attached, each at a bone of its model
([monsters-and-items.md](monsters-and-items.md#where-a-piece-is-drawn)). The game takes
the bone's place in the object's pose and brings it through the object's placement, with
the first axis turned round for a mirrored object (`0048dad0`, `00472fa0`). The attached
object keeps the bone's axes at its own scale: the game divides them by the scale of the
object that holds it and multiplies them by the scale of its own model. The division is
left out for a scale of 0.

`odl::render::ModelRenderer::held` gives the copy of a model as a placed body holds it at
a bone, from the body's placement, its posture and `odl::model::size_against_body`.

## The light

The game lights a model by the lights of the place it stands in, chosen anew for each
object before it is drawn (`0048d480`). It draws models with vertex and pixel shaders of
Direct3D 8 that it loads, compiled, from its `shaders` folder. The seven it uses for models
are the same files in both releases. A card without such shaders gets Direct3D's own
lighting (`004832a0`), which is not described here.

### The lights of an object

Every light is kept with its place, its range and its colour in a grid over the world: 256
cells each way, 8,192 world units to the cell (`0048a930`). The lights of a level's files
are put there when the level is loaded (`00412010`), with a range of 20 world units for
each unit of radius in the file ([level.md](../formats/level.md#lights-lgt-rgb-int)). The
routine that makes a prop gives props of some kinds [a light of their
own](#the-lights-that-props-carry).

For an object the game looks through the cells around it, one cell each way and one more
for every 8,192 units of the object's radius (`0048a9c0`). It takes a light when

- the distance from the light to the object's centre, less the object's radius, is below
  the light's range, and
- nothing solid of the level stands between the light and that centre (`0044e3a0`). Only
  the lights of a level's files are asked this, not the lights that props carry.

Centre and radius are those of a ball the game keeps for every object, the one it also
tests against the view (`0048d990`). The game measures the ball on the object's model each
time it places the object (`0052e880`, `004691e0`): it works out where every vertex of the
model is in the world, in the pose the model has at that moment, takes the box around them
along the axes of the world, and makes the middle of the box the centre and half the box's
diagonal the radius. A mesh whose name starts with `NOCOLL_`, or whose model's name does,
is left out of the box; no prop that a level places has such a mesh.

Until its model is measured, an object has a ball made from the radius and height of its
kind (`00483350`; [data-tables.md](../formats/data-tables.md#d6propdat)), and an object
without a model keeps that. One kind of prop, a large bush that no level places, has its
radius set to twice the larger of the two afterwards (`0050e7e0`).

Whether a light sees the centre is asked of every model of the level's `.bsp` whose box,
widened by 8 level units, meets the box of the two points (`0044df10`). The stretch between
the points is followed down the model's tree and cut in two at each plane it crosses; a
point within 0.001 of a plane is on neither side, and a stretch with no point behind a plane
goes to its front. The light is hidden when a piece ends in a solid leaf (`0044e0e0`,
`0044e190`). A [door](level-drawing.md#doors) is asked where it stands at that moment: the
two points are taken back to where they are in the file, by the place of a door that has
slid and by the turn of one that has turned (`0044df80`).

The lights taken are ranked by what each has left at the centre: its colour times
`(range - distance) / range`, nothing beyond the range, a range below one world unit
counting as one (`00412500`). The two with the most left are kept, the stronger as the main
light. A light can be registered as a special one; such a light is kept besides the two
whatever it has left, and is then the main light. None of a level's files is special:
[the light the party carries](level-drawing.md#the-light-the-party-carries) is. That makes
three lights at most.

Outdoors the game puts [the sun](#the-sun) before these, as one more light.

### The lights that props carry

The routine that makes a prop has a case for each of 64 kinds in which it hands a light to
the routine that keeps one (`0048ab20`, from 17 places in `0050e7e0`): a place, a colour and
a range of 2,560 to 32,768 world units. [prop-lights.md](../formats/prop-lights.md) has what
the cases do. The torches, braziers, lanterns, candles and fire stones carry such a light,
and so do windows, tapestries, thrones and the islands of the shadow realm.

- The place is where the prop stands or where a bone of its model is, moved by a fixed
  step, by the height of the prop's kind, and ahead of the prop or to its side by the way
  the prop is turned. The game takes the bone's place in the pose the model has as the prop
  is made.
- About half of the lights are made only for a kind whose record names an emitter, in the
  case that also makes the flame.
- A light of a level's file is put into the grid with the level it is in, and the game asks
  that level whether the light sees an object. A prop's light is put there without a level
  and is never asked: it lights through walls.
- None is a special light, so none gives a highlight.
- Such a light does nothing to the walls. 36 of the kinds paint theirs into the level's
  lightmaps besides ([level-drawing.md](level-drawing.md#the-light-that-props-paint)).

The 56 object files of the Collector's Edition place 623 props that carry a light, 756
lights in all. The 40 levels with walls have 567 of them beside the 6,265 lights of their
own files.

### The sums

There is a vertex shader for no light, one, two and three, and a pixel shader for no
light, one, and more (`00482d40`). With `N` the way a face looks, `L` the way to a light,
`f` what the light has left there, `max(range - distance, 0) / range`, and `V` the way to
the eye:

```
main    = min(colour of the main light x a x f, 1) x max(N.L, 0)
others  = sum over the other lights of colour x a x f x max(N.L, 0)
ambient = 0.33 x c x what the strongest light has left at the object's centre
lit     = min(main + min(others + ambient, 1), 1)
pixel   = lit x texture + glint x highlight
```

`a` and `c` are the first and third of the object's three light factors, and the second,
`b`, is in the highlight: `b` times what the main light has left at the object's centre
when the main light is a special one, nothing otherwise (`00482b50`, `00482cd0`).

The strongest light is the main light unless that is a special one. A special main light
leaves the ambient part to the stronger of the two others and adds 0.7 of what its own
would be; on the player's own character it adds all of it, and it is the light's colour
that is multiplied by 0.7 instead.

The glint is `g = max(N.H, 0)` with `H = (L + V) / 2` for the main light, made sharper
twice by `g = max(g x (2g - 1), 0)` and then squared.

The factors are 1.33, 0.5 and 0.5 in the Collector's Edition and 1.33, 0.5 and 0.65 in the
Steam release, which so has everything take more of the ambient light. In a level, a prop of
one of 46 kinds that the code lists (`0048d480`) takes the three numbers of its model
instead, and a prop of one of 11 more has its `b` set to 0
([prop-lights.md](../formats/prop-lights.md#the-light-factors-of-a-kind)). Bushes are of
the 46: with 0.6 for `a` and 1.9 for `c` a bush is lit more evenly than a thing beside it.

A model that no light reaches is black, whatever its texture. A texture with the unlit
trait is drawn without the shaders ([below](#the-first-pass)). The alpha of a pixel is the
texture's times a number that was not followed. A blended group is drawn later with the
lights and factors its object had (`00466ae0`, `00466600`).

The game's shaders work out the main light for each pixel and the others for each vertex,
and they carry `N`, `L` and `H` from the vertices to the pixels without making them unit
length again. They also give each vertex its share of
[fog](level-drawing.md#fog), by its distance from the eye.

### The sun

In a segment with terrain the routine that chooses an object's lights (`0048d480`, Steam
`004a4800`) makes one more light for the object alone and puts it before the others
(`00412820`), of which two at most stay. It is the main light. With `c` and `r` the centre
and the radius of the object's ball, in world units:

- The light stands at `(c.x − 4r, c.y + 4,096, c.z − 4r)` and reaches `32r`, one unit at
  the least. It is so lower the larger the thing: on a tree of the overworld it falls
  almost level, on a mushroom from above, and always from the same side.
- Its colour is the [colour of the day](terrain-drawing.md#the-light-of-the-day) times
  `s / 255`, with `s` the [shade of the ground](terrain-drawing.md#the-light-on-a-prop)
  under the centre.
- It is not a special light, so it gives no highlight.
- The ambient part of [the sums](#the-sums) takes the light's colour as what the light has
  left at the centre, and a lift is added to each of its three parts. With `B` the blue of
  the day's colour, between 0 and 1:

```
ambient = 0.33 x c x colour + lift
lift    = 0.5 x B x B x (0.25 s + 32) / 255, between 0 and 1
```

The Steam release mixes a blue of the sky, (81, 91.8, 255.75), into the colour by the
hour. With `w` going evenly from 0 at midnight to 0.5 at noon and back:

```
colour = (w x day + (1 − w) x 0.5 x (day + sky)) x s / 255
lift   = B x (0.8 + 0.2 x (1 − w)) x (0.25 s + 32) / 255, between 0 and 1
```

Outdoors the object's three factors are the usual ones whatever its model, but for nine
kinds of prop, pieces of Fargrove's wall and its gates, which take those of their models.
A list of kinds, the trees among them, has `b` set to 0, which changes nothing under a sun
that gives no highlight. For one of the nine, a gate, the light is then dimmed by how far
the player is from the gate, while the player stands at a lower z than it.

### What the code here does

`odl::terrain::sun_of` works out what of the sun is the same for every thing, for either
release, and `odl::terrain::sunlight` the light that one thing has of it.
`odl::level::ball_of` measures the ball of a placed model, `odl::level::lighting_of`
chooses the lights of a thing in a level by the rules above, with `odl::level::sees` for
the walls between, and `odl::level::point_lights` makes the lights of a level's files.
`odl::level::carried_lights` makes the lights of a placed prop from the imported table
([prop-lights.md](../formats/prop-lights.md#getting-the-table)), with
`odl::level::bone_in_the_world` for the place of a bone. `PropLightTable::factors_of` of
that table gives the factors of a prop, by its kind and its model, as the game has them
where there is no terrain, and `outdoor_factors_of` as it has them where there is.
`odl::render::ModelRenderer` takes a list of lights, an ambient colour and a highlight for
each placed model and sums them as above, the first light of the list being the main one,
and puts a fog over them by their distance from the eye. A view can have a sun, and a
model that is placed in it brings only its ball and its shade: the vertex shader makes
the model's light from the two, and the pixel shader sums it as a main light without a
highlight. The factors of that sun are the usual ones. A prop of the overworld whose kind
takes the factors of its model is given a lighting of its own instead, with its sun as
the one light ([terrain-drawing.md](terrain-drawing.md#what-the-code-here-does)).

- All of it is worked out for each pixel, with `N`, `L` and `V` made unit length there. A
  face of few triangles is lit more evenly than in the game. [Leaves](#leaves) are lit at
  their corners.
- A model takes as many lights as it is given; the two that the game keeps are a rule of
  `lighting_of`, not of the renderer.
- The grid is not kept. A light whose range is wider than a cell reaches an object here
  that the game's search around the object would miss: 897 of the 6,265 lights of the
  Collector's Edition have such a range.
- Lights of one strength are ranked in the order of the level's file; the game ranks them
  in the order its grid gives them.
- A prop's ball is measured once, on its model as the model's own animation starts, and
  so is the bone that a light is at.
- A light at a bone that the model does not have is left out. The game's files have no
  such prop.
- `lighting_of` keeps one special light, the one with the most left, where it is given
  several.
- The fog is worked out for each pixel, and for a leaf at its corners.

## The first pass

`00471930` sets the states for a model and `00471bd0` puts them back:

- Faces that turn counter-clockwise on the screen are culled; for a mirrored object the
  clockwise ones.
- The colour is the texture times the light, by [the shaders' sums](#the-sums). For a card
  without shaders the material is white, with a white highlight of power 2.5 (`00473540`).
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

### What the code here does

`odl::render::ModelRenderer` draws the same groups with the same states, but not object by
object as they come:

- A copy that stands as its model was posed is left out when the sphere around all the
  model's vertices lies beyond one side of the frustum (`odl::render::Frustum`). A copy in
  a posture of its own is always drawn: where its vertices are is not measured.
- A copy whose placement mirrors its model is drawn with pipelines of its own, which cull
  the clockwise faces. Such copies are sorted and instanced apart from the others.
- The copies left are sorted into 32 slices of the view's depth, each as many times as
  deep as the one before it (`odl::render::DepthSlices`), and drawn from the nearest slice
  to the farthest, so that the depth test spares the card most of what is hidden.
- Within a slice, the rigid meshes of a model are drawn by instancing. One draw makes every
  copy that is in the light of the view, each from a record with its placement and the
  place of its posture's skin matrices. Copies in postures of their own are made eight to
  a draw, so that the skin matrices a draw reads lie close together.
- A copy in a lighting of its own, as each prop of a lit level is, has draws of its own:
  the number of the lighting is the same for all that a draw makes. A number that changed
  from copy to copy made an integrated AMD card read the lighting from memory for every
  pixel, and 10,000 barrels took it 2.5 ms where they now take 1.5 ms.
- Copies in the sun are drawn together all the same, as their light is not read from
  memory: a copy's ball and shade are in its instance, and its light comes to the pixels
  from the vertex shader, the same for a whole copy. These draws have pipelines of their
  own, made from the same shaders with a constant set, so that a draw without a sun does
  none of that work. The whole overworld, 36,760 props in sight, takes an RTX 4090 2.6 ms
  that way, and 9.7 ms with a lighting and draws for each prop.
- A skinned mesh is drawn copy by copy, with its placement and the place of its skin
  matrices in the constants of the draw. Read for each instance instead, they cost that
  card a fifth more time for a crowd, and a draw that made many copies read skin matrices
  from all over the frame's postures, which doubled the time of an RTX 4090.

The vertex shader of a rigid mesh applies the bone's matrix and then the placement, where
the game applies their product. Only the rounding differs: in pictures of all 82 levels,
123 pixels of 18.9 million have another shade, 93 of them by one step of 255.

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

## Leaves

A model that the [model table](../formats/model-table.md#leaves) gives leaves has a square
with the picture of a [sprite kind](../formats/sprite-kinds.md) at each of its leaf bones.
The game draws them after the meshes of the object (`0052b670`, Steam `005504b0`), each
square by itself (`0052b280`, Steam `005500e0`):

- Its middle is where the bone is in the object's pose. It is left out when a ball of half
  its side about that is out of sight.
- It faces the eye. With `d` the way from the eye to its middle, its right is `up × d` and
  its top `d × right`, `up` being the world's. Seen from nearly above or below, where the
  square of the level part of `d` is under 0.1, which is within 18.4° of the upright, its
  top is `d × x` instead, `x` being the world's first axis, and its right `top × d`. The
  picture turns round on itself where the one rule takes over from the other.
- The wind rolls it about `d` and slides it along its own sides, by the two numbers of
  [the wind](../formats/model-table.md#leaves).
- The first row of its picture is at its top.
- It is drawn with the shaders and the lights of its object, as a face whose normal points
  from its middle at the eye. So all of a leaf takes the object's main light by how the way
  to the eye faces that light, and a tree seen against its light is dark.
- Only the pixels whose alpha is 40 of 255 or more are drawn, they write their depth, and
  both sides of the square show. While its object fades, the leaf is mixed by the alpha as
  well.
- Its picture has one level: the loader of the sprites fills the first level of a texture
  and no other (`0050e4f0`, `00414630`).

### What the code here does

`Drawable::add_leaves_of` gives a drawable the leaves of its table entry: for each, its
model and bone, its picture, its side at the size of the file, and how far it is ahead of
the wind. `ModelRenderer` draws them as part of the model. A leaf is four corners in a
buffer of their own, each with the place its bone is stored at, the side, and the number
of the bone's skin matrix; a vertex shader (`model_leaf.vert`) stands the square up
towards the eye, rolls and slides it, and works out the light and the fog at the corner
with [the sums](#the-sums) of the meshes, for a face that looks at the eye. A pixel is the
picture times what the corners have of the light between them, plus their highlight, in
their fog (`model_leaf.frag`). The leaves of all the copies of a model that are drawn
together are then one call for each picture, in the lighting of the copy or in
[the sun](#the-sun), and they follow a posture as the meshes do. A copy is left out by a
ball around its meshes and its leaves, not each leaf by its own.

The light of a mesh is worked out for each pixel and that of a leaf at its corners, which
is what the game's shaders do for the fog and for all but the main light of anything, and
on a flat square as small as a leaf comes to all but the same for the main light too. It
is also what leaves need: they lie many deep over one another, so a pixel of a tree is
worked out many times over. A potted tree that fills a quarter of a picture of 1920 by
1080 takes the integrated AMD card 0.5 ms a frame so, and took it 2.3 ms with the light
worked out for each pixel. The leaves of the whole overworld, 36,780 props in sight, add
0.3 ms to the 2.6 ms of an RTX 4090 and 4 ms to the 17 ms of the integrated card.

Two things are not the game's way:

- **The wind is a function of the time** (`model::wind_at`), where the game sums it frame
  by frame with a random step. The gust goes on by the mean of the game's steps, 26.6 units
  a second, and the phase is the exact sum of its pace up to the moment. A moment then has
  one picture whatever the frames before it, and the leaves sway as fast and as far as the
  game's on average. They do not gust at random.
- **The picture has smaller levels** (`formats::cutout_levels`). With the game's one level,
  a far leaf is drawn from single pixels of a picture 256 wide and glitters as the eye
  moves. The plain means that other textures have as levels would not do: a pixel is drawn
  from a low alpha up, so a mean draws more of the leaf the smaller the level, and a far
  tree would be fuller than a near one. So the alpha of each level is scaled until as large
  a share of the level is drawn as of the picture itself, and its colour is the mean of
  what shows alone. Of the 16 pictures of leaves, every level down to 16 pixels wide is
  drawn within a hundredth of the picture's share. A far tree is then as full as the game
  has it on average, without the glitter.

The fading of an object is not drawn, so neither is that of its leaves.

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

- Outdoors: the lights that follow the sun, and the dimming of one gate's light by where
  the player stands.
- One more thing the game draws for each group of an object that has a light (`0046a490`).
  It was not read; it may be the object's shadow.
- A model shown by itself is lit by one far light of the viewer's own.
- More than one animation at a time: weights, easing in and out, and the speed the game
  gives an animation.
- What moves an object along with its animation: `LoopTranslation` and the first bit of
  `AccumulationFlags`.
- Several animations at once. The game plays one over another on a creature and eases
  them in and out ([creature-animation.md](creature-animation.md)).
- Fading and shadows.
- Leaving out a copy in a posture of its own that is out of sight: an animation has no
  bounds yet.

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
