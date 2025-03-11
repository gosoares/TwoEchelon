#ifndef COST_VIOL_H
#define COST_VIOL_H
#pragma once

#include <limits>

/**
 * Represents a solution quality measure with both cost and violation components.
 * Lower values are better, with violations having priority over costs.
 */
struct CostViol {
    static constexpr double EPSILON = 1e-10;

    double cost;
    int violation;

    CostViol() = delete;
    CostViol(double cost, int violation)
        : cost(cost)
        , violation(violation) {}

    bool isFeasible() const { return violation == 0; }

    static CostViol zero() { return CostViol(0.0, 0); }
    static CostViol infinite() { return CostViol(std::numeric_limits<double>::max(), std::numeric_limits<int>::max()); }

    bool operator<(const CostViol& other) const {
        return this->violation < other.violation ||
               (this->violation == other.violation && this->cost < other.cost - EPSILON);
    }
    bool operator<=(const CostViol& other) const {
        return this->violation < other.violation ||
               (this->violation == other.violation && this->cost <= other.cost + EPSILON);
    }
    bool operator>(const CostViol& other) const { return other < *this; }
    bool operator>=(const CostViol& other) const { return other <= *this; }

    CostViol& operator+=(const CostViol& other) {
        this->cost += other.cost;
        this->violation += other.violation;
        return *this;
    }

    CostViol& operator-=(const CostViol& other) {
        this->cost -= other.cost;
        this->violation -= other.violation;
        return *this;
    }

    CostViol operator+(const CostViol& other) const {
        CostViol result = *this;
        result += other;
        return result;
    }

    CostViol operator-(const CostViol& other) const {
        CostViol result = *this;
        result -= other;
        return result;
    }

    bool operator==(const CostViol& other) const {
        return this->violation == other.violation && std::abs(this->cost - other.cost) <= EPSILON;
    }

    bool operator!=(const CostViol& other) const { return !(*this == other); }
};

#endif  // COST_VIOL_H
