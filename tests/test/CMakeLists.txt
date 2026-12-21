add_executable(graph_viewer_demo main.cpp signal_signatures.cpp)
target_link_libraries(graph_viewer_demo PRIVATE gnodegui)
set_property(TARGET graph_viewer_demo PROPERTY AUTOMOC ON)
