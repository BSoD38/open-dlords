# The parts of the code

The main classes and functions of the engine, and what each is for. The folders are described in [the
README](../README.md#layout).

| Part | Does |
|---|---|
| `odl::formats::Image`, `read_image`, `encode_png` | Reads BMP and TGA image files, and writes PNG files |
| `odl::model::Drawable` | What the game draws of a Granny file: meshes, the bones they are bound to, batches of triangles, each texture with its image and traits, and the leaves that the model table gives the model. For a time of an animation it gives the pose and the skinning matrices of the bones. For a pose it gives the skinned vertices of a mesh and the positions of the leaves |
| `odl::model::Animation`, `sample` | An animation tied to a model's bones in the way Granny ties it. `sample` gives the value of a curve at a time |
| `odl::model::AnimationSet`, `Playback`, `pose_at` | The animations that a model has, under the game's numbers. It also holds the animations that the model plays at once, with their weights and their easing, and gives the pose they blend to at a time |
| `odl::simulation::act`, `update` | Make a creature do one of the game's actions, or a prop one of its own actions |
| `odl::simulation::ActingCreature`, `NpcScript` | What a creature does while nobody is near. `NpcScript` is the script of an NPC, as far as the script affects that |
| `odl::simulation::Paths`, `Walk` | The waypoints of a level as creatures use them, or the open ground of the overworld. `Walk` is a creature that turns and walks there |
| `odl::simulation::Obstacles`, `solid_prop`, `body_of` | What the creatures collide with: each other, and the props of a level or of the overworld |
| `odl::level::solid_triangles`, `surface_at` | The triangles of a prop that creatures collide with. `surface_at` gives the highest surface among them at a point |
| `odl::model` draw rules | The order of the alpha-blended pass and of the triangles in a batch, and the UV scrolling |
| `odl::model::wind_at`, `leaf_sway_at` | The wind in the leaves at a time: how far the leaves roll, and the phase of their sway |
| `odl::formats::alpha_tested_mip_levels` | The mip levels of an alpha-tested texture. In each level, as large a share passes the alpha test as in the base level |
| `odl::render::Device`, `OffscreenTarget`, `WindowTarget` | Vulkan: a device, an offscreen render target, and a window's swapchain. The Vulkan Memory Allocator sub-allocates GPU memory from large blocks. Uploads are recorded and submitted with the next frame, without a wait. A released buffer or image lives until the GPU has finished with it. Depth is reversed: 1 at the near plane and 0 at the far plane, so that a float depth buffer stays precise far away. The projection of `ModelRenderer::perspective` uses reversed depth |
| `odl::platform::Overlay` | Dear ImGui drawn over what a window shows. It holds the ImGui context, feeds it SDL's events and draws it in the render pass of a frame. It is used for debug windows, and for [what the game shows the player](playing.md#the-windows) until the game has an interface |
| `odl::platform::play_film`, `FilmFile` | Plays a film of the game in the window until it ends or the player presses Escape. `FilmFile` reads the pictures and the sound of a Bink file |
| `odl::render::ModelRenderer` | Draws one `Drawable` or many, with any number of instances of each, each with its world transform. It uses the game's passes and states. Each instance is lit by its own lights or by the view's sun, summed as the game's shaders sum them. It skins on the GPU, and each instance has its own pose. It culls the instances outside a `Frustum`, draws the others front to back by their `DepthSlices`, and instances the rigid meshes and the leaves of a model |
| `odl::assets::Install`, `Tables` | The files of an installed game, found without regard to case. `Tables` holds its tables: those that the importer writes and those from the game's own files |
| `odl::assets::ModelLibrary`, `LevelLibrary`, `EffectTextures` | The models of a game with their textures and animations, its levels (as a segment has them, or by name), and the textures of its effects. `ModelLibrary::load_resident` keeps in memory what the game needs at once or often: the body types of player characters with their hair, the models and textures of effects, and the props and body types that `frequent_models` counts in five or more levels or blocks of the overworld, each with its animations. The game calls it at start-up. The viewer does not call it |
| `odl::assets::scene_logic`, `npc_script`, `scenery_source` | What happens in a segment and what an NPC does, as the game's files say, and everything that the overworld's scenery is made from |
| `odl::model::world_transform` | The world transform that the game gives an object of a model, computed from the object's position, angles and scale |
| `odl::level::placed_props`, `in_open_space` | The props of a level's object file, each with its model and its world transform. A prop is set down on the floor where the game sets it down |
| `odl::level::placed_creatures`, `placed_items`, `resting_position` | The monsters and items of a level's object file, each with what it is drawn as and where the game puts it. `resting_position` gives where an object that the game sets down comes to rest |
| `odl::level::bounding_sphere_of` | The bounding sphere that the game computes for a placed model. The game chooses the model's lights by this sphere |
| `odl::level::point_lights`, `has_line_of_sight`, `lighting_of` | The lights of a level's files, whether a wall occludes one point from another, and the lights that the game chooses for an object in the level |
| `odl::level::trace`, `NearbyTrace` | Where a solid of a level or a door stops a line. `NearbyTrace` does the same for many lines close to one another, such as the lines of an emitter's particles |
| `odl::level::carried_lights`, `carried_emitter`, `bone_world_position` | The lights and the particle emitter that the game gives a placed prop, and the world-space position of a bone of the prop's model |
| `odl::level::wall_lights`, `paint` | The lights that a placed prop paints on the walls. `paint` paints them on a level's lightmap |
| `odl::level::LevelMesh` | The walls of a level as triangles with texture and lightmap coordinates, in batches by door and texture. Also the level's water, and its lightmap as one atlas |
| `odl::formats::read_bmp_with_alpha`, `read_indexed_bmp` | The images of the water as the game takes them: one with the alpha from its fourth bytes, and one as a raw height map |
| `odl::level::WaveBumpMap`, `WaterMotion` | The bump map of the water's waves, made from a height map. `WaterMotion` gives its scroll offset and rotation at a time |
| `odl::level::doors_of`, `Door`, `placements` | The doors of a level, how far each door opens, and the transform of its model at a position between shut and open |
| `odl::render::LevelRenderer` | Draws a `LevelMesh` with its textures multiplied by its lightmap, then each of the level's models with its transform, and then the level's water with the game's arithmetic |
| `odl::terrain::build_ground`, `GroundMesh` | A block of the overworld. It has the vertices of the block's grid with their height, shade and noise. The vertex at the centre of a tile says what covers the tile. Each tile with water has a quad |
| `odl::terrain::BlockLoader`, `ground_mip_levels` | Reads and builds the wanted blocks on a worker thread, with the mip levels of the textures they bring, and hands the blocks over when they are ready |
| `odl::terrain::day_colours`, `under_red_sky`, `fog_of` | The light of the day on the overworld by the numbers of the game's version, where the red sky lies, and the overworld's fog |
| `odl::terrain::scenery_of`, `placed_scenery_of`, `height_at`, `shade_under` | The props of a block's scenery and the props placed on the block by hand. Each prop gets its world transform (on the ground or at a height of its own), its bounding sphere and the shade under it |
| `odl::level::rolled_gear`, `attachments_of`, `texture_swaps_of`, `mirrored` | The items that a monster's record gives it, which of them the monster shows and at which bones, the texture swaps that the items make on its body, and whether the game draws the monster mirrored |
| `odl::model::Drawable::swap_textures` | Replaces each texture of a model that a swap names with the substitute texture |
| `odl::terrain::placed_monsters_of`, `placed_items_of` | The same for the monsters and items placed on a block, and what the monsters wear and hold |
| `odl::terrain::placed_creatures_of`, `smooth_shade_under` | Every creature of the overworld with the block it is placed on. `smooth_shade_under` gives the shade under a creature that moves |
| `odl::terrain::sun_of`, `sunlight` | The light of the day outdoors. `sun_of` gives the part that is the same for every object. `sunlight` gives the light that one object gets from it, by the object's bounding sphere and shade |
| `odl::terrain::cover_of`, `cover_draw_distance`, `cover_sway_at` | The ground cover of a block: its sprites as the game makes them, their draw distance, and the wind in them at a time |
| `odl::render::SceneryRenderer` | Draws the props of the blocks it is given (scenery props and placed props), their monsters and their items. It draws camera-relative, in the sun of the day, through `ModelRenderer`. It draws their ground cover through `CoverRenderer` |
| `odl::render::CoverRenderer` | Draws the ground cover of the blocks it is given. The GPU expands each sprite into its quad and sways, lights, fogs and fades it |
| `odl::render::TerrainRenderer` | Draws blocks of the overworld camera-relative: the ground with its textures from one texture array, its roads and its colour, and the water. It culls the blocks that `outside_frustum` finds outside the view frustum |
| `odl::sky::stars`, `star_colour`, `moon_direction`, `Clouds` | The sky as the game makes it: the directions of its stars and the colour of each star, the direction of the moon at an hour, and the clouds as they drift and fade |
| `odl::sky::under_red_sky`, `over_level` | Where each version of the game leaves out the moon and the stars, and which levels have a sky |
| `odl::render::SkyRenderer` | Draws the stars as pixels, then the moon and the clouds. It draws them camera-relative and without depth, before the rest of a frame |
| `odl::effects::light_of`, `ActiveEffects` | `light_of` gives the light of an effect that is lit. `ActiveEffects` holds the effects that are alive: how each one flies and ends, and what it leaves behind |
| `odl::effects::Emitters`, `EffectSystem` | The particle emitters and their particles as the game runs them. `EffectSystem` holds the effects with what they show: the models of a frame, and the billboards in the order to draw them |
| `odl::render::BillboardRenderer` | Draws billboards on the view plane, each with a frame of a texture array. They are alpha-blended, added or multiplied, and depth-tested without writing depth |
| `odl::scene::LevelScene` | A level with everything in it. It advances the level, places and poses what moves, lights the level by the level's own lights, the player and the effects, and draws it with its water, fog and sky |
| `odl::scene::OverworldScene` | The same for the overworld. It loads and drops the blocks around the camera as the camera moves |
| `odl::scene::Fitting` | The outfit that the player changes into during play. Another thread loads the models of the outfit. The player keeps the old look and weapon stance until the models are loaded |
| `odl::scene::ItemModels` | The item models that a scene has added to its renderer. The models of items in a level or a saved game are read while it loads. When an item is dropped during play, another thread reads its model, and the item is drawn a few frames later, once the model is there |
| `odl::scene::Effects`, `Sky` | What a scene shows of its effects and the lights that the effects give. `Sky` is what the scene shows of the sky at a place and an hour |
| `odl::camera::vertical_field_of_view` | The vertical field of view of the game's camera, from the zoom of the game's version and the aspect ratio of the frame |
| `tools/dlview` | The window, the cameras, the command line and the choice of what to show |

`odl::model`, `odl::level` and `odl::simulation` need no GPU, and neither do their tests.

`odl_render_tests` renders made-up models and walls offscreen and checks the colours of the pixels. With an install of
the game, it also checks a level and the overworld as `odl::scene` draws them. On a machine without a Vulkan device it
checks nothing. `ODL_RENDER_TEST_DEVICE` names the device it should use.
