cmake_minimum_required(VERSION 3.20)
project(yubi_bond_pricing_engine VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-O3 -Wall -Wextra -Werror -pedantic)

find_package(Threads REQUIRED)

add_executable(bond_pricer src/main.cpp)
target_include_directories(bond_pricer PRIVATE src)
target_link_libraries(bond_pricer PRIVATE Threads::Threads)

add_executable(test_suite tests/test_suite.cpp)
target_include_directories(test_suite PRIVATE src)
target_link_libraries(test_suite PRIVATE Threads::Threads)

enable_testing()
add_test(NAME InvariantVerificationSuite COMMAND test_suite)
