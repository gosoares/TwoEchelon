#ifndef ROUTE_H
#define ROUTE_H
#pragma once

#include <concepts>
#include <type_traits>
#include <vector>

#include "data/CostViol.h"
#include "data/EchelonData.h"
#include "data/FeVertex.h"

/**
 * @brief Concept that defines valid vertex types for routes
 * Valid types are: int (for second echelon) and FeVertex (for first echelon)
 */
template <typename T>
concept IsVertex = std::is_same_v<T, int> || std::is_same_v<T, FeVertex>;

/**
 * @brief Traits for accessing vertex properties in a uniform way
 * Specializations provide id and demand access for each vertex type
 */
template <typename T>
    requires IsVertex<T>
struct VertexTraits;

/**
 * @brief The int vertex type represents the vertex id directly
 * It is used for second echelon routes
 * The demand is obtained from the EchelonData object
 */
template <>
struct VertexTraits<int> {
    static int id(int v) { return v; }
    static int demand(int v, const EchelonData& data) { return data.demands[v]; }
};

/**
 * @brief The FeVertex type has its own id and demand properties
 * It is used for first echelon routes with split delivery
 */
template <>
struct VertexTraits<FeVertex> {
    static int id(const FeVertex& v) { return v.id; }
    static int demand(const FeVertex& v, const EchelonData&) { return v.demand; }
};

/**
 * @brief Generic route representation that works with both echelons
 * @tparam V Vertex type, must satisfy IsVertex concept (int or FeVertex)
 *
 * Provides uniform access to vertex properties through VertexTraits and
 * implements a vector-like interface for route manipulation
 */
template <typename V>
    requires IsVertex<V>
struct Route {
    int source;               ///< Starting vertex of the route (depot or satellite)
    std::vector<V> vertices;  ///< Sequence of vertices in the route

    // Computed values
    int load = 0;
    CostViol costViol = CostViol();

    /** @brief Get vertex id at given position */
    int id(size_t index) const { return VertexTraits<V>::id(vertices[index]); }

    /** @brief Get delivered demand at given position */
    int demand(size_t index, const EchelonData data) const { return VertexTraits<V>::demand(vertices[index], data); }

    // Vector-like interface
    size_t size() const { return this->vertices.size(); }
    void push_back(V vertex) { this->vertices.push_back(vertex); }
    void pop_back() { this->vertices.pop_back(); }
    typename std::vector<V>::iterator insert(typename std::vector<V>::iterator pos, V vertex) {
        return this->vertices.insert(pos, vertex);
    }
    V operator[](size_t index) const { return vertices[index]; }
    V& operator[](size_t index) { return vertices[index]; }
    typename std::vector<V>::const_iterator begin() const { return vertices.begin(); }
    typename std::vector<V>::const_iterator end() const { return vertices.end(); }
    typename std::vector<V>::iterator begin() { return vertices.begin(); }
    typename std::vector<V>::iterator end() { return vertices.end(); }
};

/** @brief First echelon route type with split delivery support */
using FeRoute = Route<FeVertex>;

/** @brief Second echelon route type */
using SeRoute = Route<int>;

#endif  // ROUTE_H
