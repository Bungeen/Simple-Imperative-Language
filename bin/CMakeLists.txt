add_executable(sil main.cpp)

target_include_directories(sil PRIVATE ${CMAKE_SOURCE_DIR}/src)

target_link_libraries(sil PRIVATE
    common
    ast
    json_parser
    ast_interpreter
    compiler
    vm
)
