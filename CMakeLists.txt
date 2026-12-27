cmake_minimum_required(VERSION 3.20)
option(TILES "Build graphical tileset version." "ON")
# SDL2 support was removed; SDL3 is the only tiles backend. The option is kept
# so an old -DUSE_SDL3=OFF command line fails loudly instead of silently
# building something else.
option(USE_SDL3 "Removed; SDL3 is the only tiles backend." "ON")
if (TILES AND NOT USE_SDL3)
    message(FATAL_ERROR
            "USE_SDL3=OFF is no longer supported: SDL2 support was removed and \
             SDL3 is the only tiles backend. Drop the option, or build with \
             -DTILES=OFF for the headless simulation executable.")
endif()
if (TILES)
    list(APPEND VCPKG_MANIFEST_FEATURES sdl3)
endif()

project(CataclysmCleanwaterBomb)

list(APPEND CMAKE_MODULE_PATH
        ${CMAKE_SOURCE_DIR}/CMakeModules)
if (NOT VCPKG_MANIFEST_MODE)
    list(APPEND CMAKE_MODULE_PATH
            ${CMAKE_SOURCE_DIR}/CMakeModules/Find)
endif()

set(CMAKE_TLS_VERIFY ON)

# Build options
include(CMakeDependentOption)
option(SOUND "Support for in-game sounds & music." "OFF")
option(BACKTRACE "Support for printing stack backtraces on crash" "ON")
option(LIBBACKTRACE "Print backtrace with libbacktrace." "OFF")
option(USE_XDG_DIR "Use XDG directories for save and config files." "OFF")
option(USE_HOME_DIR "Use user's home directory for save and config files." "ON")
cmake_dependent_option(USE_PREFIX_DATA_DIR
    "Use UNIX system directories for game data in release build." ON
    "UNIX" OFF
)
option(LOCALIZE "Support for language localizations. Also enable UTF support." "ON")
option(LANGUAGES "Compile localization files for specified languages." "")
option(DYNAMIC_LINKING
        "Use dynamic linking. Or use static to remove MinGW dependency instead." "ON")
option(JSON_FORMAT "Build JSON formatter" "OFF")
option(CATA_CCACHE "Try to find and build with ccache" "ON")
option(CATA_FAST_LINKER "Auto-detect mold or lld linker on ELF toolchains" "ON")
option(CATA_BINDIST_RPATH "Embed $ORIGIN/lib RPATH for relocatable Linux/BSD bindist" OFF)
option(CATA_PREBUILT_SHADERS
       "Use precompiled SDL3 GPU shader artifacts instead of compiling them" OFF)
option(CATA_DEBUG_SYMBOLS "Emit compiler debug symbols" "ON")
option(CATA_PCH "Enable precompiled headers" "ON")
option(CATA_PCH_ALLOW_WITH_COMPILE_COMMANDS
    "Allow precompiled headers when CMAKE_EXPORT_COMPILE_COMMANDS is ON" "OFF")
option(CATA_MSYS2_SPLIT_DEBUG
    "Run objcopy split-debug on MSYS2 even when CATA_DEBUG_SYMBOLS is OFF" "OFF")
option(CATA_UNITY_BUILD "Enable CMake unity build for faster cold builds" "OFF")
set(CATA_UNITY_BATCH_SIZE "16" CACHE STRING "Batch size when CATA_UNITY_BUILD=ON")
option(CATA_JOB_POOLS "Configure Ninja job pools to avoid RAM thrashing" "ON")
option(CATA_CLANG_TIDY_PLUGIN "Build Cata's custom clang-tidy checks as a plugin" "OFF")
option(CATA_CLANG_TIDY_EXECUTABLE "Build Cata's custom clang-tidy checks as an executable" "OFF")
option(WARN_STALE_DATA "Warn if file integrity check fails" "OFF")
option(TESTS "Compile Cata's tests" "ON")
option(CATA_STANDALONE_TESTS "Build standalone unit test targets under tests/standalone" "OFF")
option(CATA_BUILD_CHKJSON "Build chkjson validator utility" "ON")
set(_SERVER_DEFAULT OFF)
if (NOT ANDROID AND NOT EMSCRIPTEN)
    if (DEFINED CATA_BUILD_COOP_RUNTIME)
        if (CATA_BUILD_COOP_RUNTIME)
            set(_SERVER_DEFAULT ON)
        endif ()
    elseif (NOT CMAKE_CROSSCOMPILING)
        set(_SERVER_DEFAULT ON)
    endif ()
endif ()
option(CATA_BUILD_SERVER "Build standalone dedicated multiplayer server" ${_SERVER_DEFAULT})
set(CATA_TEST_SUITE "all" CACHE STRING "Native test sources to compile: all, lua or focused")
set_property(CACHE CATA_TEST_SUITE PROPERTY STRINGS all lua focused)
set(CATA_TEST_FILES "" CACHE STRING "For focused tests: semicolon-separated filenames in tests/")
option(CATA_ENABLE_LUA_PLATFORM "Enable the Lua-first Platform runtime" "ON")
if (NOT CATA_ENABLE_LUA_PLATFORM)
    message(FATAL_ERROR "The core game data requires the Lua-first Platform runtime")
endif()
option(TRACY "Enable Tracy profiling." OFF)
option(LTO "Enable link-time optimization for Release and RelWithDebInfo builds." OFF)
set(CATA_LTO_MODE "auto" CACHE STRING "LTO mode when LTO=ON: auto, thin, full")
set_property(CACHE CATA_LTO_MODE PROPERTY STRINGS auto thin full)
set(CATA_PGO "OFF" CACHE STRING "Profile-guided optimization stage: OFF, GENERATE, USE")
set_property(CACHE CATA_PGO PROPERTY STRINGS OFF GENERATE USE)
set(CATA_PGO_DIR "" CACHE PATH "Directory for PGO raw/merged profile data")
set(CATA_PGO_PROFILE_FILE "" CACHE FILEPATH
    "Optional explicit merged .profdata file for Clang CATA_PGO=USE")

string(TOUPPER "${CATA_PGO}" CATA_PGO)
if (NOT CATA_PGO MATCHES "^(OFF|GENERATE|USE)$")
    message(FATAL_ERROR "Unsupported CATA_PGO mode '${CATA_PGO}' (expected OFF, GENERATE, or USE)")
