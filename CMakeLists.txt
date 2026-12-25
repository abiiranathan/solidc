cmake_minimum_required(VERSION 3.30.0)
project(solidc VERSION 0.2.5 LANGUAGES C CXX)

# ==============================================================================
# Global Settings
# ==============================================================================
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

if(WIN32 OR MINGW OR CMAKE_C_COMPILER MATCHES "mingw")
    set(CMAKE_INSTALL_LIBDIR "lib")
    set(CMAKE_INSTALL_BINDIR "bin")
    set(CMAKE_INSTALL_INCLUDEDIR "include")
else()
    include(GNUInstallDirs)
endif()

if(MSVC)
    # Strip the default warning level (/W1, /W2, /W3, or /W4) from global flags
    # This prevents the D9025 overriding warning when we set custom target warnings.
    string(REGEX REPLACE "/W[0-4]" "" CMAKE_C_FLAGS "${CMAKE_C_FLAGS}")
    string(REGEX REPLACE "/W[0-4]" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
endif()

set(CMAKE_C_EXTENSIONS ON)

# Retain debug info in Release builds so perf/gdb can symbolize optimized
# binaries without a separate Debug build. -DNDEBUG still disables asserts;
# -g only adds DWARF info and does not affect codegen or performance.
if(NOT MSVC)
    set(CMAKE_C_FLAGS_RELEASE "-O3 -DNDEBUG -g")
else()
    set(CMAKE_C_FLAGS_RELEASE "/Zi /O2 /DNDEBUG")
    set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} /DEBUG")
    set(CMAKE_SHARED_LINKER_FLAGS_RELEASE "${CMAKE_SHARED_LINKER_FLAGS_RELEASE} /DEBUG")
endif()

if(UNIX AND NOT APPLE)
    set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
endif()

if(APPLE)
    set(CMAKE_MACOSX_RPATH TRUE)
endif()

if(BUILD_SHARED_LIBS AND (WIN32 OR MINGW))
    set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)
endif()

# Thread hints for clang/gcc; ignored on MSVC where the CRT provides threading.
set(CMAKE_THREAD_PREFER_PTHREAD TRUE)
set(THREADS_PREFER_PTHREAD_FLAG TRUE)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

option(BUILD_TESTS "Build the tests" ON)
option(BUILD_BENCHMARKS "Build the benchmarks" ON)
option(BUILD_SHARED_LIBS "Build shared libraries" OFF)
option(BUILD_EXAMPLES "Build the examples against the in-tree library" ON)
option(BUILD_FUZZERS "Build Clang libFuzzer fuzz targets" OFF)

find_package(PCRE2 QUIET COMPONENTS 8BIT)
find_package(Threads REQUIRED)

# ==============================================================================
# Dependencies (Local)
# ==============================================================================

