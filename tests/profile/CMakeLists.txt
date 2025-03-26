include(FetchContent)

FetchContent_Declare(
    flamegraph
    GIT_REPOSITORY https://github.com/brendangregg/FlameGraph.git
    GIT_TAG master
)

FetchContent_MakeAvailable(flamegraph)

set(FLAMEGRAPH_DIR ${flamegraph_SOURCE_DIR})

# Generate profile script content
set(PROFILE_SCRIPT_CONTENT [=[
execute_process(
    COMMAND perf record -g -F 99 --call-graph dwarf -o perf.data ${CMAKE_BINARY_DIR}/2ECVRP ${CMAKE_SOURCE_DIR}/instances/Set6/A-n51-4.dat
    RESULT_VARIABLE PERF_RESULT
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
)

if(NOT PERF_RESULT EQUAL 0)
    message(FATAL_ERROR "Perf record failed with exit code: ${PERF_RESULT}")
endif()

execute_process(
    COMMAND bash -c "perf script -i perf.data | ${FLAMEGRAPH_DIR}/stackcollapse-perf.pl | ${FLAMEGRAPH_DIR}/flamegraph.pl --color js > flamegraph.svg"
    RESULT_VARIABLE FLAMEGRAPH_RESULT
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
)

if(NOT FLAMEGRAPH_RESULT EQUAL 0)
    message(FATAL_ERROR "Flamegraph generation failed with exit code: ${FLAMEGRAPH_RESULT}")
endif()

file(REMOVE "${CMAKE_BINARY_DIR}/perf.data")

message(STATUS "Profiling complete! Flamegraph generated at: ${CMAKE_BINARY_DIR}/flamegraph.svg")
]=])

# Configure the script in-memory and write to build directory
string(CONFIGURE "${PROFILE_SCRIPT_CONTENT}" CONFIGURED_SCRIPT)
file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/run_profile.cmake CONTENT "${CONFIGURED_SCRIPT}")

# Add the profile test using generated script
add_test(
    NAME ProfileTest
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_BINARY_DIR}/run_profile.cmake
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
)

set_tests_properties(ProfileTest PROPERTIES
    TIMEOUT 300  # 5 minutes timeout
    RUN_SERIAL TRUE  # Run this test alone
)