endif ()
if (NOT CATA_PGO STREQUAL "OFF")
    # Never write PGO-instrumented or PGO-specialized objects into shared ccache.
    set(CATA_CCACHE OFF CACHE BOOL
        "Disabled automatically during PGO builds to avoid cache pollution" FORCE)
endif ()
set(CATA_CLANG_TIDY_INCLUDE_DIR "" CACHE STRING
        "Path to internal clang-tidy headers required for plugin (e.g. ClangTidy.h)")
set(CATA_CHECK_CLANG_TIDY "" CACHE STRING "Path to check_clang_tidy.py for plugin tests")
set(GIT_BINARY "" CACHE STRING "Git binary name or path.")
set(GETTEXT_MSGFMT_BINARY "" CACHE FILEPATH "msgfmt binary name or path.")

if (TESTS OR CATA_STANDALONE_TESTS)
include(CTest)
endif()

message(STATUS "${PROJECT_NAME} build environment --")
message(STATUS "Build realm is: ${CMAKE_SYSTEM_NAME} ${CMAKE_HOST_SYSTEM_PROCESSOR}")

get_property(GENERATOR_IS_MULTI_CONFIG GLOBAL
    PROPERTY GENERATOR_IS_MULTI_CONFIG
)
if (NOT CMAKE_BUILD_TYPE AND NOT GENERATOR_IS_MULTI_CONFIG)
    set(CMAKE_BUILD_TYPE Debug)
endif ()

add_definitions(-DCMAKE)

# Generate a usable version header for Git checkouts and source archives.
execute_process(COMMAND ${CMAKE_COMMAND}
    "-DGIT_BINARY=${GIT_BINARY}"
    -P ${CMAKE_SOURCE_DIR}/src/version.cmake
    RESULT_VARIABLE VERSION_RESULT
    ERROR_VARIABLE GIT_VERSION
    ERROR_STRIP_TRAILING_WHITESPACE
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

if (NOT VERSION_RESULT EQUAL 0)
    message(FATAL_ERROR "Version header generation failed: ${GIT_VERSION}")
endif ()
message(STATUS "${PROJECT_NAME} build version is: ${GIT_VERSION}")
# CMake always generates version.h, even without Git. Do not change every
# target's compile flags when the checkout changes between clean and dirty.
add_definitions(-DGIT_VERSION)

#OS Check Placeholders. Will be used for BINDIST
if ("${CMAKE_SYSTEM_NAME}" MATCHES "Linux")
    set(_OS_LINUX_ 1)
endif ()

if ("${CMAKE_SYSTEM_NAME}" MATCHES "FreeBSD"
    OR "${CMAKE_SYSTEM_NAME}" MATCHES "NetBSD"
    OR "${CMAKE_SYSTEM_NAME}" MATCHES "OpenBSD")
    set(_OS_BSD_ 1)
endif ()

if ("${CMAKE_SYSTEM_NAME}" MATCHES "Darwin")
    set(_OS_DARWIN_ 1)
    add_definitions(-DMACOSX)
endif ()

include(CheckCXXCompilerFlag)

if(DEFINED ENV{MSYSTEM})
    set(MSYS2 True)
    add_definitions(-DMSYS2)
endif()
#FIXME: Add dest build choice: m32 for 32 bit or m64 for 64 bit version
#add_definitions("-m32")
#SET(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -m32")
#SET(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -m32")
#SET(CMAKE_SHARED_LIBRARY_C_FLAGS "${CMAKE_SHARED_LIBRARY_C_FLAGS} -m32")
#SET(CMAKE_SHARED_LIBRARY_CXX_FLAGS "${CMAKE_SHARED_LIBRARY_CXX_FLAGS} -m32")

if (NOT MSVC)
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -mcx16")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -mcx16")
endif()

include(ListImportedTargets)

find_package(PkgConfig)
if (NOT DYNAMIC_LINKING)
    if(NOT MSVC)
        set(CMAKE_FIND_LIBRARY_SUFFIXES ".a;.dll.a")
    endif()
    set(BUILD_SHARED_LIBRARIES OFF)
    check_cxx_compiler_flag (-static HAVE_STATIC_FLAG)
    if (HAVE_STATIC_FLAG)
        set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -static")
    endif ()
    # Workaround for cmake link library guesser
    set(CMAKE_EXE_LINK_DYNAMIC_C_FLAGS)       # remove -Wl,-Bdynamic
    set(CMAKE_EXE_LINK_DYNAMIC_CXX_FLAGS)
    set(CMAKE_SHARED_LIBRARY_C_FLAGS)         # remove -fPIC
    set(CMAKE_SHARED_LIBRARY_CXX_FLAGS)
    set(CMAKE_SHARED_LIBRARY_LINK_C_FLAGS)    # remove -rdynamic
    set(CMAKE_SHARED_LIBRARY_LINK_CXX_FLAGS)
else ()
    if (MINGW AND NOT "${CMAKE_CXX_COMPILER_ID}" MATCHES "Clang")
        # Avoid depending on MinGW runtime DLLs
        set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -static-libgcc -static-libstdc++")
    endif ()
endif ()

message(STATUS "${PROJECT_NAME} build options --")

# Preset variables
if (NOT LANGUAGES)
    set(LANGUAGES "")
endif ()

if (GIT_BINARY)
    set(GIT_EXECUTABLE ${GIT_BINARY})
else ()
    find_package(Git)
    if (NOT GIT_FOUND)
        message(WARNING
            "Git binary not found. Build version will be set to NULL. \
             Install Git package or use -DGIT_BINARY to set path to git binary.")
    endif ()
endif ()

# Terminal CURSES/ImTui builds are retired; only cataclysm-tiles (TILES=ON)
# and ccb_headless (TILES=OFF) remain.

# Can't use both home and xdg directories
if (USE_XDG_DIR)
    set(USE_HOME_DIR OFF)
endif ()

# Set build types and display info
if ("${CMAKE_BUILD_TYPE}" STREQUAL "Debug")
    set(RELEASE 0)
    message(STATUS "Build ${PROJECT_NAME} in development mode --")
    message(STATUS "Binaries will be located in: " ${CMAKE_SOURCE_DIR})
    set(CMAKE_VERBOSE_MAKEFILE ON)
    # Since Cataclysm-Cleanwater-Bomb does not respect PREFIX for development builds
    # and has funny path handlers, we should create resulting Binaries
    # in the source directory
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR} CACHE PATH
            "Single Directory for all Executables.")
    set(CMAKE_INSTALL_BINDIR .)