# --- xxHash ---
set(xxhash_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/deps/xxhash")

add_library(xxHash_obj OBJECT ${xxhash_SOURCE_DIR}/xxhash.c)
target_include_directories(xxHash_obj PUBLIC ${xxhash_SOURCE_DIR})
target_compile_options(xxHash_obj PRIVATE
    $<$<C_COMPILER_ID:MSVC>:/w>
    $<$<NOT:$<C_COMPILER_ID:MSVC>>:-w>
)
set_target_properties(xxHash_obj PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Header files
set(HEADERS
    include/aligned_alloc.h
    include/arena.h
    include/cmp.h
    include/cstr.h
    include/str.h
    include/csvparser.h
    include/defer.h
    include/file.h
    include/filepath.h
    include/global.h
    include/hash.h
    include/list.h
    include/lock.h
    include/macros.h
    include/map.h
    include/pipeline.h
    include/process.h
    include/slist.h
    include/socket.h
    include/stdstreams.h
    include/str_to_num.h
    include/thread.h
    include/threadpool.h
    include/unicode.h
    include/wintypes.h
    include/linear_alg.h
    include/vec.h
    include/matrix.h
    include/rwlock.h
    include/spinlock.h
    include/cache.h
    include/dynarray.h
    include/dotenv.h
    include/xtime.h
    include/hashset.h
    include/trie.h
    include/flags.h
    include/align.h
    include/simd.h
    include/env.h
    include/platform.h
    include/poller.h
    include/prettytable.h
    include/str_slice.h
    include/regex.h
    include/strsim.h
    include/sort.h
    include/heap.h
    # Public headers that were previously built but not installed.
    include/channels.h
    include/chan_patterns.h
    include/ckdint.h
    include/epoll.h
    include/swiss_map.h
    include/types.h
    include/win_strptime.h
)

# Source files
set(SOURCES
    src/arena.c
    src/channels.c
    src/chan_patterns.c
    src/cstr.c
    src/csvparser.c
    src/file.c
    src/poller/poller_common.c
    src/filepath/filepath.c
    src/filepath/filepath_string.c
    src/hash.c
    src/heap.c
    src/list.c
    src/lock.c
    src/map.c
    src/sort.c
    src/map_swiss.c
    src/pipeline.c
    src/process/process.c
    src/slist.c
    src/socket.c
    src/stdstreams.c
    src/str_to_num.c
    src/thread.c
    src/threadpool.c
    src/unicode.c
    src/cache.c
    src/dynarray.c
    src/dotenv.c
    src/xtime.c
    src/trie.c
    src/flags.c
    src/prettytable.c
    src/regex.c
    src/strsim.c
)

add_compile_definitions(_USE_MATH_DEFINES)

# Platform backends for filepath and process
if(WIN32 OR MINGW OR CMAKE_C_COMPILER MATCHES "mingw")
    list(APPEND SOURCES src/filepath/filepath_win32.c src/process/process_win32.c src/poller/poller_win32.c)
else()
    list(APPEND SOURCES src/filepath/filepath_posix.c src/process/process_posix.c)
    if(APPLE)
        list(APPEND SOURCES src/poller/poller_kqueue.c)
    else()
        list(APPEND SOURCES src/poller/poller_epoll.c)
    endif()
endif()

# Create the library
add_library(solidc ${SOURCES} $<TARGET_OBJECTS:xxHash_obj>)
if(WIN32)
    target_sources(solidc PRIVATE src/win_strptime.c src/filepath/filepath_win32.c)
endif()

set_target_properties(solidc PROPERTIES EXPORT_NAME solidc)
add_library(solidc::solidc ALIAS solidc)

target_include_directories(solidc PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include/>
)
target_include_directories(solidc PRIVATE ${xxhash_SOURCE_DIR})

# Threads::Threads is linked unconditionally so Windows (MinGW/MSVC) consumers
# also get the correct threading interface target.
target_link_libraries(solidc PUBLIC Threads::Threads)

# ==============================================================================
# Platform-Specific Configuration
# ==============================================================================

if(WIN32)
    target_compile_definitions(solidc PUBLIC _WIN32_WINNT=0x0602)  # Windows 8+
elseif(APPLE)
    # _DARWIN_C_SOURCE gives full POSIX + Darwin extensions (sendfile, etc.)
    # DO NOT define _POSIX_C_SOURCE on Apple as it forces strict mode and hides sendfile
    target_compile_definitions(solidc PRIVATE _DARWIN_C_SOURCE)
else()
    target_compile_definitions(solidc PUBLIC _GNU_SOURCE)
endif()

# Enable OOM on allocation failure in arena.
# CACHE_PROBE_STATS
target_compile_definitions(solidc PRIVATE ARENA_ABORT_ON_OOM)

if(WIN32 OR MINGW OR CMAKE_C_COMPILER MATCHES "mingw")
    # Add the Windows-specific dirent implementation source
    list(APPEND HEADERS include/win32_dirent.h)
    target_sources(solidc PRIVATE src/win32_dirent.c)

    target_compile_definitions(solidc PUBLIC
        _CRT_SECURE_NO_WARNINGS
        WIN32_LEAN_AND_MEAN
        NOMINMAX
    )

    target_link_libraries(solidc PUBLIC ws2_32 mswsock advapi32 kernel32)

    if(MINGW)
        target_link_libraries(solidc PUBLIC m)
    endif()

    if(MSVC)
        target_compile_options(solidc PUBLIC
            /W4 /wd4201 /wd5105 /wd4324 /experimental:c11atomics
            /wd4146 /wd4244 /wd4267 /wd4245 /wd4018 /wd4996
        )
        add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    else()
        # MinGW GCC: -Werror is omitted intentionally; the suppressed MSVC
        # diagnostics above have GCC equivalents that would need matching
        # -Wno- flags before promoting warnings to errors is safe here.
        target_compile_options(solidc PRIVATE -Wall -Wextra -Wno-unused-function)
    endif()
else()
    # Unix-like systems (Linux, macOS, BSDs)
    target_compile_options(solidc PRIVATE
        -Wall -Wextra -Werror -Wno-unused-function
    )

    target_link_libraries(solidc PUBLIC m)

    if(CMAKE_C_COMPILER_ID STREQUAL "Clang")
        target_compile_options(solidc INTERFACE
            -Wno-gnu-zero-variadic-macro-arguments -fblocks
        )
        if(NOT APPLE)
            find_library(BLOCKSRUNTIME_LIB BlocksRuntime)
            if(BLOCKSRUNTIME_LIB)
                target_link_libraries(solidc INTERFACE ${BLOCKSRUNTIME_LIB})
            endif()
        endif()
    endif()

    if(CMAKE_BUILD_TYPE STREQUAL "Release")
        target_compile_options(solidc PUBLIC
            -fstack-protector-strong
            -fPIE
            -fPIC
        )
    endif()
endif()

# ================== PCRE2 REGEX SUPPORT ==================
set(PCRE2_BUILD_TESTS     OFF CACHE BOOL "" FORCE)
set(PCRE2_BUILD_PCRE2GREP OFF CACHE BOOL "" FORCE)
set(PCRE2_SUPPORT_JIT     ON  CACHE BOOL "" FORCE)
set(PCRE2_INSTALL         ON  CACHE BOOL "" FORCE)

# Add vendored PCRE2 inside deps/pcre2-10.47 folder
add_subdirectory(deps/pcre2-10.47 EXCLUDE_FROM_ALL)
target_link_libraries(solidc PUBLIC pcre2-8-static)

# ==============================================================================
# SIMD Configuration
# ==============================================================================
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
    # x86-64: SSE4.1
    if(NOT MSVC)
        # GCC/Clang need explicit flag; MSVC enables SSE4.1 implicitly on x64.
        target_compile_options(solidc PUBLIC -msse4.1)
    endif()
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|ARM64|arm64")
    # ARM64: NEON is always available, no flags needed.
    # (NEON intrinsics work by default on aarch64)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "arm")
    # ARM32: NEON is optional, enable explicitly.
    if(NOT MSVC)
        target_compile_options(solidc PUBLIC -mfpu=neon)
    endif()
endif()

# ==============================================================================
# Project Configuration
# ==============================================================================
include(CTest)
enable_testing()

# ==============================================================================
# Installation
# ==============================================================================

install(TARGETS solidc pcre2-8-static
    EXPORT solidc_export
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES ${HEADERS} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/solidc)

install(EXPORT solidc_export
    FILE solidcTargets.cmake
    NAMESPACE solidc::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/solidc
)

include(CMakePackageConfigHelpers)

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/solidcConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY AnyNewerVersion
)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/solidcConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/solidcConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/solidc
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/solidcConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/solidcConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/solidc
)

