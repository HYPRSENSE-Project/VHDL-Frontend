cmake_minimum_required(VERSION 3.20)
project(mini_vhdl_frontend LANGUAGES CXX)
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR}/cmake)
include(ExternalProject)
include(CTest)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Debug containers change the libstdc++ ABI, so every C++ target (including
# FetchContent dependencies) must use the same setting.
string(APPEND CMAKE_CXX_FLAGS_DEBUG " -D_GLIBCXX_DEBUG")
option(ENABLE_CLANG_TIDY "Run clang-tidy when compiling C++ sources" OFF)
option(ENABLE_SANITIZERS "Enable address and undefined behavior sanitizers" OFF)

if(ENABLE_CLANG_TIDY)
    find_program(CLANG_TIDY_EXECUTABLE NAMES clang-tidy REQUIRED)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

if(ENABLE_SANITIZERS)
    if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$" AND NOT MSVC)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    else()
        message(FATAL_ERROR "ENABLE_SANITIZERS requires a GCC or Clang compiler with sanitizer support")
    endif()
endif()

add_subdirectory(src)
add_subdirectory(tests)

if(ENABLE_CLANG_TIDY)
    set(PROJECT_CLANG_TIDY_TARGETS ast parser elaboration vhdl_fe tests parser_2008_tests)
    set(PROJECT_CLANG_TIDY_CHECKS "--checks=clang-analyzer-*,bugprone-*")
    # Catch2 assertion macros intentionally combine enum flags; the opt-in checker misdiagnoses these.
    set(PROJECT_CLANG_TIDY_TEST_CHECKS "${PROJECT_CLANG_TIDY_CHECKS},-clang-analyzer-optin.core.EnumCastOutOfRange")
    set(PROJECT_CLANG_TIDY_HEADER_FILTER "--header-filter=^${PROJECT_SOURCE_DIR}/(src|tests)/")
    set(PROJECT_CLANG_TIDY_SOURCES)
    set(PROJECT_CLANG_TIDY_TEST_SOURCES)
    # Check maintained project sources, excluding dependencies and generated code.
    foreach(target IN LISTS PROJECT_CLANG_TIDY_TARGETS)
        set(target_checks "${PROJECT_CLANG_TIDY_CHECKS}")
        set(source_list PROJECT_CLANG_TIDY_SOURCES)
        if(target STREQUAL "tests" OR target STREQUAL "parser_2008_tests")
            set(target_checks "${PROJECT_CLANG_TIDY_TEST_CHECKS}")
            set(source_list PROJECT_CLANG_TIDY_TEST_SOURCES)
        endif()
        set_property(TARGET ${target} PROPERTY CXX_CLANG_TIDY
            "${CLANG_TIDY_EXECUTABLE};${target_checks};${PROJECT_CLANG_TIDY_HEADER_FILTER}")
        get_target_property(target_sources ${target} SOURCES)
        get_target_property(target_source_dir ${target} SOURCE_DIR)
        foreach(source IN LISTS target_sources)
            if(source MATCHES "\\.(cpp|cxx|cc)$")
                get_filename_component(source_path "${source}" ABSOLUTE BASE_DIR "${target_source_dir}")
                list(APPEND ${source_list} "${source_path}")
            endif()
        endforeach()
    endforeach()
    list(REMOVE_DUPLICATES PROJECT_CLANG_TIDY_SOURCES)
    list(REMOVE_DUPLICATES PROJECT_CLANG_TIDY_TEST_SOURCES)

    add_custom_target(clang-tidy-fix
        COMMAND "${CLANG_TIDY_EXECUTABLE}" --fix
            "${PROJECT_CLANG_TIDY_CHECKS}"
            "${PROJECT_CLANG_TIDY_HEADER_FILTER}"
            -p "${CMAKE_BINARY_DIR}" ${PROJECT_CLANG_TIDY_SOURCES}
        COMMAND "${CLANG_TIDY_EXECUTABLE}" --fix
            "${PROJECT_CLANG_TIDY_TEST_CHECKS}"
            "${PROJECT_CLANG_TIDY_HEADER_FILTER}"
            -p "${CMAKE_BINARY_DIR}" ${PROJECT_CLANG_TIDY_TEST_SOURCES}
        DEPENDS ${PROJECT_CLANG_TIDY_TARGETS}
        COMMENT "Applying clang-tidy fixes to project sources"
        USES_TERMINAL
        VERBATIM
    )
endif()