else ()
    set(RELEASE 1)
    add_definitions(-DRELEASE)
    # Use CMAKE_INSTALL_PREFIX as storage of data,gfx, etc.. Useful only on *nix OS.
    if(USE_PREFIX_DATA_DIR)
        if ("${CMAKE_SYSTEM_NAME}" MATCHES "(Linux|FreeBSD|Darwin)")
            set(CMAKE_INSTALL_DATAROOTDIR "${CMAKE_INSTALL_PREFIX}/share/cataclysm-dda")
            add_definitions(-DPREFIX=${CMAKE_INSTALL_PREFIX})
            configure_file(
                "${CMAKE_SOURCE_DIR}/src/prefix.h.in"
                "${CMAKE_SOURCE_DIR}/src/prefix.h"
                @ONLY)
            add_definitions(-DDATA_DIR_PREFIX)
        endif ()
    else()
        set(CMAKE_INSTALL_DATADIR   data)
        set(CMAKE_INSTALL_DOCDIR    .   )
        set(CMAKE_INSTALL_LOCALEDIR lang)
        set(CMAKE_INSTALL_BINDIR    .   )
    endif ()
    message(STATUS "CMAKE_INSTALL_PREFIX          : ${CMAKE_INSTALL_PREFIX}")
    message(STATUS "CMAKE_INSTALL_BINDIR          : ${CMAKE_INSTALL_BINDIR}")
    if (LOCALIZE)
        message(STATUS "CMAKE_INSTALL_LOCALEDIR       : ${CMAKE_INSTALL_LOCALEDIR}")
    endif ()
    message(STATUS "DESKTOP_ENTRY_PATH            : ${DESKTOP_ENTRY_PATH}")
    message(STATUS "PIXMAPS_ENTRY_PATH            : ${PIXMAPS_ENTRY_PATH}")
    message(STATUS "PIXMAPS_UNITY_ENTRY_PATH      : ${PIXMAPS_UNITY_ENTRY_PATH}")
    message(STATUS "MANPAGE_ENTRY_PATH            : ${MANPAGE_ENTRY_PATH}")
endif ()

message(STATUS "GIT_BINARY                    : ${GIT_EXECUTABLE}")
message(STATUS "DYNAMIC_LINKING               : ${DYNAMIC_LINKING}")
message(STATUS "TILES                         : ${TILES}")
message(STATUS "CATA_DEBUG_SYMBOLS            : ${CATA_DEBUG_SYMBOLS}")
message(STATUS "CATA_PCH                      : ${CATA_PCH}")
message(STATUS "CATA_FAST_LINKER              : ${CATA_FAST_LINKER}")
message(STATUS "SOUND                         : ${SOUND}")
message(STATUS "BACKTRACE                     : ${BACKTRACE}")
message(STATUS "LOCALIZE                      : ${LOCALIZE}")
message(STATUS "CATA_ENABLE_LUA_PLATFORM  : ${CATA_ENABLE_LUA_PLATFORM}")
message(STATUS "USE_XDG_DIR                   : ${USE_XDG_DIR}")
message(STATUS "USE_HOME_DIR                  : ${USE_HOME_DIR}")
message(STATUS "LANGUAGES                     : ${LANGUAGES}")
message(STATUS
    "See https://crimsoncrossbunker.github.io/CCB-Docs/validation/quickstart/ for details --")

