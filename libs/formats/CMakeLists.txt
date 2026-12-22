add_library(odl_formats
    src/al_texture.cpp
    src/code_file.cpp
    src/data_tables.cpp
    src/event_scripts.cpp
    src/gr2.cpp
    src/gr2_bink.cpp
    src/gr2_oodle0.cpp
    src/gr2_oodle1.cpp
    src/gr2_packing.cpp
    src/gr2_scene.cpp
    src/gr2_texture.cpp
    src/io.cpp
    src/level_bsp.cpp
    src/level_lighting.cpp
    src/level_navigation.cpp
    src/level_objects.cpp
    src/level_textures.cpp
    src/npc_pak.cpp
    src/npc_script.cpp
    src/picture.cpp
    src/scene_tables.cpp
    src/string_table.cpp
    src/terrain.cpp
    src/terrain_files.cpp
    src/text_pak.cpp
)
add_library(odl::formats ALIAS odl_formats)

target_include_directories(odl_formats PUBLIC include)
target_link_libraries(odl_formats PRIVATE odl_warnings)
