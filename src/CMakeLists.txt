if (UNIX)
    set(CMAKE_CXX_VISIBILITY_PRESET hidden)
    set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
endif ()

include(${CMAKE_SOURCE_DIR}/CMakeModules/CoopRuntime.cmake)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/third-party)
if (CATA_ENABLE_LUA_PLATFORM)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/lua)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/sol)
endif()

# Configure a target's Lua Platform compile definition and optional runtime dependency.
function(configure_lua_platform TARGET)
    target_compile_definitions(${TARGET} PUBLIC
        CATA_ENABLE_LUA_PLATFORM=$<BOOL:${CATA_ENABLE_LUA_PLATFORM}>)
    if (CATA_ENABLE_LUA_PLATFORM)
        target_link_libraries(${TARGET} PUBLIC libsol)
    endif()
endfunction()

# Tracy profiler interface.  When TRACY=ON (root CMakeLists.txt), this carries
# the tracy include path and libTracyClient link to every -common object lib.
# When TRACY=OFF the target is not created and these lines are inert.
if (TRACY)
    add_library(cata_tracy INTERFACE)
    # SYSTEM: tracy is a third-party header library that uses C-style casts
    # internally; marking it SYSTEM suppresses -Wold-style-cast and similar
    # warnings from its headers (they are not actionable in our codebase).
    target_include_directories(cata_tracy SYSTEM INTERFACE ${TRACY_INCLUDE_DIR})
    target_link_libraries(cata_tracy INTERFACE ${TRACY_LIBRARY})
    # Tracy's on-demand capture uses dlopen on POSIX.
    if (UNIX AND NOT APPLE)
        target_link_libraries(cata_tracy INTERFACE ${CMAKE_DL_LIBS})
    endif()
endif()

set(MAIN_CPP ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp)
set(MESSAGES_CPP ${CMAKE_CURRENT_SOURCE_DIR}/domains/systems/messages.cpp)
set(HEADLESS_MAIN_CPP ${CMAKE_CURRENT_SOURCE_DIR}/session/headless_main.cpp)
set(SERVER_MAIN_CPP ${CMAKE_CURRENT_SOURCE_DIR}/session/server_main.cpp)
set(RESOURCE_RC ${CMAKE_CURRENT_SOURCE_DIR}/resource.rc)

if (WIN32)
    set(RSRC_RC_DEP "${CMAKE_SOURCE_DIR}/data/cataicon.ico")
    set(RSRC_RC_DEP "${RSRC_RC_DEP};${CMAKE_SOURCE_DIR}/data/application_manifest.xml")
    set_source_files_properties(
            ${RESOURCE_RC}
            PROPERTIES
            OBJECT_DEPENDS "${RSRC_RC_DEP}")
endif ()

file(GLOB ccb_root_sim_sources CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)

if (NOT WARN_STALE_DATA)
    set_source_files_properties(
        ${CMAKE_CURRENT_SOURCE_DIR}/domains/systems/flexbuffer_cache.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/domains/systems/options_reg_world.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/legacy_frontends/options.cpp
        PROPERTIES COMPILE_DEFINITIONS NO_STALE_DATA_WARN
    )
endif()

list(REMOVE_ITEM ccb_root_sim_sources ${MAIN_CPP} ${MESSAGES_CPP})

file(GLOB CATACLYSM_DDA_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/*.h)

find_package(Python3 COMPONENTS Interpreter REQUIRED)
file(GLOB_RECURSE BUILTIN_MOD_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/data/mods/**/modinfo.json
    ${CMAKE_SOURCE_DIR}/data/mods/*/main.lua
    ${CMAKE_SOURCE_DIR}/data/mods/*/mod.lua)
