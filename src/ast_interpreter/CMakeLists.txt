add_subdirectory(bin_op_executor)
add_subdirectory(calls_stack)

add_library(ast_interpreter STATIC
    interpreter.cpp
    interpreter.h
)

target_include_directories(ast_interpreter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ast_interpreter PUBLIC
    common
    ast
    ast_bin_op_executor
    ast_calls_stack
)
