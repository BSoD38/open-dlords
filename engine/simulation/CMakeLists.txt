odl_module(simulation
    USES effects level model data formats rules
    SOURCES
        acting_creature.cpp
        active_prop.cpp
        actor.cpp
        status_effects.cpp
        casting.cpp
        character_script.cpp
        collision.cpp
        creature_animation.cpp
        encounters.cpp
        event_damage.cpp
        event_puzzles.cpp
        hit_effects.cpp
        ground_items.cpp
        obstacles.cpp
        party_member.cpp
        party_movement.cpp
        prop_animation.cpp
        scene_events.cpp
        sides.cpp
        simulation.cpp
        spawners.cpp
        spells.cpp
        spell_flights.cpp
        summons.cpp
        walking.cpp
)

find_package(Threads REQUIRED)
target_link_libraries(odl_simulation PUBLIC Threads::Threads)
