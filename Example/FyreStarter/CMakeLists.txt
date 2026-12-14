cmake_minimum_required(VERSION 3.24)
project(FyreStarter LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Qml Quick QuickControls2)

if(NOT TARGET fyre::qt)
    set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
    add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../.." "${CMAKE_CURRENT_BINARY_DIR}/fyre-qt" EXCLUDE_FROM_ALL)
endif()

add_executable(FyreStarter
    main.cpp
)

qt_add_resources(FyreStarter "starter_qml"
    PREFIX "/starter"
    FILES Main.qml
)

target_link_libraries(FyreStarter
    PRIVATE
        fyre::qt
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
)
