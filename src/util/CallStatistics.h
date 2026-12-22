#pragma once

#include <chrono>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "data/Vertex.h"

/**
 * @brief Number of calls, successes and estimated time of one search operator.
 *
 * Every call is counted, but only one in SAMPLE_PERIOD is timed: an operator runs hundreds of thousands of times per
 * second, so two clock reads per call would be a visible part of its cost.
 */
struct CallStatistics {
    /// Prime, so that the timed calls do not lock onto the even/odd alternation of the two directions in which
    /// asymmetric neighborhoods are explored.
    static constexpr uint32_t SAMPLE_PERIOD = 61;

    uint64_t calls = 0;             ///< Calls made
    uint64_t successes = 0;         ///< Calls that returned true (an improving move was applied)
    uint64_t timedCalls = 0;        ///< Calls whose duration was measured
    std::chrono::nanoseconds timed{0};  ///< Total duration of the timed calls

    /**
     * @brief Runs one call of the operator and records it.
     * @param call Callable that runs the operator and returns whether it succeeded
     * @return The result of the call
     */
    template <typename Call>
    bool measure(Call&& call) {
        bool success;
        if (calls % SAMPLE_PERIOD == 0) {
            const auto start = std::chrono::steady_clock::now();
            success = std::forward<Call>(call)();
            timed += std::chrono::steady_clock::now() - start;
            timedCalls++;
        } else {
            success = std::forward<Call>(call)();
        }
        calls++;
        successes += success;
        return success;
    }

    /** @brief Estimated time of all calls, in milliseconds: mean of the timed calls times the number of calls. */
    double estimatedMs() const {
        if (timedCalls == 0) return 0.0;
        return std::chrono::duration<double, std::milli>(timed).count() * static_cast<double>(calls) /
               static_cast<double>(timedCalls);
    }
};

/** @brief Statistics of an operator that works on both echelons, kept apart by echelon. */
struct EchelonCallStatistics {
    CallStatistics fe;  ///< Calls on first echelon routes
    CallStatistics se;  ///< Calls on second echelon routes

    /** @brief Statistics of the echelon with vertex type `V`. */
    template <typename V>
    CallStatistics& of() {
        if constexpr (std::is_same_v<V, FeVertex>) {
            return fe;
        } else {
            return se;
        }
    }
};

/** @brief Lookups of a memo and how many of them found the entry. */
struct MemoStatistics {
    uint64_t lookups = 0;  ///< Lookups made
    uint64_t hits = 0;     ///< Lookups that found the entry

    /**
     * @brief Records one lookup.
     * @param hit Whether the entry was found
     * @return `hit`, so that the lookup can be recorded inside a condition
     */
    bool record(bool hit) {
        lookups++;
        hits += hit;
        return hit;
    }

    /** @brief Lookups and hits of two memos together. */
    MemoStatistics operator+(const MemoStatistics& other) const {
        return {lookups + other.lookups, hits + other.hits};
    }
};
