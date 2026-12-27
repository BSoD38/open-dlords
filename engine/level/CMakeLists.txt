odl_module(level
    USES data formats model
    SOURCES
        acting_creature.cpp
        active_prop.cpp
        actor.cpp
        character_script.cpp
        collision.cpp
        creature_animation.cpp
        creatures.cpp
        doors.cpp
        floor.cpp
        fog.cpp
        gear.cpp
        items.cpp
        level_mesh.cpp
        lighting.cpp
        moving_light.cpp
        obstacles.cpp
        party_member.cpp
        party_movement.cpp
        prop_animation.cpp
        props.cpp
        scene_events.cpp
        simulation.cpp
        walking.cpp
        wall_light.cpp
        water.cpp
)

find_package(Threads REQUIRED)
target_link_libraries(odl_level PUBLIC Threads::Threads)