if (NOT MSVC)
    set(CATA_WARNINGS
            "-Werror -Wall -Wextra \
             -Wformat-signedness \
             -Wlogical-op \
             -Wmissing-declarations \
             -Wmissing-noreturn \
             -Wnon-virtual-dtor \
             -Wold-style-cast \
             -Woverloaded-virtual \
             -Wpedantic \
             -Wsuggest-override \
             -Wunused-macros \
             -Wzero-as-null-pointer-constant")
    check_cxx_compiler_flag(-Wdangling-reference HAVE_DANGLING_REFERENCE)
    if (HAVE_DANGLING_REFERENCE)
        set(CATA_WARNINGS "${CATA_WARNINGS} -Wno-dangling-reference")
    endif ()
    check_cxx_compiler_flag(-Wc++20-compat HAVE_CXX20_COMPAT)
    if (HAVE_CXX20_COMPAT)
        set(CATA_WARNINGS "${CATA_WARNINGS} -Wno-c++20-compat")
    endif ()
    if("${CMAKE_CXX_COMPILER_ID}" MATCHES "Clang")
        set(CATA_WARNINGS "${CATA_WARNINGS} -Wno-unknown-warning-option")
    endif()
    # GCC 16 -Wsfinae-incomplete: SFINAE on incomplete forward-declared types
    # (e.g. std::reference_wrapper<vehicle>) is link-compatible across TUs.
    check_cxx_compiler_flag(-Wsfinae-incomplete HAVE_SFINAE_INCOMPLETE)
    if (HAVE_SFINAE_INCOMPLETE)
        set(CATA_WARNINGS "${CATA_WARNINGS} -Wno-error=sfinae-incomplete")
    endif ()
    # GCC 16 -Wmaybe-uninitialized: false positives on std::optional-based
    # iterators (e.g. vehicle_part_iterator).  The flow-based analysis is
    # defeated by the optional wrapper.
    check_cxx_compiler_flag(-Wmaybe-uninitialized HAVE_MAYBE_UNINITIALIZED)
    if (HAVE_MAYBE_UNINITIALIZED)
        set(CATA_WARNINGS "${CATA_WARNINGS} -Wno-error=maybe-uninitialized")
    endif ()
    # GCC 16 -Warray-bounds: false positives on std::shared_ptr / make_shared
    # with -O3 inlining (e.g. _Sp_counted_ptr_inplace sizing).
    check_cxx_compiler_flag(-Warray-bounds HAVE_ARRAY_BOUNDS)
    if (HAVE_ARRAY_BOUNDS)
        set(CATA_WARNINGS "${CATA_WARNINGS} -Wno-error=array-bounds")
    endif ()
    if (NOT "${CMAKE_SYSTEM_NAME}" MATCHES "Windows")
        set(CATA_WARNINGS "${CATA_WARNINGS} -Wredundant-decls")
    endif ()
    if (CATA_DEBUG_SYMBOLS)
        set(CATA_OTHER_FLAGS "${CATA_OTHER_FLAGS} -fsigned-char -g1")
        set(CMAKE_CXX_FLAGS_DEBUG "-Og -g2")
    else ()
        set(CATA_OTHER_FLAGS "${CATA_OTHER_FLAGS} -fsigned-char -g0")
        set(CMAKE_CXX_FLAGS_DEBUG "-Og -g0")
        string(REGEX REPLACE "(^| )-g[0-9]*($| )" " -g0 "
            CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO}")
        string(REGEX REPLACE "(^| )-g[0-9]*($| )" " -g0 "
            CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")
    endif ()
    # Compact the whitespace in the warning string
    string(REGEX REPLACE "[\t ]+" " " CATA_WARNINGS "${CATA_WARNINGS}")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${CATA_WARNINGS} ${CATA_OTHER_FLAGS}")
endif ()

include(CheckLinkerFlag)
set(CATA_ACTIVE_LINKER "default")
set(CATA_LINKER_FLAG "")
if (CATA_FAST_LINKER AND NOT MSVC AND (_OS_LINUX_ OR _OS_BSD_ OR MINGW OR MSYS2))
    set(_CATA_PREFER_LLD FALSE)
    if (LTO AND "${CMAKE_CXX_COMPILER_ID}" MATCHES "Clang")
        set(_CATA_PREFER_LLD TRUE)
    endif ()

    if (_OS_LINUX_ OR _OS_BSD_)
        if (_CATA_PREFER_LLD)
            set(_CATA_LINKER_ORDER lld mold)
        else ()
            set(_CATA_LINKER_ORDER mold lld)
        endif ()
    else ()
        set(_CATA_LINKER_ORDER lld)
    endif ()

    foreach(CATA_CAND IN LISTS _CATA_LINKER_ORDER)
        if (CATA_CAND STREQUAL "mold" AND CATA_ACTIVE_LINKER STREQUAL "default")
            find_program(CATA_MOLD_LINKER mold)
            if (CATA_MOLD_LINKER)
                check_linker_flag(CXX "-fuse-ld=mold" HAVE_LD_MOLD)
                if (HAVE_LD_MOLD)
                    set(CATA_LINKER_FLAG "-fuse-ld=mold")
                    set(CATA_ACTIVE_LINKER "mold")
                endif ()
            endif ()
        elseif (CATA_CAND STREQUAL "lld" AND CATA_ACTIVE_LINKER STREQUAL "default")
            set(_LLD_NAMES ld.lld ld.lld-18 ld.lld-19 ld.lld-20 lld)
            if ("${CMAKE_CXX_COMPILER_ID}" MATCHES "Clang" AND
                CMAKE_CXX_COMPILER_VERSION MATCHES "^([0-9]+)")
                list(PREPEND _LLD_NAMES "ld.lld-${CMAKE_MATCH_1}")
            endif ()
            find_program(CATA_LLD_LINKER NAMES ${_LLD_NAMES})
            if (CATA_LLD_LINKER)
                get_filename_component(_LLD_NAME "${CATA_LLD_LINKER}" NAME)
                if (_LLD_NAME MATCHES "^ld\\.lld-([0-9]+)$")
                    set(_LLD_CANDIDATE_FLAG "-fuse-ld=lld-${CMAKE_MATCH_1}")
                else ()
                    set(_LLD_CANDIDATE_FLAG "-fuse-ld=lld")
                endif ()
                check_linker_flag(CXX "${_LLD_CANDIDATE_FLAG}" HAVE_LD_LLD)
                if (NOT HAVE_LD_LLD AND NOT _LLD_CANDIDATE_FLAG STREQUAL "-fuse-ld=lld")
                    set(_LLD_CANDIDATE_FLAG "-fuse-ld=lld")
                    check_linker_flag(CXX "${_LLD_CANDIDATE_FLAG}" HAVE_LD_LLD)
                endif ()
                if (HAVE_LD_LLD)
                    set(CATA_LINKER_FLAG "${_LLD_CANDIDATE_FLAG}")
                    set(CATA_ACTIVE_LINKER "lld")
                endif ()
            endif ()
        endif ()
    endforeach ()

    if (NOT CATA_LINKER_FLAG STREQUAL "")
        set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} ${CATA_LINKER_FLAG}")
        set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} ${CATA_LINKER_FLAG}")
    endif ()
endif ()
message(STATUS "CATA_ACTIVE_LINKER            : ${CATA_ACTIVE_LINKER}")

if (CATA_JOB_POOLS AND CMAKE_GENERATOR MATCHES "Ninja")
    include(ProcessorCount)
    ProcessorCount(_CATA_NPROC)
    if (_CATA_NPROC EQUAL 0)
        set(_CATA_NPROC 4)
    endif ()
    cmake_host_system_information(
        RESULT _CATA_MEM_MB QUERY TOTAL_PHYSICAL_MEMORY)
    if (_CATA_MEM_MB GREATER 0)
        math(EXPR _CATA_HEAVY_JOBS "${_CATA_MEM_MB} / 2048")
        if (_CATA_HEAVY_JOBS GREATER _CATA_NPROC)
            set(_CATA_HEAVY_JOBS "${_CATA_NPROC}")
        endif ()
    else ()
        math(EXPR _CATA_HEAVY_JOBS "${_CATA_NPROC} / 2")
        if (_CATA_HEAVY_JOBS GREATER 12)
            set(_CATA_HEAVY_JOBS 12)
        endif ()
    endif ()
    if (_CATA_HEAVY_JOBS LESS 2)
        set(_CATA_HEAVY_JOBS 2)
    endif ()
    set_property(GLOBAL PROPERTY JOB_POOLS
        "heavy_compile=${_CATA_HEAVY_JOBS};link_pool=1")
    message(STATUS "CATA_JOB_POOLS                : heavy_compile=${_CATA_HEAVY_JOBS}, link_pool=1")
endif ()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Force out-of-source build
if ("${CMAKE_SOURCE_DIR}" STREQUAL "${CMAKE_BINARY_DIR}")
    message(FATAL_ERROR
            "This project requires an out of source build. \
             Remove the file 'CMakeCache.txt' found in this directory before continuing; \
             create a separate build directory and run 'cmake [options] <srcs>' from there.")
endif ()

#set(THREADS_USE_PTHREADS_WIN32 True)
set(CMAKE_THREAD_PREFER_PTHREAD True)
find_package(Threads REQUIRED)

find_package(ZLIB REQUIRED)

