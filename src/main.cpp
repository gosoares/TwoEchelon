#include <iostream>

#include "algos/CheapestInsertionRepair.h"
#include "argparse/argparse.hpp"
#include "data/Data.h"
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
    Solution solution = repair.construct(data);
    std::cout << "Solution cost: " << solution.costViol.cost << " viol: " << solution.costViol.violation << std::endl;

    Validators::validateSolution(solution, data);

    return 0;
}
