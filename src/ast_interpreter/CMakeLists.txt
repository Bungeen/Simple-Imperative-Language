add_subdirectory(calls_stack)

add_library(ast_interpreter STATIC
    interpreter.cpp
    interpreter.h
)
target_include_directories(ast_interpreter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ast_interpreter PUBLIC
    common
    bin_op_executor
    value_io
    ast
    ast_calls_stack
)
