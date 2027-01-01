add_subdirectory(calls_stack)

add_library(vm STATIC
    interpreter.cpp
    interpreter.h
)
target_include_directories(vm PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(vm PUBLIC
    common
    bin_op_executor
    value_io
    vm_calls_stack
)