# --- Tracy profiler -----------------------------------------------------------
# The tracy package on Arch/Debian installs headers under a doubled path
# (e.g. /usr/include/Tracy/tracy/tracy/TracyC.h) and ships libTracyClient.
# PATH_SUFFIXES covers the common install layouts so #include "tracy/TracyC.h"
# resolves once TRACY_INCLUDE_DIR is added to the include path.
if (TRACY)
    find_path(TRACY_INCLUDE_DIR
        NAMES tracy/TracyC.h
        PATH_SUFFIXES tracy Tracy/tracy tracy/tracy)
    find_library(TRACY_LIBRARY NAMES TracyClient)
    if (NOT TRACY_INCLUDE_DIR OR NOT TRACY_LIBRARY)
        message(FATAL_ERROR "TRACY=ON but the tracy headers/library were not found.\n"
            "Install the tracy package (e.g. 'pacman -S tracy' on Arch, or build\n"
            "tracy from source and set TRACY_INCLUDE_DIR / TRACY_LIBRARY manually).")
    endif()
    include(CheckTracyClient)
    ccb_check_tracy_client()
    message(STATUS "Tracy profiler : enabled")
    message(STATUS "  Tracy include: ${TRACY_INCLUDE_DIR}")
    message(STATUS "  Tracy library: ${TRACY_LIBRARY}")
    # TRACY_ENABLE is what the tracy headers check to activate the real macros
    # (see Tracy.hpp:19).  Without it the headers compile to no-ops; we define
    # it globally so src/domains/systems/profiling.h picks up the real implementations.
    add_compile_definitions(TRACY_ENABLE)
else()
    message(STATUS "Tracy profiler : disabled")
endif()

# --- Link-time optimization ---------------------------------------------------
include(CheckCCompilerFlag)
set(_CATA_SINGLE_CONFIG_DEBUG FALSE)
if (NOT CMAKE_CONFIGURATION_TYPES AND "${CMAKE_BUILD_TYPE}" STREQUAL "Debug")
    set(_CATA_SINGLE_CONFIG_DEBUG TRUE)
endif ()
set(_CATA_REL_CFG_PREFIX "")
set(_CATA_CXX_REL_CFG_PREFIX "")
if (CMAKE_CONFIGURATION_TYPES)
    set(_CATA_REL_CFG_PREFIX "$<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:")
    set(_CATA_CXX_REL_CFG_PREFIX
        "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>>:")
endif ()
if (MSVC AND NOT CATA_PGO STREQUAL "OFF" AND CMAKE_LINKER MATCHES "lld-link")
    message(FATAL_ERROR "MSVC /GL + PGO cannot be combined with lld-link")
endif ()
if (LTO AND MSVC AND NOT CATA_PGO STREQUAL "OFF")
    message(STATUS "Link-time optimization : managed by MSVC CATA_PGO=${CATA_PGO}")
elseif (LTO AND _CATA_SINGLE_CONFIG_DEBUG)
    message(WARNING "LTO=ON skipped for single-config Debug build")
