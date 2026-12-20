cmake_minimum_required(VERSION 3.24)

project(open-dlords VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ODL_BUILD_TESTS "Build the unit tests" ON)

add_library(odl_warnings INTERFACE)
if(MSVC)
    target_compile_options(odl_warnings INTERFACE /W4 /permissive-)
else()
    target_compile_options(odl_warnings INTERFACE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

add_subdirectory(libs/formats)
add_subdirectory(libs/data)
add_subdirectory(libs/importer)
add_subdirectory(tools/dltool)

if(ODL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
