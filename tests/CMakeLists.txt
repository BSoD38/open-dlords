include(FetchContent)
FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.12
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(doctest)
if(doctest_SOURCE_DIR)
    include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
else()
    include(doctest)
endif()

add_executable(odl_tests
    main.cpp
    status_effects_test.cpp
    ambience_test.cpp
    assets_test.cpp
    audio_test.cpp
    camera_test.cpp
    casting_test.cpp
    data_tables_test.cpp
    effect_system_test.cpp
    effects_test.cpp
    emitters_test.cpp
    encounters_test.cpp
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
    simulation_test.cpp
    simulation_acting_creature_test.cpp
    simulation_animation_sounds_test.cpp
    simulation_blocked_doors_test.cpp
    simulation_casting_test.cpp
    simulation_npc_script_test.cpp
    simulation_collision_test.cpp
    simulation_creature_animation_test.cpp
    simulation_event_damage_test.cpp
    simulation_event_puzzles_test.cpp
    simulation_held_creatures_test.cpp
    simulation_obstacles_test.cpp
    simulation_player_character_test.cpp
    simulation_player_target_test.cpp
    simulation_prop_animation_test.cpp
    simulation_scene_events_test.cpp
    simulation_sounds_test.cpp
    simulation_spell_flights_test.cpp
    simulation_spells_test.cpp
    simulation_walking_test.cpp
    attack_sounds_test.cpp
    voices_test.cpp
    level_test.cpp
    lock_attempt_test.cpp
    moon_bridge_test.cpp
    model_playback_test.cpp
    model_test.cpp
    music_test.cpp
    prop_names_test.cpp
    npc_script_test.cpp
    rules_test.cpp
    save_files_test.cpp
    save_test.cpp
    saved_game_test.cpp
    image_test.cpp
    inventory_test.cpp
    item_description_test.cpp
    spell_book_test.cpp
    spell_description_test.cpp
    scene_test.cpp
    segment_test.cpp
    settings_test.cpp
    sky_models_test.cpp
    sky_test.cpp
    summoning_test.cpp
    speech_test.cpp
    spells_test.cpp
    terrain_ground_test.cpp
    terrain_light_test.cpp
    terrain_loader_test.cpp
    terrain_scenery_test.cpp
    terrain_test.cpp
    rulesets_test.cpp
    pack_list_test.cpp
    quest_log_test.cpp
    quick_slots_test.cpp
    ui_parts_test.cpp
    ui_pointer_test.cpp
    ui_atlas_test.cpp
    ui_character_page_test.cpp
    ui_compass_test.cpp
    ui_conversation_page_test.cpp
    ui_custom_breath_meter_test.cpp
    ui_fallback_font_test.cpp
    ui_game_menu_test.cpp
    ui_new_character_pages_test.cpp
    ui_held_item_test.cpp
    ui_help_page_test.cpp
    ui_heraldry_test.cpp
    ui_item_frame_test.cpp
    ui_keys_page_test.cpp
    ui_load_screen_test.cpp
    ui_lock_screen_test.cpp
    ui_gear_page_test.cpp
    ui_main_menu_test.cpp
    ui_marked_text_test.cpp
    ui_message_bar_test.cpp
    ui_message_box_test.cpp
    ui_moon_bridge_page_test.cpp
    ui_mouse_page_test.cpp
    ui_name_box_test.cpp
    ui_options_page_test.cpp
    ui_pack_page_test.cpp
    ui_player_frame_test.cpp
    ui_pointer_file_test.cpp
    ui_quantity_box_test.cpp
    ui_quick_keys_test.cpp
    ui_remark_box_test.cpp
    ui_sounds_test.cpp
    ui_status_bar_test.cpp
    ui_steam_action_bar_test.cpp
    ui_steam_bag_test.cpp
    ui_steam_cast_bar_test.cpp
    ui_steam_classes_test.cpp
    ui_steam_combat_text_test.cpp
    ui_steam_conversation_test.cpp
    ui_steam_equipment_test.cpp
    ui_steam_game_menu_test.cpp
    ui_steam_lock_screen_test.cpp
    ui_steam_loot_window_test.cpp
    ui_steam_main_menu_test.cpp
    ui_steam_message_box_test.cpp
    ui_steam_moon_bridge_page_test.cpp
    ui_steam_name_box_test.cpp
    ui_steam_new_character_test.cpp
    ui_steam_notices_test.cpp
    ui_steam_options_test.cpp
    ui_steam_quest_log_test.cpp
    ui_steam_spellbook_test.cpp
    ui_steam_target_frame_test.cpp
    ui_steam_text_panel_test.cpp
    ui_text_page_test.cpp
    ui_text_test.cpp
    ui_windows_test.cpp
    game_data_creature_test.cpp
    game_data_effect_test.cpp
    game_data_formats_test.cpp
    game_data_gear_test.cpp
    game_data_level_test.cpp
    game_data_library_test.cpp
    game_data_model_test.cpp
    game_data_overworld_test.cpp
    game_data_segment_test.cpp
)
target_link_libraries(odl_tests
    PRIVATE odl::assets odl::audio odl::model odl::level odl::simulation odl::terrain odl::effects odl::sky
            odl::camera odl::importer odl::rules odl::data odl::ui
            odl::formats doctest::doctest odl_warnings
)

