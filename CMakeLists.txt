cmake_minimum_required(VERSION 3.25)

# --- Set OS-specific C++ Compiler ---
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    message(STATUS "Detected Linux, setting C++ compiler to g++-14")
    set(CMAKE_CXX_COMPILER "g++-14" CACHE STRING "C++ compiler path" FORCE)
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin") # Darwin is the system name for macOS
    message(STATUS "Detected macOS, setting C++ compiler to clang++")
    set(CMAKE_CXX_COMPILER "clang++" CACHE STRING "C++ compiler path" FORCE)
else()
    message(STATUS "Detected OS: ${CMAKE_HOST_SYSTEM_NAME}. Using default system C++ compiler: ${CMAKE_CXX_COMPILER}")
endif()

project(2ECVRP VERSION 0.1.0 LANGUAGES C CXX)

enable_testing()

# C++23 configuration
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_SOLVER "Build the main 2ECVRP solver binary (requires CPLEX)" ON)

include_directories("${CMAKE_SOURCE_DIR}/src")

if(BUILD_SOLVER)
    # CPLEX configuration
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
    find_package(CPLEX REQUIRED)
    include_directories(${CPLEX_INCLUDE_DIR} ${CPLEX_CONCERT_INCLUDE_DIR})
    link_directories(${CPLEX_LIB_DIR} ${CPLEX_CONCERT_LIB_DIR})
endif()

add_compile_definitions(PROJECT_ROOT="${CMAKE_SOURCE_DIR}")

# Configure all dependencies before making them available
include(FetchContent)

# Set options for fmt library
set(FMT_DOC OFF CACHE BOOL "Don't build fmt docs")
set(FMT_TEST OFF CACHE BOOL "Don't build fmt tests")
set(FMT_INSTALL OFF CACHE BOOL "Don't install fmt")

# Set options for spdlog library
set(SPDLOG_FMT_EXTERNAL ON CACHE BOOL "Use external fmt library")
set(SPDLOG_BUILD_EXAMPLES OFF CACHE BOOL "Don't build spdlog examples")
set(SPDLOG_INSTALL OFF CACHE BOOL "Don't install spdlog")


# Declare all dependencies
FetchContent_Declare(
    argparse
    GIT_REPOSITORY https://github.com/p-ranav/argparse.git
    GIT_TAG v3.2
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
FetchContent_MakeAvailable(fmt nlohmann_json argparse spdlog)
get_target_property(JSON_INC_DIR nlohmann_json::nlohmann_json INTERFACE_INCLUDE_DIRECTORIES)

set(DATA
    src/data/Data.h src/data/Data.cpp src/data/EchelonData.h
    src/data/Route.h src/data/Vertex.h
    src/data/Solution.h
    src/data/RoutePool.h
    src/data/Block.h
    src/data/SolutionHistory.h
    src/data/SearchContext.h src/data/SearchContext.cpp
)

set(ALGORITHMS
    src/algos/RestrictedCandidateList.h
    src/algos/IteratedLocalSearchAlgo.h src/algos/IteratedLocalSearchAlgo.cpp
    src/algos/SearchStatistics.h
    src/algos/SimulatedAnnealing.h
    
    src/algos/repair/IRepairAlgo.h src/algos/repair/IRepairAlgo.cpp
    src/algos/repair/CheapestInsertionRepair.h
    src/algos/repair/FirstEchelonSplit.h
    src/algos/repair/GreedyInsertionWithBlinks.h
    
    src/algos/destroy/DestroyAlgo.h
    src/algos/destroy/RandomRouteRemoval.h
    src/algos/destroy/RelatedVertexRemoval.h
    src/algos/destroy/BiasedVertexRemoval.h
    src/algos/destroy/MultiDestroyAlgo.h
    src/algos/destroy/CloseSatellite.h
    src/algos/destroy/OpenSatellites.h
    src/algos/destroy/AdjacentStringRemoval.h
    
    src/algos/perturbation/IPerturbationAlgo.h
    src/algos/perturbation/DestroyAndRepairAlgo.h

    src/algos/sp/SpData.h
    src/algos/sp/SpResult.h
    src/algos/sp/SetPartitioning.h
    src/algos/sp/MyIncumbentCallback.h
    src/algos/sp/MyBranchCallback.h
    src/algos/sp/PoolReplay.h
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
    src/local_search/inter/InterSwapStarNeigh.h
    src/local_search/inter/InterReinsertionNeigh.h
    src/local_search/inter/InterTwoOptNeigh.h
    src/local_search/inter/DescentState.h
    src/local_search/inter/RoutePairBounds.h
    src/local_search/inter/InterRVND.h
)

set(UTILS
    src/util/CallStatistics.h
    src/util/ExecutionParameters.h
    src/util/FlatU64Set.h
    src/util/RNG.h src/util/RNG.cpp
    src/util/Validators.h src/util/Validators.cpp
    src/util/Formatters.h
    src/util/Logger.h
    src/util/JsonSerializer.h
    src/util/TypeName.h
)

add_compile_definitions(
    PROJECT_ROOT="${CMAKE_SOURCE_DIR}"
    $<$<CONFIG:Debug>:DEBUG_BUILD> # add DEBUG_BUILD definition for Debug build
)

if(BUILD_SOLVER)
    # Main executable
    add_executable(2ECVRP
        src/main.cpp
        ${DATA}
        ${MOVES}
        ${NEIGHBORHOODS}
        ${ALGORITHMS}
        ${UTILS}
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
endif()

# Add tests directory
add_subdirectory(tests)
