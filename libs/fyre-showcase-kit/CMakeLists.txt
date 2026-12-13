add_library(fyre_showcase_kit STATIC
    include/fyre/showcase/showcase_kit.h
    include/fyre/showcase/showcase_route.h
    include/fyre/showcase/showcase_documents.h
    include/fyre/showcase/showcase_controller.h
    src/showcase_route.cpp
    src/showcase_documents.cpp
    src/showcase_controller.cpp
)

add_library(fyre::showcase_kit ALIAS fyre_showcase_kit)

target_include_directories(fyre_showcase_kit
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_features(fyre_showcase_kit PUBLIC cxx_std_20)

target_link_libraries(fyre_showcase_kit
    PUBLIC
        fyre::qt
        fyre::bridge
        Qt6::Core
    PRIVATE
        fyre_compile_options
)

if(BUILD_TESTING)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)

    add_executable(fyre_showcase_tests
        tests/fyre_showcase_tests.cpp
    )

    target_link_libraries(fyre_showcase_tests
        PRIVATE
            fyre::showcase_kit
            Qt6::Test
            fyre_compile_options
    )

    add_test(NAME fyre_showcase_tests COMMAND fyre_showcase_tests)
endif()
