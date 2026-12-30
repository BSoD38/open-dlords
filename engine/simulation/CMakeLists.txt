odl_module(simulation
    USES level model data formats rules
    SOURCES
        acting_creature.cpp
        active_prop.cpp
        actor.cpp
        character_script.cpp
        collision.cpp
        creature_animation.cpp
        encounters.cpp
        lying_items.cpp
        obstacles.cpp
        party_member.cpp
        party_movement.cpp
        prop_animation.cpp
        scene_events.cpp
        simulation.cpp
        walking.cpp
)

find_package(Threads REQUIRED)
target_link_libraries(odl_simulation PUBLIC Threads::Threads)
