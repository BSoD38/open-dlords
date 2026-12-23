add_library(odl_importer
    src/body_extraction.cpp
    src/code_search.cpp
    src/fog_colours.cpp
    src/import.cpp
    src/item_decoding.cpp
    src/item_extraction.cpp
    src/level_settings.cpp
    src/model_extraction.cpp
    src/pe_image.cpp
    src/prop_light_extraction.cpp
    src/segment_extraction.cpp
    src/sprite_extraction.cpp
    src/texture_extraction.cpp
    src/x86_decode.cpp
    src/x86_machine.cpp
)
add_library(odl::importer ALIAS odl_importer)

target_include_directories(odl_importer PUBLIC include)
target_link_libraries(odl_importer PUBLIC odl::data odl::formats PRIVATE odl_warnings)
