add_library(fyre_bridge STATIC
    include/fyre/bridge/bridge.h
    include/fyre/bridge/types.h
    include/fyre/bridge/profile.h
    include/fyre/bridge/vml_parser.h
    include/fyre/bridge/vss.h
    include/fyre/bridge/mock_host.h
    src/types.cpp
    src/profile.cpp
    src/vml_parser.cpp
    src/vss.cpp
    src/mock_host.cpp
)

add_library(fyre::bridge ALIAS fyre_bridge)

target_include_directories(fyre_bridge
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_features(fyre_bridge PUBLIC cxx_std_20)

target_link_libraries(fyre_bridge
    PUBLIC
        Qt6::Core
    PRIVATE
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
