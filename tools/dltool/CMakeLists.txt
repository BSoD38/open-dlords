add_executable(dltool
    main.cpp
    gr2_commands.cpp
    level_commands.cpp
    scene_commands.cpp
    terrain_commands.cpp
    tga.cpp
)
target_link_libraries(dltool PRIVATE odl::importer odl::level odl::data odl::formats odl_warnings)
