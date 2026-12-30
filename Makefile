# vim: set expandtab tabstop=4 softtabstop=2 shiftwidth=2:
# Platforms:
# Linux/Cygwin native
#   (don't need to do anything)
# Linux 64-bit
#   make NATIVE=linux64
# Linux 32-bit
#   make NATIVE=linux32
# Linux cross-compile to Win32
#   make CROSS=i686-pc-mingw32-
#   or make CROSS=i586-mingw32msvc-
#   or whichever prefix your crosscompiler uses
#      as long as its name contains mingw32
# Linux cross-compile to OSX with osxcross
#   make CROSS=x86_64-apple-darwin15-
#        NATIVE=osx
#        CLANG=1
#        OSXCROSS=1
#        LIBSDIR=../libs
#        FRAMEWORKSDIR=../Frameworks
# Win32 (non-Cygwin)
#   Run: make NATIVE=win32
# OS X
#   Run: make NATIVE=osx
# Emscripten
#   Run: make NATIVE=emscripten

# Build types:
# Debug (no optimizations)
#  Default
# ccache (use compilation caches)
#  make CCACHE=1
# Release (turn on optimizations)
#  make RELEASE=1
# Tiles (uses SDL rather than ncurses)
#  make TILES=1
# Sound (requires SDL, so TILES must be enabled)
#  make TILES=1 SOUND=1
# Disable gettext, on some platforms the dependencies are hard to wrangle.
#  make LOCALIZE=0
# Disable backtrace support, not available on all platforms
#  make BACKTRACE=0
# Use libbacktrace. Only has effect if BACKTRACE=1. (currently only for MinGW and Linux builds)
#  make LIBBACKTRACE=1
# Instruct $(AR) to create a thick archive, copying to object files to cataclysm.a
#  make THIN_AR=0
# Compile localization files for specified languages
#  make localization LANGUAGES="<lang_id_1>[ lang_id_2][ ...]"
#  (for example: make LANGUAGES="zh_CN zh_TW" for Chinese)
#  make localization LANGUAGES=all
#  (for every .po file in lang/po)
# Enable sanitizer (address, undefined, etc.)
#  make SANITIZE=address
# Enable the string id debugging helper
#  make STRING_ID_DEBUG=1
# Adjust names of build artifacts (for example to allow easily toggling between build types).
#  make BUILD_PREFIX="release-"
# Generate a build artifact prefix from the other build flags.
#  make AUTO_BUILD_PREFIX=1
# Install to system directories.
#  make install
# Install to $DIR ($DIR will contain bin and share directories).
#  make PREFIX=$DIR
#  make PREFIX=$DIR install
# Use user's XDG base directories for save files and configs.
#  make USE_XDG_DIR=1
# Use user's home directory for save files.
#  make USE_HOME_DIR=1
# Use dynamic linking (requires system libraries).
#  make DYNAMIC_LINKING=1
# Use MSYS2 as the build environment on Windows
#  make MSYS2=1
# Turn off all optimizations, even debug-friendly optimizations. Overridden by RELEASE=1
#  make NOOPT=1
# Astyle all source files.
#  make astyle
# Astyle all source files as fast as possible.
#  make astyle-fast
# Check if source files are styled properly.
#  make astyle-check
# Style the whitelisted json files (maintain the current level of styling).
#  make style-json
# Style all json files using the current rules (don't PR this, it's too many changes at once).
#  make style-all-json
# Style all json files in parallel using all available CPU cores (don't make -jX on this, just make)
#  make style-all-json-parallel
# Disable astyle of source files.
#  make ASTYLE=0
# Disable format check of whitelisted json files.
#  make LINTJSON=0
# Disable building tests.
#  make TESTS=0
# Enable running tests.
#  make RUNTESTS=1
# Build source files in order of how often the matching header is included
#  make HEADERPOPULARITY=1

# comment these to toggle them as one sees fit.
# DEBUG is best turned on if you plan to debug in gdb -- please do!
# PROFILE is for use with gprof or a similar program -- don't bother generally.
# RELEASE_FLAGS is flags for release builds.
RELEASE_FLAGS =
WARNINGS = \
  -Werror -Wall -Wextra \
  -Wformat-signedness \
  -Wlogical-op \
  -Wmissing-declarations \
  -Wmissing-noreturn \
  -Wpedantic \
  -Wunused-macros
CXX_WARNINGS = \
  -Wnon-virtual-dtor \
  -Wold-style-cast \
  -Woverloaded-virtual \
  -Wsuggest-override \
  -Wzero-as-null-pointer-constant \
  -Wno-dangling-reference \
  -Wno-c++20-compat
ifeq ($(NATIVE), emscripten)
  # The EM_ASM macro triggers this warning.
  WARNINGS += -Wno-gnu-zero-variadic-macro-arguments
endif
# Uncomment below to disable warnings
#WARNINGS = -w
DEBUGSYMS = -g
#PROFILE = -pg
#OTHERS = -O3
#DEFINES = -DNDEBUG

# Tells ccache to keep comments, as they can be meaningful to the compiler (as to suppress warnings).
export CCACHE_COMMENTS=1

# Disable debug. Comment this out to get logging.
#DEFINES = -DENABLE_LOGGING

# Limit debug to level. Comment out all for all levels.
#DEFINES += -DDEBUG_INFO
#DEFINES += -DDEBUG_WARNING
#DEFINES += -DDEBUG_ERROR
#DEFINES += -DDEBUG_PEDANTIC_INFO

# Limit debug to section. Comment out all for all levels.
#DEFINES += -DDEBUG_ENABLE_MAIN
#DEFINES += -DDEBUG_ENABLE_MAP
#DEFINES += -DDEBUG_ENABLE_MAP_GEN
#DEFINES += -DDEBUG_ENABLE_GAME

# Explicitly let 'char' to be 'signed char' to fix #18776
OTHERS += -fsigned-char

VERSION = CCB

TARGET_NAME = cataclysm
TILES_TARGET_NAME = $(TARGET_NAME)-tiles
ifeq ($(NATIVE), emscripten)
  TILES_TARGET_NAME = $(TARGET_NAME)-tiles.js
endif

TARGET = $(BUILD_PREFIX)$(TARGET_NAME)
TILESTARGET = $(BUILD_PREFIX)$(TILES_TARGET_NAME)
ifeq ($(TILES), 1)
  APPTARGET = $(TILESTARGET)
else
  APPTARGET = $(TARGET)
endif
W32TILESTARGET = $(BUILD_PREFIX)$(TILES_TARGET_NAME).exe
W32TARGET = $(BUILD_PREFIX)$(TARGET_NAME).exe
CHKJSON_BIN = $(BUILD_PREFIX)chkjson
BINDIST_DIR = $(BUILD_PREFIX)bindist
BUILD_DIR = $(CURDIR)
SRC_DIR = src
IMGUI_DIR = $(SRC_DIR)/third-party/imgui
TILES ?= 1
LOCALIZE = 1
ASTYLE_BINARY = astyle
CATA_ENABLE_LUA_PLATFORM ?= 1
CATA_TEST_SUITE ?= all

ifneq ($(CATA_ENABLE_LUA_PLATFORM),1)
  $(error The core game data requires CATA_ENABLE_LUA_PLATFORM=1)
endif

# Disable stale game data warning by default
ifndef WARN_STALE_DATA
    WARN_STALE_DATA = 0
endif

# Enable debug by default
ifndef RELEASE
  RELEASE = 0
endif

# Enable astyle by default
ifndef ASTYLE
  ASTYLE = 1
endif

# Enable json format check by default
ifndef LINTJSON
  LINTJSON = 1
endif

# Enable building a thin archive by default
ifndef THIN_AR
  THIN_AR = 1
endif

# We don't want to have both 'check' and 'tests' as targets, because that will
# result in make trying to build the tests twice in parallel, wasting time
# (The tests target will be launched parallel to the check target, and both
#  will build the tests executable)
# There are three possible outcomes we expect:
#   a. Tests are built and run (check)
#   b. Tests are built (tests)
#   c. Tests are not built
#
# This table defines the expected behavior for the possible values of TESTS and
# RUNTESTS.
# TESTS defaults to 1, RUNTESTS defaults to 0.
#
#   RUNTESTS
# T # | 0 | 1
# E ----------
# S 0 | c | c
# T ----------
# S 1 | b | a
#

# Enable building tests by default
ifndef TESTS
  TESTS = 1
endif

# Disable running tests by default
ifndef RUNTESTS
  RUNTESTS = 0
endif

# Can't run tests if we aren't going to build them
ifeq ($(TESTS), 1)
  ifeq ($(RUNTESTS), 1)
    # Build and run the tests
    TESTSTARGET = check
  else
    # Only build the tests
    TESTSTARGET = tests
  endif
endif

ifeq ($(UNIVERSAL_BINARY), 1)
  override PCH = 0
endif
ifndef PCH
  PCH = 1
endif

ifndef GOLD
ifeq ($(LTO), 1)
  GOLD = 1
else
  GOLD = 0
endif
endif

# Auto-detect MSYS2
ifdef MSYSTEM
  MSYS2 = 1
endif

ifeq ($(MSYS2), 1)
  ifndef CCACHE
    ifneq ($(shell command -v ccache 2>/dev/null),)
      CCACHE = 1
    endif
  endif
endif

ifneq (,$(findstring clang,$(COMPILER)))
  CLANG = $(COMPILER)
endif

# Windows sets the OS environment variable so we can cheaply test for it.
ifneq (,$(findstring Windows_NT,$(OS)))
  IS_WINDOWS_HOST = 1
  ifeq ($(MSYS2),1)
    OS = Msys
  else ifeq ($(MAKE_HOST),x86_64-pc-cygwin)
    OS = Cygwin
  else # MAKE_HOST=x86_64-w64-mingw32
  endif
else
  IS_WINDOWS_HOST = 0
  OS := $(shell uname -o)
endif

ifneq ($(findstring Darwin,$(OS)),)
  ifndef NATIVE
    NATIVE = osx
  endif
  ifndef CLANG
    CLANG = 1
  endif
endif

# Default to disabling clang
ifndef CLANG
  CLANG = 0
endif

# Determine JSON formatter binary name
JSON_FORMATTER_BIN=tools/format/json_formatter.cgi
ifeq ($(MSYS2), 1)
  JSON_FORMATTER_BIN=tools/format/json_formatter.exe
endif
ifneq (,$(findstring mingw32,$(CROSS)))
  JSON_FORMATTER_BIN=tools/format/json_formatter.exe
endif

# Determine zzip compression tool name
ZZIP_BIN=zzip
ifeq ($(MSYS2), 1)
  ZZIP_BIN=zzip.exe
endif
ifneq (,$(findstring mingw32,$(CROSS)))
  ZZIP_BIN=zzip.exe
endif

# Enable backtrace by default
ifndef BACKTRACE
  # ...except not on native Windows builds, because the relevant headers are
  # probably not available
  ifneq ($(MSYS2), 1)
    BACKTRACE = 1
  endif
