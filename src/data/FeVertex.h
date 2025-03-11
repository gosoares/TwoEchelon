#ifndef FE_VERTEX_H
#define FE_VERTEX_H
#pragma once

/**
 * @brief Vertex type for first echelon routes that support split delivery
 */
struct FeVertex {
    int id;
    int demand;
    operator int() const = delete;  // Prevent implicit conversion to int
};

#endif  // FE_VERTEX_H
