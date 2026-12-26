# Add GoogleTest
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()

include(GoogleTest)

# Data test
add_executable(DataTest data/DataTest.cpp ../src/data/Data.cpp)
target_link_libraries(DataTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(DataTest)

# CostViol test
add_executable(CostViolTest data/CostViolTest.cpp)
target_link_libraries(CostViolTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(CostViolTest)

# Route test
add_executable(RouteTest data/RouteTest.cpp)
target_link_libraries(RouteTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(RouteTest)

# RNG test
add_executable(RNGTest util/RNGTest.cpp ../src/util/RNG.cpp)
target_include_directories(RNGTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(RNGTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(RNGTest)

# CallStatistics test
add_executable(CallStatisticsTest util/CallStatisticsTest.cpp)
target_include_directories(CallStatisticsTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(CallStatisticsTest GTest::gtest_main GTest::gtest)
gtest_discover_tests(CallStatisticsTest)

# FlatU64Set test
add_executable(FlatU64SetTest util/FlatU64SetTest.cpp)
target_include_directories(FlatU64SetTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(FlatU64SetTest GTest::gtest_main GTest::gtest)
gtest_discover_tests(FlatU64SetTest)

# RestrictedCandidateList test
add_executable(RestrictedCandidateListTest 
    algos/RestrictedCandidateListTest.cpp
    ../src/util/RNG.cpp
)
target_include_directories(RestrictedCandidateListTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(RestrictedCandidateListTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(RestrictedCandidateListTest)

# CheapestInsertionRepair test
add_executable(CheapestInsertionRepairTest
    algos/repair/CheapestInsertionRepairTest.cpp
    ../src/util/RNG.cpp
    ../src/util/Validators.cpp
    ../src/data/Data.cpp
    ../src/algos/repair/IRepairAlgo.cpp
)
target_include_directories(CheapestInsertionRepairTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(CheapestInsertionRepairTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(CheapestInsertionRepairTest)

# FirstEchelonSplit test
add_executable(FirstEchelonSplitTest algos/repair/FirstEchelonSplitTest.cpp)
target_include_directories(FirstEchelonSplitTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(FirstEchelonSplitTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(FirstEchelonSplitTest)

# Validators test
add_executable(ValidatorsTest 
    util/ValidatorsTest.cpp 
    ../src/util/Validators.cpp
    ../src/data/Data.cpp
)
target_include_directories(ValidatorsTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ValidatorsTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(ValidatorsTest)

# RandomRouteRemoval test
add_executable(AdjacentStringRemovalTest 
    algos/destroy/AdjacentStringRemovalTest.cpp
    ../src/util/RNG.cpp
)
target_include_directories(AdjacentStringRemovalTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(AdjacentStringRemovalTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(AdjacentStringRemovalTest)

add_executable(RandomRouteRemovalTest 
    algos/destroy/RandomRouteRemovalTest.cpp
    ../src/util/RNG.cpp
)

add_executable(OpenSatellitesTest
    algos/destroy/OpenSatellitesTest.cpp
    ../src/data/SearchContext.cpp
    ../src/util/RNG.cpp
)

target_include_directories(OpenSatellitesTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(OpenSatellitesTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(OpenSatellitesTest)
target_include_directories(RandomRouteRemovalTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(RandomRouteRemovalTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(RandomRouteRemovalTest)

# RelatedVertexRemoval test
add_executable(RelatedVertexRemovalTest
    algos/destroy/RelatedVertexRemovalTest.cpp
    ../src/util/RNG.cpp
    ../src/data/Data.cpp
)
target_include_directories(RelatedVertexRemovalTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(RelatedVertexRemovalTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(RelatedVertexRemovalTest)

# BiasedVertexRemoval test
add_executable(BiasedVertexRemovalTest
    algos/destroy/BiasedVertexRemovalTest.cpp
    ../src/util/RNG.cpp
    ../src/data/Data.cpp
)
target_include_directories(BiasedVertexRemovalTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(BiasedVertexRemovalTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(BiasedVertexRemovalTest)

# RouteRedistribution test
add_executable(RouteRedistributionTest
    algos/destroy/RouteRedistributionTest.cpp
    ../src/data/Data.cpp
    ../src/data/SearchContext.cpp
    ../src/util/RNG.cpp
    ../src/util/Validators.cpp
    ../src/algos/repair/IRepairAlgo.cpp
)
target_include_directories(RouteRedistributionTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(RouteRedistributionTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(RouteRedistributionTest)

# SearchStatistics test
add_executable(SearchStatisticsTest algos/SearchStatisticsTest.cpp)
target_include_directories(SearchStatisticsTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(SearchStatisticsTest GTest::gtest_main GTest::gtest)
gtest_discover_tests(SearchStatisticsTest)

# AnnealingAcceptance test
add_executable(AnnealingAcceptanceTest
    algos/AnnealingAcceptanceTest.cpp
    ../src/util/RNG.cpp
)
target_include_directories(AnnealingAcceptanceTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(AnnealingAcceptanceTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(AnnealingAcceptanceTest)

# MultiDestroyAlgo test
add_executable(MultiDestroyAlgoTest
    algos/destroy/MultiDestroyAlgoTest.cpp
    ../src/util/RNG.cpp
    ../src/data/Data.cpp
)
target_include_directories(MultiDestroyAlgoTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(MultiDestroyAlgoTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(MultiDestroyAlgoTest)

# DestroyAndRepair test
add_executable(DestroyAndRepairAlgoTest
    algos/perturbation/DestroyAndRepairAlgoTest.cpp
    ../src/util/RNG.cpp
    ../src/util/Validators.cpp
    ../src/data/Data.cpp
    ../src/algos/repair/IRepairAlgo.cpp
)
target_include_directories(DestroyAndRepairAlgoTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(DestroyAndRepairAlgoTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(DestroyAndRepairAlgoTest)

# IntraSwapNeigh test
add_executable(IntraSwapNeighTest
    local_search/intra/IntraSwapNeighTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(IntraSwapNeighTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(IntraSwapNeighTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(IntraSwapNeighTest)

# IntraReinsertionMove test
add_executable(IntraReinsertionMoveTest
    local_search/intra_moves/IntraReinsertionMoveTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(IntraReinsertionMoveTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(IntraReinsertionMoveTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(IntraReinsertionMoveTest)

# IntraReinsertionNeigh test
add_executable(IntraReinsertionNeighTest
    local_search/intra/IntraReinsertionNeighTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(IntraReinsertionNeighTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(IntraReinsertionNeighTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(IntraReinsertionNeighTest)

# IntraTwoOptMove test
add_executable(IntraTwoOptMoveTest
    local_search/intra_moves/IntraTwoOptMoveTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(IntraTwoOptMoveTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(IntraTwoOptMoveTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(IntraTwoOptMoveTest)

# IntraTwoOptNeigh test
add_executable(IntraTwoOptNeighTest
    local_search/intra/IntraTwoOptNeighTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(IntraTwoOptNeighTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(IntraTwoOptNeighTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(IntraTwoOptNeighTest)

# IntraSwapMove test
add_executable(IntraSwapMoveTest
    local_search/intra_moves/IntraSwapMoveTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(IntraSwapMoveTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(IntraSwapMoveTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(IntraSwapMoveTest)

# InterSwapMove test
add_executable(InterSwapMoveTest
    local_search/inter_moves/InterSwapMoveTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(InterSwapMoveTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(InterSwapMoveTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(InterSwapMoveTest)

# NewRouteReinsertion tests
add_executable(NewRouteReinsertionNeighTest
    local_search/intra/NewRouteReinsertionNeighTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(NewRouteReinsertionNeighTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(NewRouteReinsertionNeighTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(NewRouteReinsertionNeighTest)

add_executable(NewRouteReinsertionMoveTest
    local_search/intra_moves/NewRouteReinsertionMoveTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(NewRouteReinsertionMoveTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(NewRouteReinsertionMoveTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(NewRouteReinsertionMoveTest)

# InterTwoOptNeigh test
add_executable(InterRVNDTest
    local_search/inter/InterRVNDTest.cpp
    ../src/data/SearchContext.cpp
    ../src/util/RNG.cpp
)

target_include_directories(InterRVNDTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(InterRVNDTest GTest::gtest_main GTest::gtest spdlog::spdlog fmt::fmt)
gtest_discover_tests(InterRVNDTest)

add_executable(InterSwapStarNeighTest
    local_search/inter/InterSwapStarNeighTest.cpp
)

target_include_directories(InterSwapStarNeighTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(InterSwapStarNeighTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(InterSwapStarNeighTest)

add_executable(InterTwoOptNeighTest
    local_search/inter/InterTwoOptNeighTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(InterTwoOptNeighTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(InterTwoOptNeighTest GTest::gtest_main GTest::gtest spdlog::spdlog)

# InterTwoOptMove test
add_executable(InterTwoOptMoveTest
    local_search/inter_moves/InterTwoOptMoveTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(InterTwoOptMoveTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(InterTwoOptMoveTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(InterTwoOptMoveTest)

gtest_discover_tests(InterTwoOptNeighTest)

# InterReinsertionMove test
add_executable(InterReinsertionMoveTest
    local_search/inter_moves/InterReinsertionMoveTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(InterReinsertionMoveTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(InterReinsertionMoveTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(InterReinsertionMoveTest)

# InterReinsertionNeigh test
add_executable(InterReinsertionNeighTest
    local_search/inter/InterReinsertionNeighTest.cpp
    ../src/data/Data.cpp
)
target_include_directories(InterReinsertionNeighTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(InterReinsertionNeighTest GTest::gtest_main GTest::gtest spdlog::spdlog)
gtest_discover_tests(InterReinsertionNeighTest)

# JsonSerializer test
add_executable(JsonSerializerTest
    util/JsonSerializerTest.cpp
    ../src/data/Data.cpp
)

target_include_directories(JsonSerializerTest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_include_directories(JsonSerializerTest PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${JSON_INC_DIR}
)
target_link_libraries(JsonSerializerTest
    GTest::gtest_main
    GTest::gtest
    nlohmann_json::nlohmann_json
    spdlog::spdlog
    argparse
)
gtest_discover_tests(JsonSerializerTest)

# Create a custom target that depends on all test targets
add_custom_target(AllTests)
get_property(AllTargets DIRECTORY . PROPERTY BUILDSYSTEM_TARGETS) # Get all targets in this directory
foreach(target ${AllTargets}) # Add dependencies for any target that ends with "Test"
    if(target MATCHES ".*Test$")
        add_dependencies(AllTests ${target})
    endif()
endforeach()

