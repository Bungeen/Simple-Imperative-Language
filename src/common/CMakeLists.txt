add_library(common INTERFACE)
target_include_directories(common INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/io_providers
)

add_subdirectory(bin_op_executor)
add_subdirectory(value_io)
