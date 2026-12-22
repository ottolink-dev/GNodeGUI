project(gnodegui)

# Qt6
set(CMAKE_AUTOMOC ON)

find_package(Threads REQUIRED)

set(GNODEGUI_GUI_INCLUDES
    include/gnodegui/fade.hpp
    include/gnodegui/graph_viewer.hpp
    include/gnodegui/graphics_comment.hpp
    include/gnodegui/graphics_group.hpp
    include/gnodegui/graphics_link.hpp
    include/gnodegui/graphics_node.hpp
    include/gnodegui/graphics_node_geometry.hpp
    include/gnodegui/icon_button.hpp
    include/gnodegui/logger.hpp
    include/gnodegui/node_picker_popup.hpp
    include/gnodegui/node_proxy.hpp
    include/gnodegui/style.hpp
    include/gnodegui/toolbar_icons.hpp
    include/gnodegui/utils.hpp)

set(GNODEGUI_SOURCES
    src/fade.cpp
    src/graph_viewer.cpp
    src/graphics_comment.cpp
    src/graphics_group.cpp
    src/graphics_link.cpp
    src/graphics_node.cpp
    src/graphics_node_geometry.cpp
    src/icon_button.cpp
    src/logger.cpp
    src/node_picker_popup.cpp
    src/node_proxy.cpp
    src/style.cpp
    src/toolbar_icons.cpp
    src/utils.cpp)

add_library(${PROJECT_NAME} STATIC ${GNODEGUI_SOURCES} ${GNODEGUI_GUI_INCLUDES})

target_include_directories(${PROJECT_NAME}
                           PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
  target_compile_options(${PROJECT_NAME} PRIVATE /W4)
else()
  target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra)
endif()

# Public headers expose Qt, spdlog, and nlohmann_json types
target_link_libraries(
  ${PROJECT_NAME} PUBLIC spdlog::spdlog Qt6::Core Qt6::Widgets
                         nlohmann_json::nlohmann_json Threads::Threads)
