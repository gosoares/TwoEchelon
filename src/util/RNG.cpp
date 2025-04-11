#include "util/RNG.h"

#include <chrono>
#include <stdexcept>

#include "util/Logger.h"

RNG::RNG(unsigned int seed)
    : generator(seed)
    , realDist(0.0, 1.0)
    , seed(seed) {}

unsigned int RNG::getSeed() const { return this->seed; }

int RNG::getRandomInt(int min, int max) {
    assert(min <= max);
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
        SPDLOG_ERROR("Empty weights vector in getWeightedIndex");
        throw std::invalid_argument("Weights vector cannot be empty");
    }

    // Check for negative weights
    for (size_t i = 0; i < weights.size(); ++i) {
        if (weights[i] < 0) {
            SPDLOG_ERROR("Negative weight {} at index {} in getWeightedIndex", weights[i], i);
            throw std::invalid_argument("Weights must be non-negative");
        }
    }

    std::discrete_distribution<int> dist(weights.begin(), weights.end());
    return dist(this->generator);
}

bool RNG::draw(double probability) {
    // Caller is responsible for ensuring probability is in [0.0, 1.0]
    return this->getRandomDouble() < probability;
}
