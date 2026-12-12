#pragma once
#include <algorithm>
#include <utility>
#include <vector>
#include "algos/destroy/DestroyAlgo.h"
#include "data/Data.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "util/Logger.h"
#include "util/RNG.h"
/**
 * @brief Satellite configuration move with limited-tenure closures and seeded reopening.
 *
 * - Every closure is a trial with a random tenure (in ILS iterations). A closure that
 *   is unused when a new best solution is found has its tenure renewed.
 * - When the tenure expires, that satellite alone is reopened and the customers most
 *   attracted to it are removed, so that routes can actually form there.
 * - With all satellites open, the same seeding is occasionally applied to one satellite
 *   (preferably an unused one) to rebuild its area.
 */
class OpenSatellites : public DestroyAlgo {
    static constexpr int MIN_TENURE = 15;
    static constexpr int MAX_TENURE = 60;
    static constexpr int MIN_SEED = 5;
    static constexpr int MAX_SEED = 30;
    RNG& rng;
    const double probability;
    std::vector<int> tenure;  ///< remaining closed iterations per satellite (0: not closed)
   public:
    /**
     * @brief Construct the satellite configuration operator.
     * @param rng Reference to the random number generator.
     * @param probability Probability of repopulating one satellite area when all are open.
     */
    OpenSatellites(RNG& rng, double probability)
        : rng(rng)
        , probability(probability) {}
    /**
     * @brief Reopens satellites whose closure expired, or repopulates one satellite area.
     * @return Customers removed from the second echelon solution.
     */
    std::vector<int>
    destroy(const EchelonData& data, SearchContext& context, EchelonSolution<int>& solution) override {
        std::vector<int> removed;
        const int end = data.sources.back() + 1;
        tenure.resize(end, 0);
        std::vector<char> used(end, 0);
        for (const auto& route : solution) used[route.source] = 1;
        std::vector<int> reopened;
        bool anyClosed = false;
        for (int s : data.sources) {
            if (context.isSourceAvailable<int>(s)) {
                tenure[s] = 0;
                continue;
            }
            anyClosed = true;
            if (tenure[s] == 0 || (context.iterationsWithoutImprovement == 0 && !used[s])) {
                tenure[s] = rng.getRandomInt(MIN_TENURE, MAX_TENURE);
            } else if (--tenure[s] == 0) {
                reopened.push_back(s);
            }
        }
        for (int s : reopened) {
            context.openSatellite(s);
            seedSatellite(data, s, solution, removed);
        }
        if (!anyClosed && data.nbSources > 1 && !context.inGracePeriod() && rng.draw(probability)) {
            std::vector<int> satellites;
            std::vector<double> weights;
            for (int s : data.sources) {
                satellites.push_back(s);
                weights.push_back(used[s] ? 1.0 : 3.0);
            }
            seedSatellite(data, satellites[rng.getWeightedIndex(weights)], solution, removed);
            context.iterationsSinceGraceTrigger = 0;
        }
        return removed;
    }
    /** @brief First echelon destroy is a no-op for this operator. */
    std::vector<FeVertex> destroy(const EchelonData&, SearchContext&, EchelonSolution<FeVertex>&) override {
        return {};
    }
   private:
    /**
     * @brief Removes the customers with the smallest (randomized) extra radial distance
     *        to `satellite` compared with the satellite currently serving them.
     */
    void seedSatellite(
        const EchelonData& data, int satellite, EchelonSolution<int>& solution, std::vector<int>& removed
    ) {
        std::vector<std::pair<double, int>> candidates;
        for (const auto& route : solution) {
            if (route.source == satellite) continue;
            for (int c : route) {
                const double noise = 0.8 + 0.4 * rng.getRandomDouble();
                candidates.emplace_back(noise * data.distance(satellite, c) - data.distance(route.source, c), c);
            }
        }
        if (candidates.empty()) return;
        const int share = std::clamp(data.nbDestinations / data.nbSources, MIN_SEED, MAX_SEED);
        const int count =
            std::min(static_cast<int>(candidates.size()), rng.getRandomInt((share + 1) / 2, share));
        std::partial_sort(candidates.begin(), candidates.begin() + count, candidates.end());
        std::vector<char> selected(data.destinations.back() + 1, 0);
        for (int i = 0; i < count; ++i) {
            selected[candidates[i].second] = 1;
            removed.push_back(candidates[i].second);
        }
        for (auto& route : solution) {
            for (int i = static_cast<int>(route.size()) - 1; i >= 0; --i) {
                if (selected[route[i]]) route.erase(route.begin() + i);
            }
        }
        solution.cleanEmptyRoutes();
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "OpenSatellites: seeding satellite {} with {} customers.", satellite, count);
    }
};
