#include <iostream>

#include "algos/CheapestInsertionRepair.h"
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

int main(int argc, const char* argv[]) {
    argparse::ArgumentParser program("2ECVRP");
    program.add_argument("instance").help("path to the instance file to solve");

    try {
        program.parse_args(argc, argv);
    } catch (const std::runtime_error& err) {
        std::cerr << err.what() << std::endl;
        std::cerr << program;
        return 1;
    }

    auto instancePath = program.get<std::string>("instance");
    Data data = Data::fromFile(instancePath);
    data.print();

    RNG rng;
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

    for (int i = 0; i < 1000; i++) {
        // construct solution
        Solution solution = repair.construct(data);
        std::cout << "Solution cost: " << solution.costViol.cost << " viol: " << solution.costViol.violation
                  << std::endl;
        Validators::validateSolution(solution, data);

        // improve second echelon
        interRVND.improve(solution.se, data.seData);

        // reconstruct first echelon
        solution.syncSatelliteDemands();
        repair.repairFirstEchelon(solution, data);
        solution.syncCostViol();

        // improve first echelon
        interRVND.improve(solution.fe, data.feData);
        solution.syncCostViol();

        std::cout << "Solution cost: " << solution.costViol.cost << " viol: " << solution.costViol.violation
                  << std::endl
                  << std::endl;
        Validators::validateSolution(solution, data);
    }

    return 0;
}
