add_library(value_io STATIC value_io.cpp)
target_include_directories(value_io PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(value_io PUBLIC common)
