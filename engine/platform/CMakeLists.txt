odl_module(platform
    USES render formats
    SOURCES
        window.cpp
)
target_link_libraries(odl_platform PUBLIC SDL3::SDL3)
