add_library(odl_level
    src/doors.cpp
    src/fog.cpp
    src/level_mesh.cpp
    src/lighting.cpp
    src/moving_light.cpp
    src/props.cpp
    src/wall_light.cpp
    src/water.cpp
)
add_library(odl::level ALIAS odl_level)

target_include_directories(odl_level PUBLIC include)
target_link_libraries(odl_level PUBLIC odl::data odl::formats odl::model PRIVATE odl_warnings)
