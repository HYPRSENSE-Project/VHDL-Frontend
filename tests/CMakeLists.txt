Include(FetchContent)

FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.15.0 # or a later release
)

FetchContent_MakeAvailable(Catch2)

set(PARSER_2008_HEADER "${CMAKE_CURRENT_BINARY_DIR}/parser_2008_cases.h")
file(GLOB_RECURSE PARSER_2008_FIXTURES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/inputs/parser_2008/*.vhd")
add_custom_command(
    OUTPUT "${PARSER_2008_HEADER}"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/parser_2008_manifest.py"
            --output "${PARSER_2008_HEADER}"
    DEPENDS "${PROJECT_SOURCE_DIR}/scripts/parser_2008_manifest.py"
            "${PROJECT_SOURCE_DIR}/scripts/parser_2008_grammar_coverage.py"
            "${PROJECT_SOURCE_DIR}/src/grammar/vhdlParser.g4"
            "${CMAKE_CURRENT_SOURCE_DIR}/parser_2008_cases.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/parser_2008_coverage.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/parser_2008_grammar_coverage.json"
            "${PROJECT_SOURCE_DIR}/docs/vhdl-2008-parser-test-plan.md"
            ${PARSER_2008_FIXTURES}
    VERBATIM
)
add_executable(parser_2008_tests parser_2008_test.cpp parser_2008_m2.cpp "${PARSER_2008_HEADER}")
target_include_directories(parser_2008_tests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(parser_2008_tests PRIVATE $<$<CONFIG:DEBUG>:_GLIBCXX_DEBUG>)
target_link_libraries(parser_2008_tests PRIVATE vhdl_fe::parser vhdl_fe::elaboration Catch2::Catch2WithMain)

add_executable(tests smoke_test.cpp embedded_vhdl_test.cpp binding_test.cpp encoding_conversions_test.cpp)
target_compile_definitions(tests PRIVATE $<$<CONFIG:DEBUG>:_GLIBCXX_DEBUG>)
target_link_libraries(tests PRIVATE vhdl_fe::parser vhdl_fe::elaboration Catch2::Catch2WithMain)

list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
include(Catch)
catch_discover_tests(tests)
catch_discover_tests(parser_2008_tests TEST_SPEC "~[coverage-driver]" PROPERTIES LABELS "parser2008" TIMEOUT 60)
add_test(NAME parser_2008_manifest
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/parser_2008_manifest.py")
set_tests_properties(parser_2008_manifest PROPERTIES LABELS "parser2008;manifest;P0")
add_test(NAME parser_2008_grammar_coverage
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/parser_2008_grammar_coverage.py"
            --runner "$<TARGET_FILE:parser_2008_tests>"
            --report "${CMAKE_CURRENT_BINARY_DIR}/parser_2008_grammar_coverage.tsv")
set_tests_properties(parser_2008_grammar_coverage PROPERTIES LABELS "parser2008;coverage;M2" TIMEOUT 60)
