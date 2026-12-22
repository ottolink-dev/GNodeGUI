find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(test_edit_requests main.cpp)
target_include_directories(test_edit_requests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(test_edit_requests PRIVATE gnodegui Qt6::Test)
set_property(TARGET test_edit_requests PROPERTY AUTOMOC ON)
add_test(NAME graph_edit_requests COMMAND test_edit_requests)
set_tests_properties(graph_edit_requests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
