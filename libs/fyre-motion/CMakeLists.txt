find_package(Qt6 6.5 QUIET COMPONENTS Sensors)

add_library(fyre_motion STATIC
    include/fyre/motion/qt_motion_capability.h
    src/qt_motion_capability.cpp
)

add_library(fyre::motion ALIAS fyre_motion)

set_target_properties(fyre_motion PROPERTIES
    EXPORT_NAME motion
    VERSION ${PROJECT_VERSION}
)

target_include_directories(fyre_motion
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_compile_features(fyre_motion PUBLIC cxx_std_20)

target_link_libraries(fyre_motion
    PUBLIC
        fyre::qt
        Qt6::Core
    PRIVATE
        $<BUILD_INTERFACE:fyre_compile_options>
)

if(Qt6Sensors_FOUND)
    target_compile_definitions(fyre_motion PRIVATE FYRE_HAS_QT_SENSORS=1)
    target_link_libraries(fyre_motion PRIVATE Qt6::Sensors)
endif()

if(FYRE_QT_ENABLE_INSTALL)
    install(TARGETS fyre_motion
        EXPORT fyre-qtTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )
endif()
