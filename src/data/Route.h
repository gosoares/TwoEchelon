#pragma once

#include <algorithm>
#include <concepts>
#include <format>
#include <print>
#include <ranges>
#include <vector>

#include "data/CostViol.h"
#include "data/EchelonData.h"
#include "data/Vertex.h"

/**
 * @brief Generic route representation that works with both echelons
 * @tparam V Vertex type, must satisfy IsVertex concept (int or FeVertex)
 *
 * Provides uniform access to vertex properties through VertexTraits and
 * implements a vector-like interface for route manipulation
 */
template <typename V>
    requires IsVertex<V>
struct Route : private std::vector<V> {
    using Base = std::vector<V>;
    int source;  ///< Starting vertex of the route (depot or satellite)

    // Computed values
    int load = 0;
    CostViol costViol = CostViol::zero();

    Route(int source, std::vector<V> vertices = {})
        : Base(std::move(vertices))
        , source(source) {}

    /** @brief Get vertex id at given position */
    int id(size_t index) const { return VertexTraits<V>::id((*this)[index]); }

    /** @brief Get delivered demand at given position */
    int demand(size_t index, const EchelonData& data) const { return VertexTraits<V>::demand((*this)[index], data); }

    /** @brief Get the id of the vertex after `index` */
    int getPrevId(size_t index) const { return index == 0 ? source : id(index - 1); }

    /** @brief Get the id of the vertex before `index` */
    int getNextId(size_t index) const { return index == this->size() - 1 ? source : id(index + 1); }

    bool isFeasible() const { return costViol.isFeasible(); }

    /** @brief Counts how many routes in `routes` depart from `source` */
    static int nbFromSource(const std::vector<Route<V>>& routes, int source) {
        return std::ranges::count_if(routes, [source](const Route<V>& r) { return r.source == source; });
    }

    void syncStats(const EchelonData& data) {
        double cost = 0.0;
        this->load = 0;
        int prev = this->source;

        for (const auto& vertex : *this) {
            cost += data.distances[prev][VertexTraits<V>::id(vertex)];
            this->load += data.getDeliveredDemand(vertex);
            prev = VertexTraits<V>::id(vertex);
        }
        cost += data.distances[prev][this->source];

        this->costViol.cost = cost;
        this->costViol.violation = std::max(0, this->load - data.vehicleCapacity);
    }

    // Make selected vector operations public
    using Base::back;
    using Base::begin;
    using Base::clear;
    using Base::empty;
    using Base::end;
    using Base::erase;
    using Base::insert;
    using Base::pop_back;
    using Base::push_back;
    using Base::size;
    using Base::operator[];
};

/** @brief First echelon route type with split delivery support */
using FeRoute = Route<FeVertex>;

/** @brief Second echelon route type */
using SeRoute = Route<int>;

template <typename V>
struct std::hash<Route<V>> {
    size_t operator()(const Route<V>& route) const noexcept {
        auto int_hash = std::hash<int>{};
        size_t seed = int_hash(route.source);

        // Hash combine function similar to boost's implementation
        auto hash_combine = [](size_t& seed, size_t hash) { seed ^= hash + 0x9e3779b9 + (seed << 6) + (seed >> 2); };

        // Combine with each vertex ID in sequence
        for (size_t i = 0; i < route.size(); ++i) {
            hash_combine(seed, int_hash(route.id(i)));
        }

        return seed;
    }
};
