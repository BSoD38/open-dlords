add_executable(dltool
    main.cpp
    level_commands.cpp
    scene_commands.cpp
    terrain_commands.cpp
    tga.cpp
)
target_link_libraries(dltool PRIVATE odl::importer odl::data odl::formats odl_warnings)
