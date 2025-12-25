cmake_minimum_required(VERSION 3.10)
project(SemiLinearDemo)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Compiler warnings
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -pedantic)
endif()

# Source files for library
set(LIB_SOURCES
    SemiLinearSet.cpp
    FrobeniusUtil.cpp
    SemiLinearOperations.cpp
)

# Create a library for reuse
add_library(semilinear STATIC ${LIB_SOURCES})

# Test executables
add_executable(test_frobenius test_frobenius.cpp)
target_link_libraries(test_frobenius semilinear)

add_executable(test_operations test_operations.cpp)
target_link_libraries(test_operations semilinear)

# Main demo
add_executable(demo demo_main.cpp)
target_link_libraries(demo semilinear)

# Optional: add install targets
install(TARGETS demo test_frobenius test_operations
        RUNTIME DESTINATION bin)
