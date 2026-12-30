odl_module(render
    USES model level terrain sky effects ui formats
    SOURCES
        billboard_renderer.cpp
        cover_renderer.cpp
        device.cpp
        gpu_memory.cpp
        ground_lights.cpp
        level_renderer.cpp
        model_renderer.cpp
        pipeline.cpp
        scenery_renderer.cpp
        culling.cpp
        sky_renderer.cpp
        sprite_renderer.cpp
        targets.cpp
        terrain_renderer.cpp
        texture_upload.cpp
        vma.cpp
)

# As a system header, so that the allocator's code is not held to this project's warnings.
get_target_property(vma_include_dirs GPUOpen::VulkanMemoryAllocator INTERFACE_INCLUDE_DIRECTORIES)
target_include_directories(odl_render SYSTEM PRIVATE ${vma_include_dirs})

set(shader_dir ${CMAKE_CURRENT_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${shader_dir})
set(shader_parts
    shaders/cover_frame.glsl shaders/fog.glsl shaders/ground_light_data.glsl shaders/ground_lights.glsl
    shaders/level_frame.glsl shaders/model_frame.glsl shaders/model_lighting.glsl
    shaders/model_skin_matrices.glsl shaders/model_sun.glsl shaders/terrain_frame.glsl shaders/water_surface.glsl
)
foreach(shader
    model.vert model_skinned.vert model_leaf.vert model.frag model_leaf.frag level.vert level.frag water.vert
    water.frag terrain.vert terrain.frag terrain_water.vert terrain_water.frag cover.vert cover.frag
    sky_stars.vert sky_stars.frag sky_quad.vert sky_quad.frag sky_dome.vert sky_dome.frag billboard.vert billboard.frag
    lightning.vert lightning.frag sprite.vert sprite.frag
)
    add_custom_command(
        OUTPUT ${shader_dir}/${shader}.inc
        COMMAND Vulkan::glslc -mfmt=num -o ${shader_dir}/${shader}.inc ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}
        DEPENDS shaders/${shader} ${shader_parts}
        VERBATIM
    )
    target_sources(odl_render PRIVATE ${shader_dir}/${shader}.inc)
endforeach()

target_include_directories(odl_render PRIVATE ${shader_dir})
target_link_libraries(odl_render PUBLIC Vulkan::Vulkan glm::glm)
