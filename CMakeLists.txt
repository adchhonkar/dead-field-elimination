cmake_minimum_required(VERSION 3.16)
project(DeadFieldElimination LANGUAGES C CXX)

find_package(LLVM 18.1 REQUIRED CONFIG HINTS /usr/lib/llvm-18/lib/cmake/llvm)
message(STATUS "Using LLVM ${LLVM_PACKAGE_VERSION} from ${LLVM_DIR}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Provides add_llvm_pass_plugin.
list(APPEND CMAKE_MODULE_PATH "${LLVM_DIR}")
include(AddLLVM)

include_directories(SYSTEM ${LLVM_INCLUDE_DIRS})
separate_arguments(LLVM_DEFINITIONS_LIST NATIVE_COMMAND "${LLVM_DEFINITIONS}")
add_definitions(${LLVM_DEFINITIONS_LIST})

add_llvm_pass_plugin(PruneUnusedStructFields src/PruneUnusedStructFields.cpp)

# LLVM's helper can drop the "lib" prefix; keep it so we get libPruneUnusedStructFields.so
set_target_properties(PruneUnusedStructFields PROPERTIES PREFIX "lib")

# Google test
enable_testing()
find_package(GTest REQUIRED)
find_package(Threads REQUIRED)

add_executable(tPruneUnusedStructFields unittest/tPruneUnusedStructFields.cpp src/PruneUnusedStructFields.cpp)
target_include_directories(tPruneUnusedStructFields PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tPruneUnusedStructFields PRIVATE LLVM GTest::GTest GTest::Main Threads::Threads)
add_test(NAME tPruneUnusedStructFields COMMAND tPruneUnusedStructFields)
