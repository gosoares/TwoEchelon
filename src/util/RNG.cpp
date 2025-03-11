/**
 * @file RNG.cpp
 * @brief Implementation of the RNG (Random Number Generator) class
 */

#include "util/RNG.h"

#include <chrono>
#include <stdexcept>

unsigned int RNG::generateSeed() {
    return static_cast<unsigned int>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
}

RNG::RNG(unsigned int seed)
    : realDist(0.0, 1.0)
    , seed(seed) {
    this->generator.seed(static_cast<unsigned int>(this->seed));
}

unsigned int RNG::getSeed() const { return this->seed; }

int RNG::getRandomInt(int min, int max) {
    std::uniform_int_distribution<int> distribution(min, max);
    return distribution(this->generator);
}

int RNG::getRandomInt(int max) { return this->getRandomInt(0, max); }

double RNG::getRandomDouble() { return this->realDist(this->generator); }

std::function<int()> RNG::createIntGenerator(int min, int max) {
    auto dist = std::uniform_int_distribution<int>(min, max);
    return [this, dist]() mutable { return dist(this->generator); };
}

int RNG::getWeightedIndex(const std::vector<double>& weights) {
    if (weights.empty()) {
        throw std::invalid_argument("Weights vector cannot be empty");
    }

    // Check for negative weights
    for (const auto& w : weights) {
        if (w < 0) {
            throw std::invalid_argument("Weights must be non-negative");
        }
    }

    std::discrete_distribution<int> dist(weights.begin(), weights.end());
    return dist(this->generator);
}