# One test per test case, so that ctest -j runs them side by side.
doctest_discover_tests(odl_tests)

# The game-data tests of one ctest run read the same import of each install.
set(imports ${CMAKE_CURRENT_BINARY_DIR}/imported)
foreach(variable DLORDS_COLLECTORS_DIR DLORDS_STEAM_DIR)
    add_test(NAME odl_import_${variable}
        COMMAND ${CMAKE_COMMAND} -DDLTOOL=$<TARGET_FILE:dltool> -DINSTALL_VARIABLE=${variable}
                -DOUT=${imports}/${variable} -P ${PROJECT_SOURCE_DIR}/cmake/import_for_tests.cmake
    )
    set_tests_properties(odl_import_${variable} PROPERTIES
        FIXTURES_SETUP odl_imports SKIP_REGULAR_EXPRESSION "odl: skipped"
    )
endforeach()
add_test(NAME odl_remove_imports COMMAND ${CMAKE_COMMAND} -E rm -rf ${imports})
set_tests_properties(odl_remove_imports PROPERTIES FIXTURES_CLEANUP odl_imports)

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
        render_billboard_test.cpp
        render_cover_test.cpp
        render_device_test.cpp
        render_leaf_test.cpp
        render_level_test.cpp
        render_model_test.cpp
        render_scenery_test.cpp
        render_sky_test.cpp
        render_sprite_test.cpp
        render_terrain_test.cpp
        drawn_scene_test.cpp
        film_test.cpp
        game_play_test.cpp
        game_scene_test.cpp
        key_rows_test.cpp
        scene_fitting_test.cpp
        scene_hero_figure_test.cpp
        scene_item_models_test.cpp
        scene_portrait_test.cpp
        scene_shown_props_test.cpp
        start_screen_test.cpp
    )
    target_link_libraries(odl_render_tests
        PRIVATE odl_game odl::scene odl::render odl::assets odl::effects odl::level odl::simulation
                odl::terrain odl::importer odl::data
                odl::formats doctest::doctest odl_warnings
    )
    doctest_discover_tests(odl_render_tests)

    # Draws the game's own data to an image, without a window.
    set(level_shot --level Inn21 --props-on --doors 1 --launch orb --seconds 2
        --import-dir ${imports}/DLORDS_COLLECTORS_DIR)
    set(overworld_shot --overworld --launch fire --emit 86 --seconds 1 --import-dir ${imports}/DLORDS_COLLECTORS_DIR)
    foreach(shot level overworld)
        list(JOIN ${shot}_shot "\t" arguments)
        add_test(NAME odl_view_${shot}
            COMMAND ${CMAKE_COMMAND} -DDLVIEW=$<TARGET_FILE:dlview> -DINSTALL_VARIABLE=DLORDS_COLLECTORS_DIR
                    -DARGUMENTS=${arguments} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/${shot}.png
                    -P ${PROJECT_SOURCE_DIR}/cmake/view_for_tests.cmake
        )
        set_tests_properties(odl_view_${shot} PROPERTIES
            FIXTURES_REQUIRED odl_imports SKIP_REGULAR_EXPRESSION "odl: skipped"
            # A run never touches the import of the person who builds.
            ENVIRONMENT "XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}"
        )
    endforeach()
endif()

file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/test_properties.cmake
    "foreach(test IN LISTS odl_render_tests_TESTS)\n"
    # Vulkan's validation layer can hang.
    "  set_tests_properties(\"\${test}\" PROPERTIES\n"
    "    LABELS render TIMEOUT 600 SKIP_REGULAR_EXPRESSION \"odl: skipped\")\n"
    "endforeach()\n"
    "foreach(test IN LISTS odl_tests_TESTS odl_render_tests_TESTS)\n"
    "  if(test MATCHES \"^game data: \")\n"
    "    set_tests_properties(\"\${test}\" PROPERTIES\n"
    "      FIXTURES_REQUIRED odl_imports ENVIRONMENT \"ODL_TEST_IMPORTS=${imports}\"\n"
    "      SKIP_REGULAR_EXPRESSION \"odl: skipped\")\n"
    "  endif()\n"
    "endforeach()\n"
)
set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES ${CMAKE_CURRENT_BINARY_DIR}/test_properties.cmake)
