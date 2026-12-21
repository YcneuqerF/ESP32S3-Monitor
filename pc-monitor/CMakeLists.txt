cmake_minimum_required(VERSION 3.21)

project(ESP32S3Monitor VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Sql)
find_package(Qt6 QUIET COMPONENTS SerialPort)
qt_standard_project_setup()

qt_add_executable(ESP32S3Monitor WIN32
    src/main.cpp
    src/app/MainWindow.cpp
    src/app/MainWindow.h
    src/communication/SerialManager.cpp
    src/communication/SerialManager.h
    src/protocol/ProtocolParser.cpp
    src/protocol/ProtocolParser.h
    src/device/DeviceStatus.h
    src/device/DeviceSession.cpp
    src/device/DeviceSession.h
    src/device/DeviceManager.cpp
    src/device/DeviceManager.h
    src/alarm/AlarmManager.cpp
    src/alarm/AlarmManager.h
    src/ui/DevicePanel.cpp
    src/ui/DevicePanel.h
    src/database/DatabaseManager.h
    src/database/DatabaseManager.cpp
    src/database/StatusSampleDao.h
    src/database/StatusSampleDao.cpp
    src/database/DeviceLogDao.h
    src/database/DeviceLogDao.cpp
    src/database/DeviceEventDao.h
    src/database/DeviceEventDao.cpp
)

target_include_directories(ESP32S3Monitor PRIVATE src)
target_link_libraries(ESP32S3Monitor PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::Sql
)
if(Qt6SerialPort_FOUND)
    target_link_libraries(ESP32S3Monitor PRIVATE Qt6::SerialPort)
    target_compile_definitions(ESP32S3Monitor PRIVATE MONITOR_HAS_QSERIALPORT=1)
elseif(WIN32)
    message(STATUS "Qt SerialPort is unavailable; using the Windows serial backend")
else()
    message(FATAL_ERROR "Qt6 SerialPort is required on this platform")
endif()

set_target_properties(ESP32S3Monitor PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)

install(TARGETS ESP32S3Monitor
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin
)

if(BUILD_TESTING)
    qt_add_executable(ProtocolParserTest
        tests/ProtocolParserTest.cpp
        src/protocol/ProtocolParser.cpp
        src/protocol/ProtocolParser.h
        src/device/DeviceSession.cpp
        src/device/DeviceSession.h
        src/device/DeviceStatus.h
    )
    target_include_directories(ProtocolParserTest PRIVATE src)
    target_link_libraries(ProtocolParserTest PRIVATE Qt6::Core)
    add_test(NAME ProtocolParserTest COMMAND ProtocolParserTest)

    qt_add_executable(DatabaseManagerTest
        tests/DatabaseManagerTest.cpp
        src/database/DatabaseManager.cpp
        src/database/DatabaseManager.h
        src/database/StatusSampleDao.cpp
        src/database/StatusSampleDao.h
        src/database/DeviceLogDao.cpp
        src/database/DeviceLogDao.h
        src/database/DeviceEventDao.cpp
        src/database/DeviceEventDao.h
        src/device/DeviceSession.cpp
        src/device/DeviceSession.h
        src/device/DeviceStatus.h
    )
    target_include_directories(DatabaseManagerTest PRIVATE src)
    target_link_libraries(DatabaseManagerTest PRIVATE Qt6::Core Qt6::Sql)
    add_test(NAME DatabaseManagerTest COMMAND DatabaseManagerTest)

    qt_add_executable(DeviceManagerPersistenceTest
        tests/DeviceManagerPersistenceTest.cpp
        src/device/DeviceManager.cpp
        src/device/DeviceManager.h
        src/device/DeviceSession.cpp
        src/device/DeviceSession.h
        src/device/DeviceStatus.h
        src/communication/SerialManager.cpp
        src/communication/SerialManager.h
        src/protocol/ProtocolParser.cpp
        src/protocol/ProtocolParser.h
        src/alarm/AlarmManager.cpp
        src/alarm/AlarmManager.h
        src/database/DatabaseManager.cpp
        src/database/DatabaseManager.h
        src/database/StatusSampleDao.cpp
        src/database/StatusSampleDao.h
        src/database/DeviceLogDao.cpp
        src/database/DeviceLogDao.h
        src/database/DeviceEventDao.cpp
        src/database/DeviceEventDao.h
    )
    target_include_directories(DeviceManagerPersistenceTest PRIVATE src)
    target_link_libraries(DeviceManagerPersistenceTest PRIVATE Qt6::Core Qt6::Sql)
    if(Qt6SerialPort_FOUND)
        target_link_libraries(DeviceManagerPersistenceTest PRIVATE Qt6::SerialPort)
        target_compile_definitions(DeviceManagerPersistenceTest PRIVATE MONITOR_HAS_QSERIALPORT=1)
    endif()
    add_test(NAME DeviceManagerPersistenceTest COMMAND DeviceManagerPersistenceTest)
endif()
