#include "IteratedLocalSearchAlgo.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <numeric>
#include <random>
#include <ranges>
#include <tuple>
#include <vector>

#include "util/Logger.h"
#include "util/Validators.h"

namespace {

/** @brief Satellite choices for a single multi-start run, independent of the routing random stream. */
class SatelliteSchedule {
    std::vector<std::vector<int>> subsets;
    std::vector<CostViol> scores;
    std::vector<size_t> pool;
    std::vector<size_t> order;
    std::mt19937_64 rng;
    size_t position = 0;
    bool probing = true;

   public:
    /**
     * @brief Enumerate minimum-size sets only when every set can be tried on alternate restarts.
     * @param data Instance with satellite and vehicle limits.
     * @param restarts Total restart budget.
     * @param seed Seed for independent permutations.
     */
    SatelliteSchedule(const Data& data, int restarts, unsigned int seed)
        : rng(static_cast<uint64_t>(seed) ^ 0x9E3779B97F4A7C15ULL) {
        const int capacity = std::max(1, data.se.maxVehiclesPerSource);
        // Allow at least two sources so that customer routes can move between satellites.
        const int k = std::max(2, (data.se.minNbRoutes + capacity - 1) / capacity);
        if (k >= data.nbSatellites || restarts < 2) return;

        std::vector<int> ids(data.satellites.begin(), data.satellites.end());
        std::ranges::sort(ids);
        // Descending masks visit subsets in lexicographic order, which also breaks score ties.
        std::vector<int> mask(ids.size());
        std::fill_n(mask.begin(), k, 1);
        do {
            if (subsets.size() == static_cast<size_t>(restarts / 2)) {
                subsets.clear();
                return;
            }
            auto& subset = subsets.emplace_back();
            for (size_t i = 0; i < ids.size(); ++i) {
                if (mask[i]) subset.push_back(ids[i]);
            }
        } while (std::prev_permutation(mask.begin(), mask.end()));

        scores.assign(subsets.size(), CostViol::infinite());
        pool.resize(subsets.size());
        std::iota(pool.begin(), pool.end(), 0);
    }

    /**
     * @brief Prepare one construction. After the first cycle, rotate among the best three sets.
     * @param data Instance identifying all satellites.
     * @param context Availability for construction and descent.
     * @param restart Zero-based restart index.
     * @return Score to record during the restriction, or null for unrestricted restarts.
     */
    CostViol* prepare(const Data& data, SearchContext& context, int restart) {
        if (pool.empty()) return nullptr;
        context.openAllSatellitesSorted();
        if (restart % 2 == 0) return nullptr;

        if (position == order.size()) {
            if (probing && !order.empty()) {
                std::stable_sort(pool.begin(), pool.end(), [&](size_t i, size_t j) {
                    return std::tie(scores[i].violation, scores[i].cost) <
                           std::tie(scores[j].violation, scores[j].cost);
                });
                pool.resize(std::min<size_t>(3, pool.size()));
                probing = false;
            }
            order = pool;
            std::shuffle(order.begin(), order.end(), rng);
            position = 0;
        }

        const auto index = order[position++];
        for (int id : data.satellites) {
            if (!std::ranges::binary_search(subsets[index], id)) context.closeSatellite(id);
        }
        return &scores[index];
    }
};

}  // namespace

/**
 * @brief Runs the multi-start ILS: each restart builds a fresh construction solution and improves it with
 * runIteration() until stagnation, the time limit or the global deadline.
 * @param data Instance data (both echelons, elapsed-time clock).
 * @param timeLimit Time limit in milliseconds, compared with data.elapsedTime().
 * @return The best solution over all restarts (lexicographic violation, then cost).
 */
Solution IteratedLocalSearchAlgo::run(const Data& data, int timeLimit) {
    SPDLOG_LOGGER_INFO(Logger::algo(), "Starting ILS Algorithm");

    // Start from an infinitely bad solution so that the first restart always replaces it
    Solution bestGlobalSolution(data.nbSatellites);
    bestGlobalSolution.costViol = CostViol::infinite();

    SatelliteSchedule schedule(data, nbRestarts, scheduleSeed);
    for (int it = 0; it < this->nbRestarts && data.elapsedTime() < timeLimit; ++it) {
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Iteration {}/{}", it + 1, this->nbRestarts);

        auto* restrictedBest = schedule.prepare(data, context, it);
        // Generate initial solution using construction heuristic
        Solution currentSolution = this->repairAlgo.construct(data, context);
        Solution bestSolution = this->runIteration(data, currentSolution, timeLimit, restrictedBest);

        // Record the best solution found *during this outer iteration*
        this->solutionHistory.emplace_back(
            bestSolution, std::make_unique<MoveStatistics>(MoveStatistics::instance()), "ILS", data.elapsedTime()
        );
        MoveStatistics::reset();  // Reset stats for next outer iteration

        // Update the overall best global solution if the best from this iteration is better
        if (bestSolution.costViol < bestGlobalSolution.costViol) {
            SPDLOG_LOGGER_INFO(
                Logger::algo(), "IT: {} {}", it + 1, this->solutionHistory.back()
            );  // Log details of new best
            bestGlobalSolution = bestSolution;
        }
    }

    SPDLOG_LOGGER_INFO(Logger::algo(), "ILS completed. Solution: {}", bestGlobalSolution);
    return bestGlobalSolution;
}

