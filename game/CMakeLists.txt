add_library(odl_game
    audio.cpp
    controls.cpp
    films.cpp
    key_rows.cpp
    play.cpp
    play_moon_bridge.cpp
    start_screen.cpp
    surrounding_sounds.cpp
    ui.cpp
    ui_action_bar.cpp
    ui_cursor.cpp
    ui_heraldry.cpp
    ui_hits.cpp
    ui_loot.cpp
    ui_main_menu.cpp
    ui_menu.cpp
    ui_moon_bridge.cpp
    ui_mouse_help.cpp
    ui_new_character.cpp
    ui_options.cpp
    ui_pack.cpp
    ui_pages.cpp
    ui_quick_keys.cpp
    ui_quests.cpp
    ui_spellbook.cpp
    ui_talk.cpp
    ui_target.cpp
    ui_tooltip.cpp
)
set_source_files_properties(ui_main_menu.cpp PROPERTIES COMPILE_DEFINITIONS "ODL_VERSION=\"${PROJECT_VERSION}\"")
target_link_libraries(odl_game
    PUBLIC odl::scene odl::platform odl::assets odl::audio odl::camera odl::simulation odl::rules
    PRIVATE odl_warnings
)

add_executable(open-dlords main.cpp)
target_link_libraries(open-dlords PRIVATE odl_game odl_warnings)