endif
ifeq ($(BACKTRACE), 1)
  # Also enable libbacktrace on cross-compilation to Windows
  ifndef LIBBACKTRACE
    ifneq (,$(findstring mingw32,$(CROSS)))
      LIBBACKTRACE = 1
    endif
  endif
endif

# tiles object directories are because gcc gets confused
# Appears that the default value of $LD is unsuitable on most systems

# when preprocessor defines change, but the source doesn't
LUA_PLATFORM_OBJECT_SUFFIX = $(if $(filter 1,$(CATA_ENABLE_LUA_PLATFORM)),-lua)
ODIR = $(BUILD_PREFIX)obj$(LUA_PLATFORM_OBJECT_SUFFIX)
ODIRTILES = $(BUILD_PREFIX)obj$(LUA_PLATFORM_OBJECT_SUFFIX)/tiles
W32ODIR = $(BUILD_PREFIX)objwin$(LUA_PLATFORM_OBJECT_SUFFIX)
W32ODIRTILES = $(BUILD_PREFIX)objwin$(LUA_PLATFORM_OBJECT_SUFFIX)/tiles
# The final executable and test archive keep their conventional names, so
# switching Lua modes must explicitly invalidate their link steps.
LUA_PLATFORM_LINK_MODE_STAMP = $(BUILD_PREFIX)obj/.lua-platform-link-mode

ifdef AUTO_BUILD_PREFIX
  BUILD_PREFIX = $(if $(RELEASE),release-)$(if $(DEBUG_SYMBOLS),symbol-)$(if $(TILES),tiles-)$(if $(SOUND),sound-)$(if $(LOCALIZE),local-)$(if $(BACKTRACE),back-$(if $(LIBBACKTRACE),libbacktrace-))$(if $(SANITIZE),sanitize-)$(if $(USE_XDG_DIR),xdg-)$(if $(USE_HOME_DIR),home-)$(if $(DYNAMIC_LINKING),dynamic-)$(if $(MSYS2),msys2-)
  export BUILD_PREFIX
endif

# if $(OS) contains 'BSD'
ifneq ($(findstring BSD,$(OS)),)
  BSD = 1
endif

ifeq ($(PCH), 1)
	CCACHEBIN = CCACHE_SLOPPINESS=pch_defines,time_macros,include_file_ctime,include_file_mtime CCACHE_NOHASHDIR=1 CCACHE_COMPILERCHECK=content ccache
else
	CCACHEBIN = CCACHE_NOHASHDIR=1 CCACHE_COMPILERCHECK=content ccache
endif

ifeq ($(STRING_ID_DEBUG), 1)
	DEFINES += -DCATA_STRING_ID_DEBUGGING
endif

ifeq ($(WARN_STALE_DATA), 0)
    DEFINES += -DNO_STALE_DATA_WARN
endif

# This sets CXX and so must be up here
ifneq ($(CLANG), 0)
  # Allow setting specific CLANG version
  ifeq ($(CLANG), 1)
    CLANGCMD = clang++
  else
    CLANGCMD = $(CLANG)
  endif
  ifeq ($(NATIVE), osx)
    USE_LIBCXX = 1
  endif
  ifeq ($(BSD), 1)
    ifndef USE_LIBCXX
      USE_LIBCXX = 1
    endif
  endif
  ifdef USE_LIBCXX
    OTHERS += -stdlib=libc++
    LDFLAGS += -stdlib=libc++ -Wno-unused-command-line-argument
  endif
  ifeq ($(CCACHE), 1)
    CXX = CCACHE_CPP2=1 $(CCACHEBIN) $(CROSS)$(CLANGCMD)
    LD  = CCACHE_CPP2=1 $(CCACHEBIN) $(CROSS)$(CLANGCMD)
    CC  = CCACHE_CPP2=1 $(CCACHEBIN) $(CROSS)$(subst ++,,$(CLANGCMD))
  else
    CXX = $(CROSS)$(CLANGCMD)
    LD  = $(CROSS)$(CLANGCMD)
    CC  = $(CROSS)$(subst ++,,$(CLANGCMD))
  endif
  CXX_WARNINGS += -Wno-unknown-warning-option
  WARNINGS += -Wno-unknown-warning-option
else
  # Compiler version & target machine - used later for MXE ICE workaround
  ifdef CROSS
    CXXVERSION := $(shell $(CROSS)$(CXX) --version | grep -i gcc | sed 's/^.* //g')
    CXXMACHINE := $(shell $(CROSS)$(CXX) -dumpmachine)
  endif

  # Expand at reference time to avoid recursive reference
  ifneq ($(COMPILER),)
    OS_COMPILER := $(COMPILER)
    OS_LINKER := $(COMPILER)
  else
    OS_COMPILER := $(CXX)
    OS_LINKER := $(CXX)
  endif
  # Appears that the default value of $LD is unsuitable on most systems
  ifeq ($(CCACHE), 1)
    CXX = $(CCACHEBIN) $(CROSS)$(OS_COMPILER)
    LD  = $(CCACHEBIN) $(CROSS)$(OS_LINKER)
  else
    CXX = $(CROSS)$(OS_COMPILER)
    LD  = $(CROSS)$(OS_LINKER)
  endif
  CXX_WARNINGS += -Wno-unknown-warning
  WARNINGS += -Wno-unknown-warning
  # GCC 16 -Wsfinae-incomplete: SFINAE on incomplete forward-declared types
  # (e.g. std::reference_wrapper<vehicle>) is link-compatible across TUs.
  GCC_MAJOR := $(shell $(CROSS)$(OS_COMPILER) -dumpversion 2>/dev/null | cut -d. -f1)
  ifeq ($(shell expr $(GCC_MAJOR) \>= 16 2>/dev/null), 1)
    CXX_WARNINGS += -Wno-error=sfinae-incomplete -Wno-error=maybe-uninitialized -Wno-error=array-bounds
  endif
endif

STRIP = $(CROSS)strip
RC  = $(CROSS)windres
AR  = $(CROSS)ar
CXX_TARGET_MACHINE := $(shell $(CXX) -dumpmachine 2>/dev/null)
# -mcx16 is an x86 compiler flag and breaks ARM/aarch64 builds.
CX16_TARGETS := x86_64% i686%

LDFLAGS += $(PROFILE)

ifneq ($(SANITIZE),)
  SANITIZE_FLAGS := -fsanitize=$(SANITIZE) -fno-sanitize-recover=all -fno-omit-frame-pointer
  CXXFLAGS += $(SANITIZE_FLAGS)
  LDFLAGS += $(SANITIZE_FLAGS)
endif

# enable optimizations. slow to build
ifeq ($(RELEASE), 1)
  ifeq ($(NATIVE), osx)
    ifeq ($(shell $(CXX) -E -Os - < /dev/null > /dev/null 2>&1 && echo fos),fos)
      OPTLEVEL = -Os
    else
      OPTLEVEL = -O3
    endif
  else ifeq ($(NATIVE), emscripten)
    OPTLEVEL = -Os
  else
    # MXE ICE Workaround
    # known bad on 4.9.3 and 4.9.4, if it gets fixed this could include a version test too
    ifeq ($(CXXMACHINE), x86_64-w64-mingw32.static)
      OPTLEVEL = -O3
    else
      OPTLEVEL = -O2
    endif
  endif

  ifeq ($(LTO), 1)
    ifneq ($(CLANG), 0)
      # LLVM's LTO will complain if the optimization level isn't between O0 and
      # O3 (inclusive)
      OPTLEVEL = -O3
    endif
  endif
  CXXFLAGS += $(OPTLEVEL)

  ifeq ($(LTO), 1)
    ifeq ($(NATIVE), osx)
      ifneq ($(CLANG), 0)
        LTOFLAGS += -flto=full
      endif
    else
      ifeq ($(GOLD), 1)
        LDFLAGS += -fuse-ld=gold # This breaks in OS X because gold can only produce ELF binaries, not Mach
      endif
    endif

    ifneq ($(CLANG), 0)
      LTOFLAGS += -flto
    else
      LTOFLAGS += -flto=jobserver -flto-odr-type-merging
      ifeq ($(shell expr $(GCC_MAJOR) \<= 9 2>/dev/null), 1)
        LTOFLAGS += -Wno-error=uninitialized -Wno-error=maybe-uninitialized
      endif
    endif
  endif
  LTOFLAGS += -Wodr
  CXXFLAGS += $(LTOFLAGS)

  # OTHERS += -mmmx -m3dnow -msse -msse2 -msse3 -mfpmath=sse -mtune=native
  # OTHERS += -march=native # Uncomment this to build an optimized binary for your machine only

  # Strip symbols, generates smaller executable.
  OTHERS += $(RELEASE_FLAGS)
  DEBUG =
  ifndef DEBUG_SYMBOLS
    ifeq ($(BACKTRACE), 1)
      DEBUGSYMS = -g1
    else
      DEBUGSYMS =
    endif
  endif
  DEFINES += -DRELEASE
  # Check for astyle or JSON regressions on release builds.
  ifeq ($(ASTYLE), 1)
    CHECKS += astyle-check
  endif
  ifeq ($(LINTJSON), 1)
    CHECKS += style-json
  endif
else
  ifeq ($(NOOPT), 1)
    # While gcc claims to include all information required for
    # debugging at -Og, at least with gcc 8.3, control flow
    # doesn't move line-by-line at -Og.  Provide a command-line
    # way to turn off optimization (make NOOPT=1) entirely.
    OPTLEVEL = -O0
  else
    ifeq ($(NATIVE),emscripten)
      OPTLEVEL = -O3
    else ifeq ($(shell $(CXX) -E -Og - < /dev/null > /dev/null 2>&1 && echo fog),fog)
      OPTLEVEL = -Og
    else
      OPTLEVEL = -O0
    endif
  endif
  CXXFLAGS += $(OPTLEVEL)
endif

ifeq ($(OS),Cygwin)
  CXX_STD = -std=gnu++17
  C_STD = -std=gnu17
else
  CXX_STD = -std=c++17
  C_STD = -std=c17
endif

ifeq ($(CYGWIN),1)
WARNINGS += -Wimplicit-fallthrough=0
endif

ifeq ($(PCH), 1)
  PCHFLAGS = -Winvalid-pch
  PCH_H = pch/main-pch.hpp

  ifeq ($(CLANG), 0)
    PCHFLAGS += -include pch/main-pch.hpp
    ifeq ($(CCACHE), 1)
      PCHFLAGS += -fpch-preprocess
    endif
    PCH_P = $(ODIR)/$(PCH_H).gch
  else
    PCH_P = $(ODIR)/$(PCH_H).pch
    PCHFLAGS += -include-pch $(PCH_P)

    # FIXME: dirty hack ahead
    # ccache won't wort with clang unless it supports -fno-pch-timestamp
    ifeq ($(CCACHE), 1)
      CLANGVER := $(shell echo 'int main(void){return 0;}'|$(CXX) -Xclang -fno-pch-timestamp -x c++ -o _clang_ver.o -c - 2>&1 || echo fail)
      ifneq ($(CLANGVER),)
        PCHFLAGS = ""
        PCH_H = ""
        PCH_P = ""
        PCH = 0
        $(warning your clang version does not support -fno-pch-timestamp: $(CLANGVER) ($(.SHELLSTATUS)))
      else
        CXXFLAGS += -Xclang -fno-pch-timestamp
      endif
    endif

  endif
