cmake_minimum_required(VERSION 3.24)

project(fyre_qt
    VERSION 0.3.0
    DESCRIPTION "Native Qt 6 / Qt Quick Fyre client for Omarchy, KDE Plasma, Wayland, macOS, and Windows"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(FetchContent)

option(FYRE_QT_ENABLE_INSTALL "Install fyre-qt targets and CMake package files" ${PROJECT_IS_TOP_LEVEL})
set(FYRE_TCK_DIR "" CACHE PATH "Optional path to fyre-tck repository for conformance tests")

if(NOT FYRE_CRANE_MOCK_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/crane-mock/include/crane_mock.h")
    set(FYRE_CRANE_MOCK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/crane-mock"
        CACHE PATH "Path to crane-mock v0.3.0 header and native archives")
endif()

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

# ---- Resolve shared fyre-bridge-cpp (v0.3.0) --------------------------------
if(NOT TARGET fyre::bridge)
    set(FYRE_BRIDGE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../fyre-bridge-cpp/CMakeLists.txt")
        add_subdirectory(
            "${CMAKE_CURRENT_SOURCE_DIR}/../fyre-bridge-cpp"
            "${CMAKE_BINARY_DIR}/_deps/fyre-bridge-cpp"
        )
    else()
        find_package(fyre-bridge 0.3.0 CONFIG QUIET)
        if(NOT TARGET fyre::bridge)
            FetchContent_Declare(
                fyre_bridge_cpp
                GIT_REPOSITORY https://github.com/fyre-project/fyre-bridge-cpp.git
                GIT_TAG v0.3.0
                GIT_SHALLOW TRUE
            )
            FetchContent_MakeAvailable(fyre_bridge_cpp)
        endif()
    endif()
endif()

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

if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/fyre-qt/tests/fyre_qt_tck_test.cpp")
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    if(FYRE_TCK_DIR)
        set(_fyre_tck_dir "${FYRE_TCK_DIR}")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../fyre-tck/fixtures/wire/manifest.json")
        set(_fyre_tck_dir "${CMAKE_CURRENT_SOURCE_DIR}/../fyre-tck")
    else()
        set(_fyre_tck_dir "")
    endif()

    add_executable(fyre_qt_tck_test
        libs/fyre-qt/tests/fyre_qt_tck_test.cpp
    )
    target_link_libraries(fyre_qt_tck_test
        PRIVATE
            fyre::location
            fyre::motion
            fyre::notifications
            Qt6::Test
            fyre_compile_options
    )
    if(_fyre_tck_dir)
        target_compile_definitions(fyre_qt_tck_test
            PRIVATE
                FYRE_DEFAULT_TCK_DIR="${_fyre_tck_dir}"
        )
    endif()
    add_test(NAME fyre_qt_tck_test COMMAND fyre_qt_tck_test)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libs/fyre-showcase-kit/CMakeLists.txt")
    add_subdirectory(libs/fyre-showcase-kit)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/app/CMakeLists.txt")
    add_subdirectory(app)
endif()

# ---- CMake Package Install & Export -----------------------------------------
if(FYRE_QT_ENABLE_INSTALL)
    set(_fyre_qt_cmake_install_dir "${CMAKE_INSTALL_LIBDIR}/cmake/fyre-qt")

    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/fyre-qtConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/fyre-qtConfig.cmake"
        INSTALL_DESTINATION "${_fyre_qt_cmake_install_dir}"
    )

    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/fyre-qtConfigVersion.cmake"
        VERSION "${PROJECT_VERSION}"
        COMPATIBILITY SameMajorVersion
    )

    install(EXPORT fyre-qtTargets
        FILE fyre-qtTargets.cmake
        NAMESPACE fyre::
        DESTINATION "${_fyre_qt_cmake_install_dir}"
    )

    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/fyre-qtConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/fyre-qtConfigVersion.cmake"
        DESTINATION "${_fyre_qt_cmake_install_dir}"
    )
endif()
