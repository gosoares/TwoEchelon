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

    auto solution = ils.run(data);
    SPDLOG_LOGGER_INFO(Logger::algo(), "ILS Time: {} ms", data.elapsedTime());
    Validators::validateSolution(solution, data);

    // Run set partitioning
    SetPartitioning setPartitioning(routePools.fe, routePools.se);
    solution = setPartitioning.run(data);

    auto execTime = data.elapsedTime();
    SPDLOG_LOGGER_INFO(Logger::algo(), "Total Time: {} ms", execTime);

    Validators::validateSolution(solution, data);

    std::ofstream output(params.outputFile);
    fmt::print(output, "TIME {}\n", execTime);
    fmt::print(output, "COST {}\n", solution.costViol.cost);
    fmt::print(output, "FEROUTES {}\n", solution.fe.size());
    for (const auto& route : solution.fe) {
        fmt::print(output, "{}", route[0]);
        for (size_t i = 1; i < route.size(); ++i) {
            fmt::print(output, " {}", route[i]);
        }
        fmt::print(output, "\n");
    }
    std::sort(solution.se.begin(), solution.se.end(), [](const auto& a, const auto& b) { return a.source < b.source; });
    fmt::print(output, "SEROUTES {}\n", solution.se.size());
    for (const auto& route : solution.se) {
        fmt::print(output, "{}", route.source);
        for (const auto& vertex : route) {
            fmt::print(output, " {}", vertex);
        }
        fmt::print(output, "\n");
    }
    output.close();
}

int main(int argc, const char* argv[]) {
    auto params = ExecutionParameters::fromArgs(argc, argv);
    Data data = Data::fromFile(params.instancePath);
    run(data, params);
    return 0;
}
