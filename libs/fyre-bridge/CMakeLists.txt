set(CRANE_MOCK_ROOT "${PROJECT_SOURCE_DIR}/third_party/crane-mock")
set(CRANE_MOCK_INCLUDE_DIR "${CRANE_MOCK_ROOT}/include")

string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _fyre_arch)
if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    if(CMAKE_OSX_ARCHITECTURES AND NOT CMAKE_OSX_ARCHITECTURES MATCHES ";")
        string(TOLOWER "${CMAKE_OSX_ARCHITECTURES}" _fyre_arch)
    endif()
    if(_fyre_arch STREQUAL "arm64" OR _fyre_arch STREQUAL "aarch64")
        set(CRANE_MOCK_PLATFORM "macos-arm64")
    elseif(_fyre_arch STREQUAL "x86_64" OR _fyre_arch STREQUAL "amd64")
        set(CRANE_MOCK_PLATFORM "macos-x86_64")
    else()
        message(FATAL_ERROR "Unsupported macOS architecture for crane-mock: ${CMAKE_SYSTEM_PROCESSOR}")
    endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    if(_fyre_arch STREQUAL "x86_64" OR _fyre_arch STREQUAL "amd64")
        set(CRANE_MOCK_PLATFORM "linux-x86_64")
    elseif(_fyre_arch STREQUAL "aarch64" OR _fyre_arch STREQUAL "arm64")
        set(CRANE_MOCK_PLATFORM "linux-aarch64")
    else()
        message(FATAL_ERROR "Unsupported Linux architecture for crane-mock: ${CMAKE_SYSTEM_PROCESSOR}")
    endif()
else()
    message(FATAL_ERROR "Unsupported host OS for crane-mock: ${CMAKE_SYSTEM_NAME}")
endif()

set(CRANE_MOCK_LIBRARY "${CRANE_MOCK_ROOT}/lib/${CRANE_MOCK_PLATFORM}/libcrane_mock.a")
if(NOT EXISTS "${CRANE_MOCK_INCLUDE_DIR}/crane_mock.h" OR NOT EXISTS "${CRANE_MOCK_LIBRARY}")
    message(FATAL_ERROR
        "Missing crane-mock artifacts (${CRANE_MOCK_LIBRARY}). "
        "Run ./scripts/sync-crane-mock.sh to populate third_party/crane-mock/.")
endif()

add_library(crane_mock_static STATIC IMPORTED GLOBAL)
set_target_properties(crane_mock_static PROPERTIES
    IMPORTED_LOCATION "${CRANE_MOCK_LIBRARY}"
)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Threads REQUIRED)
    set_target_properties(crane_mock_static PROPERTIES
        INTERFACE_LINK_LIBRARIES "Threads::Threads"
    )
endif()

add_library(fyre_bridge STATIC
    include/fyre/bridge/bridge.h
    include/fyre/bridge/types.h
    include/fyre/bridge/profile.h
    include/fyre/bridge/geometry.h
    include/fyre/bridge/vml_parser.h
    include/fyre/bridge/vss.h
    include/fyre/bridge/engine_host.h
    include/fyre/bridge/mock_host.h
    src/crane_wire_codec.h
    src/crane_wire_codec.cpp
    src/types.cpp
    src/profile.cpp
    src/geometry.cpp
    src/vml_parser.cpp
    src/vss.cpp
    src/mock_host.cpp
    src/programmatic_host.cpp
)

add_library(fyre::bridge ALIAS fyre_bridge)

target_include_directories(fyre_bridge
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        "${CRANE_MOCK_INCLUDE_DIR}"
)

target_compile_features(fyre_bridge PUBLIC cxx_std_20)

target_link_libraries(fyre_bridge
    PUBLIC
        Qt6::Core
    PRIVATE
        crane_mock_static
        fyre_compile_options
)

if(BUILD_TESTING)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)

    add_executable(fyre_bridge_tests
        tests/fyre_bridge_tests.cpp
    )

    target_link_libraries(fyre_bridge_tests
        PRIVATE
            fyre::bridge
            Qt6::Test
            fyre_compile_options
    )

    add_test(NAME fyre_bridge_tests COMMAND fyre_bridge_tests)
endif()
