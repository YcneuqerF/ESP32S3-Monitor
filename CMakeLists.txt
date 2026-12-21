cmake_minimum_required(VERSION 3.21)

project(ESP32S3MonitorWorkspace LANGUAGES CXX)

include(CTest)

option(BUILD_PC_MONITOR "Build the Qt desktop monitor" ON)

if(BUILD_PC_MONITOR)
    add_subdirectory(pc-monitor)
endif()
