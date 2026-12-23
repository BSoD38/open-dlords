add_library(odl_terrain
    src/day.cpp
    src/ground.cpp
)
add_library(odl::terrain ALIAS odl_terrain)

target_include_directories(odl_terrain PUBLIC include)
target_link_libraries(odl_terrain PUBLIC odl::level odl::data odl::formats PRIVATE odl_warnings)
