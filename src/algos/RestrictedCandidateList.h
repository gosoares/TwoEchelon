#ifndef RESTRICTED_CANDIDATE_LIST_H
#define RESTRICTED_CANDIDATE_LIST_H
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include "util/RNG.h"

/**
 * @brief Implements the Restricted Candidate List (RCL) mechanism used in GRASP meta-heuristics
 *
 * This class implements the construction phase component of the GRASP (Greedy Randomized Adaptive Search
 * Procedure) meta-heuristic. It maintains a list of candidates sorted by cost, and allows random selection
 * from the best alpha% of candidates, balancing greediness with randomization.
 *
 * Usage:
 * 1. Create with RNG and alpha value (0.0-1.0, smaller means more greedy)
 * 2. Add candidates with their costs using addCandidate()
 * 3. Call select() to choose randomly from the best candidates
 *
 * @tparam Cost The type used for candidate costs (must support comparison)
 * @tparam Value The type of the actual candidate values to store
 */
template <typename Cost, typename Value>
class RestrictedCandidateList {
   private:
    struct Candidate {
        Cost cost;
        Value value;

        Candidate(Cost c, Value v)
            : cost(c)
            , value(v) {}
    };

    RNG& rng;
    double alpha;                                        // Fraction of best candidates to consider during selection
    std::vector<std::unique_ptr<Candidate>> candidates;  // All candidates with their costs

   public:
    // alpha represents the fraction of best candidates to consider during selection
    RestrictedCandidateList(RNG& rng, double alpha = 0.2)
        : rng(rng)
        , alpha(alpha) {}

    void push(Cost cost, Value value) { this->candidates.push_back(std::make_unique<Candidate>(cost, value)); }

    // Select randomly from the alpha% best valid candidates
    Value select();

    void reserve(size_t capacity) { candidates.reserve(capacity); }
    size_t size() const { return candidates.size(); }
    bool empty() const { return candidates.empty(); }
    void clear() { candidates.clear(); }
};

template <typename Cost, typename Value>
Value RestrictedCandidateList<Cost, Value>::select() {
    if (this->candidates.empty()) {
        throw std::runtime_error("Cannot select from empty RCL");
    }

    // Calculate RCL size based on alpha (as a fraction of total valid candidates)
    int rclSize = std::max(1, static_cast<int>(this->alpha * static_cast<double>(this->candidates.size())));

    // Select random position in the RCL
    int selectedIdx = this->rng.getRandomInt(0, rclSize - 1);

    // Partition around the selected position to ensure the best elements are before it
    std::nth_element(
        this->candidates.begin(),
        this->candidates.begin() + selectedIdx,
        this->candidates.end(),
        [](const auto& a, const auto& b) { return a->cost < b->cost; }
    );

    // Return the value at the selected position
    return this->candidates[selectedIdx]->value;
}

#endif  // RESTRICTED_CANDIDATE_LIST_H
