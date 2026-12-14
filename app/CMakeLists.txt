find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Qml
    Quick
    QuickControls2
)

add_executable(FyreQtShowcase
    main.cpp
)

qt_add_resources(FyreQtShowcase "fyre_showcase_app_qml"
    PREFIX "/fyre/showcase"
    BASE "qml"
    FILES
        qml/Main.qml
)

qt_add_resources(FyreQtShowcase "fyre_showcase_app_assets"
    PREFIX "/fyre/showcase"
    FILES
        resources/fyre-mark.png
        resources/fyre-appicon.png
)

get_target_property(_fyre_is_macos_bundle FyreQtShowcase MACOSX_BUNDLE)
if(APPLE AND _fyre_is_macos_bundle)
    set(FYRE_MACOS_ICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/fyre.icns")
    set_source_files_properties("${FYRE_MACOS_ICON}" PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources"
    )
    target_sources(FyreQtShowcase PRIVATE "${FYRE_MACOS_ICON}")
    set_target_properties(FyreQtShowcase PROPERTIES
        MACOSX_BUNDLE_ICON_FILE "fyre.icns"
    )
endif()

target_compile_features(FyreQtShowcase PRIVATE cxx_std_20)

target_link_libraries(FyreQtShowcase
    PRIVATE
        fyre::showcase_kit
        fyre::qt
        fyre::bridge
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        fyre_compile_options
)
