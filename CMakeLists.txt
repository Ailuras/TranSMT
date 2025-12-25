cmake_minimum_required(VERSION 3.10)
project(REG-Split-CPP VERSION 1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Set common binary output directory
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# Check homebrew paths on macOS
if(APPLE)
    set(EXTRA_SEARCH_PATHS
        /opt/homebrew/opt/gmp
        /opt/homebrew/opt/mpfr
        /usr/local/opt/gmp
        /usr/local/opt/mpfr
        /opt/local
        /usr/local
    )
else()
    set(EXTRA_SEARCH_PATHS /usr/local /usr)
endif()

# Find GMP library
find_path(GMP_INCLUDE_DIRS gmp.h
    PATHS ${EXTRA_SEARCH_PATHS}
    PATH_SUFFIXES include
)
find_library(GMP_LIBRARIES gmp
    PATHS ${EXTRA_SEARCH_PATHS}
    PATH_SUFFIXES lib
)

if(NOT GMP_INCLUDE_DIRS OR NOT GMP_LIBRARIES)
    message(FATAL_ERROR "GMP library not found. Please install GMP (brew install gmp on macOS)")
endif()
message(STATUS "Found GMP: ${GMP_LIBRARIES}")
message(STATUS "GMP include: ${GMP_INCLUDE_DIRS}")

# Find MPFR library
find_path(MPFR_INCLUDE_DIRS mpfr.h
    PATHS ${EXTRA_SEARCH_PATHS}
    PATH_SUFFIXES include
)
find_library(MPFR_LIBRARIES mpfr
    PATHS ${EXTRA_SEARCH_PATHS}
    PATH_SUFFIXES lib
)

if(NOT MPFR_INCLUDE_DIRS OR NOT MPFR_LIBRARIES)
    message(FATAL_ERROR "MPFR library not found. Please install MPFR (brew install mpfr on macOS)")
endif()
message(STATUS "Found MPFR: ${MPFR_LIBRARIES}")
message(STATUS "MPFR include: ${MPFR_INCLUDE_DIRS}")

# SMTParser library sources
file(GLOB_RECURSE SMTPARSER_SOURCES
    "${CMAKE_SOURCE_DIR}/external/SMTParser/src/*.cpp"
)

# Find all header files
file(GLOB_RECURSE REGSPLIT_HEADERS
    "${CMAKE_SOURCE_DIR}/src/*.h"
)

# REG-Split sources
set(REGSPLIT_SOURCES
    src/main.cpp
    src/Context.cpp
    src/Processor.cpp
    src/utils/ParserWrapper.cpp
    src/utils/Comment.cpp
    # CNF encoding
    src/utils/TseitinEncoder.cpp
    # Preprocessing
    src/preprocess/Rewriter.cpp
    src/preprocess/PreprocessManager.cpp
    src/preprocess/SatProcessor.cpp
    # Theory phase
    src/theory/TheoryManager.cpp
    src/theory/simplify/Simplifier.cpp
    src/theory/simplify/SimplifierRegistry.cpp
    src/theory/simplify/CharSimplifier.cpp
    src/theory/lemma/LemmaGenerator.cpp
    src/theory/lemma/LemmaRegistry.cpp
    src/theory/lemma/SplitProcessor.cpp
    src/theory/lemma/LengthProcessor.cpp
    src/theory/lemma/SubsumptionProcessor.cpp
    ${REGSPLIT_HEADERS}
)

# Create SMTParser static library
add_library(smtparser STATIC ${SMTPARSER_SOURCES})
target_include_directories(smtparser PUBLIC 
    ${CMAKE_SOURCE_DIR}/external/SMTParser/include
    ${GMP_INCLUDE_DIRS}
    ${MPFR_INCLUDE_DIRS}
)
target_link_libraries(smtparser PUBLIC ${GMP_LIBRARIES} ${MPFR_LIBRARIES})

# Create REG-Split executable
add_executable(REG-Split ${REGSPLIT_SOURCES})
target_link_libraries(REG-Split PRIVATE smtparser)
target_include_directories(REG-Split PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/external/SMTParser/include
    ${GMP_INCLUDE_DIRS}
    ${MPFR_INCLUDE_DIRS}
)

# Compiler warnings
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(REG-Split PRIVATE -Wall -Wextra)
endif()

# ============================================================================#
# Tests / demos (kept opt-in)
# ============================================================================#
option(BUILD_REGSPLIT_TESTS "Build REG-Split tests and demos under debug/" OFF)
if(BUILD_REGSPLIT_TESTS)
    add_subdirectory(debug)
endif()
