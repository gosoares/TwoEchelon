# System Patterns

This file documents recurring patterns and standards used in the project.

[2025-03-17 19:09:37] - Source Code Analysis

## Code Organization Patterns

### Directory Structure
```
src/
├── algos/           # Algorithm implementations
│   └── destroy/     # Destruction phase algorithms
├── data/           # Data structures and models
├── local_search/   # Local search implementations
│   ├── inter/      # Inter-route operations
│   └── intra/      # Intra-route operations
└── util/           # Utility functions and helpers
```

### Implementation Patterns

#### Algorithm Design
* Interface-based design (IRepairAlgo)
* Strategy pattern for different algorithms
* Separation of concerns between:
  - Data structures (data/)
  - Algorithm logic (algos/)
  - Local search operations (local_search/)
  - Utility functions (util/)

#### Local Search Structure
* Hierarchical neighborhood organization
* Separation between inter and intra-route operations
* Common base classes for neighborhoods
* RVND (Random Variable Neighborhood Descent) implementation

#### Data Management
* Encapsulated vertex representation
* Route and solution abstractions
* Pool-based route management
* Cost and violation tracking

## Architectural Patterns

### Core Components
* Main algorithm: Iterated Local Search
* Destruction/Repair mechanism
* Two-level neighborhood search (inter/intra)
* Route pool management
* Random number generation control

### Quality Assurance
* Validator implementations
* Logging infrastructure
* Execution parameter management
* Formatting utilities

## Build Patterns

* CMake-based configuration
* Preset-based build settings
* Output directory organization:
  - Build files: out/build/{presetName}
  - Program output: out/

## Test Patterns

* Test file naming: *Test suffix
* Directory structure mirrors src/
* Instance-based testing requirements:
  - Vertex indices validation
  - Demand value verification
