cmake_minimum_required(VERSION 3.20)
project(lsm VERSION 0.1.0 LANGUAGES CXX)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(land src/land.cpp src/input.cpp)
target_compile_features(land PUBLIC cxx_std_20)
target_include_directories(land PUBLIC include)

find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
configure_file(tools/lsm.py lsm @ONLY
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

add_executable(lsm src/main.cpp)
set_target_properties(lsm PROPERTIES OUTPUT_NAME lsm_engine)
target_link_libraries(lsm PRIVATE land)

include(CTest)
if(BUILD_TESTING)
    add_executable(test_land tests/land.cpp)
    target_link_libraries(test_land PRIVATE land)
    add_test(NAME land COMMAND test_land)

    add_test(NAME pipeline COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/pipeline.py"
             "${PROJECT_BINARY_DIR}/lsm" $<TARGET_FILE:lsm>)

    if(EXISTS "${PROJECT_SOURCE_DIR}/data/tn")
        add_executable(test_input tests/input.cpp)
        target_link_libraries(test_input PRIVATE land)
        set(launcher "${Python3_EXECUTABLE}" "${PROJECT_BINARY_DIR}/lsm")
        add_test(NAME input COMMAND ${launcher} --engine $<TARGET_FILE:test_input>
                 --basin all --data "${PROJECT_SOURCE_DIR}/data")
        add_test(NAME water_balance COMMAND ${launcher} --engine $<TARGET_FILE:lsm>
                 --basin all --data "${PROJECT_SOURCE_DIR}/data"
                 --output "${CMAKE_CURRENT_BINARY_DIR}/test-results")
    else()
        message(STATUS "Basin data absent. Skipping data-dependent tests.")
    endif()
endif()
