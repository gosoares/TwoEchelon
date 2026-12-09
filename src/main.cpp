#include <fmt/ostream.h>

#include <fstream>
#include <memory>
#include <stdexcept>
#include <vector>

#include "algos/IteratedLocalSearchAlgo.h"
#include "algos/SimulatedAnnealing.h"
#include "algos/destroy/AdjacentStringRemoval.h"
#include "algos/destroy/BiasedVertexRemoval.h"
#include "algos/destroy/CloseSatellite.h"
#include "algos/destroy/MultiDestroyAlgo.h"
#include "algos/destroy/OpenSatellites.h"
#include "algos/destroy/RandomRouteRemoval.h"
#include "algos/destroy/RelatedVertexRemoval.h"
#include "algos/perturbation/DestroyAndRepairAlgo.h"
#include "algos/repair/GreedyInsertionWithBlinks.h"
#include "algos/sp/SetPartitioning.h"
#include "argparse/argparse.hpp"
#include "data/Data.h"
#include "local_search/inter/InterRVND.h"
#include "local_search/inter/InterSwapStarNeigh.h"
#include "local_search/inter/InterReinsertionNeigh.h"
#include "local_search/inter/InterSwapNeigh.h"
#include "local_search/inter/InterTwoOptNeigh.h"
#include "local_search/intra/IntraRVND.h"
#include "local_search/intra/IntraReinsertionNeigh.h"
#include "local_search/intra/IntraSwapNeigh.h"
#include "local_search/intra/IntraTwoOptNeigh.h"
#include "local_search/intra/NewRouteReinsertionNeigh.h"
#include "util/ExecutionParameters.h"
#include "util/JsonSerializer.h"
#include "util/Logger.h"
#include "util/RNG.h"
#include "util/Validators.h"

