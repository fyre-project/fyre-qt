find_package(Qt6 6.5 QUIET COMPONENTS Positioning)

add_library(fyre_location STATIC
    include/fyre/location/qt_location_capability.h
    src/qt_location_capability.cpp
)

add_library(fyre::location ALIAS fyre_location)

set_target_properties(fyre_location PROPERTIES
    EXPORT_NAME location
    VERSION ${PROJECT_VERSION}
)

target_include_directories(fyre_location
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_compile_features(fyre_location PUBLIC cxx_std_20)

target_link_libraries(fyre_location
    PUBLIC
        fyre::qt
        Qt6::Core
    PRIVATE
        $<BUILD_INTERFACE:fyre_compile_options>
)

if(Qt6Positioning_FOUND)
    target_compile_definitions(fyre_location PRIVATE FYRE_HAS_QT_POSITIONING=1)
    target_link_libraries(fyre_location PRIVATE Qt6::Positioning)
endif()

if(FYRE_QT_ENABLE_INSTALL)
    install(TARGETS fyre_location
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
