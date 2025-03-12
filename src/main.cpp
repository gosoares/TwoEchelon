#include <iostream>

#include "algos/CheapestInsertionRepair.h"
#include "argparse/argparse.hpp"
#include "data/Data.h"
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

    IntraRVND intraRVND(rng, intraNeighs);

    for (int i = 0; i < 1000; i++) {
        Solution solution = repair.construct(data);
        std::cout << "Solution cost: " << solution.costViol.cost << " viol: " << solution.costViol.violation
                  << std::endl;
        Validators::validateSolution(solution, data);

        for (auto& route : solution.se) {
            intraRVND.improve(route, data.seData);
        }

        InterSwapNeigh<1, 1> interSwap(rng);
        while (interSwap.explore(solution.se, data.seData));
        solution.syncSatelliteDemands();
        repair.repairFirstEchelon(solution, data);
        solution.syncCostViol();

        for (auto& route : solution.fe.routes) {
            intraRVND.improve(route, data.feData);
        }
        std::cout << "Solution cost: " << solution.costViol.cost << " viol: " << solution.costViol.violation
                  << std::endl
                  << std::endl;
        Validators::validateSolution(solution, data);
    }

    return 0;
}
