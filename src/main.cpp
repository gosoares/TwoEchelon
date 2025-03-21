#include "algos/CheapestInsertionRepair.h"
#include "algos/IteratedLocalSearchAlgo.h"
#include "algos/SetPartitioning.h"
#include "algos/destroy/BiasedVertexRemoval.h"
#include "algos/destroy/MultiDestroyAlgo.h"
#include "algos/destroy/RandomRouteRemoval.h"
#include "algos/destroy/RelatedVertexRemoval.h"
#include "algos/perturbation/DestroyAndRepairAlgo.h"
#include "argparse/argparse.hpp"
#include "data/Data.h"
#include "local_search/inter/InterRVND.h"
#include "local_search/inter/InterReinsertionNeigh.h"
#include "local_search/inter/InterSwapNeigh.h"
#include "local_search/inter/InterTwoOptNeigh.h"
#include "local_search/intra/IntraRVND.h"
#include "local_search/intra/IntraReinsertionNeigh.h"
#include "local_search/intra/IntraSwapNeigh.h"
#include "local_search/intra/IntraTwoOptNeigh.h"
#include "local_search/intra/NewRouteReinsertionNeigh.h"
#include "spdlog/fmt/ostr.h"
#include "util/ExecutionParameters.h"
#include "util/JsonSerializer.h"
#include "util/Logger.h"
#include "util/Validators.h"

void run(const Data& data, const ExecutionParameters& params) {
    Logger::init(params.logLevel, params.outputFile);
    SPDLOG_LOGGER_INFO(Logger::algo(), "{}", params);

    RNG rng(params.seed);
    CheapestInsertionRepair repair(rng);

    RelatedVertexRemoval relatedVertexRemoval(rng, 0.2);
    RandomRouteRemoval randomRouteRemoval(rng, 0.35);
    BiasedVertexRemoval biasedVertexRemoval(rng, 0.25);
    MultiDestroyAlgo destroy({relatedVertexRemoval, randomRouteRemoval, biasedVertexRemoval});

    DestroyAndRepairAlgo perturbation(destroy, repair);

    std::vector<std::unique_ptr<IntraNeighborhood>> intraNeighs;
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 1>>());
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 2>>());
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<2, 2>>());
    intraNeighs.emplace_back(std::make_unique<IntraReinsertionNeigh<1>>());
    intraNeighs.emplace_back(std::make_unique<IntraReinsertionNeigh<2>>());
    intraNeighs.emplace_back(std::make_unique<NewRouteReinsertionNeigh<1>>());
    intraNeighs.emplace_back(std::make_unique<IntraTwoOptNeigh>());

    std::vector<std::unique_ptr<InterNeighborhood>> interNeighs;
    interNeighs.emplace_back(std::make_unique<InterSwapNeigh<1, 1>>());
    interNeighs.emplace_back(std::make_unique<InterSwapNeigh<1, 2>>());
    interNeighs.emplace_back(std::make_unique<InterReinsertionNeigh<1>>());
    interNeighs.emplace_back(std::make_unique<InterReinsertionNeigh<2>>());
    interNeighs.emplace_back(std::make_unique<InterTwoOptNeigh>());

    IntraRVND intraRVND(rng, intraNeighs);
    InterRVND interRVND(rng, interNeighs, intraRVND);

    RoutePools routePools;
    IteratedLocalSearchAlgo ils(
        repair, interRVND, perturbation, routePools, params.maxIterations, params.maxNoImprovementIterations
    );

    // Run ILS
    auto ilsSolution = ils.run(data);
    auto ilsTime = data.elapsedTime();
    auto ilsCost = ilsSolution.costViol.cost;
    SPDLOG_LOGGER_INFO(Logger::algo(), "ILS Time: {} ms", ilsTime);
    Validators::validateSolution(ilsSolution, data);

    // Run set partitioning
    SetPartitioning setPartitioning(routePools.fe, routePools.se);
    auto solution = setPartitioning.run(data);
    auto execTime = data.elapsedTime();
    SPDLOG_LOGGER_INFO(Logger::algo(), "Total Time: {} ms", execTime);

    Validators::validateSolution(solution, data);

    // Write solution to JSON file
    auto result =
        JsonSerializer::result(solution, params, execTime, ilsCost, ilsTime, routePools, ils.improvedSolutions);

    // Write to file with indentation
    std::ofstream output(params.outputFile);
    if (!output.is_open()) {
        throw std::runtime_error("Failed to open output file: " + params.outputFile.string());
    }
    output << result.dump(2);
    output.close();
}

int main(int argc, const char* argv[]) {
    auto params = ExecutionParameters::fromArgs(argc, argv);
    Data data = Data::fromFile(params.instancePath);
    run(data, params);
    return 0;
}
