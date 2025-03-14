#include "algos/CheapestInsertionRepair.h"
#include "algos/IteratedLocalSearchAlgo.h"
#include "argparse/argparse.hpp"
#include "data/Data.h"
#include "local_search/inter/InterRVND.h"
#include "local_search/inter/InterReinsertionNeigh.h"
#include "local_search/inter/InterSwapNeigh.h"
#include "local_search/intra/IntraRVND.h"
#include "local_search/intra/IntraReinsertionNeigh.h"
#include "local_search/intra/IntraSwapNeigh.h"
#include "local_search/intra/IntraTwoOptNeigh.h"
#include "util/ExecutionParameters.h"
#include "util/Logger.h"
#include "util/Validators.h"

void run(const Data& data, const ExecutionParameters& params) {
    Logger::init(params.logLevel, params.outputFile);
    SPDLOG_LOGGER_INFO(Logger::solution(), "{}", params);

    RNG rng(params.seed);
    CheapestInsertionRepair repair(rng);

    std::vector<std::unique_ptr<IntraNeighborhood>> intraNeighs;
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 1>>());
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 2>>());
    intraNeighs.emplace_back(std::make_unique<IntraReinsertionNeigh<1>>());
    intraNeighs.emplace_back(std::make_unique<IntraReinsertionNeigh<2>>());
    intraNeighs.emplace_back(std::make_unique<IntraTwoOptNeigh>());

    std::vector<std::unique_ptr<InterNeighborhood>> interNeighs;
    interNeighs.emplace_back(std::make_unique<InterSwapNeigh<1, 1>>());
    interNeighs.emplace_back(std::make_unique<InterSwapNeigh<1, 2>>());
    interNeighs.emplace_back(std::make_unique<InterReinsertionNeigh<1>>());
    interNeighs.emplace_back(std::make_unique<InterReinsertionNeigh<2>>());

    IntraRVND intraRVND(rng, intraNeighs);
    InterRVND interRVND(rng, interNeighs, intraRVND);

    IteratedLocalSearchAlgo ils(repair, interRVND, params.maxIterations, params.maxNoImprovementIterations);

    auto solution = ils.run(data);

    SPDLOG_LOGGER_INFO(Logger::solution(), "{}", solution);
    SPDLOG_LOGGER_INFO(Logger::solution(), "Elapsed time: {}ms", data.elapsedTime());

    Validators::validateSolution(solution, data);
}

int main(int argc, const char* argv[]) {
    try {
        auto params = ExecutionParameters::fromArgs(argc, argv);
        Data data = Data::fromFile(params.instancePath);
        run(data, params);
        return 0;
    } catch (const std::exception& e) {
        // Log error and ensure it's flushed
        spdlog::error("Fatal error: {}", e.what());
        spdlog::shutdown();
        return 1;
    } catch (...) {
        // Log unknown errors
        spdlog::error("Fatal error: Unknown exception occurred");
        spdlog::shutdown();
        return 2;
    }
}
