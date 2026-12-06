include(ExternalProject)

add_executable(
        json_formatter
        format.cpp
        format_main.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/json.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/json_split_object.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/json_split_array.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/json_split_text_in.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/json_split_errors_read.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/wcwidth.cpp)

target_link_libraries(json_formatter PRIVATE flatbuffers)

add_definitions(-DCATA_IN_TOOL)

include_directories(${CMAKE_SOURCE_DIR}/src)

