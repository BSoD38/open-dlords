odl_module(data
    USES formats
    SOURCES
        action_table.cpp
        attachment_table.cpp
        body_table.cpp
        body_texture_table.cpp
        character_id.cpp
        character_rules.cpp
        effect_table.cpp
        encounter_table.cpp
        font_table.cpp
        icon_table.cpp
        item_model_table.cpp
        item_table.cpp
        model_table.cpp
        prop_light_table.cpp
        save.cpp
        scene_rules.cpp
        segment_table.cpp
        settings.cpp
        sky_model_table.cpp
        source_id.cpp
        spell_table.cpp
        sprite_kind_table.cpp
        texture_rules.cpp
)
target_link_libraries(odl_data PRIVATE nlohmann_json::nlohmann_json)
