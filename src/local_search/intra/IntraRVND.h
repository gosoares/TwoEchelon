#pragma once

#include <memory>
#include <vector>

#include "IntraNeighborhood.h"
#include "data/Route.h"
#include "util/RNG.h"

struct IntraRVND {
    RNG& rng;
    std::vector<std::unique_ptr<IntraNeighborhood>> neighborhoods;

    explicit IntraRVND(RNG& rng, std::vector<std::unique_ptr<IntraNeighborhood>>& neighborhoods)
        : rng(rng)
        , neighborhoods(std::move(neighborhoods)) {};

    template <typename V>
    bool improve(Route<V>& route, const EchelonData& data);
};

template <typename V>
inline bool IntraRVND::improve(Route<V>& route, const EchelonData& data) {
    bool foundAnyImprovement = false;
    bool improved = true;

    while (improved) {
        improved = false;
        this->rng.shuffle(this->neighborhoods.begin(), this->neighborhoods.end());

        for (const auto& neighborhood : this->neighborhoods) {
            if (neighborhood->explore(route, data)) {
                improved = true;
                foundAnyImprovement = true;
                break;
            }
        }
    }

    return foundAnyImprovement;
}
