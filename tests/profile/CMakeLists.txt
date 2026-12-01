include(FetchContent)

FetchContent_Declare(
    flamegraph
    GIT_REPOSITORY https://github.com/brendangregg/FlameGraph.git
    GIT_TAG master
)

FetchContent_MakeAvailable(flamegraph)

set(FLAMEGRAPH_DIR ${flamegraph_SOURCE_DIR})

# ProfileTest needs both `perf` and the solver binary. Neither is guaranteed in the
# debug/test workflow (the 'test' build preset only builds the AllTests targets, so
# 2ECVRP is not even present in that build tree) or on machines without perf tools.
# The generated script therefore skips the test (exit 77, mapped to a CTest skip via
# SKIP_RETURN_CODE below) when the prerequisites are missing, instead of failing.
#
# The script is generated with string(CONFIGURE ... @ONLY) so that only @VAR@
# placeholders are substituted; shell constructs like $? or $VAR stay literal.
# (The previous version used ${PERF_RESULT} inside the template, which
# string(CONFIGURE) substituted at configure time — blanking the runtime value
# out of the error messages.)
set(PROFILE_SCRIPT_CONTENT [=[
#!/usr/bin/env bash
set -u

if ! command -v perf >/dev/null 2>&1; then
    echo "ProfileTest skipped: perf is not available in PATH"
    exit 77
fi

if [ ! -x "@TARGET_BINARY@" ]; then
    echo "ProfileTest skipped: solver binary @TARGET_BINARY@ not built in this build tree"
    echo "(the 'test' build preset only builds the test targets; use the 'profile' workflow)"
    exit 77
fi

cd "@BINARY_DIR@" || exit 1

if ! perf record -g -F 99 --call-graph dwarf -o perf.data "@TARGET_BINARY@" "@INSTANCE_FILE@"; then
    echo "Perf record failed with exit code: $?"
    exit 1
fi

if ! bash -c "perf script -i perf.data | '@FLAMEGRAPH_DIR@'/stackcollapse-perf.pl | '@FLAMEGRAPH_DIR@'/flamegraph.pl --color js > flamegraph.svg"; then
    echo "Flamegraph generation failed with exit code: $?"
    exit 1
fi

rm -f "@BINARY_DIR@/perf.data"

echo "Profiling complete! Flamegraph generated at: @BINARY_DIR@/flamegraph.svg"
]=])

set(TARGET_BINARY "${CMAKE_BINARY_DIR}/2ECVRP")
set(INSTANCE_FILE "${CMAKE_SOURCE_DIR}/instances/Set6/A-n51-4.dat")
set(BINARY_DIR "${CMAKE_BINARY_DIR}")

# Configure the script in-memory (only @VAR@ placeholders) and write to build directory
string(CONFIGURE "${PROFILE_SCRIPT_CONTENT}" CONFIGURED_SCRIPT @ONLY)
file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/run_profile.sh CONTENT "${CONFIGURED_SCRIPT}")

# Add the profile test using the generated script
add_test(
    NAME ProfileTest
    COMMAND bash ${CMAKE_BINARY_DIR}/run_profile.sh
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
)

set_tests_properties(ProfileTest PROPERTIES
    TIMEOUT 300  # 5 minutes timeout
    RUN_SERIAL TRUE  # Run this test alone
    SKIP_RETURN_CODE 77  # prerequisites missing -> skipped, not failed
)
