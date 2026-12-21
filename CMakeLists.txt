cmake_minimum_required(VERSION 3.16)
project(gnodegui-root VERSION 0.0.0)

option(GNODEGUI_ENABLE_TESTS "" ON)

set(EXECUTABLE_OUTPUT_PATH ${CMAKE_BINARY_DIR}/bin)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# --- dependencies
find_package(Threads REQUIRED)
find_package(spdlog REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Core Widgets)
find_package(nlohmann_json REQUIRED)

add_subdirectory(GNodeGUI)

if(GNODEGUI_ENABLE_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
