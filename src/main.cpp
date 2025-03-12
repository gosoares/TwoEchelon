#include <iostream>

#include "algos/CheapestInsertionRepair.h"
#include "argparse/argparse.hpp"
#include "data/Data.h"
#include "local_search/inter/InterSwapNeigh.h"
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

    for (int i = 0; i < 1000; i++) {
        std::cout << "Iteration " << i << std::endl;
        RNG rng(i);
        CheapestInsertionRepair repair(rng);
        Solution solution = repair.construct(data);
        std::cout << "Solution cost: " << solution.costViol.cost << " viol: " << solution.costViol.violation
                  << std::endl;
        Validators::validateSolution(solution, data);

        IntraSwapNeigh<1, 1> intraSwap;
        IntraSwapNeigh<1, 2> intraSwap2;
        IntraReinsertionNeigh<1> intraReinsertion;
        IntraReinsertionNeigh<2> intraReinsertion2;
        IntraTwoOptNeigh twoOpt;

        for (auto& route : solution.se) {
            while (intraSwap.explore(route, data.seData));
            while (intraSwap2.explore(route, data.seData));
            while (intraReinsertion.explore(route, data.seData));
            while (intraReinsertion2.explore(route, data.seData));
            while (twoOpt.explore(route, data.seData));
        }

        InterSwapNeigh<1, 1> interSwap(rng);
        while (interSwap.explore(solution.se, data.seData));
        solution.syncSatelliteDemands();
        repair.repairFirstEchelon(solution, data);
        solution.syncCostViol();
        std::cout << "Solution cost: " << solution.costViol.cost << " viol: " << solution.costViol.violation
                  << std::endl;
        Validators::validateSolution(solution, data);
    }

    return 0;
}
