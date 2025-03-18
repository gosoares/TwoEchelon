# Product Context

This file provides a high-level overview of the project and expected product.

[2025-03-17 19:11:00] - Implementation Analysis Update

## Project Overview

A C++23 implementation of the Two-Echelon Capacitated Vehicle Routing Problem (2EVRP) focusing on:
* High performance execution
* Modern C++ practices
* Modular and maintainable design
* Comprehensive testing

## Core Components

### Algorithmic Framework
* Main Algorithm: Iterated Local Search
* Repair Mechanism: Cheapest Insertion
* Destroy Mechanism: Random Route Removal
* Local Search: Two-level neighborhood structure
* Solution Management: Route pool-based approach

### Data Structures
* Consistent vertex indexing across echelons:
  - depot: vertex 0
  - satellites: vertices 1 to nb_satellites
  - customers: vertices (nb_satellites+1) to (nb_satellites+nb_customers)
* Matrix-based distance representation
* Specialized route and solution classes
* Cost and violation tracking system

### Quality Assurance
* Comprehensive validation system
* Logging infrastructure
* Execution parameter management
* Test suite with mirrored structure

## Implementation Features

### Local Search Operations
* Inter-route:
  - Reinsertion
  - Swap
  - RVND implementation
* Intra-route:
  - Reinsertion
  - Swap
  - Two-Opt
  - New Route Reinsertion

### Support Infrastructure
* Random number generation
* Formatting utilities
* Validation tools
* Parameter management

## Instance Support

* Multiple instance sets available:
  - Set2a, Set2b, Set2c
  - Set3
  - Set4a, Set4b
  - Set5, Set6, Set7
* Various problem sizes and configurations

## Development Goals

### Performance
* Efficient algorithm implementation
* Optimized memory usage
* Potential for parallelization

### Quality
* Comprehensive test coverage
* Robust validation
* Clear documentation

### Usability
* Configurable parameters
* Clear output formatting
* Instance handling flexibility