elseif (LTO)
    string(TOLOWER "${CATA_LTO_MODE}" CATA_LTO_MODE)
    if (NOT CATA_LTO_MODE MATCHES "^(auto|thin|full)$")
        message(FATAL_ERROR
            "Unsupported CATA_LTO_MODE '${CATA_LTO_MODE}' (expected auto, thin, or full)")
    endif ()
    if ("${CMAKE_CXX_COMPILER_ID}" MATCHES "Clang" AND NOT MSVC
        AND NOT CATA_LTO_MODE STREQUAL "full")
        check_cxx_compiler_flag("-flto=thin" HAVE_CLANG_THINLTO)
        check_linker_flag(CXX "-flto=thin" HAVE_CLANG_THINLTO_LINK)
        set(HAVE_C_CLANG_THINLTO FALSE)
        if ("${CMAKE_C_COMPILER_ID}" STREQUAL "${CMAKE_CXX_COMPILER_ID}")
            check_c_compiler_flag("-flto=thin" HAVE_C_CLANG_THINLTO)
        endif ()
        if (HAVE_CLANG_THINLTO AND HAVE_CLANG_THINLTO_LINK)
            if (HAVE_C_CLANG_THINLTO)
                if (_CATA_REL_CFG_PREFIX)
                    add_compile_options("${_CATA_REL_CFG_PREFIX}-flto=thin>")
                else ()
                    add_compile_options(-flto=thin)
                endif ()
            else ()
                if (_CATA_REL_CFG_PREFIX)
                    add_compile_options("${_CATA_CXX_REL_CFG_PREFIX}-flto=thin>")
                else ()
                    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-flto=thin>")
                endif ()
            endif ()
            if (_CATA_REL_CFG_PREFIX)
                add_link_options("${_CATA_REL_CFG_PREFIX}-flto=thin>")
            else ()
                add_link_options(-flto=thin)
            endif ()
            if (UNIX AND NOT APPLE AND NOT MSVC)
                check_linker_flag(CXX "-Wl,--icf=safe" HAVE_LD_ICF_SAFE)
                if (HAVE_LD_ICF_SAFE)
                    if (_CATA_REL_CFG_PREFIX)
                        add_link_options("${_CATA_REL_CFG_PREFIX}-Wl,--icf=safe>")
                    else ()
                        add_link_options("-Wl,--icf=safe")
                    endif ()
                endif ()
                check_linker_flag(CXX "-Wl,--thinlto-jobs=all" HAVE_LD_THINLTO_JOBS)
                if (HAVE_LD_THINLTO_JOBS)
                    if (_CATA_REL_CFG_PREFIX)
                        add_link_options("${_CATA_REL_CFG_PREFIX}-Wl,--thinlto-jobs=all>")
                    else ()
                        add_link_options("-Wl,--thinlto-jobs=all")
                    endif ()
                endif ()
                set(_THINLTO_CACHE_DIR "${CMAKE_BINARY_DIR}/thinlto-cache")
                set(_THINLTO_CACHE_FLAG "-Wl,--thinlto-cache-dir=${_THINLTO_CACHE_DIR}")
                check_linker_flag(CXX "${_THINLTO_CACHE_FLAG}" HAVE_LD_THINLTO_CACHE)
                if (HAVE_LD_THINLTO_CACHE)
                    file(MAKE_DIRECTORY "${_THINLTO_CACHE_DIR}")
                    if (_CATA_REL_CFG_PREFIX)
                        add_link_options("${_CATA_REL_CFG_PREFIX}${_THINLTO_CACHE_FLAG}>")
                    else ()
                        add_link_options("${_THINLTO_CACHE_FLAG}")
                    endif ()
                endif ()
                check_cxx_compiler_flag("-flto=thin -fwhole-program-vtables" HAVE_CLANG_WPVT)
                check_linker_flag(CXX "-flto=thin -fwhole-program-vtables" HAVE_CLANG_WPVT_LINK)
                if (HAVE_CLANG_WPVT AND HAVE_CLANG_WPVT_LINK)
                    if (_CATA_REL_CFG_PREFIX)
                        add_compile_options(
                            "${_CATA_CXX_REL_CFG_PREFIX}-fwhole-program-vtables>")
                        add_link_options("${_CATA_REL_CFG_PREFIX}-fwhole-program-vtables>")
                    else ()
                        add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fwhole-program-vtables>")
                        add_link_options(-fwhole-program-vtables)
                    endif ()
                    message(STATUS "ThinLTO devirtualize   : enabled (-fwhole-program-vtables)")
                endif ()
            endif ()
            message(STATUS "Link-time optimization : enabled (Clang ThinLTO)")
        else ()
            include(CheckIPOSupported)
            check_ipo_supported(RESULT lto_supported OUTPUT lto_output)
            if (lto_supported)
                set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
                message(STATUS "Link-time optimization : enabled (IPO fallback)")
            else ()
                message(WARNING "LTO=ON but not supported by Clang toolchain: ${lto_output}")
            endif ()
        endif ()
    elseif ("${CMAKE_CXX_COMPILER_ID}" STREQUAL "GNU" AND NOT CATA_LTO_MODE STREQUAL "full")
        check_cxx_compiler_flag("-flto=auto" HAVE_GCC_LTO_AUTO)
        check_linker_flag(CXX "-flto=auto" HAVE_GCC_LTO_AUTO_LINK)
        set(HAVE_C_GCC_LTO_AUTO FALSE)
        if ("${CMAKE_C_COMPILER_ID}" STREQUAL "GNU")
            check_c_compiler_flag("-flto=auto" HAVE_C_GCC_LTO_AUTO)
        endif ()
        if (HAVE_GCC_LTO_AUTO AND HAVE_GCC_LTO_AUTO_LINK)
            if (HAVE_C_GCC_LTO_AUTO)
                if (_CATA_REL_CFG_PREFIX)
                    add_compile_options("${_CATA_REL_CFG_PREFIX}-flto=auto>")
                else ()
                    add_compile_options(-flto=auto)
                endif ()
            else ()
                if (_CATA_REL_CFG_PREFIX)
                    add_compile_options("${_CATA_CXX_REL_CFG_PREFIX}-flto=auto>")
                else ()
                    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-flto=auto>")
                endif ()
            endif ()
            if (_CATA_REL_CFG_PREFIX)
                add_link_options("${_CATA_REL_CFG_PREFIX}-flto=auto>")
            else ()
                add_link_options(-flto=auto)
            endif ()
            message(STATUS "Link-time optimization : enabled (GCC -flto=auto)")
        else ()
            include(CheckIPOSupported)
            check_ipo_supported(RESULT lto_supported OUTPUT lto_output)
            if (lto_supported)
                set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
                message(STATUS "Link-time optimization : enabled (GCC IPO)")
            else ()
                message(WARNING "LTO=ON but not supported by GCC toolchain: ${lto_output}")
            endif ()
        endif ()
    else ()
        include(CheckIPOSupported)
        check_ipo_supported(RESULT lto_supported OUTPUT lto_output)
        if (lto_supported)
            set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
            message(STATUS "Link-time optimization : enabled (${CATA_LTO_MODE})")
        else()
            message(WARNING "LTO=ON but not supported by the current toolchain: ${lto_output}\n"
                "Proceeding without LTO.")
        endif()
    endif ()
else()
    message(STATUS "Link-time optimization : disabled")
endif()

# --- Profile-guided optimization (release-only) ------------------------------
if (CATA_PGO STREQUAL "GENERATE")
    if ("${CATA_PGO_DIR}" STREQUAL "")
        message(FATAL_ERROR "CATA_PGO=GENERATE requires CATA_PGO_DIR to be set")
    endif ()
    if ("${CMAKE_CXX_COMPILER_ID}" MATCHES "Clang" AND NOT MSVC)
        file(MAKE_DIRECTORY "${CATA_PGO_DIR}")
        if ("${CMAKE_C_COMPILER_ID}" STREQUAL "${CMAKE_CXX_COMPILER_ID}")
            add_compile_options("-fprofile-generate=${CATA_PGO_DIR}")
        else ()
            add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fprofile-generate=${CATA_PGO_DIR}>")
        endif ()
        add_link_options("-fprofile-generate=${CATA_PGO_DIR}")
        message(STATUS "Profile-guided opt     : GENERATE (Clang IR PGO, dir=${CATA_PGO_DIR})")
    elseif ("${CMAKE_CXX_COMPILER_ID}" STREQUAL "GNU")
        if ("${CMAKE_C_COMPILER_ID}" STREQUAL "GNU")
            add_compile_options("-fprofile-generate=${CATA_PGO_DIR}")
        else ()
            add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fprofile-generate=${CATA_PGO_DIR}>")
        endif ()
        add_link_options("-fprofile-generate=${CATA_PGO_DIR}")
        message(STATUS
            "Profile-guided opt     : GENERATE (GCC instrumentation, dir=${CATA_PGO_DIR})")
    elseif (MSVC)
        file(MAKE_DIRECTORY "${CATA_PGO_DIR}")
        set(_PGD_NAME "cataclysm-tiles.pgd")
        if (NOT TILES)
            set(_PGD_NAME "ccb_headless.pgd")
        endif ()
        add_compile_options("$<$<CONFIG:Release>:/GL>")
        set(CATA_MSVC_PGO_LINK_OPTIONS
            "$<$<CONFIG:Release>:/LTCG:PGINSTRUMENT>"
            "$<$<CONFIG:Release>:/PGD:${CATA_PGO_DIR}/${_PGD_NAME}>"
            "$<$<CONFIG:Release>:/INCREMENTAL:NO>")
        message(STATUS "Profile-guided opt     : GENERATE (MSVC PGD, dir=${CATA_PGO_DIR})")
    else ()
        message(FATAL_ERROR
            "CATA_PGO=GENERATE is unsupported for compiler '${CMAKE_CXX_COMPILER_ID}'")
    endif ()
