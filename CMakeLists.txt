cmake_minimum_required(VERSION 3.24)

project(open-dlords VERSION 0.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_program(ODL_CCACHE ccache)
if(ODL_CCACHE AND UNIX)
    # Without PWD, a build started from another path to this directory, as distrobox does, shares nothing.
    set(CMAKE_CXX_COMPILER_LAUNCHER
        env PWD=${PROJECT_BINARY_DIR} ${ODL_CCACHE} base_dir=${PROJECT_SOURCE_DIR})
    # The checkouts share cached objects, so their debug information names no checkout.
    add_compile_options(-ffile-prefix-map=${PROJECT_SOURCE_DIR}=.)
endif()
find_program(ODL_MOLD mold)
if(ODL_MOLD)
    set(CMAKE_LINKER_TYPE MOLD)
endif()

option(ODL_BUILD_TESTS "Build the unit tests" ON)

add_library(odl_warnings INTERFACE)
if(MSVC)
    target_compile_options(odl_warnings INTERFACE /W4 /permissive-)
else()
    target_compile_options(odl_warnings INTERFACE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

option(ODL_BUILD_VIEWER "Build the renderer, the game and the viewer, which need Vulkan, glslc, SDL3 and GLM" ON)
if(ODL_BUILD_VIEWER)
    find_package(Vulkan COMPONENTS glslc)
    find_package(SDL3 3.2.12 CONFIG)
    find_package(glm CONFIG)
    if(NOT (Vulkan_FOUND AND Vulkan_glslc_FOUND AND SDL3_FOUND AND glm_FOUND))
        message(WARNING "The game and the viewer are left out: they need Vulkan with glslc, SDL3 and GLM.")
        set(ODL_BUILD_VIEWER OFF)
    endif()
endif()
# An installed one is taken before this one is fetched.
include(FetchContent)
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
    FIND_PACKAGE_ARGS 3.11.3 CONFIG
)
FetchContent_MakeAvailable(nlohmann_json)
# The fallback font of the UI in two styles, and what draws its glyphs: each is one file, built into odl::ui.
FetchContent_Declare(stb_truetype
    URL https://raw.githubusercontent.com/nothings/stb/9f755b604db3492df2cbeb39bf84b81e3e3932e3/stb_truetype.h
    URL_HASH SHA256=428cfe93520f2aed5e413a220b0db5bba5b17e2ebe5a64e4a8efa9eeeb67ec5f
    DOWNLOAD_NO_EXTRACT TRUE
)
set(alegreya https://raw.githubusercontent.com/huertatipografica/Alegreya/254c16b651af6926154b9af159c7af8eb908a6ea)
FetchContent_Declare(alegreya_bold
    URL ${alegreya}/fonts/ttf/Alegreya-Bold.ttf
    URL_HASH SHA256=ba5f7c026c7677a879442ffda746aaf544e7b8e1cb394f476df80147986d1684
    DOWNLOAD_NO_EXTRACT TRUE
)
FetchContent_Declare(alegreya_sc
    URL ${alegreya}/fonts/ttf/AlegreyaSC-Regular.ttf
    URL_HASH SHA256=6554d5eb8d5448b3aaf8e74147a5907dbe826414924b183e5a7e2211bacd649e
    DOWNLOAD_NO_EXTRACT TRUE
)
FetchContent_Declare(miniaudio
    URL https://raw.githubusercontent.com/mackron/miniaudio/0.11.26/miniaudio.h
    URL_HASH SHA256=6b376c7fbb1352ba1e0e432ab66069b335ea9405e45cb6c30b97ef0f3c9c3e0e
    DOWNLOAD_NO_EXTRACT TRUE
)
FetchContent_MakeAvailable(stb_truetype alegreya_bold alegreya_sc miniaudio)
if(ODL_BUILD_VIEWER)
    FetchContent_Declare(VulkanMemoryAllocator
        GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
        GIT_TAG v3.5.0
        GIT_SHALLOW TRUE
        FIND_PACKAGE_ARGS 3.1 CONFIG
    )
    FetchContent_MakeAvailable(VulkanMemoryAllocator)
    FetchContent_Declare(imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.93.1
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(imgui)
    # Dear ImGui has no build files of its own. Its headers are system headers, so that its code
    # is not held to this project's warnings.
    add_library(odl_imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp
    )
    target_include_directories(odl_imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
    target_link_libraries(odl_imgui PUBLIC Vulkan::Vulkan SDL3::SDL3)
    # Only the decoder is built. `src` has no build files, which keeps CMake from those of the whole library.
    FetchContent_Declare(libbink
        GIT_REPOSITORY https://github.com/raynorpat/libbink.git
        GIT_TAG 73d884f45b0d6c360dd806a32e2c59766d7d34e1
        SOURCE_SUBDIR src
    )
    FetchContent_MakeAvailable(libbink)
    add_library(odl_bink STATIC
        ${libbink_SOURCE_DIR}/src/bink.c
        ${libbink_SOURCE_DIR}/src/bink_audio.c
        ${libbink_SOURCE_DIR}/src/bink_bits.c
        ${libbink_SOURCE_DIR}/src/bink_dsp.c
        ${libbink_SOURCE_DIR}/src/bink_video.c
    )
    target_include_directories(odl_bink SYSTEM PUBLIC ${libbink_SOURCE_DIR}/src)
endif()

add_subdirectory(engine)
add_subdirectory(tools/dltool)
if(ODL_BUILD_VIEWER)
    add_subdirectory(game)
    add_subdirectory(tools/dlview)
endif()

if(ODL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