endif

CPPFLAGS += -Isrc -Isrc/domains/systems -I$(ODIR) -isystem ${SRC_DIR}/third-party -isystem ${SRC_DIR}/third-party/asio/asio/include $(DEFINES)
CXXFLAGS += $(WARNINGS) $(DEBUG) $(DEBUGSYMS) $(PROFILE) $(OTHERS)
TOOL_CXXFLAGS = -DCATA_IN_TOOL
DEFINES += -DZSTD_STATIC_LINKING_ONLY -DZSTD_DISABLE_ASM -DFMT_USE_LOCALE=0

BINDIST_EXTRAS += README.md data doc LICENSE.txt LICENSE-OFL-Terminus-Font.txt VERSION.txt
BINDIST_NAME = Cataclysm-Cleanwater-Bomb
BINDIST    = $(BUILD_PREFIX)$(BINDIST_NAME).tar.gz
W32BINDIST = $(BUILD_PREFIX)$(BINDIST_NAME).zip
BINDIST_CMD    = tar --transform=s@^$(BINDIST_DIR)@$(BINDIST_NAME)@ -czvf $(BINDIST) $(BINDIST_DIR)
W32BINDIST_CMD = cd $(BINDIST_DIR) && zip -r ../$(W32BINDIST) * && cd $(BUILD_DIR)


# Check if called without a special build target
ifeq ($(NATIVE),)
  ifeq ($(CROSS),)
    ifeq ($(OS),Cygwin)
      DEFINES += -DCATA_NO_CPP11_STRING_CONVERSIONS
      TARGETSYSTEM=CYGWIN
    else
      TARGETSYSTEM=LINUX
    endif
  endif
endif

# Linux 64-bit
ifeq ($(NATIVE), linux64)
  CXXFLAGS += -m64
  LDFLAGS += -m64
  TARGETSYSTEM=LINUX
  ifeq ($(GOLD), 1)
    CXXFLAGS += -fuse-ld=gold
    LDFLAGS += -fuse-ld=gold -Wl,--detect-odr-violations
  endif
  ifeq ($(MOLD), 1)
    CXXFLAGS += -fuse-ld=mold
    LDFLAGS += -fuse-ld=mold
  endif
else
  # Linux 32-bit
  ifeq ($(NATIVE), linux32)
    CXXFLAGS += -m32
    LDFLAGS += -m32
    TARGETSYSTEM=LINUX
    ifeq ($(GOLD), 1)
      CXXFLAGS += -fuse-ld=gold
      LDFLAGS += -fuse-ld=gold -Wl,--detect-odr-violations
    endif
    ifeq ($(MOLD), 1)
      CXXFLAGS += -fuse-ld=mold
      LDFLAGS += -fuse-ld=mold
    endif
  endif
endif

# OSX
ifeq ($(NATIVE), osx)
  DEFINES += -DMACOSX
  CXXFLAGS += -mmacosx-version-min=10.15
  CFLAGS += -mmacosx-version-min=10.15
  LDFLAGS += -mmacosx-version-min=10.15 -framework CoreFoundation -Wl,-headerpad_max_install_names
  # doesn't use GNU ar
  THIN_AR=0
  ifeq ($(UNIVERSAL_BINARY), 1)
    CXXFLAGS += -arch x86_64 -mcx16 -arch arm64
    CFLAGS += -arch x86_64 -mcx16 -arch arm64
    LDFLAGS += -arch x86_64 -arch arm64
  else
    ifneq ($(findstring x86-64,$(shell $(CXX) -v 2>&1 | grep Target: | awk '{print $2}')),)
      CXXFLAGS += -mcx16
      CFLAGS += -mcx16
    endif
  endif
  ifdef FRAMEWORK
    SDL_FRAMEWORK_GLOB := SDL3.*
    ifeq ($(FRAMEWORKSDIR),)
      FRAMEWORKSDIR := $(strip $(if $(shell [ -d $(HOME)/Library/Frameworks ] && echo 1), \
                             $(if $(shell find $(HOME)/Library/Frameworks -name '$(SDL_FRAMEWORK_GLOB)'), \
                               $(HOME)/Library/Frameworks,),))
    endif
    ifeq ($(FRAMEWORKSDIR),)
      FRAMEWORKSDIR := $(strip $(if $(shell find /Library/Frameworks -name '$(SDL_FRAMEWORK_GLOB)'), \
                                 /Library/Frameworks,))
    endif
    ifeq ($(FRAMEWORKSDIR),)
      $(error "SDL framework not found")
    endif
  endif
  BINDIST_CMD = tar -s"@^$(BINDIST_DIR)@$(BINDIST_NAME)@" -czvf $(BINDIST) $(BINDIST_DIR)
endif

# Win32 (MinGW32 or MinGW-w64(32bit)?)
ifeq ($(NATIVE), win32)
# Any reason not to use -m32 on MinGW32?
  TARGETSYSTEM=WINDOWS
else
  # Win64 (MinGW-w64?)
  ifeq ($(NATIVE), win64)
    CXXFLAGS += -m64
    LDFLAGS += -m64
    TARGETSYSTEM=WINDOWS
  endif
endif

# MSYS2
ifeq ($(MSYS2), 1)
  TARGETSYSTEM=WINDOWS
  ifneq ($(LLD), 0)
    ifneq ($(shell command -v ld.lld 2>/dev/null),)
      LDFLAGS += -fuse-ld=lld
    endif
  endif
endif

# Cygwin
ifeq ($(NATIVE), cygwin)
  TARGETSYSTEM=CYGWIN
endif

# Emscripten
ifeq ($(NATIVE), emscripten)
  CXX=emcc
  LD=emcc
  ifeq ($(CCACHE), 1)
    CXX=$(CCACHEBIN) emcc
    LD=$(CCACHEBIN) emcc
  endif

  # Flags that are common across compile and link phases.
  $(error WebAssembly tiles builds are unavailable during the SDL3 migration; use a native tiles build)
  EMCC_COMMON_FLAGS = -fexceptions

  ifneq ($(RELEASE), 1)
    EMCC_COMMON_FLAGS += -g
  endif

  CXXFLAGS += $(EMCC_COMMON_FLAGS)
  LDFLAGS += $(EMCC_COMMON_FLAGS)

  LDFLAGS += -sFORCE_FILESYSTEM
  LDFLAGS += -sEXPORTED_RUNTIME_METHODS=['FS','stackTrace','jsStackTrace']
  LDFLAGS += -sINITIAL_MEMORY=512MB
  LDFLAGS += -sMAXIMUM_MEMORY=4GB
  LDFLAGS += -sALLOW_MEMORY_GROWTH
  LDFLAGS += -sSTACK_SIZE=262144
  LDFLAGS += -sASYNCIFY
  LDFLAGS += -sASYNCIFY_STACK_SIZE=16384
  LDFLAGS += -sENVIRONMENT=web
  LDFLAGS += -lidbfs.js
  LDFLAGS += -lembind
  LDFLAGS += -sWASM_BIGINT # Browser will require BigInt support.
  LDFLAGS += -sMAX_WEBGL_VERSION=2

  ifeq ($(RELEASE), 1)
    # Release-mode Linker flags.
    LDFLAGS += -Os
    LDFLAGS += -sLZ4
  else
    # Debug mode linker flags.
    LDFLAGS += -O1 # Emscripten link time is slow, so use low optimization level.
    LDFLAGS += -sFS_DEBUG
    LDFLAGS += -gseparate-dwarf
  endif
endif

# MXE cross-compile to win32
ifneq (,$(findstring mingw32,$(CROSS)))
  DEFINES += -DCROSS_LINUX
  TARGETSYSTEM=WINDOWS
endif

ifneq ($(TARGETSYSTEM),WINDOWS)
  WARNINGS += -Wredundant-decls
endif

# Global settings for Windows targets
ifeq ($(TARGETSYSTEM),WINDOWS)
  DEFINES += -DWIN32_LEAN_AND_MEAN
  CHKJSON_BIN = chkjson.exe
  TARGET = $(W32TARGET)
  BINDIST = $(W32BINDIST)
  BINDIST_CMD = $(W32BINDIST_CMD)
  ODIR = $(W32ODIR)
  ifeq ($(DYNAMIC_LINKING), 1)
    # Windows isn't sold with programming support, these are static to remove MinGW dependency.
    LDFLAGS += -static-libgcc -static-libstdc++
  else
    LDFLAGS += -static
  endif
  W32FLAGS += -Wl,-stack,12000000,-subsystem,windows
  RFLAGS = -J rc -O coff
  ifeq ($(NATIVE), win64)
    RFLAGS += -F pe-x86-64
  endif
endif

ifeq ($(shell git rev-parse --is-inside-work-tree),true)
  # We have a git repository, use git version
  DEFINES += -DGIT_VERSION
endif

PKG_CONFIG = $(CROSS)pkg-config

# Utility and pure-headless targets should not require desktop SDL dependencies.
NO_SDL_GOALS = clean clean-lang clean-tests distclean localization lang/mo_built.stamp \
  python-check astyle astyle-check astyle-fast style-json style-all-json style-all-json-parallel \
  tools/format/json_formatter.cgi ccb_headless version prefix
ifneq ($(MAKECMDGOALS),)
  ifeq ($(filter-out $(NO_SDL_GOALS) %ccb_headless,$(MAKECMDGOALS)),)
    override SDL3 = 0
    override SDL = 0
    override TILES = 0
    override SOUND = 0
  endif
endif

# SDL2 support was removed; SDL3 is the only tiles backend. SDL3=1 stays a
# spelling of TILES=1 so old command lines keep working, and SDL3=0 is a hard
# error rather than a silent switch to a curses build.
ifeq ($(SDL3), 1)
  TILES = 1
endif
ifeq ($(SDL3), 0)
  ifeq ($(TILES), 1)
    $(error SDL3=0 is no longer supported: SDL2 support was removed and SDL3 is the only tiles backend. Drop the flag, or build without TILES=1 for a text-only compilation)
  endif
endif

