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
    PRIVATE odl::scene odl::platform odl::render odl::assets odl::model odl::level odl::simulation odl::terrain
            odl::effects odl::sky odl::camera odl::data odl::formats odl_warnings
)