/**
 * @brief One ILS trajectory: local search (RVND), annealing acceptance and perturbation (ruin and recreate),
 * repeated until stagnation.
 *
 * Each loop turn: (1) improve the second echelon, rebuild and improve the first echelon; (2) update the best
 * solution; (3) decide whether the new local optimum replaces the previous incumbent (AnnealingAcceptance);
 * (4) periodically reset the search to the best solution; (5) perturb the second echelon.
 *
 * The stagnation limit (maxNoImprovementIterations) grows up to 7x as the run advances, so late iterations
 * tolerate longer plateaus.
 *
 * @param data Instance data.
 * @param currentSolution Starting solution; it is modified in place and ends in an arbitrary state.
 * @param timeLimit Time limit in milliseconds; std::numeric_limits<int>::max() means "no limit", and the
 * cooling is then kept at its final (coldest) temperature.
 * @param restrictedBest Optional score of the restricted phase before opening all satellites.
 * @return The best solution found during this trajectory.
 */
Solution IteratedLocalSearchAlgo::runIteration(
    const Data& data, Solution& currentSolution, int timeLimit, CostViol* restrictedBest
) {
    Solution bestSolution = currentSolution;
    SPDLOG_LOGGER_DEBUG(Logger::algo(), "Initial solution: {}", currentSolution.costViol);

    // Reset context state at the start of each outer iteration
    context.satelliteHoldActive = restrictedBest != nullptr;
    if (restrictedBest) {
        *restrictedBest = currentSolution.costViol;
    } else {
        context.openAllSatellites();
    }
    this->context.iterationsWithoutImprovement = 0;
    this->context.iterationsSinceGraceTrigger = 0;
    this->context.ruinOperators = 0;  // the first local optimum does not come from a perturbation

    RestartStatistics restart;
    restart.startMs = restart.bestMs = static_cast<int>(data.elapsedTime());

    // Longest reset-to-best period (iterations without a new best before the search returns to the best solution)
    const int baseResetPeriod = std::max(40, this->maxNoImprovementIterations / 6);
    int sinceReset = 0;             // iterations without a new best since the last reset
    int sinceResetTotal = 1000000;  // iterations since the last reset-to-best (large: no reheating at start)
    bool havePrev = false;          // false until a first incumbent cost (prevCV) exists

    // Fraction of the run already spent, which drives the cooling. Without a time limit the call is an
    // intensification around a given solution (set-partitioning incumbents), made at the end of the run.
    const auto elapsedFraction = [&data, timeLimit] {
        if (timeLimit == std::numeric_limits<int>::max()) return 1.0;
        return std::clamp(static_cast<double>(data.elapsedTime()) / std::max(1, timeLimit), 0.0, 1.0);
    };

    Solution incumbent = currentSolution;    // accepted local optimum used for rollback
    CostViol prevCV = CostViol::infinite();  // cost of the incumbent after the previous local search

    // Stop on stagnation (limit grows with elapsed time), on the time limit or on the global deadline
    while (this->context.iterationsWithoutImprovement <
               static_cast<int>(this->maxNoImprovementIterations *
                                (1.0 + 6.0 * std::min(1.0, static_cast<double>(data.elapsedTime()) /
                                                               std::max(1, timeLimit)))) &&
           data.elapsedTime() < std::min(timeLimit, this->deadlineMs)) {
        // Perform local search on the second echelon routes
        this->statistics.timePhase(SearchPhase::SecondEchelonDescent, [&] {
            this->localSearchAlgo.improve(data.se, context, currentSolution.se, this->seDescentState);
        });

        // Reconstruct first echelon routes and improve them
        this->statistics.timePhase(SearchPhase::FirstEchelonRebuild, [&] {
            this->repairAlgo.reconstructFirstEchelon(currentSolution, data, context);
        });
        this->statistics.timePhase(SearchPhase::FirstEchelonDescent, [&] {
            this->localSearchAlgo.improve(data.fe, context, currentSolution.fe, this->feDescentState);
        });
        currentSolution.syncStats();
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "After local search: {}", currentSolution.costViol);

        // --- Check for Improvement ---
        bool newBest = false;
        if (currentSolution.costViol < bestSolution.costViol) {
            SPDLOG_LOGGER_DEBUG(Logger::algo(), "Found better solution: {}", currentSolution.costViol);
            bestSolution = currentSolution;
            context.iterationsWithoutImprovement = 0;  // Reset stagnation counter
            sinceReset = 0;
            newBest = true;
            restart.newBests++;
            restart.bestMs = static_cast<int>(data.elapsedTime());
            routePools.push(bestSolution);  // Store the best solution in the route pools
        } else {
            context.iterationsWithoutImprovement++;  // Increment stagnation counter
            sinceReset++;
        }
#ifdef VALIDATE_SOLUTIONS
        Validators::validateSolution(currentSolution, data);
#endif
        context.iterationsSinceGraceTrigger++;  // Increment grace trigger counter

        // A failed first descent needs all sources immediately. Otherwise give the subset
        // 50 consecutive non-improving steps before allowing the full assignment search.
        if (context.satelliteHoldActive && ((restart.iterations == 0 && !currentSolution.costViol.isFeasible()) ||
                                            context.iterationsWithoutImprovement >= 50)) {
            *restrictedBest = bestSolution.costViol;
            context.satelliteHoldActive = false;
            context.openAllSatellitesSorted();
            context.iterationsSinceGraceTrigger = 0;
            // Local optimality under a restricted source set no longer certifies these routes.
            seDescentState.intraClean = FlatU64Set{};
            seDescentState.certified.clear();
        }

        bool changed = true;  // whether the incumbent must be refreshed

        const double progress = elapsedFraction();

        // --- Acceptance: compare the new local optimum with the previous incumbent ---
        // A new best is always kept; otherwise the acceptance rule decides.
        if (!newBest && havePrev) {
            const CostViol& nv = currentSolution.costViol;
            const bool accept =
                this->acceptance.accepts(nv, prevCV, bestSolution.costViol.cost, progress, sinceResetTotal);

            if (!accept) {
                // Roll back to the previous accepted incumbent
                currentSolution = incumbent;
                changed = false;
            } else if (nv.violation == bestSolution.costViol.violation &&
                       nv.cost <= bestSolution.costViol.cost * 1.003) {
                // Near-best accepted optimum (within 0.3% of the best cost): keep its routes for the
                // set-partitioning pool
                routePools.push(currentSolution);
            }
        }

        restart.iterations++;
        restart.accepted += changed;
        this->statistics.recordRuin(context.ruinOperators, changed, newBest);

        // Periodic reset of the incumbent to the best solution; period shrinks late in the run (intensification)
        const int resetPeriod = std::max(25, static_cast<int>(baseResetPeriod * (1.0 - 0.5 * progress)));
        sinceResetTotal++;
        if (sinceReset >= resetPeriod) {
            // Too long without a new best: restart the trajectory from the best solution. Resetting the grace
            // counter also restarts the grace period of the satellite closure/reopening logic.
            currentSolution = bestSolution;
            sinceReset = 0;
            sinceResetTotal = 0;  // triggers the temporary reheating in the acceptance rule
            context.iterationsSinceGraceTrigger = 0;
            changed = true;
            restart.resets++;
        }

        // Remember the (possibly new) incumbent for the next rollback and acceptance comparison
        if (changed) {
            incumbent = currentSolution;
        }
        prevCV = currentSolution.costViol;
        havePrev = true;

        // Perturb the second echelon (ruin and recreate); the first echelon is rebuilt after the next local search
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Performing perturbation (inGracePeriod={}).", context.inGracePeriod());
        this->statistics.timePhase(SearchPhase::Perturbation, [&] {
            this->perturbationAlgo.perturb(currentSolution.se, context, data.se);
        });
    }

    // A deadline can interrupt the restricted phase before its normal release.
    if (context.satelliteHoldActive) {
        *restrictedBest = bestSolution.costViol;
        context.satelliteHoldActive = false;
        context.openAllSatellitesSorted();
    }

    restart.endMs = static_cast<int>(data.elapsedTime());
    restart.bestCost = bestSolution.costViol.cost;
    this->statistics.restarts.push_back(restart);
    return bestSolution;
}