# pkg-config is useful under MinGW too, so only skip it for MSVC builds.
if(NOT MSVC)
    if (CMAKE_C_COMPILER_ID STREQUAL "Clang")
        set(SOLIDC_PKG_EXTRA_LIBS "-lBlocksRuntime")
        set(SOLIDC_PKG_EXTRA_CFLAGS "-fblocks")
    else()
        set(SOLIDC_PKG_EXTRA_LIBS "")
        set(SOLIDC_PKG_EXTRA_CFLAGS "")
    endif()

    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/solidc.pc.in
        ${CMAKE_CURRENT_BINARY_DIR}/solidc.pc @ONLY)
        
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/solidc.pc
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
endif()

# ==============================================================================
# Fuzzers
# ==============================================================================
if(BUILD_FUZZERS)
    if(NOT CMAKE_C_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR "BUILD_FUZZERS requires Clang (libFuzzer)")
    endif()
    target_compile_options(solidc PRIVATE
        -fsanitize=fuzzer-no-link,address,undefined
        -fno-omit-frame-pointer
    )
    target_compile_options(xxHash_obj PRIVATE
        -fsanitize=fuzzer-no-link,address,undefined
        -fno-omit-frame-pointer
    )
    add_subdirectory(fuzz)
endif()

# ==============================================================================
# Tests and Benchmarks
# ==============================================================================
if(BUILD_TESTS)
    add_subdirectory(tests)
endif()

# Only build benchmarks on Linux (x86_64)
if(BUILD_BENCHMARKS AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
    add_subdirectory(benchmarks)
endif()

# Examples link against the in-tree solidc target (see examples/CMakeLists.txt)
if(BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
