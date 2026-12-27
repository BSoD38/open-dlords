add_executable(dlview
    main.cpp
    aim.cpp
    fly.cpp
    launch.cpp
    level_view.cpp
    model_files.cpp
    orbit.cpp
    terrain_view.cpp
    timing.cpp
    window.cpp
)
target_link_libraries(dlview
    PRIVATE odl::scene odl::render odl::assets odl::model odl::level odl::terrain odl::effects odl::sky
            odl::camera odl::data odl::formats SDL3::SDL3 odl_warnings
)
