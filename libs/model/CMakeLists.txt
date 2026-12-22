add_library(odl_model
    src/drawable.cpp
    src/draw_rules.cpp
    src/pose.cpp
)
add_library(odl::model ALIAS odl_model)

target_include_directories(odl_model PUBLIC include)
target_link_libraries(odl_model PUBLIC odl::data odl::formats PRIVATE odl_warnings)
