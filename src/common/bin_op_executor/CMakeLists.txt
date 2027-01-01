add_library(bin_op_executor STATIC bin_op_executor.cpp)
target_include_directories(bin_op_executor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(bin_op_executor PUBLIC common)
