#pragma once

#include <fmt/ostream.h>

#include <argparse/argparse.hpp>
#include <chrono>
#include <string>

#include "Logger.h"

struct ExecutionParameters {
    std::string instancePath;
    unsigned int seed;
    int maxIterations;
    int maxNoImprovementIterations;
    int timeLimit;  // in seconds
    std::filesystem::path outputFile;
    spdlog::level::level_enum logLevel;

    static ExecutionParameters fromArgs(int argc, const char* argv[]) {
        argparse::ArgumentParser program("2ECVRP");
        program.add_argument("instance").help("path to the instance file to solve");

        program.add_argument("-s", "--seed")
            .help("random seed (default: current time)")
            .default_value(
                static_cast<unsigned int>(std::chrono::high_resolution_clock::now().time_since_epoch().count())
            )
            .nargs(1)
            .scan<'u', unsigned int>();

        program.add_argument("-m", "--max-iterations")
            .help("maximum number of iterations")
            .default_value(80)
            .nargs(1)
            .scan<'i', int>();

        program.add_argument("-n", "--max-no-improvement")
            .help("maximum number of iterations without improvement")
            .default_value(200)
            .nargs(1)
            .scan<'i', int>();

        program.add_argument("-l", "--log-level")
            .help("log level")
            .default_value("info")
            .choices("trace", "debug", "info", "warn", "error", "critical", "off")
            .nargs(1);

        program.add_argument("-o", "--output")
            .help("output file for the solution")
            .default_value((std::filesystem::path(PROJECT_ROOT) / "out" / "logs" / "execution.json").string())
            .nargs(1);

        program.add_argument("-t", "--time-limit")
            .help("Maximum execution time, in seconds")
            .default_value(600)
            .scan<'i', int>();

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
            .timeLimit = program.get<int>("time-limit"),
            .outputFile = std::filesystem::path(program.get<std::string>("output")),
            .logLevel = spdlog::level::from_str(program.get<std::string>("log-level"))
        };
    }

    friend std::ostream& operator<<(std::ostream& os, const ExecutionParameters& params) {
        return os << fmt::format(
                   "instancePath={}, seed={}, maxIterations={}, maxNoImprovementIterations={}, timeLimit={}",
                   params.instancePath,
                   params.seed,
                   params.maxIterations,
                   params.maxNoImprovementIterations,
                   params.timeLimit
               );
    }
};

template <>
struct fmt::formatter<ExecutionParameters> : fmt::ostream_formatter {};
