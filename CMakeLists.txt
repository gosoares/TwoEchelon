cmake_minimum_required(VERSION 3.25)
project(2ECVRP VERSION 0.1.0 LANGUAGES C CXX)

enable_testing()

# CPLEX configuration
list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
find_package(CPLEX REQUIRED)
include_directories(${CPLEX_INCLUDE_DIR} ${CPLEX_CONCERT_INCLUDE_DIR} "${CMAKE_SOURCE_DIR}/src")
link_directories(${CPLEX_LIB_DIR} ${CPLEX_CONCERT_LIB_DIR})

add_compile_definitions(PROJECT_ROOT="${CMAKE_SOURCE_DIR}")

include(FetchContent)
FetchContent_Declare(
    argparse
    GIT_REPOSITORY https://github.com/p-ranav/argparse.git
)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
)
FetchContent_Declare(
    fmt
    GIT_REPOSITORY https://github.com/fmtlib/fmt.git
    GIT_TAG 11.1.4
)

FetchContent_Declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG v1.15.1
)

# Make dependencies available
FetchContent_MakeAvailable(argparse nlohmann_json fmt)

set(SPDLOG_FMT_EXTERNAL ON CACHE BOOL "Use external fmt library instead of bundled")
FetchContent_MakeAvailable(spdlog)
get_target_property(JSON_INC_DIR nlohmann_json::nlohmann_json INTERFACE_INCLUDE_DIRECTORIES) # Include directories for json library

set(DATA
    src/data/Data.h src/data/Data.cpp src/data/EchelonData.h
    src/data/Route.h src/data/Vertex.h
    src/data/Solution.h
    src/data/RoutePool.h
    src/data/Block.h
    src/data/SolutionHistory.h
)

set(ALGORITHMS
    src/algos/IRepairAlgo.h src/algos/IRepairAlgo.cpp
    src/algos/RestrictedCandidateList.h
    src/algos/CheapestInsertionRepair.h
    src/algos/IteratedLocalSearchAlgo.h src/algos/IteratedLocalSearchAlgo.cpp
    src/algos/SetPartitioning.h

    src/algos/destroy/DestroyAlgo.h
    src/algos/destroy/RandomRouteRemoval.h
    src/algos/destroy/RelatedVertexRemoval.h
    src/algos/destroy/BiasedVertexRemoval.h
    src/algos/destroy/MultiDestroyAlgo.h

    src/algos/perturbation/IPerturbationAlgo.h
    src/algos/perturbation/DestroyAndRepairAlgo.h
)

set(MOVES
    src/local_search/MoveTraits.h
    src/local_search/IMove.h
    src/local_search/MoveStatistics.h

    src/local_search/intra_moves/IntraSwapMove.h
    src/local_search/intra_moves/IntraReinsertionMove.h
    src/local_search/intra_moves/IntraTwoOptMove.h
    src/local_search/intra_moves/NewRouteReinsertionMove.h
    src/local_search/inter_moves/InterSwapMove.h
    src/local_search/inter_moves/InterTwoOptMove.h
    src/local_search/inter_moves/InterReinsertionMove.h
)

set(NEIGHBORHOODS
    src/local_search/intra/IntraNeighborhood.h
    src/local_search/intra/IntraSwapNeigh.h
    src/local_search/intra/IntraReinsertionNeigh.h
    src/local_search/intra/NewRouteReinsertionNeigh.h
    src/local_search/intra/IntraTwoOptNeigh.h
    src/local_search/intra/IntraRVND.h

    src/local_search/inter/InterNeighborhood.h
    src/local_search/inter/InterSwapNeigh.h
    src/local_search/inter/InterReinsertionNeigh.h
    src/local_search/inter/InterTwoOptNeigh.h
    src/local_search/inter/InterRVND.h
)

set(UTILS
    src/util/ExecutionParameters.h
    src/util/RNG.h src/util/RNG.cpp
    src/util/Validators.h src/util/Validators.cpp
    src/util/Formatters.h
    src/util/Logger.h
    src/util/JsonSerializer.h
)

# Main executable
add_executable(2ECVRP
    src/main.cpp
    ${DATA}
    ${MOVES}
    ${NEIGHBORHOODS}
    ${ALGORITHMS}
    ${UTILS}
)

add_compile_definitions(
    PROJECT_ROOT="${CMAKE_SOURCE_DIR}"
    $<$<CONFIG:Debug>:DEBUG_BUILD> # add DEBUG_BUILD definition for Debug build
)

target_link_libraries(2ECVRP PRIVATE
    ilocplex
    concert
    cplex
    m
    pthread
    argparse
    spdlog::spdlog
    fmt::fmt
    nlohmann_json::nlohmann_json
)

target_include_directories(2ECVRP PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${JSON_INC_DIR}
)

add_subdirectory(tests/profile)

# Add tests directory
add_subdirectory(tests)
