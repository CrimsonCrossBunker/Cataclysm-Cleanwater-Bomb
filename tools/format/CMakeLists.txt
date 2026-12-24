include(ExternalProject)

add_executable(
        json_formatter
        format.cpp
        format_main.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/json.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/json_out.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/json_object.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/json_array.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/json_text_in.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/json_errors_read.cpp
        ${CMAKE_SOURCE_DIR}/src/domains/systems/wcwidth.cpp)

target_link_libraries(json_formatter PRIVATE flatbuffers)

add_definitions(-DCATA_IN_TOOL)

include_directories(${CMAKE_SOURCE_DIR}/src)
