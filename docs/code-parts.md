# The parts of the code

The main classes and functions of the engine, and what each is for. The folders are described in [the
README](../README.md#layout).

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
| `odl::platform::Overlay` | Dear ImGui over what a window shows: its context, fed with SDL's events and drawn in the render pass of a frame. For debug windows, and for [what the game shows the player](playing.md#the-windows) until it has an interface |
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
