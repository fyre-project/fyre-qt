find_package(Qt6 6.5 QUIET COMPONENTS Sensors)

add_library(fyre_motion STATIC
    include/fyre/motion/qt_motion_capability.h
    src/qt_motion_capability.cpp
)

add_library(fyre::motion ALIAS fyre_motion)

target_include_directories(fyre_motion
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_features(fyre_motion PUBLIC cxx_std_20)

target_link_libraries(fyre_motion
    PUBLIC
        fyre::qt
        Qt6::Core
    PRIVATE
        fyre_compile_options
)

if(Qt6Sensors_FOUND)
    target_compile_definitions(fyre_motion PRIVATE FYRE_HAS_QT_SENSORS=1)
    target_link_libraries(fyre_motion PRIVATE Qt6::Sensors)
endif()
