odl_module(platform
    USES render ui formats
    SOURCES
        cursor.cpp
        overlay.cpp
        window.cpp
)
target_link_libraries(odl_platform PUBLIC SDL3::SDL3 odl_imgui)