void run(const Data& data, const ExecutionParameters& params) {
    Logger::init(params.logLevel, params.outputFile);
    SPDLOG_LOGGER_INFO(Logger::algo(), "{}", params);

    RNG rng(params.seed);
    GreedyInsertionWithBlinks repair(rng, 0.02);

    // Instantiate Destroy Operators
    RandomRouteRemoval randomRouteRemoval(rng, params.randomRouteRatio);
    AdjacentStringRemoval adjacentStringRemoval(rng, 10, 10, 0.02);
    CloseSatellite closeSatellite(rng, params.closeSatelliteProbability);
    OpenSatellites openSatellites(rng, params.closeSatelliteProbability / static_cast<double>(data.nbSatellites));
    // Previatedly unwired operators (off by default; ratios already existed as
    // dead CLI flags — see decisions/bug-destroy-ops-nao-wired in the research KB)
    RelatedVertexRemoval relatedVertexRemoval(rng, params.relatedVertexRatio);
    BiasedVertexRemoval biasedVertexRemoval(rng, params.biasedVertexRatio);

    std::vector<std::reference_wrapper<DestroyAlgo>> destroyOps = {
        randomRouteRemoval, closeSatellite, openSatellites, adjacentStringRemoval
    };
    if (params.useRelatedDestroy) destroyOps.push_back(relatedVertexRemoval);
    if (params.useBiasedDestroy) destroyOps.push_back(biasedVertexRemoval);
    MultiDestroyAlgo destroy(std::move(destroyOps));

    DestroyAndRepairAlgo perturbation(destroy, repair);

    // Instantiate Local Search Neighborhoods
    std::vector<std::unique_ptr<IntraNeighborhood>> intraNeighs;
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 1>>());
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 2>>());
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<2, 2>>());
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 3>>());
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<2, 3>>());
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<3, 3>>());
    intraNeighs.emplace_back(std::make_unique<IntraReinsertionNeigh<1>>());
    intraNeighs.emplace_back(std::make_unique<IntraReinsertionNeigh<2>>());
    intraNeighs.emplace_back(std::make_unique<IntraReinsertionNeigh<3>>());
    intraNeighs.emplace_back(std::make_unique<NewRouteReinsertionNeigh<1>>());
    intraNeighs.emplace_back(std::make_unique<NewRouteReinsertionNeigh<2>>());
    intraNeighs.emplace_back(std::make_unique<IntraTwoOptNeigh>());

    std::vector<std::unique_ptr<InterNeighborhood>> interNeighs;
    interNeighs.emplace_back(std::make_unique<InterSwapNeigh<1, 1>>());
    interNeighs.emplace_back(std::make_unique<InterSwapNeigh<1, 2>>());
    interNeighs.emplace_back(std::make_unique<InterSwapNeigh<2, 2>>());
    interNeighs.emplace_back(std::make_unique<InterSwapNeigh<1, 3>>());
    interNeighs.emplace_back(std::make_unique<InterSwapNeigh<2, 3>>());
    interNeighs.emplace_back(std::make_unique<InterSwapNeigh<3, 3>>());
    interNeighs.emplace_back(std::make_unique<InterReinsertionNeigh<1>>());
    interNeighs.emplace_back(std::make_unique<InterReinsertionNeigh<2>>());
    interNeighs.emplace_back(std::make_unique<InterReinsertionNeigh<3>>());
    interNeighs.emplace_back(std::make_unique<InterTwoOptNeigh>());
    interNeighs.emplace_back(std::make_unique<InterSwapStarNeigh>());

    IntraRVND intraRVND(rng, intraNeighs);
    InterRVND interRVND(rng, interNeighs, intraRVND);

    SearchContext context(data.satellites, params.gracePeriodThreshold);

    AdjacentStringRemoval sisrsRuin(rng, 10, 10, 0.01);
    DestroyAndRepairAlgo sisrsPerturb(sisrsRuin, repair);
    SimulatedAnnealing sisrs(rng, sisrsPerturb, repair, 100, 1, 100, context);

    RoutePools routePools;
    IteratedLocalSearchAlgo ils(rng, repair, interRVND, perturbation, routePools, context, params);

    // Run ILS (full time budget when SP is disabled)
    const auto ilsTimeLimit = params.runSp ? params.timeLimit * 0.8 : params.timeLimit;  // at least 20% of time for SP
    auto ilsSolution = ils.run(data, ilsTimeLimit);
    auto ilsTime = data.elapsedTime();
    SPDLOG_LOGGER_INFO(Logger::algo(), "ILS Time: {} ms", ilsTime);

    // The searches that set partitioning starts from its incumbents must not outlive the run
    ils.deadlineMs = params.timeLimit;

    // Run set partitioning (optional; --no-sp skips the phase entirely)
    SPResult spResult;
    if (params.runSp) {
        const int spTimeLimit = std::max(0, params.timeLimit - static_cast<int>(ilsTime)) / 1000;
        SPDLOG_LOGGER_INFO(Logger::algo(), "SpTimeLimit: {} s", spTimeLimit);
        SetPartitioning setPartitioning(data, routePools.se, ils);
        spResult = setPartitioning.run(ilsSolution, spTimeLimit);
    } else {
        SPDLOG_LOGGER_INFO(Logger::algo(), "Skipping set partitioning (--no-sp)");
        spResult.terminationStatus = "not_run";
        spResult.executionTime = 0;
    }
    auto execTime = data.elapsedTime();
    SPDLOG_LOGGER_INFO(Logger::algo(), "Total Time: {} ms", execTime);

    SolutionHistory& solutionHistory = ils.solutionHistory;
    if (spResult.solution != nullptr) {
        solutionHistory.emplace_back(*spResult.solution, nullptr, "SP", execTime);
    }

    for (int s = 0; s < solutionHistory.size(); s++) {
        try {
            Validators::validateSolution(solutionHistory[s].solution, data);
        } catch (const std::runtime_error& e) {
            SPDLOG_LOGGER_ERROR(Logger::algo(), "Failed solution: {}/{}", s + 1, solutionHistory.size());
            throw;
        }
    }

    // Write solution to JSON file
    auto jsonResult = JsonSerializer::result(solutionHistory, params, execTime, routePools, spResult);

    // Write to file with indentation
    std::ofstream output(params.outputFile);
    if (!output.is_open()) {
        throw std::runtime_error("Failed to open output file: " + params.outputFile.string());
    }
    output << jsonResult.dump(2);
    output.close();
}

int main(int argc, const char* argv[]) {
    auto params = ExecutionParameters::fromArgs(argc, argv);
    Data data = Data::fromFile(params.instancePath);
    run(data, params);
    return 0;
}
