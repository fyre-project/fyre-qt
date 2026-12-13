find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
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

target_compile_features(FyreQtShowcase PRIVATE cxx_std_20)

target_link_libraries(FyreQtShowcase
    PRIVATE
        fyre::showcase_kit
        fyre::qt
        fyre::bridge
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        fyre_compile_options
)
