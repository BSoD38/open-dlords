add_library(odl_data
    src/body_table.cpp
    src/item_table.cpp
    src/model_table.cpp
    src/prop_light_table.cpp
    src/segment_table.cpp
    src/source_id.cpp
    src/sprite_kind_table.cpp
    src/texture_rules.cpp
)
add_library(odl::data ALIAS odl_data)

target_include_directories(odl_data PUBLIC include)
target_link_libraries(odl_data PUBLIC odl::formats PRIVATE odl_warnings)
