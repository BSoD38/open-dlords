add_library(odl_render
    src/device.cpp
    src/gpu_memory.cpp
    src/level_renderer.cpp
    src/mip_levels.cpp
    src/model_renderer.cpp
    src/targets.cpp
    src/texture_upload.cpp
)
add_library(odl::render ALIAS odl_render)

set(shader_dir ${CMAKE_CURRENT_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${shader_dir})
foreach(shader model.vert model.frag level.vert level.frag water.vert water.frag)
    add_custom_command(
        OUTPUT ${shader_dir}/${shader}.inc
        COMMAND Vulkan::glslc -mfmt=num -o ${shader_dir}/${shader}.inc ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}
        DEPENDS shaders/${shader} shaders/level_frame.glsl
        VERBATIM
    )
    target_sources(odl_render PRIVATE ${shader_dir}/${shader}.inc)
endforeach()

target_include_directories(odl_render PUBLIC include PRIVATE ${shader_dir})
target_link_libraries(odl_render PUBLIC odl::model odl::level odl::formats Vulkan::Vulkan glm::glm PRIVATE odl_warnings)