ifeq ($(TILES), 1)
  SDL = 1
  # SDL_SetGPURenderState and SDL_GetGPURendererDevice were added in SDL 3.4.0.
  # macOS FRAMEWORK builds resolve SDL3 via Apple framework lookup rather than
  # pkg-config, so skip the version check there; non-framework macOS still
  # uses pkg-config and gets the check.
  SDL3_DO_VERSION_CHECK := 1
  ifeq ($(NATIVE),osx)
    ifdef FRAMEWORK
      SDL3_DO_VERSION_CHECK :=
    endif
  endif
  ifeq ($(SDL3_DO_VERSION_CHECK),1)
    SDL3_VERSION_OK := $(shell $(PKG_CONFIG) --atleast-version=3.4.0 sdl3 && echo ok)
    ifneq ($(SDL3_VERSION_OK),ok)
      $(error SDL3 >= 3.4.0 required for the GPU shader path; install or build a newer SDL3)
    endif
  endif
endif

ifeq ($(SDL), 1)
  TILES = 1
endif

ifeq ($(TILES), 1)
  SDL = 1
  BINDIST_EXTRAS += gfx
  ifeq ($(NATIVE),osx)
    ifdef FRAMEWORK
      OSX_INC = -F$(FRAMEWORKSDIR) \
		-I$(FRAMEWORKSDIR)/SDL3.framework/Headers \
		-I$(FRAMEWORKSDIR)/SDL3_image.framework/Headers \
		-I$(FRAMEWORKSDIR)/SDL3_ttf.framework/Headers
      LDFLAGS += -F$(FRAMEWORKSDIR) -rpath $(FRAMEWORKSDIR) \
		 -framework SDL3 -framework SDL3_image -framework SDL3_ttf -framework Cocoa
      CXXFLAGS += $(OSX_INC)
    else
      CXXFLAGS += $(subst -I,-isystem ,$(shell $(PKG_CONFIG) --cflags sdl3 sdl3-image sdl3-ttf))
      LDFLAGS += -framework Cocoa $(shell $(PKG_CONFIG) --libs sdl3 sdl3-image sdl3-ttf)
    endif
    CXXFLAGS += $(subst -I,-isystem ,$(shell $(PKG_CONFIG) --cflags freetype2))
    LDFLAGS += $(shell $(PKG_CONFIG) --libs freetype2)
  else ifneq ($(NATIVE),emscripten)
    CXXFLAGS += $(subst -I,-isystem ,$(shell $(PKG_CONFIG) --cflags sdl3))
    CXXFLAGS += $(subst -I,-isystem ,$(shell $(PKG_CONFIG) --cflags sdl3-image sdl3-ttf))
    CXXFLAGS += $(subst -I,-isystem ,$(shell $(PKG_CONFIG) --cflags freetype2))

    ifeq ($(STATIC), 1)
      LDFLAGS += $(shell $(PKG_CONFIG) sdl3 --static --libs)
    else
      LDFLAGS += $(shell $(PKG_CONFIG) sdl3 --libs)
    endif

    LDFLAGS += $(shell $(PKG_CONFIG) --libs sdl3-image sdl3-ttf)
    LDFLAGS += $(shell $(PKG_CONFIG) --libs freetype2)
  endif

  DEFINES += -DTILES

  ifeq ($(TARGETSYSTEM),WINDOWS)
    ifndef DYNAMIC_LINKING
      # These differ depending on what SDL is configured to use.
      ifneq (,$(findstring mingw32,$(CROSS)))
        # We use pkg-config to find out which libs are needed with MXE
        LDFLAGS += $(shell $(PKG_CONFIG) --libs sdl3-image sdl3-ttf)
      else
        ifeq ($(MSYS2),1)
          LDFLAGS += -Wl,--start-group -lharfbuzz -lfreetype -Wl,--end-group -lgraphite2 -lpng -lz -ltiff -lbz2 -lglib-2.0 -llzma -lws2_32 -lwebp -ljpeg -luuid
        else
          LDFLAGS += -lfreetype -lpng -lz -ljpeg -lbz2
        endif
      endif
    else
      # Currently none needed by the game itself (only used by the SDL layer).
      # Placeholder for future use (savegame compression, etc).
      LDFLAGS +=
    endif
    TARGET = $(W32TILESTARGET)
    ODIR = $(W32ODIRTILES)
  else
    TARGET = $(TILESTARGET)
    ODIR = $(ODIRTILES)
  endif
else
  ifneq ($(MAKECMDGOALS),)
    ifeq ($(filter-out $(NO_SDL_GOALS) %ccb_headless,$(MAKECMDGOALS)),)
      # Utility / pure-headless simulation target only.
    else
      $(error Terminal CURSES/ImTui builds are retired; build cataclysm-tiles (TILES=1) or ccb_headless)
    endif
  else
    $(error Terminal CURSES/ImTui builds are retired; build cataclysm-tiles (TILES=1) or ccb_headless)
  endif
endif # TILES

ifeq ($(SOUND), 1)
  CXXFLAGS += $(subst -I,-isystem ,$(shell $(PKG_CONFIG) --cflags sdl3-mixer))
  LDFLAGS += $(shell $(PKG_CONFIG) --libs sdl3-mixer)
  ifneq ($(NATIVE),osx)
    LDFLAGS += -lpthread
  endif

  CXXFLAGS += -DSDL_SOUND
endif

# We don't use SDL_main -- we have proper main()/WinMain()
CXXFLAGS := $(filter-out -Dmain=SDL_main,$(CXXFLAGS))
LDFLAGS := $(filter-out -lSDL3main,$(LDFLAGS))

ifeq ($(BSD), 1)
  # BSDs have backtrace() and friends in a separate library
  ifeq ($(BACKTRACE), 1)
    LDFLAGS += -lexecinfo
    # ...which requires the frame pointer
    CXXFLAGS += -fno-omit-frame-pointer
  endif

  # libexecinfo may be located in /usr/local on BSD
  CXXFLAGS += -I/usr/local/include
  LDFLAGS += -L/usr/local/lib
endif

# Global settings for Windows targets (at end)
ifeq ($(TARGETSYSTEM),WINDOWS)
  LDFLAGS += -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lversion -lWindowsApp -lmincore -lBcrypt
  ifeq ($(BACKTRACE),1)
    LDFLAGS += -ldbghelp
  endif
endif

ifeq ($(BACKTRACE),1)
  DEFINES += -DBACKTRACE
  ifeq ($(LIBBACKTRACE),1)
      DEFINES += -DLIBBACKTRACE
      LDFLAGS += -lbacktrace
      ifneq ("$(wildcard LICENSE-libbacktrace.txt)","")
        BINDIST_EXTRAS += LICENSE-libbacktrace.txt
      endif
  endif
endif

ifeq ($(LOCALIZE),1)
  DEFINES += -DLOCALIZE
  LOCALIZE_TEST_DEPS = localization $(TEST_MO)
endif

ifeq ($(THIN_AR), 1)
  AR_FLAGS = --thin
else
  AR_FLAGS =
endif

ifeq ($(TARGETSYSTEM),LINUX)
  ifneq ($(filter $(CX16_TARGETS),$(CXX_TARGET_MACHINE)),)
    CFLAGS += -mcx16
    CXXFLAGS += -mcx16
  endif
  BINDIST_EXTRAS += cataclysm-launcher
  ifeq ($(TILES),1)
    # bundle-sdl3-linux.sh fills bindist/lib/; RUNPATH=$$ORIGIN/lib lets
    # the binary resolve bundled libs without the launcher.
    LDFLAGS += -Wl,-rpath,'$$ORIGIN/lib'
    BUNDLE_SDL3_LINUX = 1
  endif
  ifneq ("$(wildcard LICENSE-SDL.txt)","")
    BINDIST_EXTRAS += LICENSE-SDL.txt
    ifeq ($(TILES),1)
      ifneq ("$(wildcard LICENSE-SDL3_image.txt)","")
        BINDIST_EXTRAS += LICENSE-SDL3_image.txt
      endif
      ifneq ("$(wildcard LICENSE-SDL3_ttf.txt)","")
        BINDIST_EXTRAS += LICENSE-SDL3_ttf.txt
      endif
      ifneq ("$(wildcard LICENSE-SDL3_mixer.txt)","")
        BINDIST_EXTRAS += LICENSE-SDL3_mixer.txt
      endif
    endif
  endif
  ifeq ($(BACKTRACE),1)
    # -rdynamic needed for symbols in backtraces
    LDFLAGS += -rdynamic
  endif
endif

ifeq ($(TARGETSYSTEM),CYGWIN)
  ifneq ($(filter $(CX16_TARGETS),$(CXX_TARGET_MACHINE)),)
    CFLAGS += -mcx16
    CXXFLAGS += -mcx16
  endif
  BINDIST_EXTRAS += cataclysm-launcher
  DEFINES += -D_GLIBCXX_USE_C99_MATH_TR1
endif

ifeq ($(MSYS2),1)
  DEFINES += -DMSYS2 -D_GLIBCXX_USE_C99_MATH_TR1
  # pkg-config on MSYS2 emits -I<prefix>/bin/../include; passing it as
  # -isystem breaks GCC's #include_next <stdlib.h> in <cstdlib>.
  CXXFLAGS := $(subst __ISYS__,-isystem ,$(filter-out __ISYS__%/bin/../include,$(subst -isystem ,__ISYS__,$(CXXFLAGS))))
endif

CFLAGS += $(C_STD) $(WARNINGS) -fvisibility=hidden
CXXFLAGS += $(CXX_STD) $(CXX_WARNINGS) -fvisibility=hidden -fvisibility-inlines-hidden
ifeq ($(RELEASE), 1)
  CFLAGS += -ffunction-sections -fdata-sections
  CXXFLAGS += -ffunction-sections -fdata-sections
  ifeq ($(TARGETSYSTEM), LINUX)
    LDFLAGS += -Wl,--gc-sections
  else ifeq ($(NATIVE), osx)
    LDFLAGS += -Wl,-dead_strip
  endif
endif
ifeq ($(CATA_ENABLE_LUA_PLATFORM),1)
  DEFINES += -DCATA_ENABLE_LUA_PLATFORM=1
  CXXFLAGS += -I$(SRC_DIR)/lua
  # Native Lua modules resolve the public Lua C API from the host process.
  # Override hidden visibility only for bundled Lua C objects, not game C++.
  LUA_NATIVE_CFLAGS := -fvisibility=default
  ifeq ($(NATIVE),osx)
    LUA_NATIVE_CFLAGS += -DLUA_USE_DLOPEN
    LDFLAGS += -Wl,-export_dynamic
  else ifeq ($(TARGETSYSTEM),LINUX)
    LUA_NATIVE_CFLAGS += -DLUA_USE_DLOPEN
    LDFLAGS += -ldl -Wl,--export-dynamic
  else ifeq ($(TARGETSYSTEM),WINDOWS)
    # Lua's own LUA_CORE/LUA_LIB headers mark public functions dllexport.
    # Do not apply LUA_BUILD_AS_DLL to game C++ callers of the static library.
    LUA_NATIVE_CFLAGS += -DLUA_BUILD_AS_DLL
  endif
else
  DEFINES += -DCATA_ENABLE_LUA_PLATFORM=0
  # The disabled stub still exposes sol::table in linkable declarations.
  CXXFLAGS += -I$(SRC_DIR)/lua