elseif (CATA_PGO STREQUAL "USE")
    if ("${CMAKE_CXX_COMPILER_ID}" MATCHES "Clang" AND NOT MSVC)
        set(_PGO_PROFILE "${CATA_PGO_PROFILE_FILE}")
        if ("${_PGO_PROFILE}" STREQUAL "")
            if ("${CATA_PGO_DIR}" STREQUAL "")
                message(FATAL_ERROR "CATA_PGO=USE requires CATA_PGO_DIR or CATA_PGO_PROFILE_FILE")
            endif ()
            set(_PGO_PROFILE "${CATA_PGO_DIR}/ccb.profdata")
        endif ()
        if (NOT EXISTS "${_PGO_PROFILE}")
            message(FATAL_ERROR "PGO profile data file does not exist: ${_PGO_PROFILE}")
        endif ()
        if ("${CMAKE_C_COMPILER_ID}" STREQUAL "${CMAKE_CXX_COMPILER_ID}")
            add_compile_options(
                "-fprofile-use=${_PGO_PROFILE}"
                -Wno-profile-instr-out-of-date
                -Wno-profile-instr-unprofiled
                -Wno-backend-plugin)
        else ()
            add_compile_options(
                "$<$<COMPILE_LANGUAGE:CXX>:-fprofile-use=${_PGO_PROFILE}>"
                "$<$<COMPILE_LANGUAGE:CXX>:-Wno-profile-instr-out-of-date>"
                "$<$<COMPILE_LANGUAGE:CXX>:-Wno-profile-instr-unprofiled>"
                "$<$<COMPILE_LANGUAGE:CXX>:-Wno-backend-plugin>")
        endif ()
        add_link_options("-fprofile-use=${_PGO_PROFILE}")
        message(STATUS "Profile-guided opt     : USE (Clang IR PGO profile=${_PGO_PROFILE})")
    elseif ("${CMAKE_CXX_COMPILER_ID}" STREQUAL "GNU")
        if ("${CATA_PGO_DIR}" STREQUAL "" OR NOT EXISTS "${CATA_PGO_DIR}")
            message(FATAL_ERROR "GCC CATA_PGO=USE requires existing CATA_PGO_DIR: ${CATA_PGO_DIR}")
        endif ()
        if ("${CMAKE_C_COMPILER_ID}" STREQUAL "GNU")
            add_compile_options(
                "-fprofile-use=${CATA_PGO_DIR}"
                -fprofile-correction
                -Wno-missing-profile)
        else ()
            add_compile_options(
                "$<$<COMPILE_LANGUAGE:CXX>:-fprofile-use=${CATA_PGO_DIR}>"
                "$<$<COMPILE_LANGUAGE:CXX>:-fprofile-correction>"
                "$<$<COMPILE_LANGUAGE:CXX>:-Wno-missing-profile>")
        endif ()
        add_link_options("-fprofile-use=${CATA_PGO_DIR}" -fprofile-correction)
        message(STATUS "Profile-guided opt     : USE (GCC dir=${CATA_PGO_DIR})")
    elseif (MSVC)
        set(_PGD_NAME "cataclysm-tiles.pgd")
        if (NOT TILES)
            set(_PGD_NAME "ccb_headless.pgd")
        endif ()
        set(_PGD_FILE "${CATA_PGO_DIR}/${_PGD_NAME}")
        if ("${CATA_PGO_DIR}" STREQUAL "" OR NOT EXISTS "${_PGD_FILE}")
            message(FATAL_ERROR "MSVC CATA_PGO=USE requires existing PGD file: ${_PGD_FILE}")
        endif ()
        add_compile_options("$<$<CONFIG:Release>:/GL>")
        set(CATA_MSVC_PGO_LINK_OPTIONS
            "$<$<CONFIG:Release>:/LTCG:PGOPTIMIZE>"
            "$<$<CONFIG:Release>:/PGD:${_PGD_FILE}>"
            "$<$<CONFIG:Release>:/INCREMENTAL:NO>")
        message(STATUS "Profile-guided opt     : USE (MSVC PGD=${_PGD_FILE})")
    else ()
        message(FATAL_ERROR "CATA_PGO=USE is unsupported for compiler '${CMAKE_CXX_COMPILER_ID}'")
    endif ()
else ()
    message(STATUS "Profile-guided opt     : disabled")
endif ()
if (CATA_BINDIST_RPATH AND (_OS_LINUX_ OR _OS_BSD_))
    add_link_options("LINKER:-rpath,$ORIGIN/lib")
endif ()

# Check for build types and libraries
if (TILES)
    message(STATUS "Searching for SDL3 library --")
    # SDL_SetGPURenderState and SDL_GetGPURendererDevice were added in SDL 3.4.0;
    # the GPU shader path requires that floor.
    find_package(SDL3 3.4.0 CONFIG)
    if (NOT (SDL3_FOUND OR TARGET SDL3::SDL3 OR TARGET SDL3::SDL3-static))
        message(FATAL_ERROR
                "The tiles build requires SDL3 >= 3.4.0 to be installed. \
                 Install or build a newer SDL3 development library.")
    endif ()

    message(STATUS "Searching for SDL3_ttf library --")
    find_package(SDL3_ttf CONFIG)
    if (NOT (SDL3_TTF_FOUND OR TARGET SDL3_ttf::SDL3_ttf OR TARGET SDL3_ttf::SDL3_ttf-static))
        message(FATAL_ERROR
                "The tiles build requires SDL3_ttf to be installed.")
    endif ()

    message(STATUS "Searching for SDL3_image library --")
    find_package(SDL3_image CONFIG)
    if (NOT (SDL3_IMAGE_FOUND OR TARGET SDL3_image::SDL3_image
                              OR TARGET SDL3_image::SDL3_image-static))
        message(FATAL_ERROR
                "The tiles build requires SDL3_image to be installed.")
    endif ()
    add_definitions(-DTILES -DUSE_SDL3)
endif ()

if (SOUND)
    message(STATUS "Searching for SDL3_mixer library --")
    find_package(SDL3_mixer CONFIG)
    if (NOT (SDL3_MIXER_FOUND OR TARGET SDL3_mixer::SDL3_mixer
                              OR TARGET SDL3_mixer::SDL3_mixer-static))
        message(FATAL_ERROR
                "SOUND requires SDL3_mixer to be installed.")
    endif()
