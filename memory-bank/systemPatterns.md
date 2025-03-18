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

### File Include Process
* Both header and source (.cpp) files must be added to the corresponding target in CMakeLists.txt
* Add files to appropriate section (DATA, ALGORITHMS, NEIGHBORHOODS, UTILS)
* Include paths in source files should be relative to the src directory
* Example: use 'data/Data.h' instead of '../data/Data.h'

## Build Patterns
* CMake-based configuration
* Preset-based build settings
* Output directory organization:
  - Build files: out/build/{presetName}
  - Program output: out/
* After adding new files, run `cmake --preset debug` to reconfigure the project
  - This step is required to update the build system with new files
  - Include errors will persist until both CMakeLists.txt is updated AND cmake is reconfigured

## Test Patterns
* Test file naming: *Test suffix
* Directory structure mirrors src/
* Instance-based testing requirements:
  - Vertex indices validation
  - Demand value verification
   
## Logging and Formatting Pattern
* Project uses `spdlog` with `<spdlog/fmt/ostr.h>` for formatting
* No direct fmt includes needed when using through spdlog
* Required for overloading stream operators and custom type formatting

## Template Interface Pattern for Echelon-Based Algorithms

[2025-03-18 00:41] - Interface design for echelon algorithms

### Template Parameter Constraints
- EchelonSolution/Route classes are templates with vertex type V
- V can only be `FeVertex` (first echelon) or `int` (second echelon)
- C++ doesn't allow virtual methods with template parameters
- Solution: define both versions explicitly in interface

### Implementation Pattern
```cpp
// Interface definition
struct IEchelonAlgo {
    virtual void process(EchelonSolution<FeVertex>& s) = 0;  // First echelon
    virtual void process(EchelonSolution<int>& s) = 0;       // Second echelon
};

// Implementation with template helper
struct ConcreteAlgo : IEchelonAlgo {
    template <typename V>
    void process(EchelonSolution<V>& s) {
        // Common implementation for both vertex types
    }

    void process(EchelonSolution<FeVertex>& s) override { process<FeVertex>(s); }
    void process(EchelonSolution<int>& s) override { process<int>(s); }
};
```

### Examples in Codebase
- `DestroyAlgo` interface and `RandomRouteRemoval` implementation
- `IRepairAlgo` interface


## Constraint Handling Pattern in 2EVRP

[2025-03-18 00:52] - Vehicle constraints strategy

### Constraints Priority
- Hard Constraints:
  - Maximum number of vehicles (enforced during construction/repair)
- Soft Constraints:
  - Vehicle capacity (tracked as violations)

### Solution Evaluation
- Uses CostViol structure to track:
  1. Capacity violations (primary objective)
  2. Solution cost (secondary objective)
- Algorithms aim to:
  1. First minimize violations
  2. Then minimize cost while maintaining feasibility
