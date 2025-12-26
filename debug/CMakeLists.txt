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

# Test for multi-union case
add_executable(test_multi_union test_multi_union.cpp)
target_link_libraries(test_multi_union semilinear)

add_executable(test_multi_union2 test_multi_union2.cpp)
target_link_libraries(test_multi_union2 semilinear)
add_executable(test_multi_union3 test_multi_union3.cpp)
target_link_libraries(test_multi_union3 semilinear)
add_executable(test_period_extraction test_period_extraction.cpp)
target_link_libraries(test_period_extraction semilinear)

add_executable(test_extreme_cases test_extreme_cases.cpp)
target_link_libraries(test_extreme_cases semilinear)

add_executable(test_quantifier_elimination test_quantifier_elimination.cpp)
target_link_libraries(test_quantifier_elimination semilinear)

add_executable(test_debug_concat test_debug_concat.cpp)
target_link_libraries(test_debug_concat semilinear)

add_executable(test_three_periods test_three_periods.cpp)
target_link_libraries(test_three_periods semilinear)
