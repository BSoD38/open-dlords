add_executable(dlview
    main.cpp
    actor.cpp
    effect_library.cpp
    fly.cpp
    game_files.cpp
    launched_effects.cpp
    level_library.cpp
    level_view.cpp
    model_library.cpp
    orbit.cpp
    sky_view.cpp
    terrain_view.cpp
    timing.cpp
    window.cpp
)
target_link_libraries(dlview
    PRIVATE odl::render odl::model odl::level odl::terrain odl::effects odl::sky odl::camera odl::importer
            odl::data odl::formats SDL3::SDL3 odl_warnings
)
