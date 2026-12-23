add_library(odl_level
    src/level_mesh.cpp
)
add_library(odl::level ALIAS odl_level)

target_include_directories(odl_level PUBLIC include)
target_link_libraries(odl_level PUBLIC odl::formats PRIVATE odl_warnings)
