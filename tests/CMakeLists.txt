include(FetchContent)
FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.12
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(doctest)

add_executable(odl_tests
    main.cpp
    data_tables_test.cpp
    imported_data_test.cpp
    importer_test.cpp
    item_decoding_test.cpp
    formats_test.cpp
    gr2_test.cpp
    gr2_texture_test.cpp
    level_doors_test.cpp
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
    terrain_ground_test.cpp
    terrain_test.cpp
    game_data_test.cpp
)
target_link_libraries(odl_tests PRIVATE odl::model odl::level odl::terrain odl::importer odl::data odl::formats doctest::doctest odl_warnings)

# The test packers for Granny sections and textures share the reader's tables of weights.
target_include_directories(odl_tests PRIVATE ${PROJECT_SOURCE_DIR}/libs/formats/src)

add_test(NAME odl_tests COMMAND odl_tests)

if(TARGET odl_render)
    # Draws made-up models with the graphics device of the machine and looks at the pixels.
    add_executable(odl_render_tests
        main.cpp
        render_test.cpp
    )
    target_link_libraries(odl_render_tests PRIVATE odl::render doctest::doctest odl_warnings)
    target_include_directories(odl_render_tests PRIVATE ${PROJECT_SOURCE_DIR}/libs/render/src)
    add_test(NAME odl_render_tests COMMAND odl_render_tests)
endif()
