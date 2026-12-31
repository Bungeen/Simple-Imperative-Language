add_library(ast_calls_stack STATIC calls_stack.cpp)
target_include_directories(ast_calls_stack PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ast_calls_stack PUBLIC common)
