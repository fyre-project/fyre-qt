find_package(Qt6 6.5 QUIET COMPONENTS Widgets DBus)

add_library(fyre_notifications STATIC
    include/fyre/notifications/qt_notifications_capability.h
    src/qt_notifications_capability.cpp
)

add_library(fyre::notifications ALIAS fyre_notifications)

target_include_directories(fyre_notifications
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_features(fyre_notifications PUBLIC cxx_std_20)

target_link_libraries(fyre_notifications
    PUBLIC
        fyre::qt
        Qt6::Core
    PRIVATE
        fyre_compile_options
)

if(Qt6Widgets_FOUND)
    target_compile_definitions(fyre_notifications PRIVATE FYRE_HAS_QT_WIDGETS=1)
    target_link_libraries(fyre_notifications PRIVATE Qt6::Widgets)
endif()

if(Qt6DBus_FOUND)
    target_compile_definitions(fyre_notifications PRIVATE FYRE_HAS_QT_DBUS=1)
    target_link_libraries(fyre_notifications PRIVATE Qt6::DBus)
endif()
