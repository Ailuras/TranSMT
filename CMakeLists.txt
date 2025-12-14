cmake_minimum_required(VERSION 3.10)
project(REG-Split-CPP VERSION 1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Set common binary output directory
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Include directories
include_directories(src)

# Find sources
file(GLOB_RECURSE SOURCES 
    "src/*.cpp"
    "src/*.h"
)

# For now we might not have .cpp files yet, so main.cpp will be created soon.
# We will explicitly list subdirectories once populated, or use glob for simplicity in this phase.
# NOTE: GLOB is generally discouraged for complex projects but fine for initial migration setup.

add_executable(regsplit ${SOURCES})

# Logging options (Future proofing for spdlog)
# find_package(spdlog QUIET)
# if(spdlog_FOUND)
#     target_link_libraries(regsplit PRIVATE spdlog::spdlog)
#     add_compile_definitions(USE_SPDLOG)
# endif()
