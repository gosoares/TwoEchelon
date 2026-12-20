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
#include "algos/sp/PoolReplay.h"
#include "algos/sp/SetPartitioning.h"
#include "algos/sp/SpModelTest.h"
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

/**
 * @brief Solves only the set-partitioning phase on the second-echelon pool saved by an earlier execution.
 *
 * Loads the pool (optionally capped to the routes with the lowest solution cost), builds the starting solution
 * (the cheapest ILS solution of the saved file, or a best known solution from a solution file), makes sure the
 * routes of that solution are in the pool, and runs the same model, callbacks and ILS-improved incumbents as
 * the normal run for `params.replaySpTimeLimit` seconds. The result file records the pool size, the starting
 * cost, the final cost and the termination status; incumbents appear in the log as "SP: New incumbent".
 * With `--replay-model` other than "callbacks" it instead solves the model alone (no callbacks) in the chosen
 * first-echelon formulation and records bounds and model size.
 *
 * @param data Problem data of the instance
 * @param params Execution parameters (`replay*` fields)
 * @param routePools Pools to fill (second echelon only)
 * @param ils ILS used by the incumbent callback
 */
void replaySetPartitioning(
    const Data& data, const ExecutionParameters& params, RoutePools& routePools, IteratedLocalSearchAlgo& ils
) {
    const auto saved = PoolReplay::readJson(params.replayPoolFile);
    const size_t savedSize = PoolReplay::loadPool(saved, data, params.replayPoolCap, routePools.se);

    Solution start = [&] {
        if (params.replayStart == "ils") {
            return PoolReplay::buildSolution(PoolReplay::cheapestSolutionOf(saved, "ILS"), data);
        }
        const auto bks = PoolReplay::readJson(params.replayStart);
        return PoolReplay::buildSolution(bks.at("solutions").at(0).at("solution"), data);
    }();
    Validators::validateSolution(start, data);
    PoolReplay::addSolutionRoutes(start, routePools.se);

    SPDLOG_LOGGER_INFO(
        Logger::algo(),
        "Replay: pool {} of {} routes, start cost {}, SP limit {} s",
        routePools.se.routes.size(),
        savedSize,
        start.costViol.cost,
        params.replaySpTimeLimit
    );

    nlohmann::ordered_json result;
    result["instance"] = params.instancePath;
    result["pool_file"] = params.replayPoolFile;
    result["start"] = params.replayStart;
    result["pool_cap"] = params.replayPoolCap;
    result["pool_saved_routes"] = savedSize;
    result["pool_used_routes"] = routePools.se.routes.size();
    result["start_cost"] = start.costViol.cost;
    result["sp_time_limit_s"] = params.replaySpTimeLimit;
    result["model"] = params.replayModel;

    if (params.replayModel == "callbacks") {
        // The searches started from SP incumbents must end with the SP time limit
        ils.deadlineMs = static_cast<int>(data.elapsedTime()) + params.replaySpTimeLimit * 1000;

        SetPartitioning setPartitioning(data, routePools.se, ils);
        const auto spResult = setPartitioning.run(start, params.replaySpTimeLimit);
        Validators::validateSolution(*spResult.solution, data);

        result["sp_status"] = spResult.terminationStatus;
        result["sp_time_ms"] = spResult.executionTime;
        result["final_cost"] = spResult.solution->costViol.cost;
    } else {
        // Formulation comparison: the model alone, without callbacks, from the same pool and start
        const int lpTimeLimit = 300;
        ModelTestResult figures;
        if (params.replayModel == "arcflow") {
            figures = SpModelTest::runArcFlow(
                data, routePools.se, ils, start, params.replaySpTimeLimit, lpTimeLimit
            );
        } else {
            const int maxSatellites = params.replayModel == "routes6" ? 6 : data.nbSatellites;
            figures = SpModelTest::runFeRoutes(
                data, routePools.se, start, maxSatellites, params.replayModel != "routes-nocut", params.replaySpTimeLimit, lpTimeLimit
            );
        }
        result["sp_status"] = figures.status;
        result["sp_time_ms"] = static_cast<int>(figures.solveSeconds * 1000);
        result["final_cost"] = figures.objective;
        result["figures"] = SpModelTest::toJson(figures);
    }

    std::ofstream output(params.outputFile);
    if (!output.is_open()) {
        throw std::runtime_error("Failed to open output file: " + params.outputFile.string());
    }
    output << result.dump(2);
}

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

    if (!params.replayPoolFile.empty()) {
        replaySetPartitioning(data, params, routePools, ils);
        return;
    }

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
