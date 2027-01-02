odl_module(platform
    USES render ui formats
    SOURCES
        cursor.cpp
        film.cpp
        film_file.cpp
        overlay.cpp
        window.cpp
)
target_link_libraries(odl_platform PUBLIC SDL3::SDL3 odl_imgui PRIVATE odl_bink)
