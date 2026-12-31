add_library(vm_calls_stack STATIC calls_stack.cpp)
target_include_directories(vm_calls_stack PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)
target_link_libraries(vm_calls_stack PUBLIC common)
