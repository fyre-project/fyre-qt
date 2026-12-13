cmake_minimum_required(VERSION 3.24)

project(fyre_qt
    VERSION 0.1.0
    DESCRIPTION "Native Qt 6 / Qt Quick Fyre client for Omarchy, KDE Plasma, Wayland, macOS, and Windows"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core)
qt_standard_project_setup(REQUIRES 6.5)

include(CTest)
enable_testing()

add_library(fyre_compile_options INTERFACE)
target_compile_features(fyre_compile_options INTERFACE cxx_std_20)
if(MSVC)
    target_compile_options(fyre_compile_options INTERFACE /W4 /permissive-)
else()
    target_compile_options(fyre_compile_options INTERFACE -Wall -Wextra -Wpedantic)
endif()

add_subdirectory(libs/fyre-bridge)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/fyre-qt/CMakeLists.txt")
    add_subdirectory(libs/fyre-qt)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/fyre-location/CMakeLists.txt")
    add_subdirectory(libs/fyre-location)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/fyre-motion/CMakeLists.txt")
    add_subdirectory(libs/fyre-motion)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/fyre-notifications/CMakeLists.txt")
    add_subdirectory(libs/fyre-notifications)
endif()

if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/fyre-qt/tests/fyre_capabilities_tests.cpp")
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    add_executable(fyre_capabilities_tests
        libs/fyre-qt/tests/fyre_capabilities_tests.cpp
    )
    target_link_libraries(fyre_capabilities_tests
        PRIVATE
            fyre::location
            fyre::motion
            fyre::notifications
            Qt6::Test
            fyre_compile_options
    )
    add_test(NAME fyre_capabilities_tests COMMAND fyre_capabilities_tests)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/fyre-showcase-kit/CMakeLists.txt")
    add_subdirectory(libs/fyre-showcase-kit)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/app/CMakeLists.txt")
    add_subdirectory(app)
endif()
