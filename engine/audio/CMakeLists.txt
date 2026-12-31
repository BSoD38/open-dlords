odl_module(audio
    USES formats
    SOURCES
        miniaudio.cpp
        mixer.cpp
        sound.cpp
)

find_package(Threads REQUIRED)
# As a system header, so that its code is not held to this project's warnings.
target_include_directories(odl_audio SYSTEM PRIVATE ${miniaudio_SOURCE_DIR})
target_link_libraries(odl_audio PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
