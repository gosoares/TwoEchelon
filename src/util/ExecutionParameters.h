#pragma once

#include <fmt/ostream.h>

#include <argparse/argparse.hpp>
#include <chrono>
#include <string>

#include "Logger.h"

struct ExecutionParameters {
    std::string instancePath;
    unsigned int seed;
    int nbRestarts;
    int maxNoImprovementIterations;
    int timeLimit;  // in milliseconds
    std::filesystem::path outputFile;

    // Parameters for Destroy Operators
    double relatedVertexRatio;
    double randomRouteRatio;
    double biasedVertexRatio;
    double closeSatelliteProbability;

    int gracePeriodThreshold;

    bool runSp = true;  ///< whether to run the set partitioning phase (--no-sp disables it)

    // Wiring switches for the (previously unwired) destroy operators.
    // Default OFF: the default destroy mix is unchanged (see
    // decisions/bug-destroy-ops-nao-wired in the research KB).
    bool useRelatedDestroy = false;
    bool useBiasedDestroy = false;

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

        program.add_argument("-m", "--restarts")
            .help("number of restarts of the ils algorithm")
            .default_value(80)
            .nargs(1)
            .scan<'i', int>();

        program.add_argument("-n", "--max-no-improvement")
            .help("maximum number of iterations without improvement")
            .default_value(800)
            .nargs(1)
            .scan<'i', int>();

        program.add_argument("--grace-threshold")
            .help("iterations without improvement to exit grace period for close satellite")
            .default_value(50)
            .nargs(1)
            .scan<'i', int>();

        program.add_argument("--no-sp")
            .help("skip the set partitioning phase (ILS only; ILS gets the full time budget)")
            .default_value(false)
            .implicit_value(true);

        program.add_argument("--close-prob")
            .help("probability to attempt close satellite when not in grace period")
            .default_value(0.1)
            .nargs(1)
            .scan<'g', double>();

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
            .default_value(900)
            .scan<'i', int>();

        program.add_argument("--related-ratio")
            .help("Ratio of related vertices to remove during perturbation")
            .default_value(0.1)  // Same as member default
            .nargs(1)
            .scan<'g', double>();

        program.add_argument("--random-route-ratio")
            .help("Ratio of random routes to remove during perturbation")
            .default_value(0.35)  // Same as member default
            .nargs(1)
            .scan<'g', double>();

        program.add_argument("--biased-ratio")
            .help("Ratio of biased vertices to remove during perturbation")
            .default_value(0.25)  // Same as member default
            .nargs(1)
            .scan<'g', double>();

        program.add_argument("--use-related-destroy")
            .help("wire RelatedVertexRemoval into the destroy mix (off by default)")
            .default_value(false)
            .implicit_value(true);

        program.add_argument("--use-biased-destroy")
            .help("wire BiasedVertexRemoval into the destroy mix (off by default)")
            .default_value(false)
            .implicit_value(true);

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
            .nbRestarts = program.get<int>("restarts"),
            .maxNoImprovementIterations = program.get<int>("max-no-improvement"),
            .timeLimit = program.get<int>("time-limit") * 1000,  // Convert to milliseconds
            .outputFile = std::filesystem::path(program.get<std::string>("output")),
            .relatedVertexRatio = program.get<double>("--related-ratio"),
            .randomRouteRatio = program.get<double>("--random-route-ratio"),
            .biasedVertexRatio = program.get<double>("--biased-ratio"),
            .closeSatelliteProbability = program.get<double>("--close-prob"),
            .gracePeriodThreshold = program.get<int>("--grace-threshold"),
            .runSp = !program.get<bool>("--no-sp"),
            .useRelatedDestroy = program.get<bool>("--use-related-destroy"),
            .useBiasedDestroy = program.get<bool>("--use-biased-destroy"),
            .logLevel = spdlog::level::from_str(program.get<std::string>("log-level"))
        };
    }

    friend std::ostream& operator<<(std::ostream& os, const ExecutionParameters& params) {
        return os << fmt::format(
                   "instancePath={}, seed={}, nbRestarts={}, maxNoImprovementIterations={}, timeLimit={}, "
                   "relatedVertexRatio={}, randomRouteRatio={}, biasedVertexRatio={}, "
                   "closeSatelliteProbability={}, gracePeriodThreshold={}",
                   params.instancePath,
                   params.seed,
                   params.nbRestarts,
                   params.maxNoImprovementIterations,
                   params.timeLimit,
                   params.relatedVertexRatio,
                   params.randomRouteRatio,
                   params.biasedVertexRatio,
                   params.closeSatelliteProbability,
                   params.gracePeriodThreshold
               );
    }
};

template <>
struct fmt::formatter<ExecutionParameters> : fmt::ostream_formatter {};
