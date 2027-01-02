odl_module(simulation
    USES effects level model data formats rules
    SOURCES
        acting_creature.cpp
        active_prop.cpp
        actor.cpp
        animation_sounds.cpp
        attack_sounds.cpp
        status_effects.cpp
        casting.cpp
        npc_script.cpp
        collision.cpp
        creature_animation.cpp
        effect_sounds.cpp
        encounters.cpp
        event_damage.cpp
        event_puzzles.cpp
        force_areas.cpp
        hit_effects.cpp
        horn.cpp
        moon_bridge.cpp
        ground_items.cpp
        obstacles.cpp
        player_character.cpp
        player_movement.cpp
        prop_animation.cpp
        relic_awards.cpp
        scene_events.cpp
        sides.cpp
        simulation.cpp
        spawners.cpp
        spinners.cpp
        spells.cpp
        spell_flights.cpp
        spoken_lines.cpp
        summons.cpp
        voices.cpp
        walking.cpp
        interaction.cpp
        mouse_picking.cpp
)

find_package(Threads REQUIRED)
target_link_libraries(odl_simulation PUBLIC Threads::Threads)
