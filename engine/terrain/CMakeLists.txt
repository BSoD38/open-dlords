odl_module(terrain
    USES simulation level data formats
    SOURCES
        block_loader.cpp
        cover.cpp
        day.cpp
        ground.cpp
        ground_light.cpp
        land.cpp
        object_light.cpp
        party_light.cpp
        scenery.cpp
)

find_package(Threads REQUIRED)
target_link_libraries(odl_terrain PUBLIC Threads::Threads)