endif

# Enumerations of all the source files and headers.
MODULAR_SUBDIRS := core protocol sim scripting session domains legacy_frontends activities
MODULAR_CPP_SOURCES := $(foreach dir,$(MODULAR_SUBDIRS),$(wildcard $(SRC_DIR)/$(dir)/*.cpp $(SRC_DIR)/$(dir)/*/*.cpp $(SRC_DIR)/$(dir)/*/*/*.cpp))
MODULAR_HEADERS := $(foreach dir,$(MODULAR_SUBDIRS),$(wildcard $(SRC_DIR)/$(dir)/*.h $(SRC_DIR)/$(dir)/*/*.h $(SRC_DIR)/$(dir)/*/*/*.h))
ifeq ($(HEADERPOPULARITY), 1)
  # Alternate source file enumeration sorted in order of how many times the matching header file is included in source files
  SOURCES := $(shell echo "$$(echo $$(grep -oh "^#include \"[^\"]*.h\"" $(SRC_DIR)/*.cpp | sort | uniq -c | sort -rn | cut -d \" -f 2 | sed -e 's/\.h$$/.cpp/' | sed -e 's/^/$(SRC_DIR)\//') | xargs -n 1 ls 2> /dev/null; ls -1 $(SRC_DIR)/*.cpp)" | awk '!x[$$0]++') $(MODULAR_CPP_SOURCES)
else
  SOURCES := $(wildcard $(SRC_DIR)/*.cpp) $(MODULAR_CPP_SOURCES)
endif
SOURCES := $(filter-out $(SRC_DIR)/session/headless_main.cpp $(SRC_DIR)/session/server_main.cpp,$(SOURCES))
C_SOURCES := $(SRC_DIR)/core/cata_allocator_c.c
LUA_C_SOURCE_NAMES := \
  lapi.c \
  lauxlib.c \
  lbaselib.c \
  lcode.c \
  lcorolib.c \
  lctype.c \
  ldblib.c \
  ldebug.c \
  ldo.c \
  ldump.c \
  lfunc.c \
  lgc.c \
  linit.c \
  liolib.c \
  llex.c \
  lmathlib.c \
  lmem.c \
  loadlib.c \
  lobject.c \
  lopcodes.c \
  loslib.c \
  lparser.c \
  lstate.c \
  lstring.c \
  lstrlib.c \
  ltable.c \
  ltablib.c \
  ltm.c \
  lundump.c \
  lutf8lib.c \
  lvm.c \
  lzio.c
LUA_C_SOURCES := $(addprefix $(SRC_DIR)/lua/,$(LUA_C_SOURCE_NAMES))
LUA_PLATFORM_ENABLED_SOURCES := \
  $(SRC_DIR)/scripting/lua_platform/lua_content_registry_forwarders_entities.cpp \
  $(SRC_DIR)/scripting/lua_platform/lua_content_registry_forwarders_world.cpp \
  $(SRC_DIR)/scripting/lua_platform/lua_platform_dialogue.cpp \
  $(SRC_DIR)/scripting/lua_platform/lua_platform_mapgen_dispatch.cpp \
  $(SRC_DIR)/scripting/lua_platform/lua_platform_snapshots.cpp \
  $(SRC_DIR)/scripting/lua_platform/lua_platform_registry.cpp \
  $(SRC_DIR)/scripting/lua_platform/lua_platform_services.cpp \
  $(SRC_DIR)/scripting/lua_platform/lua_platform_values.cpp \
  $(SRC_DIR)/scripting/lua_platform/lua_script_hook_adapter_ext.cpp
THIRD_PARTY_SOURCES := $(wildcard $(SRC_DIR)/third-party/flatbuffers/*.cpp $(SRC_DIR)/third-party/fmt/*.cc)
THIRD_PARTY_C_SOURCES := $(wildcard $(SRC_DIR)/third-party/zstd/common/*.c $(SRC_DIR)/third-party/zstd/compress/*.c $(SRC_DIR)/third-party/zstd/decompress/*.c)
HEADERS := $(wildcard $(SRC_DIR)/*.h) $(MODULAR_HEADERS)
TESTSRC := $(wildcard tests/*.cpp)
TESTHDR := $(wildcard tests/*.h)
JSON_FORMATTER_SOURCES := $(wildcard tools/format/*.cpp) src/domains/systems/wcwidth.cpp src/domains/systems/json.cpp src/domains/systems/json_out.cpp src/domains/systems/json_object.cpp src/domains/systems/json_array.cpp src/domains/systems/json_text_in.cpp src/domains/systems/json_errors_read.cpp
JSON_FORMATTER_HEADERS := $(wildcard tools/format/*.h)
ZZIP_SOURCES := tools/save/zzip_main.cpp
CHKJSON_SOURCES := $(wildcard src/chkjson/*.cpp) src/domains/systems/wcwidth.cpp src/domains/systems/json.cpp src/domains/systems/json_out.cpp src/domains/systems/json_object.cpp src/domains/systems/json_array.cpp src/domains/systems/json_text_in.cpp src/domains/systems/json_errors_read.cpp
CLANG_TIDY_PLUGIN_SOURCES := \
  $(wildcard tools/clang-tidy-plugin/*.cpp tools/clang-tidy-plugin/*/*.cpp)
CLANG_TIDY_PLUGIN_HEADERS := \
  $(wildcard tools/clang-tidy-plugin/*.h tools/clang-tidy-plugin/*/*.h)
# Using sort here because it has the side-effect of deduplicating the list
ASTYLE_SOURCES := $(sort \
  $(SOURCES) \
  $(C_SOURCES) \
  $(HEADERS) \
  $(TESTSRC) \
  $(TESTHDR) \
  $(JSON_FORMATTER_SOURCES) \
  $(JSON_FORMATTER_HEADERS) \
  $(ZZIP_SOURCES) \
  $(CHKJSON_SOURCES) \
  $(CLANG_TIDY_PLUGIN_SOURCES) \
  $(CLANG_TIDY_PLUGIN_HEADERS))

# Third party sources should not be astyle'd
ifeq ($(CATA_ENABLE_LUA_PLATFORM),0)
  SOURCES := $(filter-out $(LUA_PLATFORM_ENABLED_SOURCES),$(SOURCES))
  LUA_C_SOURCES :=
else
  SOURCES := $(filter-out $(SRC_DIR)/scripting/lua_platform/lua_platform_disabled.cpp,$(SOURCES))
endif
SOURCES += $(THIRD_PARTY_SOURCES)
C_SOURCES += $(THIRD_PARTY_C_SOURCES) $(LUA_C_SOURCES)

IMGUI_SOURCES = $(IMGUI_DIR)/imgui.cpp $(IMGUI_DIR)/imgui_demo.cpp $(IMGUI_DIR)/imgui_draw.cpp $(IMGUI_DIR)/imgui_stdlib.cpp $(IMGUI_DIR)/imgui_tables.cpp $(IMGUI_DIR)/imgui_widgets.cpp
ifeq ($(SDL), 1)
	IMGUI_SOURCES += $(IMGUI_DIR)/imgui_freetype.cpp
	IMGUI_SOURCES += $(IMGUI_DIR)/imgui_impl_sdl3.cpp $(IMGUI_DIR)/imgui_impl_sdlrenderer3.cpp
endif

SOURCES += $(IMGUI_SOURCES)

CPP_SOURCES := $(filter %.cpp,$(SOURCES))
CC_SOURCES := $(filter %.cc,$(SOURCES))
_OBJS = $(CPP_SOURCES:$(SRC_DIR)/%.cpp=%.o)
_OBJS += $(CC_SOURCES:$(SRC_DIR)/%.cc=%.o)
_OBJS += $(C_SOURCES:$(SRC_DIR)/%.c=%.o)
ifeq ($(TARGETSYSTEM),WINDOWS)
  RSRC = $(wildcard $(SRC_DIR)/*.rc)
  _OBJS += $(RSRC:$(SRC_DIR)/%.rc=%.o)
endif
ifeq ($(HEADERPOPULARITY), 1)
	OBJS = $(patsubst %,$(ODIR)/%,$(_OBJS))
else
	OBJS = $(sort $(patsubst %,$(ODIR)/%,$(_OBJS)))
endif

ifdef LANGUAGES
  export LOCALE_DIR
  L10N = localization
endif

ifeq ($(TILES), 1)
  SHADERS_DIR := data/shaders
  SHADERS_SRC := $(wildcard $(SHADERS_DIR)/*.frag $(SHADERS_DIR)/*.vert $(SHADERS_DIR)/*.glsl)
  # Default the shader format set to whatever the local GPU backend can
  # consume: Vulkan on Linux (SPIR-V), Metal on macOS (MSL), D3D12 on
  # Windows (DXIL). MSL and DXIL require shadercross; if it is missing the
  # build errors out at the shader compile step rather than shipping
  # artifacts the runtime variant_pass cannot load. Override
  # BUILD_SHADER_FORMATS to add more formats when shipping a multi-platform
  # bindist.
  ifeq ($(NATIVE),osx)
    BUILD_SHADER_FORMATS ?= msl
  else ifeq ($(NATIVE),win64)
    ifeq ($(shell command -v shadercross 2>/dev/null),)
      ifneq ($(shell command -v glslangValidator 2>/dev/null),)
        BUILD_SHADER_FORMATS ?= spv
      else
        BUILD_SHADER_FORMATS ?= dxil
      endif
    else
      BUILD_SHADER_FORMATS ?= dxil
    endif
  else ifeq ($(NATIVE),win32)
    ifeq ($(shell command -v shadercross 2>/dev/null),)
      ifneq ($(shell command -v glslangValidator 2>/dev/null),)
        BUILD_SHADER_FORMATS ?= spv
      else
        BUILD_SHADER_FORMATS ?= dxil
      endif
    else
      BUILD_SHADER_FORMATS ?= dxil
    endif
  else
    BUILD_SHADER_FORMATS ?= spv
  endif
  # Stamp filename encodes the format set so switching BUILD_SHADER_FORMATS
  # invalidates the stamp and forces a rebuild. Hyphen-separated to avoid
  # commas in filenames; matches the CMake and MSVC prebuild stamp names.
  # Old stamps from different combos remain harmless; the clean rule wipes them.
  comma := ,
  SHADERS_STAMP := $(SHADERS_DIR)/build-$(subst $(comma),-,$(BUILD_SHADER_FORMATS)).stamp
endif

ifeq ($(TARGETSYSTEM), LINUX)
  ifneq ($(PREFIX),)
    DEFINES += -DPREFIX="$(PREFIX)" -DDATA_DIR_PREFIX
  endif
endif

ifeq ($(TARGETSYSTEM), CYGWIN)
  ifneq ($(PREFIX),)
    DEFINES += -DPREFIX="$(PREFIX)" -DDATA_DIR_PREFIX
  endif
endif

ifeq ($(USE_HOME_DIR),1)
  ifeq ($(USE_XDG_DIR),1)
    $(error "USE_HOME_DIR=1 does not work with USE_XDG_DIR=1")
  endif
  DEFINES += -DUSE_HOME_DIR
endif

ifeq ($(USE_XDG_DIR),1)
  ifeq ($(USE_HOME_DIR),1)
    $(error "USE_HOME_DIR=1 does not work with USE_XDG_DIR=1")
  endif
  DEFINES += -DUSE_XDG_DIR
endif

ifeq ($(LTO), 1)
  # Depending on the compiler version, LTO usually requires all the
  # optimization flags to be specified on the link line, and requires them to
  # match the original invocations.
  LDFLAGS += $(CXXFLAGS)

  # If GCC or CLANG, use a wrapper for AR (if it exists) else test fails to build
  ifeq ($(CLANG), 0)
    GCCAR := $(shell command -v gcc-ar 2> /dev/null)
    ifdef GCCAR
      ifneq (,$(findstring gcc version,$(shell $(CXX) -v </dev/null 2>&1)))
        AR = gcc-ar
      endif
    endif
  else
    LLVMAR := $(shell command -v llvm-ar 2> /dev/null)
    ifdef LLVMAR
      ifneq (,$(findstring clang version,$(shell $(CXX) -v </dev/null 2>&1)))
        AR = llvm-ar
      endif
    endif
  endif
endif

LDFLAGS += -lz

all: version prefix $(CHECKS) $(TARGET) $(L10N) $(TESTSTARGET) $(ZZIP_BIN) $(SHADERS_STAMP)
	@

include build-scripts/coop.mk

ifeq ($(TILES), 1)
$(SHADERS_STAMP): $(SHADERS_SRC) tools/build_shaders.py
	python3 tools/build_shaders.py --shader-dir $(SHADERS_DIR) --formats $(BUILD_SHADER_FORMATS) --stamp $@
endif

$(TARGET): $(OBJS) $(SHADERS_STAMP) $(LUA_PLATFORM_LINK_MODE_STAMP)
ifeq ($(TARGETSYSTEM),WINDOWS)
	# Keep the object list out of the Windows process command line.
	$(file >$(ODIR)/link-objects.rsp,$(OBJS))
	+$(LD) $(W32FLAGS) -o $(TARGET) @$(ODIR)/link-objects.rsp $(LDFLAGS)
else
	+$(LD) $(W32FLAGS) -o $(TARGET) $(OBJS) $(LDFLAGS)
endif
ifeq ($(RELEASE), 1)
  ifndef DEBUG_SYMBOLS
    ifneq ($(BACKTRACE),1)
      ifneq ($(NATIVE), emscripten)
	$(STRIP) -Sx $(TARGET)
      endif
    endif
  endif
endif

CCB_HEADLESS_TARGET = $(BUILD_PREFIX)ccb_headless
CCB_HEADLESS_MAIN_OBJ = $(ODIR)/session/headless_main.o
CCB_HEADLESS_OBJS = $(CCB_HEADLESS_MAIN_OBJ) $(filter-out $(ODIR)/main.o $(ODIR)/legacy_frontends/%.o $(ODIR)/third-party/imgui/%.o,$(OBJS))
CCB_HEADLESS_LDFLAGS = $(filter-out -lSDL% -lfreetype% -lharfbuzz%,$(LDFLAGS))

$(CCB_HEADLESS_MAIN_OBJ): $(SRC_DIR)/session/headless_main.cpp | $(PCH_P)
	mkdir -p $(@D)
	$(COMPILE.cc) $(OUTPUT_OPTION) -MMD -MP $<

$(CCB_HEADLESS_TARGET): $(CCB_HEADLESS_OBJS) $(LUA_PLATFORM_LINK_MODE_STAMP)
	+$(LD) $(W32FLAGS) -o $@ $(CCB_HEADLESS_OBJS) $(CCB_HEADLESS_LDFLAGS)
-include $(CCB_HEADLESS_MAIN_OBJ:.o=.d)

ifneq ($(PCH_P),)
PCH_HASH_CMD = { printf '%s\n' "$(COMPILE.cc)"; $(COMPILE.cc) -E -P -dD -Wno-error $(PCH_H) 2>/dev/null; } | sha256sum | cut -d' ' -f1
PCH_CONTENT = $(ODIR)/$(PCH_H).sha256
$(PCH_P): $(PCH_H)
	@mkdir -p $(@D)
	@if command -v sha256sum >/dev/null 2>&1; then \
	  NEW_HASH=$$( $(PCH_HASH_CMD) ); \
	  if [ -n "$$NEW_HASH" ] && [ -f "$@" ] && [ -f "$(PCH_CONTENT)" ] && [ "$$(cat "$(PCH_CONTENT)")" = "$$NEW_HASH" ]; then \
	    touch "$@"; \
	  else \
	    $(COMPILE.cc) $(OUTPUT_OPTION) -MMD -MP -Wno-error $< && \
	    if [ -n "$$NEW_HASH" ]; then printf '%s\n' "$$NEW_HASH" > "$(PCH_CONTENT)"; fi; \
	  fi; \
	else \
	  $(COMPILE.cc) $(OUTPUT_OPTION) -MMD -MP -Wno-error $< && \
	  date +%s%N > "$(PCH_CONTENT)"; \
	fi
$(PCH_CONTENT): $(PCH_P)
	@if [ ! -f "$@" ] && [ -f "$(PCH_P)" ]; then \
	  if command -v sha256sum >/dev/null 2>&1; then \
	    $(PCH_HASH_CMD) > "$@"; \
	  else \
	    date +%s%N > "$@"; \
	  fi; \
	fi
-include $(basename $(PCH_P)).d
endif

$(BUILD_PREFIX)$(TARGET_NAME).a: $(OBJS) $(LUA_PLATFORM_LINK_MODE_STAMP)
	$(RM) $@
	$(AR) $(AR_FLAGS) rcs $(BUILD_PREFIX)$(TARGET_NAME).a $(filter-out $(ODIR)/main.o $(ODIR)/domains/systems/messages.o,$(OBJS))

.PHONY: FORCE_LUA_PLATFORM_LINK_MODE version prefix
FORCE_LUA_PLATFORM_LINK_MODE:

$(LUA_PLATFORM_LINK_MODE_STAMP): FORCE_LUA_PLATFORM_LINK_MODE
	@mkdir -p $(@D)
	@if [ ! -f "$@" ] || [ "$$(cat "$@")" != "$(CATA_ENABLE_LUA_PLATFORM)" ]; then \
		printf '%s\n' "$(CATA_ENABLE_LUA_PLATFORM)" > "$@"; \
	fi

version:
	@( BUILD_DATE=$$(date +%Y-%m-%d) ; \
	   VERSION_STRING="$$BUILD_DATE-$(VERSION)" ; \
        [ -e ".git" ] && \
          GITVERSION=$$( git describe --tags --always --match "[0-9A-Z]*.[0-9A-Z]*" --match "ccb-*" --exact-match 2>/dev/null || true ) && \
          GITSHA=$$( git rev-parse --short HEAD ) && \
          DIRTYFLAG=$$( [ -z "$$(git -c core.autocrlf=input -c core.safecrlf=false diff --numstat | grep -v lang/po/)" ] || echo "-dirty") && \
          VERSION_STRING="$$GITVERSION $$GITSHA$$DIRTYFLAG" && \
          VERSION_STRING="$${VERSION_STRING## }" && \
          VERSION_STRING="$$BUILD_DATE-$$VERSION_STRING" ; \
        [ -e "$(SRC_DIR)/version.h" ] && \
          OLDVERSION=$$(grep VERSION $(SRC_DIR)/version.h | cut -d '"' -f2) ; \
        if [ "x$$VERSION_STRING" != "x$$OLDVERSION" ]; then \
          printf '// NOLINT(cata-header-guard)\n#define VERSION "%s"\n' "$$VERSION_STRING" | tee $(SRC_DIR)/version.h ; \
        fi \
     )

prefix:
	@( PREFIX_STRING=$(PREFIX) ; \
            [ -e "$(SRC_DIR)/prefix.h" ] && OLDPREFIX=$$(grep -s PREFIX $(SRC_DIR)/prefix.h|cut -d '"' -f2) ; \
            if [ "x$$PREFIX_STRING" != "x$$OLDPREFIX" ]; then printf '// NOLINT(cata-header-guard)\n#define PREFIX "%s"\n' "$$PREFIX_STRING" | tee $(SRC_DIR)/prefix.h ; fi \
         )

# Unconditionally create the object dirs on every invocation.
DIRS = $(sort $(dir $(OBJS) $(PCH_P)))
$(shell mkdir -p $(DIRS))

$(ODIR)/%.inc: $(SRC_DIR)/%.cpp
	@mkdir -p $(@D)
	$(COMPILE.cc) -o /dev/null -Wno-error -H -E $< 2> $@

$(ODIR)/%.inc: $(SRC_DIR)/%.cc
	@mkdir -p $(@D)
	$(COMPILE.cc) -o /dev/null -Wno-error -H -E $< 2> $@

$(ODIR)/%.inc: $(SRC_DIR)/%.c
	@mkdir -p $(@D)
	$(COMPILE.c) -o /dev/null -Wno-error -H -E $< 2> $@

.PHONY: includes
includes: $(OBJS:.o=.inc)
	+make -C tests includes

$(ODIR)/third-party/%.o: $(SRC_DIR)/third-party/%.cpp
	@mkdir -p $(@D)
	$(COMPILE.cc) $(OUTPUT_OPTION) -w -MMD -MP $<

$(ODIR)/third-party/%.o: $(SRC_DIR)/third-party/%.cc
	@mkdir -p $(@D)
	$(COMPILE.cc) $(OUTPUT_OPTION) -w -MMD -MP $<

$(ODIR)/third-party/%.o: $(SRC_DIR)/third-party/%.c
	@mkdir -p $(@D)
	$(COMPILE.c) $(OUTPUT_OPTION) -x c $(CFLAGS) -w -MMD -MP $<

$(ODIR)/lua/%.o: $(SRC_DIR)/lua/%.c
	@mkdir -p $(@D)
	$(COMPILE.c) $(OUTPUT_OPTION) -x c $(CFLAGS) $(LUA_NATIVE_CFLAGS) -w -MMD -MP $<

$(ODIR)/%.o: $(SRC_DIR)/%.cpp $(PCH_CONTENT) | $(PCH_P)
	@mkdir -p $(@D)
	$(COMPILE.cc) $(OUTPUT_OPTION) $(PCHFLAGS) -MD -MP $<

$(ODIR)/legacy_frontends/%.o $(ODIR)/legacy_frontends/%.inc: CXXFLAGS += -I$(SRC_DIR)/legacy_frontends
$(ODIR)/main.o $(ODIR)/main.inc: CXXFLAGS += -I$(SRC_DIR)/legacy_frontends
ifeq ($(RELEASE), 1)
  ifeq ($(PCH), 0)
    $(ODIR)/scripting/lua_platform/%.o: CXXFLAGS += -Os
  endif
endif

# Some GCC/PCH dependency files omit this header; keep route callers in sync.
$(addprefix $(ODIR)/,domains/game/game_io.o scripting/lua_platform/lua_platform_overmap.o domains/missions/mission_start.o domains/missions/mission_util.o domains/missions/mission_util_target.o domains/npc/npctalk.o domains/systems/overmapbuffer.o): $(SRC_DIR)/domains/systems/overmapbuffer.h

$(ODIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(@D)
	$(COMPILE.c) $(OUTPUT_OPTION) -x c $(CFLAGS) -MMD -MP $<

$(ODIR)/%.o: $(SRC_DIR)/%.rc
	$(RC) $(RFLAGS) $< -o $@

$(ODIR)/resource.o: data/cataicon.ico data/application_manifest.xml

$(SRC_DIR)/version.h: version
	@:

$(ODIR)/version.o $(ODIR)/version.inc: $(SRC_DIR)/version.h

BUILTIN_MODS_HEADER := $(ODIR)/builtin_mods_generated.h
BUILTIN_MOD_SOURCES := $(shell find data/mods -type f \( -name modinfo.json -o -name main.lua -o -name mod.lua \))

.PHONY: check-builtin-mod-manifest
check-builtin-mod-manifest:
	mkdir -p $(dir $(BUILTIN_MODS_HEADER))
	python3 tools/generate_builtin_mods.py --source data/mods --output $(BUILTIN_MODS_HEADER)

$(BUILTIN_MODS_HEADER): tools/generate_builtin_mods.py tools/bundled_mod_metadata.py tools/lua_api/extract_translations.py $(BUILTIN_MOD_SOURCES) | check-builtin-mod-manifest
	@:

$(ODIR)/domains/systems/mod_manager.o $(ODIR)/domains/systems/mod_manager.inc: $(BUILTIN_MODS_HEADER)

TEST_MO := data/mods/TEST_DATA/lang/mo/ru/LC_MESSAGES/TEST_DATA.mo

$(TEST_MO): data/mods/TEST_DATA/lang/po/ru.po
	mkdir -p $(dir $@)
	msgfmt -f -o $@ $<

MO_DEPS := \
  $(wildcard lang/*.sh lang/*.py src/*.cpp src/*.h) \
  $(MODULAR_CPP_SOURCES) $(MODULAR_HEADERS) \
  $(shell find data/raw data/json data/mods data/core -type f -name '*.json')

lang/mo_built.stamp: $(MO_DEPS)
	$(MAKE) -C lang
	touch $@

localization: lang/mo_built.stamp

$(CHKJSON_BIN): $(CHKJSON_SOURCES)
	$(LINK.cc) $(OUTPUT_OPTION) $(TOOL_CXXFLAGS) -Isrc/chkjson -Isrc -Isrc/domains/systems -isystem src/third-party $^

json-check: $(CHKJSON_BIN)
	./$(CHKJSON_BIN)

clean: clean-tests clean-lang
	rm -rf *$(TARGET_NAME) *$(TILES_TARGET_NAME) *ccb_headless
	rm -rf *$(TILES_TARGET_NAME).exe *$(TARGET_NAME).exe *$(TARGET_NAME).a
	rm -rf *obj *objwin *obj-lua
	rm -rf *$(BINDIST_DIR) *$(BINDIST_NAME)*.tar.gz *$(BINDIST_NAME)*.zip *cataclysmdda-*.tar.gz *cataclysmdda-*.zip
	rm -f $(SRC_DIR)/version.h $(SRC_DIR)/prefix.h
	rm -f $(CHKJSON_BIN)
	rm -f $(TEST_MO)
	rm -rf zzip.dSYM
	rm -f zzip zzip.* zstd.a
	rm -f data/shaders/*.spv data/shaders/*.dxil data/shaders/*.msl data/shaders/build-*.stamp

distclean:
	rm -rf *$(BINDIST_DIR)
	rm -rf save
	rm -rf lang/mo lang/mo_built.stamp
	rm -f data/options.txt
	rm -f data/keymap.txt
	rm -f data/auto_pickup.txt
	rm -f data/fontlist.txt

bindist: $(BINDIST)

ifeq ($(TARGETSYSTEM), LINUX)
DATA_PREFIX=$(DESTDIR)$(PREFIX)/share/cataclysm-dda/
BIN_PREFIX=$(DESTDIR)$(PREFIX)/bin
LOCALE_DIR=$(DESTDIR)$(PREFIX)/share/locale
SHARE_DIR=$(DESTDIR)$(PREFIX)/share
install: version $(TARGET) $(ZZIP_BIN)
	mkdir -p $(DATA_PREFIX)
	mkdir -p $(BIN_PREFIX)
	install --mode=755 $(TARGET) $(BIN_PREFIX)
ifeq ($(RUST_COOP),1)
	install --mode=755 $(COOP_LIBRARY) $(BIN_PREFIX)
endif
	install --mode=755 $(ZZIP_BIN) $(BIN_PREFIX)
	cp -R --no-preserve=ownership data/core $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/font $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/json $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/mods $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/names $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/raw $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/motd $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/credits $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/title $(DATA_PREFIX)
ifeq ($(CATA_ENABLE_LUA_PLATFORM),1)
	cp -R --no-preserve=ownership data/lua $(DATA_PREFIX)
endif
ifeq ($(TILES), 1)
	cp -R --no-preserve=ownership gfx $(DATA_PREFIX)
	install -Dm755 -t $(SHARE_DIR)/applications/ data/xdg/com.crimsoncrossbunker.CataclysmCleanwaterBomb.desktop
	install -Dm644 -t $(SHARE_DIR)/metainfo/ data/xdg/com.crimsoncrossbunker.CataclysmCleanwaterBomb.appdata.xml
	install -Dm644 -t $(SHARE_DIR)/icons/hicolor/scalable/apps/ data/xdg/com.crimsoncrossbunker.CataclysmCleanwaterBomb.svg
endif
ifeq ($(SOUND), 1)
	cp -R --no-preserve=ownership data/sound $(DATA_PREFIX)
endif
ifeq ($(TILES), 1)
	cp -R --no-preserve=ownership data/shaders $(DATA_PREFIX)
endif
	install --mode=644 data/changelog.txt data/cataicon.ico data/fontdata.json \
                   LICENSE.txt LICENSE-OFL-Terminus-Font.txt -t $(DATA_PREFIX)
ifdef LANGUAGES
	$(MAKE) -C lang install
endif
endif

ifeq ($(TARGETSYSTEM), CYGWIN)
DATA_PREFIX=$(DESTDIR)$(PREFIX)/share/cataclysm-dda/
BIN_PREFIX=$(DESTDIR)$(PREFIX)/bin
LOCALE_DIR=$(DESTDIR)$(PREFIX)/share/locale
SHARE_DIR=$(DESTDIR)$(PREFIX)/share
install: version $(TARGET)
	mkdir -p $(DATA_PREFIX)
	mkdir -p $(BIN_PREFIX)
	install --mode=755 $(TARGET) $(BIN_PREFIX)
ifeq ($(RUST_COOP),1)
	install --mode=755 $(COOP_LIBRARY) $(BIN_PREFIX)
endif
	cp -R --no-preserve=ownership data/core $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/font $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/json $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/mods $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/names $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/raw $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/motd $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/credits $(DATA_PREFIX)
	cp -R --no-preserve=ownership data/title $(DATA_PREFIX)
ifeq ($(TILES), 1)
	cp -R --no-preserve=ownership gfx $(DATA_PREFIX)
	install -Dm755 -t $(SHARE_DIR)/applications/ data/xdg/com.crimsoncrossbunker.CataclysmCleanwaterBomb.desktop
	install -Dm644 -t $(SHARE_DIR)/metainfo/ data/xdg/com.crimsoncrossbunker.CataclysmCleanwaterBomb.appdata.xml
	install -Dm644 -t $(SHARE_DIR)/icons/hicolor/scalable/apps/ data/xdg/com.crimsoncrossbunker.CataclysmCleanwaterBomb.svg
endif
ifeq ($(SOUND), 1)
	cp -R --no-preserve=ownership data/sound $(DATA_PREFIX)
endif
ifeq ($(TILES), 1)
	cp -R --no-preserve=ownership data/shaders $(DATA_PREFIX)
endif
	install --mode=644 data/changelog.txt data/cataicon.ico data/fontdata.json \
                   LICENSE.txt LICENSE-OFL-Terminus-Font.txt -t $(DATA_PREFIX)
ifdef LANGUAGES
	$(MAKE) -C lang install
endif
endif


ifeq ($(NATIVE), osx)
APPTARGETDIR=Cataclysm-Cleanwater-Bomb.app
APPRESOURCESDIR=$(APPTARGETDIR)/Contents/Resources
APPDATADIR=$(APPRESOURCESDIR)/data
appclean:
	rm -rf $(APPTARGETDIR)
	rm -f data/options.txt
	rm -f data/keymap.txt
	rm -f data/auto_pickup.txt
	rm -f data/fontlist.txt

build-data/osx/AppIcon.icns: build-data/osx/AppIcon.iconset
	iconutil -c icns $<

ifdef OSXCROSS
app: appclean version $(APPTARGET) $(ZZIP_BIN) $(SHADERS_STAMP)
else
app: appclean version build-data/osx/AppIcon.icns $(APPTARGET) $(ZZIP_BIN) $(SHADERS_STAMP)
endif
	mkdir -p $(APPTARGETDIR)/Contents
	cp build-data/osx/Info.plist $(APPTARGETDIR)/Contents/
	mkdir -p $(APPTARGETDIR)/Contents/MacOS
	cp build-data/osx/Cataclysm.sh $(APPTARGETDIR)/Contents/MacOS/
	mkdir -p $(APPRESOURCESDIR)
	cp $(APPTARGET) $(APPRESOURCESDIR)/
ifeq ($(RUST_COOP),1)
	cp $(COOP_LIBRARY) $(APPRESOURCESDIR)/
endif
	cp $(ZZIP_BIN) $(APPRESOURCESDIR)/
	cp build-data/osx/AppIcon.icns $(APPRESOURCESDIR)/
	mkdir -p $(APPDATADIR)
	cp data/fontdata.json $(APPDATADIR)
	cp -R data/core $(APPDATADIR)
	cp -R data/font $(APPDATADIR)
	cp -R data/json $(APPDATADIR)
	cp -R data/mods $(APPDATADIR)
	cp -R data/names $(APPDATADIR)
	cp -R data/raw $(APPDATADIR)
	cp -R data/motd $(APPDATADIR)
	cp -R data/credits $(APPDATADIR)
	cp -R data/title $(APPDATADIR)
ifeq ($(CATA_ENABLE_LUA_PLATFORM),1)
	cp -R data/lua $(APPDATADIR)
endif
	rm -rf $(APPDATADIR)/mods/TEST_DATA $(APPDATADIR)/lua/reference $(APPDATADIR)/lua/types $(APPDATADIR)/cache $(APPDATADIR)/reference $(APPDATADIR)/screenshots
ifdef LANGUAGES
	$(MAKE) -C lang
	mkdir -p $(APPRESOURCESDIR)/lang/mo/
	cp -pR lang/mo/* $(APPRESOURCESDIR)/lang/mo/
endif
ifeq ($(SOUND), 1)
	cp -R data/sound $(APPDATADIR)
endif  # ifeq ($(SOUND), 1)
ifeq ($(TILES), 1)
	cp -R data/shaders $(APPDATADIR)
endif  # ifeq ($(TILES), 1)
	cp -R gfx $(APPRESOURCESDIR)/
ifdef FRAMEWORK
	cp -R $(FRAMEWORKSDIR)/SDL3.framework $(APPRESOURCESDIR)/
	cp -R $(FRAMEWORKSDIR)/SDL3_image.framework $(APPRESOURCESDIR)/
	cp -R $(FRAMEWORKSDIR)/SDL3_ttf.framework $(APPRESOURCESDIR)/
endif  # ifdef FRAMEWORK
	dylibbundler -of -b -x $(APPRESOURCESDIR)/$(APPTARGET) -d $(APPRESOURCESDIR)/ -p @executable_path/ $(addprefix -s ,$(DYLIBBUNDLER_SEARCH_PATHS))

dmgdistclean:
	rm -rf Cataclysm
	rm -f Cataclysm.dmg
	rm -rf lang/mo

dmgdist: dmgdistclean $(L10N) app
ifdef OSXCROSS
	mkdir Cataclysm
	cp -a $(APPTARGETDIR) Cataclysm/$(APPTARGETDIR)
	cp build-data/osx/DS_Store Cataclysm/.DS_Store
	cp build-data/osx/dmgback.png Cataclysm/.background.png
	ln -s /Applications Cataclysm/Applications
	genisoimage -quiet -D -V "Cataclysm-Cleanwater-Bomb" -no-pad -r -apple -o Cataclysm-uncompressed.dmg Cataclysm/
	dmg dmg Cataclysm-uncompressed.dmg Cataclysm.dmg
	rm Cataclysm-uncompressed.dmg
else
	plutil -convert binary1 $(APPTARGETDIR)/Contents/Info.plist
ifeq ($(TILES), 1)
	# Sign AFTER plutil rewrites Info.plist; signing earlier would be
	# invalidated by the plist edit. dmgbuild does not modify the bundle.
	bash build-scripts/codesign-macos.sh $(APPTARGETDIR)
endif  # ifeq ($(TILES), 1)
	dmgbuild -s build-data/osx/dmgsettings.py "Cataclysm-Cleanwater-Bomb" Cataclysm.dmg
endif

endif  # ifeq ($(NATIVE), osx)

$(BINDIST): distclean version $(TARGET) $(ZZIP_BIN) $(L10N) $(BINDIST_EXTRAS) $(BINDIST_LOCALE) $(SHADERS_STAMP)
	mkdir -p $(BINDIST_DIR)
	cp -R $(TARGET) $(ZZIP_BIN) $(BINDIST_EXTRAS) $(BINDIST_DIR)
	rm -rf $(BINDIST_DIR)/data/cache $(BINDIST_DIR)/data/mods/TEST_DATA $(BINDIST_DIR)/data/lua/reference $(BINDIST_DIR)/data/lua/types $(BINDIST_DIR)/data/reference $(BINDIST_DIR)/data/screenshots
ifeq ($(RELEASE), 1)
  ifndef DEBUG_SYMBOLS
    ifneq ($(NATIVE), emscripten)
	$(STRIP) -S $(BINDIST_DIR)/$(notdir $(TARGET)) $(BINDIST_DIR)/$(notdir $(ZZIP_BIN))
    endif
  endif
endif
	$(foreach lib,$(INSTALL_EXTRAS),install --strip $(lib) $(BINDIST_DIR);)
ifdef LANGUAGES
	cp -R --parents lang/mo $(BINDIST_DIR)
endif
ifeq ($(BUNDLE_SDL3_LINUX),1)
	bash build-scripts/bundle-sdl3-linux.sh $(BINDIST_DIR) $(BINDIST_DIR)/$(notdir $(TARGET))
endif
	$(BINDIST_CMD)

export ODIR _OBJS LDFLAGS CXX W32FLAGS DEFINES CXXFLAGS TARGETSYSTEM CLANG PCH PCHFLAGS
export CATA_ENABLE_LUA_PLATFORM CATA_TEST_SUITE

ctags: $(ASTYLE_SOURCES)
	ctags $^
	./tools/json_tools/cddatags.py

etags: $(ASTYLE_SOURCES)
	etags $^
	find data -name "*.json" -print0 | xargs -0 -L 50 etags --append

ifneq ($(IS_WINDOWS_HOST),1)
# Parallel astyle for posix hosts where fork and filesystem are cheap.

ASTYLE_CHECK_STAMPS = $(sort $(patsubst %,$(ODIR)/%.astyle-check-stamp,$(ASTYLE_SOURCES)))
astyle: $(ASTYLE_CHECK_STAMPS)
$(ASTYLE_CHECK_STAMPS): $(ODIR)/%.astyle-check-stamp : %
	$(ASTYLE_BINARY) --options=.astylerc -n $< && mkdir -p $(@D) && touch $@

else
# Serial astyle for Windows hosts which processes all files in one invocation.

astyle: $(ODIR)/.astyle-check-stamp
$(ODIR)/.astyle-check-stamp: $(ASTYLE_SOURCES)
	$(ASTYLE_BINARY) --options=.astylerc -n $?
	mkdir -p $(@D) && touch $@

endif

astyle-fast: $(ASTYLE_SOURCES)
	echo $(ASTYLE_SOURCES) | xargs -P 0 -L 1 $(ASTYLE_BINARY) --quiet --options=.astylerc -n

astyle-diff: $(ASTYLE_SOURCES)
	$(ASTYLE_BINARY) --options=.astylerc -n $$(git -c core.autocrlf=input -c core.safecrlf=false diff --name-only src/*.h src/*.cpp tests/*.h tests/*.cpp tools/*.h tools/*.cpp)

astyle-all: $(ASTYLE_SOURCES)
	$(ASTYLE_BINARY) --options=.astylerc -n $(ASTYLE_SOURCES)
	mkdir -p $(ODIR) && touch $(ODIR)/.astyle-check-stamp

# Test whether the system has a version of astyle that supports --dry-run
ifeq ($(shell $(ASTYLE_BINARY) -Q -X --dry-run src/domains/character/character.h >/dev/null 2>/dev/null && echo foo),foo)
  ASTYLE_CHECK=$(shell $(ASTYLE_BINARY) --options=.astylerc --dry-run -X -Q --ascii $(ASTYLE_SOURCES) | sed -E "s/Formatted[[:space:]]+(.*)/Needs formatting: \1\\\n/" | tr -d '\n')
endif

astyle-check:
ifdef ASTYLE_CHECK
	$(info $(ASTYLE_BINARY) -V: $(shell $(ASTYLE_BINARY) -V))
	@if [ "$(findstring Needs formatting:,$(ASTYLE_CHECK))" = "" ]; then echo "no astyle regressions";\
        else printf "astyle regressions found.\n$(ASTYLE_CHECK)" && false; fi
else
	@echo Cannot run an astyle check, your system either does not have astyle, or it is too old.
endif

# 生成文件（tools/lua_api 与 tools/json_api 输出）不参与格式检查
JSON_SOURCES := $(shell find data -name '* *' -prune -o \
	-path 'data/lua/reference/*' -prune -o \
	-path 'data/reference/*' -prune -o \
	-name "*.json" -print)
JSON_CHECK_STAMPS = $(sort $(patsubst %,$(ODIR)/%,$(JSON_SOURCES:.json=.jstyle-check-stamp)))
style-json : $(JSON_CHECK_STAMPS) $(JSON_FORMATTER_BIN)
$(JSON_CHECK_STAMPS) : $(ODIR)/%.jstyle-check-stamp : %.json $(JSON_FORMATTER_BIN)
ifndef CROSS
	$(JSON_FORMATTER_BIN) $< && mkdir -p $(@D) && touch $@
else
	@echo Cannot run json formatter in cross compiles.
endif

# 生成文件（tools/lua_api 与 tools/json_api 输出）不参与格式检查
JSON_STYLE_FIND := find data -name '* *' -prune -o \
	-path 'data/lua/reference/*' -prune -o \
	-path 'data/reference/*' -prune -o \
	-name "*.json" -print0

style-all-json: $(JSON_FORMATTER_BIN)
	$(JSON_STYLE_FIND) | xargs -0 -L 1 $(JSON_FORMATTER_BIN)

style-all-json-parallel: $(JSON_FORMATTER_BIN)
	$(JSON_STYLE_FIND) | xargs -0 -L 1 -P $$(nproc) $(JSON_FORMATTER_BIN)

$(JSON_FORMATTER_BIN): $(JSON_FORMATTER_SOURCES)
	$(LINK.cc) $(OUTPUT_OPTION) -MMD -MP $(TOOL_CXXFLAGS) -Itools/format -Isrc -Isrc/domains/systems -isystem src/third-party $^

$(BUILD_PREFIX)zstd.a: $(filter $(ODIR)/third-party/zstd/%.o,$(OBJS))
	$(AR) $(AR_FLAGS) rcs $(BUILD_PREFIX)zstd.a $^

$(ZZIP_BIN): $(ZZIP_SOURCES) $(BUILD_PREFIX)zstd.a
  # Remove SDL libraries used by cataclysm
	$(subst $(LDFLAGS),,$(LINK.cc)) $(OUTPUT_OPTION) -MMD -MP -isystem src/third-party $^

python-check:
	git ls-files -z -- '*.py' ':!obj-lua' ':!obj-lua/**' | xargs -0 flake8

tests: version $(BUILD_PREFIX)cataclysm.a $(LOCALIZE_TEST_DEPS)
	$(MAKE) -C tests

check: version $(BUILD_PREFIX)cataclysm.a $(LOCALIZE_TEST_DEPS)
	$(MAKE) -C tests check

clean-tests:
	$(MAKE) -C tests clean

clean-lang:
	$(MAKE) -C lang clean

.PHONY: tests check ctags etags clean-tests clean-lang install lint

compile_commands.txt:
	@echo 'COMPILE.cc := $(COMPILE.cc)' > $@
	@echo 'LINK.cc := $(LINK.cc)' >> $@
	@echo 'COMPILE.c := $(COMPILE.c)' >> $@
	@echo 'LINK.c := $(LINK.c)' >> $@

-include ${OBJS:.o=.d}