endif ()

if (BACKTRACE)
    add_definitions(-DBACKTRACE)
    if (LIBBACKTRACE)
        add_definitions(-DLIBBACKTRACE)
    endif ()
    if (_OS_LINUX_ AND NOT MSVC AND DYNAMIC_LINKING)
        add_link_options(-rdynamic)
    endif ()
    if (_OS_BSD_)
        add_link_options(-lexecinfo)
    endif ()
endif ()

if ((LOCALIZE OR BUILD_TESTING) AND "${GETTEXT_MSGFMT_BINARY}" STREQUAL "")
    if(MSVC)
        list(APPEND Gettext_ROOT C:\\msys64\\usr)
        list(APPEND Gettext_ROOT C:\\Program\ Files\\Git\\usr)
    endif(MSVC)
    find_package(Gettext)
endif ()
if (NOT GETTEXT_MSGFMT_EXECUTABLE )
    set(GETTEXT_MSGFMT_EXECUTABLE "${GETTEXT_MSGFMT_BINARY}")
endif()

# Ok. Now create build and install recipes
if (LOCALIZE)
    add_subdirectory(lang)
    add_definitions(-DLOCALIZE)
endif ()

if (USE_HOME_DIR)
    add_definitions(-DUSE_HOME_DIR)
endif ()

if (USE_XDG_DIR)
    add_definitions(-DUSE_XDG_DIR)
endif ()

find_program(CCACHE_FOUND NAMES ccache sccache HINTS ${CMAKE_CURRENT_SOURCE_DIR}/ccache)
if (CCACHE_FOUND AND CATA_CCACHE)
    get_filename_component(_CCACHE_NAME "${CCACHE_FOUND}" NAME_WE)
    if (NOT MSVC AND CATA_PCH AND _CCACHE_NAME STREQUAL "ccache")
        set(_CATA_CCACHE_ENV
            "CCACHE_SLOPPINESS=pch_defines,time_macros,include_file_mtime,include_file_ctime"
            "CCACHE_NOHASHDIR=1"
            "CCACHE_COMPILERCHECK=content")
        set(CMAKE_C_COMPILER_LAUNCHER
            ${CMAKE_COMMAND} -E env ${_CATA_CCACHE_ENV} ${CCACHE_FOUND})
        set(CMAKE_CXX_COMPILER_LAUNCHER
            ${CMAKE_COMMAND} -E env ${_CATA_CCACHE_ENV} ${CCACHE_FOUND})
        if ("${CMAKE_CXX_COMPILER_ID}" STREQUAL "GNU")
            add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fpch-preprocess>)
        endif ()
    else ()
        set(CMAKE_C_COMPILER_LAUNCHER ${CCACHE_FOUND})
        set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_FOUND})
    endif ()
    if (MSVC)
        string(REPLACE /Zi /Z7 CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
        string(REPLACE /Zi /Z7 CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
        string(REPLACE /Zi /Z7 CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO}")
        string(REPLACE /Zi /Z7 CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")
        cmake_path(GET CCACHE_FOUND PARENT_PATH ClToolPath)
        file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/Directory.Build.props "
<Project>
    <PropertyGroup>
        <ClToolPath>${ClToolPath}</ClToolPath>
        <TrackFileAccess>false</TrackFileAccess>
        <UseMultiToolTask>true</UseMultiToolTask>
    </PropertyGroup>
</Project>
        ")
    endif ()
endif ()

if (MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
    include(MSVCDependencies)
    ccb_msvc_dependencies()
endif ()

if (MSVC)
    add_link_options(/OPT:NOICF)
    add_compile_options(
        $<$<CONFIG:Release,MinSizeRel,RelWithDebInfo>:/Gw>
        $<$<CONFIG:Release,MinSizeRel,RelWithDebInfo>:/GF>
    )
elseif (UNIX)
    add_compile_options(
        $<$<CONFIG:Release,MinSizeRel>:-ffunction-sections>
        $<$<CONFIG:Release,MinSizeRel>:-fdata-sections>
    )
    if (APPLE)
        add_link_options($<$<CONFIG:Release,MinSizeRel>:LINKER:-dead_strip>)
    else ()
        add_link_options($<$<CONFIG:Release,MinSizeRel>:LINKER:--gc-sections>)
    endif ()
endif ()

include_directories(${CMAKE_SOURCE_DIR}/src/domains/systems)
add_subdirectory(src)
add_subdirectory(data)
if (NOT MSVC AND CATA_BUILD_CHKJSON)
    add_subdirectory(src/chkjson)
endif()

if(TESTS)
    list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/tests/catch/contrib)
    include(Catch)
    add_subdirectory(tests)
endif()

if (CATA_STANDALONE_TESTS)
    enable_testing()
    add_subdirectory(tests/standalone)
    if (NOT TILES AND TARGET ccb_headless AND NOT TEST ccb.headless.smoke)
        add_test(NAME ccb.headless.smoke
                COMMAND ccb_headless --seed 20261208 --turns 2 --verify-only
                WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
        set_tests_properties(ccb.headless.smoke PROPERTIES TIMEOUT 120)
    endif()
endif()

if (JSON_FORMAT)
    add_subdirectory(tools/format)
endif()
if (CATA_CLANG_TIDY_PLUGIN OR CATA_CLANG_TIDY_EXECUTABLE)
    add_subdirectory(tools/clang-tidy-plugin)
endif()

install(DIRECTORY doc TYPE DOC)

if (RELEASE)
    install(FILES
        ${CMAKE_SOURCE_DIR}/README.md
        ${CMAKE_SOURCE_DIR}/LICENSE.txt
        ${CMAKE_SOURCE_DIR}/LICENSE-OFL-Terminus-Font.txt
        ${CMAKE_SOURCE_DIR}/VERSION.txt
        TYPE DOC)
    if (TILES)
        if (USE_PREFIX_DATA_DIR)
            install(DIRECTORY ${CMAKE_SOURCE_DIR}/gfx
                TYPE DATA)
        else()
            install(DIRECTORY ${CMAKE_SOURCE_DIR}/gfx
                DESTINATION .)
        endif()
    endif()
endif()

configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake_uninstall.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
        IMMEDIATE @ONLY)

add_custom_target(uninstall
        "${CMAKE_COMMAND}"
        -P "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake")