set(BUILTIN_MODS_HEADER ${CMAKE_CURRENT_BINARY_DIR}/builtin_mods_generated.h)
execute_process(
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/generate_builtin_mods.py
                --source ${CMAKE_SOURCE_DIR}/data/mods
                --output ${BUILTIN_MODS_HEADER}
        RESULT_VARIABLE BUILTIN_MODS_RESULT
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
if (NOT BUILTIN_MODS_RESULT STREQUAL "0")
    message(FATAL_ERROR "Failed to generate the built-in mod manifest")
endif()
add_custom_command(
        OUTPUT ${BUILTIN_MODS_HEADER}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/generate_builtin_mods.py
                --source ${CMAKE_SOURCE_DIR}/data/mods
                --output ${BUILTIN_MODS_HEADER}
        DEPENDS ${CMAKE_SOURCE_DIR}/tools/generate_builtin_mods.py
                ${CMAKE_SOURCE_DIR}/tools/bundled_mod_metadata.py
                ${CMAKE_SOURCE_DIR}/tools/lua_api/extract_translations.py
                ${BUILTIN_MOD_SOURCES}
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        VERBATIM)
add_custom_target(builtin_mod_manifest DEPENDS ${BUILTIN_MODS_HEADER})
list(APPEND CATACLYSM_DDA_HEADERS ${BUILTIN_MODS_HEADER})

# Get GIT version strings
add_custom_target(
        get_version
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/version.h
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

add_custom_command(
        OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/version.h
        COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/version.cmake
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

set(_CATA_ENABLE_PCH OFF)
if (CATA_PCH AND (CATA_PCH_ALLOW_WITH_COMPILE_COMMANDS OR NOT CMAKE_EXPORT_COMPILE_COMMANDS))
    set(_CATA_ENABLE_PCH ON)
endif ()

# Layered modular engine targets (enforces compile-time dependency boundaries:
# core <- protocol <- sim (+ domains + activities) <- scripting/session/frontends).
file(GLOB_RECURSE CCB_CORE_HEADERS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/core/*.h
    ${CMAKE_CURRENT_SOURCE_DIR}/core/*.hpp)
file(GLOB_RECURSE CCB_CORE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/core/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/*.c)
file(GLOB_RECURSE CCB_PROTOCOL_HEADERS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/protocol/*.h)
file(GLOB_RECURSE CCB_PROTOCOL_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/protocol/*.cpp)
file(GLOB_RECURSE CCB_SIM_HEADERS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/sim/*.h)
file(GLOB_RECURSE CCB_SIM_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/sim/*.cpp)
file(GLOB_RECURSE CCB_DOMAINS_HEADERS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/domains/*.h)
file(GLOB_RECURSE ccb_domains_sources CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/domains/*.cpp)
list(REMOVE_ITEM ccb_domains_sources ${MESSAGES_CPP})
file(GLOB_RECURSE CCB_ACTIVITIES_HEADERS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/activities/*.h)
file(GLOB_RECURSE ccb_activities_sources CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/activities/*.cpp)
file(GLOB_RECURSE CCB_SCRIPTING_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/*.cpp)
file(GLOB_RECURSE CCB_SCRIPTING_HEADERS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/*.h)
file(GLOB_RECURSE CCB_SESSION_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/session/*.cpp)
list(REMOVE_ITEM CCB_SESSION_SOURCES ${HEADLESS_MAIN_CPP} ${SERVER_MAIN_CPP})
file(GLOB_RECURSE CCB_HIGHER_MODULAR_HEADERS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/session/*.h
    ${CMAKE_CURRENT_SOURCE_DIR}/legacy_frontends/*.h)
file(GLOB_RECURSE CCB_LEGACY_FRONTEND_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/legacy_frontends/*.cpp)
set_source_files_properties(
    ${CCB_LEGACY_FRONTEND_SOURCES} ${MAIN_CPP}
    PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/legacy_frontends"
)

set(LUA_PLATFORM_ENABLED_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/hook_cli.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/hook_dispatch_engine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/hook_marshalling.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/hook_registry.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/hook_registry_api.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/hook_resolution.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/lua_content_registry_forwarders_entities.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/lua_content_registry_forwarders_world.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/lua_platform_dialogue.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/lua_platform_mapgen_dispatch.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/lua_platform_snapshots.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/lua_platform_registry.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/lua_platform_services.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/lua_platform_values.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/lua_script_hook_adapter_ext.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/loader/static_vehicles_powertrain.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/rt_hooks/platform_event_dispatch.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/rt_lifecycle/task_migration.cpp)
if (CATA_ENABLE_LUA_PLATFORM)
    list(REMOVE_ITEM CCB_SCRIPTING_SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/scripting/lua_platform/lua_platform_disabled.cpp)
else()
    list(REMOVE_ITEM CCB_SCRIPTING_SOURCES ${LUA_PLATFORM_ENABLED_SOURCES})
endif()

set(CATACLYSM_DDA_SOURCES
    ${CCB_SESSION_SOURCES}
    ${CCB_LEGACY_FRONTEND_SOURCES})
list(APPEND CATACLYSM_DDA_HEADERS ${CCB_HIGHER_MODULAR_HEADERS})

if (MSVC)
    set_source_files_properties(
        ${CMAKE_CURRENT_SOURCE_DIR}/domains/worldgen/mapgen.cpp
        PROPERTIES COMPILE_OPTIONS "/bigobj"
    )
endif()

add_library(ccb_core INTERFACE)
target_compile_features(ccb_core INTERFACE cxx_std_17)
target_include_directories(ccb_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

add_library(ccb_protocol INTERFACE)
target_link_libraries(ccb_protocol INTERFACE ccb_core)

add_library(ccb_sim STATIC
    ${CCB_CORE_SOURCES}
    ${CCB_PROTOCOL_SOURCES}
    ${CCB_SIM_SOURCES}
    ${ccb_domains_sources}
    ${ccb_activities_sources}
    ${ccb_root_sim_sources}
    ${CCB_CORE_HEADERS}
    ${CCB_PROTOCOL_HEADERS}
    ${CCB_SIM_HEADERS}
    ${CCB_DOMAINS_HEADERS}
    ${CCB_ACTIVITIES_HEADERS})
add_dependencies(ccb_sim builtin_mod_manifest get_version)
target_include_directories(ccb_sim PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(ccb_sim PUBLIC
    ccb_protocol
    flatbuffers
    fmt
    ghc-filesystem
    snmalloc
    zstd)
configure_lua_platform(ccb_sim)
if (TARGET ZLIB::ZLIB)
    target_link_libraries(ccb_sim PUBLIC ZLIB::ZLIB)
else()
    target_link_libraries(ccb_sim PUBLIC ${ZLIB_LIBRARIES})
endif()
if (LOCALIZE)
    target_include_directories(ccb_sim PUBLIC
        ${LIBINTL_INCLUDE_DIR}
        ${ICONV_INCLUDE_DIR})
    target_link_libraries(ccb_sim PUBLIC
        ${LIBINTL_LIBRARIES}
        ${ICONV_LIBRARIES})
endif()
if (CMAKE_USE_PTHREADS_INIT)
    target_compile_options(ccb_sim PUBLIC "-pthread")
endif()
if (CMAKE_THREAD_LIBS_INIT)
    target_link_libraries(ccb_sim PUBLIC ${CMAKE_THREAD_LIBS_INIT})
endif()
if (TARGET cata_tracy)
    target_link_libraries(ccb_sim PUBLIC cata_tracy)
endif()
if (TILES AND SOUND)
    set_property(
        SOURCE
            ${CMAKE_CURRENT_SOURCE_DIR}/domains/systems/options_data.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/domains/systems/sounds.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/domains/systems/sounds_audio.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/domains/systems/sounds_gameplay.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/domains/systems/sounds_sfx.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/domains/systems/sounds_vehicle_engine.cpp
        APPEND PROPERTY COMPILE_DEFINITIONS SDL_SOUND
    )
endif()
if (_CATA_ENABLE_PCH)
    target_precompile_headers(ccb_sim PRIVATE
        "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/pch/main-pch.hpp>")
endif ()

add_library(ccb_lua_platform STATIC
    ${CCB_SCRIPTING_SOURCES}
    ${CCB_SCRIPTING_HEADERS})
add_dependencies(ccb_lua_platform builtin_mod_manifest get_version)
target_include_directories(ccb_lua_platform PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(ccb_lua_platform PUBLIC third-party ccb_sim)
configure_lua_platform(ccb_lua_platform)
if (MSVC)
    target_compile_options(ccb_lua_platform PRIVATE
        /bigobj
        $<$<CONFIG:Release,MinSizeRel>:/O1>)
else ()
    target_compile_options(ccb_lua_platform PRIVATE
        $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:-Os>)
endif ()
if (_CATA_ENABLE_PCH)
    target_precompile_headers(ccb_lua_platform PRIVATE
        "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/pch/lua-platform-pch.hpp>")
endif ()
if (CATA_JOB_POOLS AND CMAKE_GENERATOR MATCHES "Ninja")
    set_target_properties(ccb_lua_platform PROPERTIES JOB_POOL_COMPILE heavy_compile)
    set_source_files_properties(
        ${CMAKE_CURRENT_SOURCE_DIR}/domains/worldgen/mapgen.cpp
        PROPERTIES JOB_POOL_COMPILE heavy_compile)
endif ()

# Build tiles version if requested
if (TILES)
    add_library(
            cataclysm-tiles-common OBJECT
            ${CATACLYSM_DDA_SOURCES}
            ${CATACLYSM_DDA_HEADERS})
    add_dependencies(cataclysm-tiles-common builtin_mod_manifest)
    target_include_directories(cataclysm-tiles-common PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
    target_include_directories(cataclysm-tiles-common INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

    target_link_libraries(cataclysm-tiles-common PUBLIC third-party ccb_lua_platform ccb_sim)
    configure_lua_platform(cataclysm-tiles-common)

    if (TARGET cata_tracy)
        target_link_libraries(cataclysm-tiles-common PUBLIC cata_tracy)
    endif()

    if (WIN32)
        add_definitions(-DUSE_WINMAIN)
        add_executable(
                cataclysm-tiles WIN32
                ${MAIN_CPP}
                ${MESSAGES_CPP}
                ${RESOURCE_RC})
        if (MSYS2)
            if (CATA_DEBUG_SYMBOLS OR CATA_MSYS2_SPLIT_DEBUG)
                set(_KEEP $<$<CONFIG:RelWithDebInfo,Debug>:objcopy
                --only-keep-debug
                $<TARGET_FILE:cataclysm-tiles>
                $<TARGET_FILE:cataclysm-tiles>.debug
                >)
                set(_STRIP $<$<CONFIG:RelWithDebInfo,Debug>:objcopy
                --strip-unneeded
                --add-gnu-debuglink=$<TARGET_FILE:cataclysm-tiles>.debug
                $<TARGET_FILE:cataclysm-tiles>
                >)
                add_custom_command(TARGET cataclysm-tiles POST_BUILD
                    COMMAND "${_KEEP}"
                    COMMAND "${_STRIP}"
                    COMMAND_EXPAND_LISTS
                )
            endif ()
        elseif (MSVC)
            # Use only our RT_MANIFEST from resource.rc
            target_link_options(cataclysm-tiles PRIVATE
                "LINKER:/MANIFEST:NO"
            )
        endif ()
    else ()
        add_executable(cataclysm-tiles
                ${MAIN_CPP}
                ${MESSAGES_CPP})
    endif ()

    add_dependencies(cataclysm-tiles-common get_version)

    target_link_libraries(cataclysm-tiles PRIVATE cataclysm-tiles-common)
    if (MSVC AND DEFINED CATA_MSVC_PGO_LINK_OPTIONS)
        target_link_options(cataclysm-tiles PRIVATE ${CATA_MSVC_PGO_LINK_OPTIONS})
    endif ()
    configure_coop_runtime(cataclysm-tiles cataclysm-tiles-common)
    target_compile_definitions(cataclysm-tiles-common PUBLIC TILES )
    if (_CATA_ENABLE_PCH)
        target_precompile_headers(cataclysm-tiles-common PRIVATE
            "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/pch/frontend-pch.hpp>")
    endif ()
    if (CATA_JOB_POOLS AND CMAKE_GENERATOR MATCHES "Ninja")
        set_target_properties(cataclysm-tiles PROPERTIES JOB_POOL_LINK link_pool)
    endif ()
    if (LOCALIZE)
        target_include_directories(cataclysm-tiles-common PUBLIC
                ${LIBINTL_INCLUDE_DIR}
                ${ICONV_INCLUDE_DIR})
        target_link_libraries(cataclysm-tiles-common PUBLIC
                ${LIBINTL_LIBRARIES}
                ${ICONV_LIBRARIES})
    endif ()

    if (CMAKE_USE_PTHREADS_INIT)
        target_compile_options(cataclysm-tiles-common PUBLIC "-pthread")
    endif ()

    if (CMAKE_THREAD_LIBS_INIT)
        target_link_libraries(cataclysm-tiles-common PUBLIC ${CMAKE_THREAD_LIBS_INIT})
    endif ()

    if (NOT DYNAMIC_LINKING)
        if (TARGET SDL3::SDL3-static)
            set(_SDL3 SDL3::SDL3-static)
        else ()
            set(_SDL3 SDL3::SDL3)
        endif ()
        if (TARGET SDL3_image::SDL3_image-static)
            set(_SDL3_IMAGE SDL3_image::SDL3_image-static)
        else ()
            set(_SDL3_IMAGE SDL3_image::SDL3_image)
        endif ()
        if (TARGET SDL3_ttf::SDL3_ttf-static)
            set(_SDL3_TTF SDL3_ttf::SDL3_ttf-static)
        else ()
            set(_SDL3_TTF SDL3_ttf::SDL3_ttf)
        endif ()
        target_link_libraries(cataclysm-tiles-common PUBLIC
            ${_SDL3}
            ${_SDL3_IMAGE}
            ${_SDL3_TTF}
        )
    else()
        target_link_libraries(cataclysm-tiles-common PUBLIC
            SDL3::SDL3
            SDL3_image::SDL3_image
            SDL3_ttf::SDL3_ttf
        )
    endif ()
    if (SOUND)
        if (NOT DYNAMIC_LINKING AND TARGET SDL3_mixer::SDL3_mixer-static)
            target_link_libraries(cataclysm-tiles-common PUBLIC
                SDL3_mixer::SDL3_mixer-static
            )
        else()
            target_link_libraries(cataclysm-tiles-common PUBLIC
                SDL3_mixer::SDL3_mixer
            )
        endif()
        target_compile_definitions(cataclysm-tiles-common PUBLIC SDL_SOUND)
    endif ()

    if (WIN32)
        # Global settings for Windows targets (at end)
        target_link_libraries(cataclysm-tiles-common PUBLIC gdi32.lib)
        target_link_libraries(cataclysm-tiles-common PUBLIC winmm.lib)
        target_link_libraries(cataclysm-tiles-common PUBLIC imm32.lib)
        target_link_libraries(cataclysm-tiles-common PUBLIC ole32.lib)
        target_link_libraries(cataclysm-tiles-common PUBLIC oleaut32.lib)
        target_link_libraries(cataclysm-tiles-common PUBLIC version.lib)
        target_link_libraries(cataclysm-tiles-common PUBLIC setupapi.lib)
        if (SOUND)
            target_link_libraries(cataclysm-tiles-common PUBLIC shlwapi.lib)
            target_link_libraries(cataclysm-tiles-common PUBLIC dwrite.lib)
        endif()
        if (BACKTRACE)
            target_link_libraries(cataclysm-tiles-common PUBLIC dbghelp.lib)
            if (LIBBACKTRACE)
                target_link_libraries(cataclysm-tiles-common PUBLIC backtrace)
            endif ()
        endif ()
    elseif (APPLE)
        target_link_libraries(cataclysm-tiles-common PUBLIC "-framework CoreFoundation")
    endif ()

    if (LIBBACKTRACE)
        target_link_libraries(cataclysm-tiles-common PUBLIC backtrace)
    endif ()

    if (RELEASE)
        install(TARGETS cataclysm-tiles RUNTIME)
    endif ()

    if (TARGET ZLIB::ZLIB)
        target_link_libraries(cataclysm-tiles-common PUBLIC ZLIB::ZLIB)
    else()
        target_link_libraries(cataclysm-tiles-common PUBLIC ${ZLIB_LIBRARIES})
    endif()

    # Compile GLSL shaders to per-backend artifacts (.spv / .dxil / .msl)
    # for the GPU shader path. Pattern mirrors lang/CMakeLists.txt locale
    # build. Default the format set to the local GPU backend so that
    # builds without shadercross succeed (variant_pass goes inert at
    # runtime if the expected artifact format is missing). Override
    # CATA_SHADER_FORMATS when shipping a multi-platform bindist.
    set(_SHADERS_DIR ${CMAKE_SOURCE_DIR}/data/shaders)
    if (NOT DEFINED CATA_SHADER_FORMATS)
        if (APPLE)
            set(CATA_SHADER_FORMATS "msl")
        elseif (WIN32)
            set(CATA_SHADER_FORMATS "dxil")
        else()
            set(CATA_SHADER_FORMATS "spv")
        endif()
    endif()
    # Stamp filename encodes the format set so switching CATA_SHADER_FORMATS
    # invalidates the stamp and triggers a rebuild. Hyphen-separated to
    # avoid commas in filenames; matches the Makefile and MSVC prebuild.
    string(REPLACE "," "-" _SHADER_STAMP_TAG "${CATA_SHADER_FORMATS}")
    set(_SHADERS_STAMP ${_SHADERS_DIR}/build-${_SHADER_STAMP_TAG}.stamp)
    file(GLOB _SHADER_SOURCES "${_SHADERS_DIR}/*.frag" "${_SHADERS_DIR}/*.vert")
    file(GLOB _SHADER_INCLUDES "${_SHADERS_DIR}/*.glsl")
    if(CATA_PREBUILT_SHADERS)
        string(REPLACE "," ";" _SHADER_FORMAT_LIST "${CATA_SHADER_FORMATS}")
        if(NOT _SHADER_SOURCES)
            message(FATAL_ERROR "No shader sources found under ${_SHADERS_DIR}")
        endif()
        foreach(SHADER ${_SHADER_SOURCES})
            foreach(SHADER_FORMAT IN LISTS _SHADER_FORMAT_LIST)
                set(_PREBUILT_SHADER "${SHADER}.${SHADER_FORMAT}")
                if(NOT EXISTS "${_PREBUILT_SHADER}")
                    message(FATAL_ERROR
                        "Precompiled shader artifact is missing: ${_PREBUILT_SHADER}")
                endif()
                file(SIZE "${_PREBUILT_SHADER}" _PREBUILT_SHADER_SIZE)
                if(_PREBUILT_SHADER_SIZE EQUAL 0)
                    message(FATAL_ERROR
                        "Precompiled shader artifact is empty: ${_PREBUILT_SHADER}")
                endif()
            endforeach()
        endforeach()
        message(STATUS "Using precompiled shader artifacts (${CATA_SHADER_FORMATS})")
        add_custom_target(compile_shaders)
    elseif(VCPKG_MANIFEST_MODE AND WIN32)
        string(REPLACE "," ";" _SHADER_FORMAT_LIST "${CATA_SHADER_FORMATS}")
        set(VCPKG_TOOLS_DIR "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/tools")
        foreach(SHADER ${_SHADER_SOURCES})
            get_filename_component(_filename ${SHADER} NAME)
            set(_SPV "${_SHADERS_DIR}/${_filename}.spv")
            list(APPEND COMPILED_SHADERS "${_SPV}")
            add_custom_command(
                OUTPUT "${_SPV}"
                MAIN_DEPENDENCY ${SHADER}
                DEPENDS ${_SHADER_INCLUDES}
                COMMAND
                    "${VCPKG_TOOLS_DIR}/glslang/glslangValidator.exe"
                    --quiet -V -o "${_SPV}" "${SHADER}"
            )
            foreach(SHADER_FORMAT IN LISTS _SHADER_FORMAT_LIST)
                if(SHADER_FORMAT STREQUAL "spv")
                    continue()
                elseif(NOT SHADER_FORMAT STREQUAL "dxil" AND NOT SHADER_FORMAT STREQUAL "msl")
                    message(FATAL_ERROR "Unsupported shader format: ${SHADER_FORMAT}")
                endif()
                set(_COMPILED "${_SHADERS_DIR}/${_filename}.${SHADER_FORMAT}")
                string(TOUPPER "${SHADER_FORMAT}" _DEST_FORMAT)
                list(APPEND COMPILED_SHADERS "${_COMPILED}")
                add_custom_command(
                    OUTPUT "${_COMPILED}"
                    MAIN_DEPENDENCY "${_SPV}"
                    COMMAND
                        "${VCPKG_TOOLS_DIR}/sdl3-shadercross/shadercross.exe"
                        "${_SPV}" -s SPIRV -d ${_DEST_FORMAT} -o "${_COMPILED}"
                )
            endforeach()
        endforeach()
        add_custom_target(compile_shaders ALL DEPENDS ${COMPILED_SHADERS})
    else()
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
        add_custom_command(
                OUTPUT ${_SHADERS_STAMP}
                COMMAND ${Python3_EXECUTABLE}
                    ${CMAKE_SOURCE_DIR}/tools/build_shaders.py
                    --shader-dir ${_SHADERS_DIR}
                    --formats ${CATA_SHADER_FORMATS}
                    --stamp ${_SHADERS_STAMP}
                WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                DEPENDS ${_SHADER_SOURCES} ${_SHADER_INCLUDES}
                        ${CMAKE_SOURCE_DIR}/tools/build_shaders.py
                COMMENT "Compiling shader artifacts (${CATA_SHADER_FORMATS})"
        )
        add_custom_target(compile_shaders ALL DEPENDS ${_SHADERS_STAMP})
    endif()
    add_dependencies(cataclysm-tiles-common compile_shaders)

endif ()

# Pure-SIM headless executable (links zero curses/SDL/ImGui/ImTui/legacy_frontends)
if (NOT TILES)
    add_executable(ccb_headless
        ${HEADLESS_MAIN_CPP}
        ${MESSAGES_CPP}
        ${CCB_SESSION_SOURCES})
else()
    add_executable(ccb_headless EXCLUDE_FROM_ALL
        ${HEADLESS_MAIN_CPP}
        ${MESSAGES_CPP}
        ${CCB_SESSION_SOURCES})
endif()
target_link_libraries(ccb_headless PRIVATE third-party ccb_lua_platform ccb_sim)
if (MSVC AND NOT TILES AND DEFINED CATA_MSVC_PGO_LINK_OPTIONS)
    target_link_options(ccb_headless PRIVATE ${CATA_MSVC_PGO_LINK_OPTIONS})
endif ()
if (_CATA_ENABLE_PCH)
    target_precompile_headers(ccb_headless PRIVATE
        "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/pch/main-pch.hpp>")
endif ()
if (CATA_JOB_POOLS AND CMAKE_GENERATOR MATCHES "Ninja")
    set_target_properties(ccb_headless PROPERTIES JOB_POOL_LINK link_pool)
endif ()
if (CATA_UNITY_BUILD)
    foreach(CATA_UNITY_TARGET ccb_sim ccb_lua_platform cataclysm-tiles-common)
        if (TARGET ${CATA_UNITY_TARGET})
            set_target_properties(${CATA_UNITY_TARGET} PROPERTIES
                UNITY_BUILD ON
                UNITY_BUILD_BATCH_SIZE ${CATA_UNITY_BATCH_SIZE})
        endif ()
    endforeach ()
    file(GLOB _UNITY_SKIP_FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/domains/worldgen/mapgen.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/domains/systems/flexbuffer_cache.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/domains/systems/options*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/legacy_frontends/options*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/domains/systems/sounds*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/legacy_frontends/render3d/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/legacy_frontends/sdltiles*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/legacy_frontends/sdl/sdltiles*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/legacy_frontends/cata_tiles*.cpp)
    if (_UNITY_SKIP_FILES)
        set_source_files_properties(${_UNITY_SKIP_FILES}
            PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
    endif ()
endif ()
configure_coop_runtime(ccb_headless ccb_headless)
if (WIN32)
    target_link_libraries(ccb_headless PRIVATE
        gdi32.lib winmm.lib imm32.lib ole32.lib oleaut32.lib version.lib)
    if (BACKTRACE)
        target_link_libraries(ccb_headless PRIVATE dbghelp.lib)
    endif()
elseif (APPLE)
    target_link_libraries(ccb_headless PRIVATE "-framework CoreFoundation")
endif()
if (LIBBACKTRACE)
    target_link_libraries(ccb_headless PRIVATE backtrace)
endif()

# Standalone zero-UI dedicated multiplayer server (links zero SDL/ImGui/curses/legacy_frontends)
if (CATA_BUILD_SERVER)
    add_executable(ccb_server
        ${SERVER_MAIN_CPP}
        ${MESSAGES_CPP}
        ${CCB_SESSION_SOURCES})
    target_link_libraries(ccb_server PRIVATE third-party ccb_lua_platform ccb_sim)
    if (MSVC AND NOT TILES AND DEFINED CATA_MSVC_PGO_LINK_OPTIONS)
        target_link_options(ccb_server PRIVATE ${CATA_MSVC_PGO_LINK_OPTIONS})
    endif ()
    if (_CATA_ENABLE_PCH)
        target_precompile_headers(ccb_server PRIVATE
            "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/pch/main-pch.hpp>")
    endif ()
    if (CATA_JOB_POOLS AND CMAKE_GENERATOR MATCHES "Ninja")
        set_target_properties(ccb_server PROPERTIES JOB_POOL_LINK link_pool)
    endif ()
    configure_coop_runtime(ccb_server ccb_server)
    if (WIN32)
        target_link_libraries(ccb_server PRIVATE
            gdi32.lib winmm.lib imm32.lib ole32.lib oleaut32.lib version.lib)
        if (BACKTRACE)
            target_link_libraries(ccb_server PRIVATE dbghelp.lib)
        endif()
    elseif (APPLE)
        target_link_libraries(ccb_server PRIVATE "-framework CoreFoundation")
    endif()
    if (LIBBACKTRACE)
        target_link_libraries(ccb_server PRIVATE backtrace)
    endif()
    install(TARGETS ccb_server RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

add_executable(zzip EXCLUDE_FROM_ALL ${CMAKE_SOURCE_DIR}/tools/save/zzip_main.cpp)
target_link_libraries(zzip PRIVATE zstd Threads::Threads)

if (MINGW AND NOT RELEASE)
    # Try to Install shared libraries for dev builds
    # Note: It is specific to MSYS2 and uses hardcoded versions so
    # probably it will fail if you run it :)

    # GCC-specific libraries and zlib
    find_library(RuntimeLib_GCC_S_DW2_1  "gcc_s_dw2-1")
    find_library(RuntimeLib_STDC_PP_6    "stdc++-6")
    find_library(RuntimeLib_WINPTHREAD_1 "winpthread-1")
    find_library(RuntimeLib_zlib  "zlib1")

    set(RuntimeLib_GCC_ALL
            ${RuntimeLib_GCC_S_DW2_1}
            ${RuntimeLib_STDC_PP_6}
            ${RuntimeLib_WINPTHREAD_1}
            ${RuntimeLib_zlib})
    if (TILES)
        # SDL can have a varius deps. Here you are the MSYS2 ones...
        find_library(RuntimeLib_SDL3  "SDL3")
        find_library(RuntimeLib_SDL3_IMG  "SDL3_image")
        find_library(RuntimeLib_png  "libpng16-16")
        find_library(RuntimeLib_jpeg  "libjpeg-8")
        find_library(RuntimeLib_jbig  "libjbig-0")
        find_library(RuntimeLib_tiff  "libtiff-5")
        find_library(RuntimeLib_webp  "libwebp-5")
        find_library(RuntimeLib_lzma  "liblzma-5")
        find_library(RuntimeLib_bz2  "libbz2-1")
        find_library(RuntimeLib_hb  "libharfbuzz-0")
        find_library(RuntimeLib_SDL3_TTF  "SDL3_ttf")
        find_library(RuntimeLib_ft  "libfreetype-6")
        find_library(RuntimeLib_glib  "libglib-2.0-0")
        set(RuntimeLib_SDL
                ${RuntimeLib_SDL3}
                ${RuntimeLib_SDL3_IMG}
                ${RuntimeLib_png}
                ${RuntimeLib_jpeg}
                ${RuntimeLib_jbig}
                ${RuntimeLib_tiff}
                ${RuntimeLib_webp}
                ${RuntimeLib_lzma}
                ${RuntimeLib_bz2}
                ${RuntimeLib_hb}
                ${RuntimeLib_SDL3_TTF}
                ${RuntimeLib_ft}
                ${RuntimeLib_glib})
        if (SOUND)
            find_library(RuntimeLib_SDL_SND  "SDL3_mixer")
            find_library(RuntimeLib_flac  "libFLAC-8")
            find_library(RuntimeLib_ogg  "libogg-0")
            find_library(RuntimeLib_flu  "libfluidsynth-1")
            find_library(RuntimeLib_port  "libportaudio-2")
            find_library(RuntimeLib_snd  "libsndfile-1")
            find_library(RuntimeLib_vorb  "libvorbis-0")
            find_library(RuntimeLib_vorb_enc  "libvorbisenc-2")
            find_library(RuntimeLib_vorb_f  "libvorbisfile-3")
            find_library(RuntimeLib_mod  "libmodplug-1")
            find_library(RuntimeLib_mpeg  "smpeg2")
            set(RuntimeLib_SDL_SOUND
                    ${RuntimeLib_SDL_SND}
                    ${RuntimeLib_flac}
                    ${RuntimeLib_ogg}
                    ${RuntimeLib_flu}
                    ${RuntimeLib_port}
                    ${RuntimeLib_snd}
                    ${RuntimeLib_vorb}
                    ${RuntimeLib_vorb_enc}
                    ${RuntimeLib_vorb_f}
                    ${RuntimeLib_mod}
                    ${RuntimeLib_mpeg})
        endif ()
    endif ()
    install(FILES ${RuntimeLib_GCC_ALL}
            ${RuntimeLib_LOCALIZE}
            ${RuntimeLib_SDL}
            ${RuntimeLib_SDL_SOUND}
            TYPE BIN)
endif ()
