odl_module(ui
    USES formats
    SOURCES
        amount_slider.cpp art.cpp atlas.cpp character_page.cpp compass.cpp conversation.cpp
        conversation_page.cpp custom/breath_meter.cpp fallback_font.cpp game_menu.cpp gear_page.cpp
        help_page.cpp heraldry_page.cpp item_frame.cpp item_icons.cpp keys_page.cpp load_screen.cpp
        lock_screen.cpp main_menu.cpp marked_text.cpp message_bar.cpp message_box.cpp mixture_panel.cpp
        moon_bridge_page.cpp mouse_page.cpp name_box.cpp
        new_character_pages.cpp options_page.cpp options_screen.cpp pack_icon.cpp pack_page.cpp player_frame.cpp
        pointer_file.cpp quantity_box.cpp quick_keys.cpp
        remark_box.cpp save_slots.cpp status_bar.cpp steam_action_bar.cpp steam_bag.cpp steam_cast_bar.cpp
        steam_classes.cpp
        steam_combat_text.cpp steam_conversation.cpp steam_equipment.cpp steam_game_menu.cpp
        steam_heraldry_window.cpp steam_keys_page.cpp steam_lock_screen.cpp steam_loot_window.cpp
        steam_message_box.cpp steam_main_menu.cpp steam_name_box.cpp steam_new_character.cpp steam_notices.cpp
        steam_moon_bridge_page.cpp
        steam_options_frame.cpp steam_options_page.cpp steam_quest_log.cpp steam_spellbook.cpp
        steam_target_frame.cpp steam_text_panel.cpp text.cpp text_page.cpp typed_name.cpp
)

# As a system header, so that its code is not held to this project's warnings.
target_include_directories(odl_ui SYSTEM PRIVATE ${stb_truetype_SOURCE_DIR})

set(font_dir ${CMAKE_CURRENT_BINARY_DIR}/fonts)
file(MAKE_DIRECTORY ${font_dir})
foreach(font alegreya_bold/Alegreya-Bold.ttf alegreya_sc/AlegreyaSC-Regular.ttf)
    get_filename_component(name ${font} DIRECTORY)
    get_filename_component(file ${font} NAME)
    add_custom_command(
        OUTPUT ${font_dir}/${name}.inc
        COMMAND ${CMAKE_COMMAND} -DIN=${${name}_SOURCE_DIR}/${file} -DOUT=${font_dir}/${name}.inc
                -P ${PROJECT_SOURCE_DIR}/cmake/embed.cmake
        DEPENDS ${${name}_SOURCE_DIR}/${file} ${PROJECT_SOURCE_DIR}/cmake/embed.cmake
        VERBATIM
    )
    target_sources(odl_ui PRIVATE ${font_dir}/${name}.inc)
endforeach()
target_include_directories(odl_ui PRIVATE ${font_dir})
