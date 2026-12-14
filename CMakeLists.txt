cmake_minimum_required(VERSION 3.15)
project(LexicalAnalyzerGenerator CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include_directories(include)

# Core lexer library (Steps 0, 1, 2, 3 & 4)
add_library(lexer_core
    src/RegexToken.cpp
    src/RuleParser.cpp
    src/NFA.cpp
    src/NFABuilder.cpp
    src/DFA.cpp
    src/DFABuilder.cpp
    src/DFAMinimizer.cpp
    src/SymbolTable.cpp
    src/LexicalAnalyzer.cpp
)

# Test executable for Step 0
add_executable(test_step0 tests/test_step0.cpp)
target_link_libraries(test_step0 PRIVATE lexer_core)

# Test executable for Step 1
add_executable(test_step1 tests/test_step1.cpp)
target_link_libraries(test_step1 PRIVATE lexer_core)

# Test executable for Step 2
add_executable(test_step2 tests/test_step2.cpp)
target_link_libraries(test_step2 PRIVATE lexer_core)

# Test executable for Step 3
add_executable(test_step3 tests/test_step3.cpp)
target_link_libraries(test_step3 PRIVATE lexer_core)

# Test executable for Step 4
add_executable(test_step4 tests/test_step4.cpp)
target_link_libraries(test_step4 PRIVATE lexer_core)

# Main executable for the Lexical Analyzer Generator
add_executable(lexer_generator src/main.cpp)
target_link_libraries(lexer_generator PRIVATE lexer_core)

# Phase 2: Parser Generator core library
add_library(parser_core
    src/GrammarReader.cpp
    src/GrammarTransform.cpp
    src/FirstFollow.cpp
    src/TableBuilder.cpp
    src/Parser.cpp
)
target_link_libraries(parser_core PUBLIC lexer_core)

# Phase 2 Test executable for Part 1 (GrammarReader)
add_executable(test_grammar_reader tests/test_grammar_reader.cpp)
target_link_libraries(test_grammar_reader PRIVATE parser_core)

# Phase 2 Test executable for Part 2 (FIRST/FOLLOW + parsing table)
add_executable(test_first_follow tests/test_first_follow.cpp)
target_link_libraries(test_first_follow PRIVATE parser_core)

# Phase 2 Test executable for Part 3 (Parser driver)
add_executable(test_parser tests/test_parser.cpp)
target_link_libraries(test_parser PRIVATE parser_core)

# Phase 2 Test executable for Bonus (GrammarTransform: left recursion + left factoring)
add_executable(test_transform tests/test_transform.cpp)
target_link_libraries(test_transform PRIVATE parser_core)

# Integrated Phase 1 + Phase 2 Compiler CLI executable
add_executable(compiler src/compiler_main.cpp)
target_link_libraries(compiler PRIVATE parser_core)

# Always copy latest test files to build directory on every build
add_custom_command(TARGET compiler POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/tests
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/sample_program.java
        ${CMAKE_CURRENT_BINARY_DIR}/tests/sample_program.java
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/lexical_rules.txt
        ${CMAKE_CURRENT_BINARY_DIR}/tests/lexical_rules.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/java_grammar.txt
        ${CMAKE_CURRENT_BINARY_DIR}/tests/java_grammar.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/java_grammar_raw.txt
        ${CMAKE_CURRENT_BINARY_DIR}/tests/java_grammar_raw.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/phase2_test_if_only.java
        ${CMAKE_CURRENT_BINARY_DIR}/tests/phase2_test_if_only.java
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/phase2_test_if_else.java
        ${CMAKE_CURRENT_BINARY_DIR}/tests/phase2_test_if_else.java
)

# Always copy latest test files to build directory on every build
add_custom_command(TARGET lexer_generator POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/tests
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/sample_program.java
        ${CMAKE_CURRENT_BINARY_DIR}/sample_program.java
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/sample_program.java
        ${CMAKE_CURRENT_BINARY_DIR}/tests/sample_program.java
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/lexical_rules.txt
        ${CMAKE_CURRENT_BINARY_DIR}/lexical_rules.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/lexical_rules.txt
        ${CMAKE_CURRENT_BINARY_DIR}/tests/lexical_rules.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/java_grammar.txt
        ${CMAKE_CURRENT_BINARY_DIR}/tests/java_grammar.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/java_grammar_raw.txt
        ${CMAKE_CURRENT_BINARY_DIR}/tests/java_grammar_raw.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/phase2_test_if_only.java
        ${CMAKE_CURRENT_BINARY_DIR}/tests/phase2_test_if_only.java
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/phase2_test_if_else.java
        ${CMAKE_CURRENT_BINARY_DIR}/tests/phase2_test_if_else.java
)