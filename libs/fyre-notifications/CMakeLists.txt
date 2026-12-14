find_package(Qt6 6.5 QUIET COMPONENTS Widgets DBus)

add_library(fyre_notifications STATIC
    include/fyre/notifications/qt_notifications_capability.h
    src/qt_notifications_capability.cpp
)

add_library(fyre::notifications ALIAS fyre_notifications)

set_target_properties(fyre_notifications PROPERTIES
    EXPORT_NAME notifications
    VERSION ${PROJECT_VERSION}
)

target_include_directories(fyre_notifications
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_compile_features(fyre_notifications PUBLIC cxx_std_20)

target_link_libraries(fyre_notifications
    PUBLIC
        fyre::qt
        Qt6::Core
    PRIVATE
        $<BUILD_INTERFACE:fyre_compile_options>
)

if(Qt6Widgets_FOUND)
    target_compile_definitions(fyre_notifications PRIVATE FYRE_HAS_QT_WIDGETS=1)
    target_link_libraries(fyre_notifications PRIVATE Qt6::Widgets)
endif()

if(Qt6DBus_FOUND)
    target_compile_definitions(fyre_notifications PRIVATE FYRE_HAS_QT_DBUS=1)
    target_link_libraries(fyre_notifications PRIVATE Qt6::DBus)
endif()

if(FYRE_QT_ENABLE_INSTALL)
    install(TARGETS fyre_notifications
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
