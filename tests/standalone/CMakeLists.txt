cmake_minimum_required(VERSION 3.20)
project(CCBStandaloneTests LANGUAGES CXX)

# These targets link actual production sources without initializing game data
# or building the full engine. They supplement native integration acceptance.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_program(CCB_TEST_CCACHE ccache)
if(CCB_TEST_CCACHE)
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CCB_TEST_CCACHE}")
endif()
enable_testing()
if(MSVC)
    add_compile_options(/UNDEBUG)
else()
    add_compile_options(-UNDEBUG)
endif()

get_filename_component(CCB_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
include_directories("${CCB_ROOT}/src/domains/systems")
add_executable(input_replay_test
    input_replay_test.cpp
    "${CCB_ROOT}/src/session/input_replay.cpp"
    "${CCB_ROOT}/src/sim/session/legacy_runtime_bridge.cpp"
    "${CCB_ROOT}/src/domains/character/player_identity.cpp"
    "${CCB_ROOT}/src/domains/systems/identity_random.cpp"
    "${CCB_ROOT}/src/domains/systems/cached_options.cpp")
target_include_directories(input_replay_test PRIVATE "${CCB_ROOT}/src")
target_include_directories(input_replay_test SYSTEM PRIVATE "${CCB_ROOT}/src/third-party")
add_test(NAME input_replay_protocol COMMAND input_replay_test)

find_package(Threads REQUIRED)
add_executable(compute_resources_test
    compute_resources_test.cpp
    "${CCB_ROOT}/src/session/thread_pool.cpp"
    "${CCB_ROOT}/src/session/compute_budget.cpp"
    "${CCB_ROOT}/src/domains/systems/string_id.cpp"
    "${CCB_ROOT}/src/session/opaque_sync.cpp")
target_include_directories(compute_resources_test PRIVATE "${CCB_ROOT}/src")
target_link_libraries(compute_resources_test PRIVATE Threads::Threads)
add_test(NAME compute_resources COMMAND compute_resources_test)
set_tests_properties(compute_resources PROPERTIES TIMEOUT 30)

# The allocation override uses posix_memalign. Keep this fault-injection driver
# separate from native test binaries and from Windows builds.
if(UNIX)
    add_executable(ai_reachability_fault_test
        ai_reachability_fault_test.cpp
        "${CCB_ROOT}/src/session/ai_reachability.cpp"
        "${CCB_ROOT}/src/session/thread_pool.cpp"
        "${CCB_ROOT}/src/session/compute_budget.cpp"
        "${CCB_ROOT}/src/sim/session/sim_ui_marshal_port.cpp"
        "${CCB_ROOT}/src/domains/systems/string_id.cpp"
        "${CCB_ROOT}/src/session/opaque_sync.cpp")
    target_include_directories(ai_reachability_fault_test PRIVATE "${CCB_ROOT}/src")
    target_include_directories(ai_reachability_fault_test SYSTEM PRIVATE
        "${CCB_ROOT}/src/third-party")
    target_link_libraries(ai_reachability_fault_test PRIVATE Threads::Threads)
    add_test(NAME ai_reachability_fault COMMAND ai_reachability_fault_test)
    set_tests_properties(ai_reachability_fault PROPERTIES TIMEOUT 30)
endif()

add_executable(arch_foundation_test
    arch_foundation_test.cpp
    "${CCB_ROOT}/src/sim/control/player_control_modes.cpp"
    "${CCB_ROOT}/src/sim/control/prompt_queue.cpp")
target_include_directories(arch_foundation_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME arch_foundation COMMAND arch_foundation_test)

add_executable(stats_watcher_set_test stats_watcher_set_test.cpp)
target_include_directories(stats_watcher_set_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME stats_watcher_set COMMAND stats_watcher_set_test)

add_executable(protocol_contracts_test
    protocol_contracts_test.cpp)
target_include_directories(protocol_contracts_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME protocol_contracts COMMAND protocol_contracts_test)

add_executable(player_control_modes_test
    player_control_modes_test.cpp
    "${CCB_ROOT}/src/sim/control/player_control_modes.cpp"
    "${CCB_ROOT}/src/sim/control/prompt_queue.cpp")
target_include_directories(player_control_modes_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME player_control_modes COMMAND player_control_modes_test)

add_executable(sim_items_test
    sim_items_test.cpp
    "${CCB_ROOT}/src/sim/items/item_ops.cpp"
    "${CCB_ROOT}/src/sim/control/prompt_queue.cpp")
target_include_directories(sim_items_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME sim_items COMMAND sim_items_test)

add_executable(sim_combat_test
    sim_combat_test.cpp
    "${CCB_ROOT}/src/sim/combat/combat_ops.cpp"
    "${CCB_ROOT}/src/sim/creatures/body/creature_body_port.cpp")
target_include_directories(sim_combat_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME sim_combat COMMAND sim_combat_test)

add_executable(combat_pipeline_test
    combat_pipeline_test.cpp
    "${CCB_ROOT}/src/sim/combat/combat_pipeline.cpp")
target_include_directories(combat_pipeline_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME combat_pipeline COMMAND combat_pipeline_test)

add_executable(field_rule_registry_test
    field_rule_registry_test.cpp
    "${CCB_ROOT}/src/sim/map/field_rule_registry.cpp")
target_include_directories(field_rule_registry_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME field_rule_registry COMMAND field_rule_registry_test)

add_executable(periodic_effect_engine_test
    periodic_effect_engine_test.cpp
    "${CCB_ROOT}/src/sim/effects/periodic_effect_engine.cpp")
target_include_directories(periodic_effect_engine_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME periodic_effect_engine COMMAND periodic_effect_engine_test)

add_executable(inventory_transaction_test
    inventory_transaction_test.cpp
    "${CCB_ROOT}/src/sim/items/inventory_transaction.cpp")
target_include_directories(inventory_transaction_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME inventory_transaction COMMAND inventory_transaction_test)

add_executable(item_finalize_pipeline_test
    item_finalize_pipeline_test.cpp
    "${CCB_ROOT}/src/sim/items/item_finalize_pipeline.cpp")
target_include_directories(item_finalize_pipeline_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME item_finalize_pipeline COMMAND item_finalize_pipeline_test)

add_executable(ai_planner_test
    ai_planner_test.cpp
    "${CCB_ROOT}/src/sim/creatures/ai_planner.cpp"
    "${CCB_ROOT}/src/protocol/command.cpp")
target_include_directories(ai_planner_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME ai_planner COMMAND ai_planner_test)

add_executable(behavior_primitives_test
    behavior_primitives_test.cpp
    "${CCB_ROOT}/src/sim/behaviors/behavior_primitives.cpp")
target_include_directories(behavior_primitives_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME behavior_primitives COMMAND behavior_primitives_test)

add_executable(domain_script_port_test
    domain_script_port_test.cpp
    "${CCB_ROOT}/src/protocol/command.cpp"
    "${CCB_ROOT}/src/protocol/command_json.cpp"
    "${CCB_ROOT}/src/protocol/command_json_ext.cpp"
    "${CCB_ROOT}/src/protocol/command_json_writer.cpp"
    "${CCB_ROOT}/src/sim/world/choice_session.cpp"
    "${CCB_ROOT}/src/sim/world/command_dispatcher.cpp"
    "${CCB_ROOT}/src/sim/world/world_runtime.cpp"
    "${CCB_ROOT}/src/sim/session/sim_ui_marshal_port.cpp"
    "${CCB_ROOT}/src/sim/world/turn_scheduler.cpp"
    "${CCB_ROOT}/src/sim/world/simulation_region.cpp"
    "${CCB_ROOT}/src/sim/world/content_database.cpp"
    "${CCB_ROOT}/src/sim/world/sim_config.cpp"
    "${CCB_ROOT}/src/sim/world/world_mutation_log.cpp"
    "${CCB_ROOT}/src/sim/world/message_sink.cpp"
    "${CCB_ROOT}/src/sim/scripting/domain_script_port.cpp"
    "${CCB_ROOT}/src/sim/scripting/domain_script_port_ext.cpp"
    "${CCB_ROOT}/src/sim/scripting/domain_script_port_husbandry.cpp"
    "${CCB_ROOT}/src/sim/scripting/script_hook_registry.cpp"
    "${CCB_ROOT}/src/session/opaque_sync.cpp"
    "${CCB_ROOT}/src/session/thread_pool.cpp")
target_include_directories(domain_script_port_test PRIVATE "${CCB_ROOT}/src")
target_link_libraries(domain_script_port_test PRIVATE Threads::Threads)
add_test(NAME domain_script_port COMMAND domain_script_port_test)

add_executable(sim_world_act_test
    sim_world_act_test.cpp
    "${CCB_ROOT}/src/sim/map/tile_ops.cpp"
    "${CCB_ROOT}/src/sim/crafting/craft_ops.cpp"
    "${CCB_ROOT}/src/sim/control/prompt_queue.cpp")
target_include_directories(sim_world_act_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME sim_world_act COMMAND sim_world_act_test)

add_executable(sim_creatures_test
    sim_creatures_test.cpp
    "${CCB_ROOT}/src/sim/actors/actor_capabilities.cpp"
    "${CCB_ROOT}/src/sim/creatures/ai_orders.cpp"
    "${CCB_ROOT}/src/sim/creatures/dialogue_ops.cpp"
    "${CCB_ROOT}/src/sim/vehicles/vehicle_ops.cpp"
    "${CCB_ROOT}/src/sim/world/world_mutation_log.cpp")
target_include_directories(sim_creatures_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME sim_creatures COMMAND sim_creatures_test)

add_executable(ui_prompt_hook_test
    ui_prompt_hook_test.cpp
    "${CCB_ROOT}/src/legacy_frontends/ui_prompt_hook.cpp"
    "${CCB_ROOT}/src/sim/prompts/prompt_port_registry.cpp"
    "${CCB_ROOT}/src/sim/session/sim_ui_marshal_port.cpp")
target_include_directories(ui_prompt_hook_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME ui_prompt_hook COMMAND ui_prompt_hook_test)

add_executable(zeus_inspect_test
    zeus_inspect_test.cpp
    "${CCB_ROOT}/src/sim/inspect/inspector.cpp"
    "${CCB_ROOT}/src/sim/control/player_control_modes.cpp"
    "${CCB_ROOT}/src/sim/control/prompt_queue.cpp")
target_include_directories(zeus_inspect_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME zeus_inspect COMMAND zeus_inspect_test)

add_executable(zeus_world_edit_test
    zeus_world_edit_test.cpp
    "${CCB_ROOT}/src/sim/inspect/inspector.cpp"
    "${CCB_ROOT}/src/sim/world/undo_stack.cpp"
    "${CCB_ROOT}/src/sim/world/blueprint.cpp"
    "${CCB_ROOT}/src/sim/world/component_codec.cpp"
    "${CCB_ROOT}/src/sim/world/zeus_executor.cpp"
    "${CCB_ROOT}/src/sim/control/player_control_modes.cpp"
    "${CCB_ROOT}/src/sim/control/prompt_queue.cpp")
target_include_directories(zeus_world_edit_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME zeus_world_edit COMMAND zeus_world_edit_test)

add_executable(sim_session_test
    sim_session_test.cpp
    "${CCB_ROOT}/src/sim/session/sim_session.cpp"
    "${CCB_ROOT}/src/sim/control/player_control_modes.cpp"
    "${CCB_ROOT}/src/sim/control/prompt_queue.cpp"
    "${CCB_ROOT}/src/sim/inspect/inspector.cpp"
    "${CCB_ROOT}/src/sim/world/undo_stack.cpp"
    "${CCB_ROOT}/src/sim/world/blueprint.cpp"
    "${CCB_ROOT}/src/sim/world/component_codec.cpp"
    "${CCB_ROOT}/src/sim/world/zeus_executor.cpp")
target_include_directories(sim_session_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME sim_session COMMAND sim_session_test)

add_executable(world_runtime_test
    world_runtime_test.cpp
    "${CCB_ROOT}/src/protocol/command.cpp"
    "${CCB_ROOT}/src/protocol/command_json.cpp"
    "${CCB_ROOT}/src/protocol/command_json_ext.cpp"
    "${CCB_ROOT}/src/protocol/command_json_writer.cpp"
    "${CCB_ROOT}/src/sim/world/choice_session.cpp"
    "${CCB_ROOT}/src/sim/world/command_dispatcher.cpp"
    "${CCB_ROOT}/src/sim/world/world_runtime.cpp"
    "${CCB_ROOT}/src/sim/session/sim_ui_marshal_port.cpp"
    "${CCB_ROOT}/src/sim/world/turn_scheduler.cpp"
    "${CCB_ROOT}/src/sim/world/simulation_region.cpp"
    "${CCB_ROOT}/src/sim/world/content_database.cpp"
    "${CCB_ROOT}/src/sim/world/sim_config.cpp"
    "${CCB_ROOT}/src/sim/world/world_mutation_log.cpp"
    "${CCB_ROOT}/src/sim/world/message_sink.cpp"
    "${CCB_ROOT}/src/sim/scripting/script_hook_registry.cpp"
    "${CCB_ROOT}/src/session/opaque_sync.cpp"
    "${CCB_ROOT}/src/session/thread_pool.cpp")
target_include_directories(world_runtime_test PRIVATE "${CCB_ROOT}/src")
target_link_libraries(world_runtime_test PRIVATE Threads::Threads)
add_test(NAME world_runtime COMMAND world_runtime_test)

add_executable(command_framework_test
    command_framework_test.cpp
    "${CCB_ROOT}/src/protocol/command.cpp"
    "${CCB_ROOT}/src/protocol/command_json.cpp"
    "${CCB_ROOT}/src/protocol/command_json_ext.cpp"
    "${CCB_ROOT}/src/protocol/command_json_writer.cpp"
    "${CCB_ROOT}/src/sim/world/choice_session.cpp"
    "${CCB_ROOT}/src/sim/world/command_dispatcher.cpp"
    "${CCB_ROOT}/src/sim/world/world_runtime.cpp"
    "${CCB_ROOT}/src/sim/session/sim_ui_marshal_port.cpp"
    "${CCB_ROOT}/src/sim/world/turn_scheduler.cpp"
    "${CCB_ROOT}/src/sim/world/simulation_region.cpp"
    "${CCB_ROOT}/src/sim/world/content_database.cpp"
    "${CCB_ROOT}/src/sim/world/sim_config.cpp"
    "${CCB_ROOT}/src/sim/world/world_mutation_log.cpp"
    "${CCB_ROOT}/src/sim/world/message_sink.cpp"
    "${CCB_ROOT}/src/sim/scripting/script_hook_registry.cpp"
    "${CCB_ROOT}/src/session/opaque_sync.cpp"
    "${CCB_ROOT}/src/session/thread_pool.cpp")
target_include_directories(command_framework_test PRIVATE "${CCB_ROOT}/src")
target_link_libraries(command_framework_test PRIVATE Threads::Threads)
add_test(NAME command_framework COMMAND command_framework_test)

add_executable(world_mutation_log_test
    world_mutation_log_test.cpp
    "${CCB_ROOT}/src/sim/world/world_mutation_log.cpp"
    "${CCB_ROOT}/src/sim/world/message_sink.cpp")
target_include_directories(world_mutation_log_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME world_mutation_log COMMAND world_mutation_log_test)

add_executable(modifier_stack_test
    modifier_stack_test.cpp
    "${CCB_ROOT}/src/sim/stats/modifier_stack.cpp"
    "${CCB_ROOT}/src/sim/actors/actor_capabilities.cpp")
target_include_directories(modifier_stack_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME modifier_stack COMMAND modifier_stack_test)

add_executable(sim_prompts_test
    sim_prompts_test.cpp
    "${CCB_ROOT}/src/sim/prompts/prompt_port_registry.cpp"
    "${CCB_ROOT}/src/sim/session/sim_ui_marshal_port.cpp"
    "${CCB_ROOT}/src/sim/prompts/prompt_ports_dispatch.cpp"
    "${CCB_ROOT}/src/sim/prompts/item_iexamine_prompt_dispatch.cpp"
    "${CCB_ROOT}/src/sim/prompts/dialogue_prompt_dispatch.cpp"
    "${CCB_ROOT}/src/sim/prompts/gameplay_prompt_dispatch.cpp"
    "${CCB_ROOT}/src/sim/prompts/gameplay_bridge_dispatch.cpp"
    "${CCB_ROOT}/src/sim/prompts/camp_mission_prompt_dispatch.cpp"
    "${CCB_ROOT}/src/sim/prompts/scripting_prompt_dispatch.cpp"
    "${CCB_ROOT}/src/sim/prompts/inventory_prompt_dispatch.cpp"
    "${CCB_ROOT}/src/sim/prompts/vehicle_map_prompt_dispatch.cpp"
    "${CCB_ROOT}/src/sim/prompts/session_prompt_dispatch.cpp")
target_include_directories(sim_prompts_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME sim_prompts COMMAND sim_prompts_test)

add_executable(sim_session_ports_test
    sim_session_ports_test.cpp
    "${CCB_ROOT}/src/sim/prompts/prompt_port_registry.cpp"
    "${CCB_ROOT}/src/sim/session/sim_ui_marshal_port.cpp"
    "${CCB_ROOT}/src/sim/prompts/session_prompt_dispatch.cpp"
    "${CCB_ROOT}/src/sim/session/viewport_presentation_port.cpp"
    "${CCB_ROOT}/src/sim/session/viewport_presentation_port_audio.cpp"
    "${CCB_ROOT}/src/sim/session/legacy_runtime_bridge.cpp")
target_include_directories(sim_session_ports_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME sim_session_ports COMMAND sim_session_ports_test)

# R-Plan v2.2 §4.9 #5 link probe: links ALL pure L0/L1 core/protocol/sim sources
# and non-popup defaults with ZERO src/legacy_frontends/ files and ZERO UI libs.
file(GLOB_RECURSE CCB_STANDALONE_CORE_SOURCES CONFIGURE_DEPENDS
    "${CCB_ROOT}/src/core/*.cpp")
file(GLOB_RECURSE CCB_STANDALONE_PROTOCOL_SOURCES CONFIGURE_DEPENDS
    "${CCB_ROOT}/src/protocol/*.cpp")
file(GLOB_RECURSE CCB_STANDALONE_SIM_SOURCES CONFIGURE_DEPENDS
    "${CCB_ROOT}/src/sim/*.cpp")
add_executable(sim_link_probe_test
    sim_link_probe_test.cpp
    ${CCB_STANDALONE_CORE_SOURCES}
    ${CCB_STANDALONE_PROTOCOL_SOURCES}
    ${CCB_STANDALONE_SIM_SOURCES}
    "${CCB_ROOT}/src/session/opaque_sync.cpp"
    "${CCB_ROOT}/src/session/thread_pool.cpp")
target_include_directories(sim_link_probe_test PRIVATE "${CCB_ROOT}/src")
target_compile_definitions(sim_link_probe_test PRIVATE CCB_DISABLE_SNMALLOC=1)
target_link_libraries(sim_link_probe_test PRIVATE Threads::Threads)
add_test(NAME sim_link_probe COMMAND sim_link_probe_test)

# Phase 7 full-SIM probe switch (domains + activities + root SIM, zero legacy_frontends).
option(CCB_STANDALONE_FULL_SIM_PROBE
    "Attempt linking all SIM domains/activities into sim_full_link_probe without legacy_frontends"
    OFF)
if(CCB_STANDALONE_FULL_SIM_PROBE)
    file(GLOB_RECURSE CCB_STANDALONE_DOMAIN_SOURCES CONFIGURE_DEPENDS
        "${CCB_ROOT}/src/domains/*.cpp"
        "${CCB_ROOT}/src/activities/*.cpp")
    add_executable(sim_full_link_probe EXCLUDE_FROM_ALL
        sim_link_probe_test.cpp
        ${CCB_STANDALONE_CORE_SOURCES}
        ${CCB_STANDALONE_PROTOCOL_SOURCES}
        ${CCB_STANDALONE_SIM_SOURCES}
        ${CCB_STANDALONE_DOMAIN_SOURCES}
        "${CCB_ROOT}/src/session/opaque_sync.cpp"
        "${CCB_ROOT}/src/session/thread_pool.cpp")
    target_include_directories(sim_full_link_probe PRIVATE "${CCB_ROOT}/src")
    target_include_directories(sim_full_link_probe SYSTEM PRIVATE "${CCB_ROOT}/src/third-party")
    target_compile_definitions(sim_full_link_probe PRIVATE CCB_DISABLE_SNMALLOC=1)
    target_link_libraries(sim_full_link_probe PRIVATE Threads::Threads)
endif()

add_executable(world_runtime_isolation_test
    world_runtime_isolation_test.cpp
    "${CCB_ROOT}/src/protocol/command.cpp"
    "${CCB_ROOT}/src/protocol/command_json.cpp"
    "${CCB_ROOT}/src/protocol/command_json_ext.cpp"
    "${CCB_ROOT}/src/protocol/command_json_writer.cpp"
    "${CCB_ROOT}/src/sim/world/choice_session.cpp"
    "${CCB_ROOT}/src/sim/world/command_dispatcher.cpp"
    "${CCB_ROOT}/src/sim/world/world_runtime.cpp"
    "${CCB_ROOT}/src/sim/session/sim_ui_marshal_port.cpp"
    "${CCB_ROOT}/src/sim/world/turn_scheduler.cpp"
    "${CCB_ROOT}/src/sim/world/simulation_region.cpp"
    "${CCB_ROOT}/src/sim/world/content_database.cpp"
    "${CCB_ROOT}/src/sim/world/sim_config.cpp"
    "${CCB_ROOT}/src/sim/world/world_mutation_log.cpp"
    "${CCB_ROOT}/src/sim/world/message_sink.cpp"
    "${CCB_ROOT}/src/sim/scripting/domain_script_port.cpp"
    "${CCB_ROOT}/src/sim/scripting/domain_script_port_ext.cpp"
    "${CCB_ROOT}/src/sim/scripting/domain_script_port_husbandry.cpp"
    "${CCB_ROOT}/src/sim/scripting/script_hook_registry.cpp"
    "${CCB_ROOT}/src/session/opaque_sync.cpp"
    "${CCB_ROOT}/src/session/thread_pool.cpp")
target_include_directories(world_runtime_isolation_test PRIVATE "${CCB_ROOT}/src")
target_link_libraries(world_runtime_isolation_test PRIVATE Threads::Threads)
add_test(NAME world_runtime_isolation COMMAND world_runtime_isolation_test)

add_executable(component_codec_test
    component_codec_test.cpp
    "${CCB_ROOT}/src/sim/inspect/inspector.cpp"
    "${CCB_ROOT}/src/sim/world/blueprint.cpp"
    "${CCB_ROOT}/src/sim/world/component_codec.cpp"
    "${CCB_ROOT}/src/sim/world/undo_stack.cpp"
    "${CCB_ROOT}/src/sim/world/zeus_executor.cpp")
target_include_directories(component_codec_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME component_codec COMMAND component_codec_test)

add_executable(monster_motion_kernel_test
    monster_motion_test.cpp
    "${CCB_ROOT}/tests/monster_motion_profile_test.cpp"
    "${CCB_ROOT}/tests/monster_batch_policy_test.cpp"
    "${CCB_ROOT}/tests/monster_disposition_test.cpp"
    "${CCB_ROOT}/tests/route_snapshot_test.cpp"
    "${CCB_ROOT}/tests/monster_scent_search_test.cpp"
    "${CCB_ROOT}/tests/monster_candidate_reuse_test.cpp"
    "${CCB_ROOT}/src/domains/map/route_snapshot.cpp"
    "${CCB_ROOT}/src/domains/creatures/monster_scent_search.cpp"
    "${CCB_ROOT}/src/session/monster_target_candidates.cpp"
    "${CCB_ROOT}/src/session/thread_pool.cpp"
    "${CCB_ROOT}/src/session/compute_budget.cpp")
target_include_directories(monster_motion_kernel_test PRIVATE "${CCB_ROOT}/src" "${CCB_ROOT}/tests")
target_include_directories(monster_motion_kernel_test SYSTEM PRIVATE "${CCB_ROOT}/src/third-party")
target_link_libraries(monster_motion_kernel_test PRIVATE Threads::Threads)
add_test(NAME monster_motion_kernels COMMAND monster_motion_kernel_test)
set_tests_properties(monster_motion_kernels PROPERTIES TIMEOUT 30)

add_executable(stage5b_isolation_test
    stage5b_isolation_test.cpp
    "${CCB_ROOT}/src/protocol/command.cpp"
    "${CCB_ROOT}/src/protocol/command_json.cpp"
    "${CCB_ROOT}/src/protocol/command_json_ext.cpp"
    "${CCB_ROOT}/src/protocol/command_json_writer.cpp"
    "${CCB_ROOT}/src/sim/world/choice_session.cpp"
    "${CCB_ROOT}/src/sim/world/command_dispatcher.cpp"
    "${CCB_ROOT}/src/sim/world/component_codec.cpp"
    "${CCB_ROOT}/src/sim/world/world_runtime.cpp"
    "${CCB_ROOT}/src/sim/session/sim_ui_marshal_port.cpp"
    "${CCB_ROOT}/src/sim/world/turn_scheduler.cpp"
    "${CCB_ROOT}/src/sim/world/simulation_region.cpp"
    "${CCB_ROOT}/src/sim/world/content_database.cpp"
    "${CCB_ROOT}/src/sim/world/sim_config.cpp"
    "${CCB_ROOT}/src/sim/world/world_mutation_log.cpp"
    "${CCB_ROOT}/src/sim/world/message_sink.cpp"
    "${CCB_ROOT}/src/sim/scripting/domain_script_port.cpp"
    "${CCB_ROOT}/src/sim/scripting/domain_script_port_ext.cpp"
    "${CCB_ROOT}/src/sim/scripting/domain_script_port_husbandry.cpp"
    "${CCB_ROOT}/src/sim/scripting/script_hook_registry.cpp"
    "${CCB_ROOT}/src/session/opaque_sync.cpp"
    "${CCB_ROOT}/src/session/thread_pool.cpp")
target_include_directories(stage5b_isolation_test PRIVATE "${CCB_ROOT}/src")
target_link_libraries(stage5b_isolation_test PRIVATE Threads::Threads)
add_test(NAME stage5b_isolation COMMAND stage5b_isolation_test)

add_executable(async_save_writer_test
    async_save_writer_test.cpp
    "${CCB_ROOT}/src/sim/session/save_writer_port.cpp"
    "${CCB_ROOT}/src/sim/prompts/prompt_port_registry.cpp"
    "${CCB_ROOT}/src/protocol/command.cpp"
    "${CCB_ROOT}/src/protocol/command_json.cpp"
    "${CCB_ROOT}/src/protocol/command_json_ext.cpp"
    "${CCB_ROOT}/src/protocol/command_json_writer.cpp"
    "${CCB_ROOT}/src/sim/world/choice_session.cpp"
    "${CCB_ROOT}/src/sim/world/command_dispatcher.cpp"
    "${CCB_ROOT}/src/sim/world/component_codec.cpp"
    "${CCB_ROOT}/src/sim/world/world_runtime.cpp"
    "${CCB_ROOT}/src/sim/session/sim_ui_marshal_port.cpp"
    "${CCB_ROOT}/src/sim/world/turn_scheduler.cpp"
    "${CCB_ROOT}/src/sim/world/simulation_region.cpp"
    "${CCB_ROOT}/src/sim/world/content_database.cpp"
    "${CCB_ROOT}/src/sim/world/sim_config.cpp"
    "${CCB_ROOT}/src/sim/world/world_mutation_log.cpp"
    "${CCB_ROOT}/src/sim/world/message_sink.cpp"
    "${CCB_ROOT}/src/sim/scripting/domain_script_port.cpp"
    "${CCB_ROOT}/src/sim/scripting/domain_script_port_ext.cpp"
    "${CCB_ROOT}/src/sim/scripting/domain_script_port_husbandry.cpp"
    "${CCB_ROOT}/src/sim/scripting/script_hook_registry.cpp"
    "${CCB_ROOT}/src/session/opaque_sync.cpp"
    "${CCB_ROOT}/src/session/thread_pool.cpp")
target_include_directories(async_save_writer_test PRIVATE "${CCB_ROOT}/src")
target_link_libraries(async_save_writer_test PRIVATE Threads::Threads)
add_test(NAME async_save_writer COMMAND async_save_writer_test)
set_tests_properties(async_save_writer PROPERTIES TIMEOUT 15)

add_executable(render_snapshot_channel_test
    render_snapshot_channel_test.cpp)
target_include_directories(render_snapshot_channel_test PRIVATE "${CCB_ROOT}/src")
target_link_libraries(render_snapshot_channel_test PRIVATE Threads::Threads)
add_test(NAME render_snapshot_channel COMMAND render_snapshot_channel_test)
set_tests_properties(render_snapshot_channel PROPERTIES TIMEOUT 30)

add_executable(sim_thread_bridge_test
    sim_thread_bridge_test.cpp
    "${CCB_ROOT}/src/sim/session/sim_ui_marshal_port.cpp"
    "${CCB_ROOT}/src/session/sim_thread_bridge.cpp"
    "${CCB_ROOT}/src/session/sim_thread_runner.cpp")
target_include_directories(sim_thread_bridge_test PRIVATE "${CCB_ROOT}/src")
target_link_libraries(sim_thread_bridge_test PRIVATE Threads::Threads)
if(WIN32)
    target_link_libraries(sim_thread_bridge_test PRIVATE winmm)
endif()
add_test(NAME sim_thread_bridge COMMAND sim_thread_bridge_test)
set_tests_properties(sim_thread_bridge PROPERTIES TIMEOUT 30)

add_executable(dedicated_server_contracts_test
    dedicated_server_contracts_test.cpp
    "${CCB_ROOT}/src/session/dedicated_server_config.cpp")
target_include_directories(dedicated_server_contracts_test PRIVATE "${CCB_ROOT}/src")
add_test(NAME dedicated_server_contracts COMMAND dedicated_server_contracts_test)
