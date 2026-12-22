add_executable(dlview
    main.cpp
    model_library.cpp
    orbit.cpp
)
target_link_libraries(dlview PRIVATE odl::render odl::model odl::importer odl::data odl::formats SDL3::SDL3 odl_warnings)
