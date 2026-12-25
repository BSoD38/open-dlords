include(FetchContent)
FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.12
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(doctest)

add_executable(odl_tests
    main.cpp
    camera_test.cpp
    data_tables_test.cpp
    imported_data_test.cpp
    importer_test.cpp
    item_decoding_test.cpp
    formats_test.cpp
    gr2_test.cpp
    gr2_texture_test.cpp
    level_doors_test.cpp
    level_floor_test.cpp
    level_gear_test.cpp
    level_inhabitants_test.cpp
    level_mesh_test.cpp
    level_lighting_test.cpp
    level_moving_light_test.cpp
    level_wall_light_test.cpp
    level_water_test.cpp
    level_props_test.cpp
    level_test.cpp
    model_test.cpp
    npc_script_test.cpp
    picture_test.cpp
    scene_test.cpp
    segment_test.cpp
    sky_test.cpp
    terrain_ground_test.cpp
    terrain_loader_test.cpp
    terrain_scenery_test.cpp
    terrain_test.cpp
    game_data_test.cpp
)
target_link_libraries(odl_tests
    PRIVATE odl::model odl::level odl::terrain odl::sky odl::camera odl::importer odl::data odl::formats
            doctest::doctest odl_warnings
)

add_test(NAME odl_tests COMMAND odl_tests)

get_property(modules GLOBAL PROPERTY ODL_MODULES)
set(layers "")
foreach(module IN LISTS modules)
    get_property(within_reach GLOBAL PROPERTY ODL_REACH_OF_${module})
    list(JOIN within_reach "," within_reach)
    list(APPEND layers "${module}=${within_reach}")
endforeach()
list(JOIN layers " " layers)
add_test(NAME odl_layers
    COMMAND ${CMAKE_COMMAND} -DENGINE=${PROJECT_SOURCE_DIR}/engine -DLAYERS=${layers}
            -P ${PROJECT_SOURCE_DIR}/cmake/check_layers.cmake
)

if(TARGET odl_render)
    # Draws made-up models with the graphics device of the machine and looks at the pixels.
    add_executable(odl_render_tests
        main.cpp
        render_test.cpp
    )
    target_link_libraries(odl_render_tests PRIVATE odl::render doctest::doctest odl_warnings)
    add_test(NAME odl_render_tests COMMAND odl_render_tests)
endif()
