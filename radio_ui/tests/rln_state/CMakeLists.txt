# Standalone build of tests/rln_state_test.cpp (Qt Core only, no Logos SDK). Driven by tests/run-rln-state-test.sh.
cmake_minimum_required(VERSION 3.16)
project(radio_ui_rln_state_test LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
find_package(Qt6 REQUIRED COMPONENTS Core)
set(SRC ${CMAKE_CURRENT_LIST_DIR}/../../src)
add_executable(rln_state_test ${CMAKE_CURRENT_LIST_DIR}/../rln_state_test.cpp ${SRC}/rln_membership.h)
target_include_directories(rln_state_test PRIVATE ${SRC})
target_link_libraries(rln_state_test PRIVATE Qt6::Core)
