add_library(odl_formats
    src/al_texture.cpp
    src/code_file.cpp
    src/data_tables.cpp
    src/io.cpp
    src/npc_pak.cpp
    src/npc_script.cpp
    src/string_table.cpp
    src/text_pak.cpp
)
add_library(odl::formats ALIAS odl_formats)

target_include_directories(odl_formats PUBLIC include)
target_link_libraries(odl_formats PRIVATE odl_warnings)
