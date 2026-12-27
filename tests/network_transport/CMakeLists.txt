cmake_minimum_required(VERSION 3.20)
project(ccb_network_transport_tests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
get_filename_component(CCB_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
find_package(Threads REQUIRED)
find_library(ZSTD_LIBRARY zstd REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
option(CCB_NETWORK_BUILD_COOP_RUNTIME "Build Rust co-op FFI runtime beside network_harness" ON)
add_executable(network_harness harness.cpp runtime_context_test.cpp
    ${CCB_ROOT}/src/session/multiplayer/mp_server.cpp
    ${CCB_ROOT}/src/session/multiplayer/mp_server_handshake.cpp
    ${CCB_ROOT}/src/session/multiplayer/mp_client_conn.cpp
    ${CCB_ROOT}/src/session/multiplayer/mp_renet_transport.cpp
    ${CCB_ROOT}/src/session/multiplayer/mp_renet_transport_sync.cpp
    ${CCB_ROOT}/src/session/multiplayer/mp_renet_loader.cpp
    ${CCB_ROOT}/src/session/multiplayer/mp_protocol.cpp
    ${CCB_ROOT}/src/session/multiplayer/mp_protocol_choice.cpp
    ${CCB_ROOT}/src/protocol/command.cpp
    ${CCB_ROOT}/src/domains/character/player_identity.cpp
    ${CCB_ROOT}/src/domains/systems/identity_random.cpp
    ${CCB_ROOT}/src/domains/game/world_identity.cpp
    ${CCB_ROOT}/src/domains/systems/json.cpp
    ${CCB_ROOT}/src/domains/systems/json_out.cpp
    ${CCB_ROOT}/src/domains/systems/json_object.cpp
    ${CCB_ROOT}/src/domains/systems/json_array.cpp
    ${CCB_ROOT}/src/domains/systems/json_text_in.cpp
    ${CCB_ROOT}/src/domains/systems/json_errors_read.cpp
    ${CCB_ROOT}/src/domains/systems/wcwidth.cpp)
target_compile_definitions(network_harness PRIVATE CATA_IN_TOOL)
target_include_directories(network_harness PRIVATE ${CCB_ROOT}/src ${CCB_ROOT}/src/domains/systems)
target_include_directories(network_harness SYSTEM PRIVATE ${CCB_ROOT}/src/third-party
    ${CCB_ROOT}/src/third-party/asio/asio/include)
target_link_libraries(network_harness PRIVATE Threads::Threads ${CMAKE_DL_LIBS} ${ZSTD_LIBRARY})
if(CCB_NETWORK_BUILD_COOP_RUNTIME)
    add_custom_target(network_harness_coop_runtime
        COMMAND ${Python3_EXECUTABLE} ${CCB_ROOT}/build-scripts/build-coop-runtime.py
            --profile release
            --target-dir "${CMAKE_BINARY_DIR}/coop-rust"
            --library-dir "$<TARGET_FILE_DIR:network_harness>"
        COMMENT "Building Rust co-op FFI runtime for network_harness"
        VERBATIM)
    add_dependencies(network_harness network_harness_coop_runtime)
endif()
enable_testing()
add_test(NAME protocol COMMAND network_harness unit)
add_executable(watchdog_test watchdog_test.cpp
    ${CCB_ROOT}/src/session/multiplayer/mp_apply_watchdog.cpp)
target_include_directories(watchdog_test PRIVATE ${CCB_ROOT}/src)
target_link_libraries(watchdog_test PRIVATE Threads::Threads)
add_test(NAME watchdog COMMAND watchdog_test)
set_tests_properties(watchdog PROPERTIES TIMEOUT 30)
add_library(incompatible_runtime SHARED incompatible_runtime.cpp)
set_target_properties(incompatible_runtime PROPERTIES OUTPUT_NAME ccb_bevy_ecs_coop
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bad-abi"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bad-abi")
add_test(NAME integration COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/run_integration.py $<TARGET_FILE:network_harness>
    --logs ${CMAKE_BINARY_DIR}/integration-logs
    --incompatible-library $<TARGET_FILE:incompatible_runtime>)
