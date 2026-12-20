#pragma once

#include <fmt/ostream.h>

#include <argparse/argparse.hpp>
#include <chrono>
#include <string>

#include "Logger.h"

/**
 * @brief Run configuration parsed from the command line (`fromArgs`).
 *
 * Fields are filled with designated initializers in `fromArgs`; the CLI defaults live there. Consumers: the
 * wiring in main.cpp, `IteratedLocalSearchAlgo`, `SearchContext` and the destroy operators; the values are also
 * dumped to the output JSON (`JsonSerializer.h`).
 */
struct ExecutionParameters {
    std::string instancePath;  ///< Instance file to solve (positional argument)
    unsigned int seed;         ///< Seed of the random number generator; default is derived from the clock

    /// Number of ILS restarts (-m, default 80). Each restart builds a new initial solution and runs the ILS
    /// loop; more restarts mean more diversification, bounded anyway by the time limit.
    int nbRestarts;

    /// Base stagnation limit of one ILS run, in iterations without a new best (-n, default 800). The effective
    /// limit grows linearly with the elapsed fraction of the time limit, up to 7x at the end
    /// (IteratedLocalSearchAlgo.cpp); it also sets the reset-to-best period (max(40, n / 6)). Higher: longer
    /// runs per restart; lower: more, shorter restarts.
    int maxNoImprovementIterations;

    /// Total wall-clock budget in milliseconds (-t is given in seconds, default 900 s). The ILS gets 80% of it
    /// when the set-partitioning phase runs (100% with --no-sp) and the SP phase gets the remainder; the
    /// searches started from SP incumbents are cut at this limit too.
    int timeLimit;
    std::filesystem::path outputFile;  ///< Output JSON path (-o)

    // Parameters for Destroy Operators
    /// Fraction of the destination vertices removed by RelatedVertexRemoval (--related-ratio, default 0.2,
    /// in (0, 1]). Only used when `useRelatedDestroy` is set.
    double relatedVertexRatio;

    /// Fraction of `minNbRoutes` (rounded) routes removed by RandomRouteRemoval (--random-route-ratio,
    /// default 0.35, in [0, 1]). Higher: larger perturbations.
    double randomRouteRatio;

    /// Maximum fraction of vertices removed by BiasedVertexRemoval (--biased-ratio, default 0.25, in (0, 1]).
    /// Only used when `useBiasedDestroy` is set.
    double biasedVertexRatio;

    /// Probability (--close-prob, default 0.1) that CloseSatellite closes a satellite when it is not in its
    /// grace period; OpenSatellites uses this value divided by the number of satellites as the probability of
    /// repopulating one satellite area. Higher: satellite configuration changes more often.
    double closeSatelliteProbability;

    /// Length, in ILS iterations, of the grace period that follows a satellite closure/reopening or a
    /// reset-to-best (--grace-threshold, default 50): CloseSatellite does nothing while the period lasts.
    /// Higher: satellite closures are attempted less often.
    int gracePeriodThreshold;

    bool runSp = true;  ///< whether to run the set partitioning phase (--no-sp disables it)

    // Switches that add the optional destroy operators to the destroy mix in main.cpp.
    // Default OFF: the default mix is RandomRouteRemoval, CloseSatellite, OpenSatellites and
    // AdjacentStringRemoval.
    bool useRelatedDestroy = false;  ///< add RelatedVertexRemoval (--use-related-destroy)
    bool useBiasedDestroy = false;   ///< add BiasedVertexRemoval (--use-biased-destroy)
    bool saveRoutePools = false;     ///< serialize final FE/SE route pools in JSON output (--save-route-pools)

    // Set-partitioning replay: skips the ILS and solves only the SP over the pool saved by an earlier execution.
    /// Output file of an earlier execution written with --save-route-pools (--replay-pool). Empty: normal run.
    std::string replayPoolFile;
    /// Starting solution of the replay (--replay-start): "ils" (last ILS solution of the pool file) or the path of
    /// a solution file with `solutions[0].solution` (a best known solution).
    std::string replayStart = "ils";
    int replaySpTimeLimit = 180;  ///< Wall-clock limit of the replayed SP, in seconds (--replay-sp-time)
    /// Formulation of the replay (--replay-model): "callbacks" (the normal SP with its callbacks), "arcflow", "routes"
    /// (first-echelon truck routes over every satellite set), "routes6" (sets of at most 6 satellites) or
    /// "routes-nocut" (routes without the minimum-trucks cut); all but "callbacks" run without callbacks and
    /// report bounds and model size.
    std::string replayModel = "callbacks";
    int replayPoolCap = 0;        ///< Keep only this many pool routes, lowest solution cost first; 0 keeps all (--replay-pool-cap)

    spdlog::level::level_enum logLevel;  ///< Log verbosity (-l, default "info")

    /**
     * @brief Parses the command line.
     *
     * Prints the error and usage and exits with status 1 when the arguments are invalid.
     *
     * @param argc Argument count
     * @param argv Argument values; the first positional argument is the instance path
     * @return The parsed parameters (time limit converted from seconds to milliseconds)
     */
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
            .default_value(0.2)  // Same as member default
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

        program.add_argument("--save-route-pools")
            .help("serialize the final first- and second-echelon route pools in the output JSON (off by default)")
            .default_value(false)
            .implicit_value(true);

        program.add_argument("--replay-pool")
            .help("replay only the set partitioning on the second-echelon pool saved in this output file")
            .default_value(std::string(""));

        program.add_argument("--replay-start")
            .help("starting solution of the replay: 'ils' (last ILS solution in the pool file) or a solution file path")
            .default_value(std::string("ils"));

        program.add_argument("--replay-sp-time")
            .help("wall-clock limit of the replayed set partitioning, in seconds")
            .default_value(180)
            .scan<'i', int>();

        program.add_argument("--replay-model")
            .help("replay formulation: callbacks, arcflow, routes, routes6 or routes-nocut")
            .default_value(std::string("callbacks"))
            .choices("callbacks", "arcflow", "routes", "routes6", "routes-nocut");

        program.add_argument("--replay-pool-cap")
            .help("keep only this many pool routes (lowest solution cost first); 0 keeps all")
            .default_value(0)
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
            .saveRoutePools = program.get<bool>("--save-route-pools"),
            .replayPoolFile = program.get<std::string>("--replay-pool"),
            .replayStart = program.get<std::string>("--replay-start"),
            .replaySpTimeLimit = program.get<int>("--replay-sp-time"),
            .replayModel = program.get<std::string>("--replay-model"),
            .replayPoolCap = program.get<int>("--replay-pool-cap"),
            .logLevel = spdlog::level::from_str(program.get<std::string>("log-level"))
        };
    }

    /// Logs the numeric search parameters (not the switches, output file or log level).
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
