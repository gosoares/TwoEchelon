#include <iostream>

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
#include "util/Validators.h"

struct ExecutionParameters {
    std::string instancePath;
    unsigned int seed;
    int maxIterations;
    int maxNoImprovementIterations;
    bool verbose;

    static ExecutionParameters fromArgs(int argc, const char* argv[]) {
        argparse::ArgumentParser program("2ECVRP");
        program.add_argument("instance").help("path to the instance file to solve");
        program.add_argument("-s", "--seed")
            .help("random seed (default: current time)")
            .default_value(static_cast<unsigned int>(std::chrono::high_resolution_clock::now().time_since_epoch().count(
            )))
            .scan<'u', unsigned int>();
        program.add_argument("-m", "--max-iterations")
            .help("maximum number of iterations (default: 20)")
            .default_value(20)
            .scan<'i', int>();
        program.add_argument("-n", "--max-no-improvement")
            .help("maximum number of iterations without improvement (default: 100)")
            .default_value(100)
            .scan<'i', int>();
        program.add_argument("-v", "--verbose").help("enable verbose output").default_value(false).implicit_value(true);

        try {
            program.parse_args(argc, argv);
        } catch (const std::runtime_error& err) {
            std::cerr << err.what() << std::endl;
            std::cerr << program;
            exit(1);
        }

        return ExecutionParameters{
            .instancePath = program.get<std::string>("instance"),
            .seed = program.get<unsigned int>("seed"),
            .maxIterations = program.get<int>("max-iterations"),
            .maxNoImprovementIterations = program.get<int>("max-no-improvement"),
            .verbose = program.get<bool>("verbose"),
        };
    }
};

void run(const Data& data, const ExecutionParameters& params) {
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
    Validators::validateSolution(solution, data);
    if (params.verbose) {
        std::cout << "Solution cost: " << solution.costViol.cost << " viol: " << solution.costViol.violation
                  << std::endl;
        std::cout << "Elapsed time: " << data.elapsedTime() << " ms" << std::endl;
    }
}

int main(int argc, const char* argv[]) {
    auto params = ExecutionParameters::fromArgs(argc, argv);
    Data data = Data::fromFile(params.instancePath);
    run(data, params);
    return 0;
}
