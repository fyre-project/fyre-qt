find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Qml
    Quick
    QuickControls2
    Network
    Svg
)

find_package(Qt6 6.5 QUIET COMPONENTS Widgets)

# Debug-only QML resource library (linked ONLY in non-Release configs via generator expression)
add_library(fyre_qt_debug_qml STATIC
    src/fyre_debug_qml_init.cpp
)
qt_add_resources(fyre_qt_debug_qml "fyre_qt_debug_qml"
    PREFIX "/qt/qml/Fyre/Qt"
    BASE "qml"
    OUTPUT_TARGETS _fyre_qt_debug_res_targets
    FILES
        qml/FyreDiagnosticsOverlay.qml
        qml/FyreNodeHighlightOverlay.qml
)
target_compile_features(fyre_qt_debug_qml PRIVATE cxx_std_20)
target_link_libraries(fyre_qt_debug_qml
    PRIVATE
        Qt6::Core
        $<BUILD_INTERFACE:fyre_compile_options>
)

add_library(fyre_qt STATIC
    include/fyre/qt/fyre_qt.h
    include/fyre/qt/fyre_qt_types.h
    include/fyre/qt/fyre_diagnostics.h
    include/fyre/qt/fyre_capabilities.h
    include/fyre/qt/fyre_element_registry.h
    include/fyre/qt/fyre_theme.h
    include/fyre/qt/fyre_style_parser.h
    include/fyre/qt/fyre_store.h
    include/fyre/qt/fyre_font_registry.h
    include/fyre/qt/fyre_image_loader.h
    include/fyre/qt/fyre_image_provider.h
    include/fyre/qt/fyre_navigation.h
    include/fyre/qt/fyre_network_monitor.h
    include/fyre/qt/fyre_environment.h
    include/fyre/qt/fyre_window_coordinator.h
    include/fyre/qt/fyre_engine.h
    src/fyre_diagnostics.cpp
    src/fyre_capabilities.cpp
    src/fyre_element_registry.cpp
    src/fyre_theme.cpp
    src/fyre_style_parser.cpp
    src/fyre_store.cpp
    src/fyre_font_registry.cpp
    src/fyre_image_loader.cpp
    src/fyre_image_provider.cpp
    src/fyre_navigation.cpp
    src/fyre_network_monitor.cpp
    src/fyre_environment.cpp
    src/fyre_window_coordinator.cpp
    src/fyre_engine.cpp
)

add_library(fyre::qt ALIAS fyre_qt)

set_target_properties(fyre_qt PROPERTIES
    EXPORT_NAME qt
    VERSION ${PROJECT_VERSION}
)

qt_add_resources(fyre_qt "fyre_qt_qml"
    PREFIX "/qt/qml/Fyre/Qt"
    BASE "qml"
    OUTPUT_TARGETS _fyre_qt_res_targets
    FILES
        qml/qmldir
        qml/FyreNodeTemplates.qml
        qml/FyreView.qml
        qml/FyreNodeView.qml
        qml/FyreChildSlot.qml
        qml/FyreDialogOverlay.qml
        qml/FyreLifecycleOverlay.qml
)

target_include_directories(fyre_qt
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_compile_features(fyre_qt PUBLIC cxx_std_20)

# Multi-config-safe Release debug stripping (NEVER rely on single-config CMAKE_BUILD_TYPE)
target_compile_definitions(fyre_qt
    PUBLIC
        $<$<CONFIG:Release>:NDEBUG>
        $<$<NOT:$<CONFIG:Release>>:FYRE_ENABLE_DEBUG_TOOLS=1>
    PRIVATE
        $<$<NOT:$<CONFIG:Release>>:FYRE_HAS_DEBUG_QML_RESOURCES=1>
)

target_link_libraries(fyre_qt
    PUBLIC
        fyre::bridge
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Network
        Qt6::Svg
    PRIVATE
        $<$<NOT:$<CONFIG:Release>>:fyre_qt_debug_qml>
        $<BUILD_INTERFACE:fyre_compile_options>
)

if(TARGET Qt6::Widgets)
    target_link_libraries(fyre_qt PRIVATE Qt6::Widgets)
    target_compile_definitions(fyre_qt PRIVATE FYRE_HAS_QT_WIDGETS=1)
endif()

if(FYRE_QT_ENABLE_INSTALL)
    install(TARGETS fyre_qt fyre_qt_debug_qml ${_fyre_qt_res_targets} ${_fyre_qt_debug_res_targets}
        EXPORT fyre-qtTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        OBJECTS DESTINATION "${CMAKE_INSTALL_LIBDIR}/objects"
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )
endif()

if(BUILD_TESTING)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)

    add_executable(fyre_qt_tests
        tests/fyre_qt_tests.cpp
    )

    qt_add_resources(fyre_qt_tests "fyre_qt_test_qml"
        PREFIX "/fyre/test"
        BASE "tests/qml"
        FILES
            tests/qml/BadgeCard.qml
            tests/qml/BrokenView.qml
    )

    target_link_libraries(fyre_qt_tests
        PRIVATE
            fyre::qt
            Qt6::Test
            fyre_compile_options
    )

    add_test(NAME fyre_qt_tests COMMAND fyre_qt_tests)
endif()
