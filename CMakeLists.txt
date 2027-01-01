cmake_minimum_required(VERSION 3.21)

project(VirtualDeviceProtocolLab VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Network Sql Charts Test)

qt_add_library(protocol_core STATIC
    src/common/protocol.cpp
    src/common/protocol.h
    src/common/selftest.cpp
    src/common/selftest.h
)
target_link_libraries(protocol_core PUBLIC Qt6::Core)
target_include_directories(protocol_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

qt_add_executable(device_simulator
    src/simulator/main.cpp
    src/simulator/virtualdevice.cpp
    src/simulator/virtualdevice.h
)
target_link_libraries(device_simulator PRIVATE protocol_core Qt6::Core Qt6::Network)

qt_add_executable(device_lab
    src/server/main.cpp
    src/server/mainwindow.cpp
    src/server/mainwindow.h
    src/server/appcontroller.cpp
    src/server/appcontroller.h
    src/server/databaseworker.cpp
    src/server/databaseworker.h
    src/server/models.cpp
    src/server/models.h
    src/server/simulatorlauncher.cpp
    src/server/simulatorlauncher.h
    resources/resources.qrc
)
target_link_libraries(device_lab PRIVATE
    protocol_core
    Qt6::Widgets
    Qt6::Network
    Qt6::Sql
    Qt6::Charts
)

qt_add_executable(protocol_tests
    tests/tst_protocol.cpp
)
target_link_libraries(protocol_tests PRIVATE protocol_core Qt6::Test)

enable_testing()
add_test(NAME protocol_tests COMMAND protocol_tests)

install(TARGETS device_lab device_simulator RUNTIME DESTINATION .)
