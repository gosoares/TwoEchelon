# Decision Log

This file records architectural and implementation decisions.

[2025-03-17 19:09:56] - Implementation Analysis

## Algorithmic Decisions

* Primary Algorithm: Iterated Local Search
  - Rationale: Balance between solution quality and computational efficiency
  - Implementation: IteratedLocalSearchAlgo class

* Repair Strategy: Cheapest Insertion
  - Rationale: Common and effective repair mechanism
  - Implementation: CheapestInsertionRepair class

* Local Search Organization:
  - Decision: Two-level neighborhood structure (inter/intra route operations)
  - Rationale: Clear separation of concerns and modular design
  - Implementation: Separate inter/ and intra/ directories with specialized operations

## Architecture Decisions

* Language: C++23
  - Rationale: Performance requirements and modern language features

* Project Structure:
  - Modular organization with clear separation:
    * algos/ - Core algorithmic implementations
    * data/ - Problem representation
    * local_search/ - Neighborhood operations
    * util/ - Support functionality
  - Rationale: Maintainability and clear responsibility boundaries

* Interface-Based Design:
  - Example: IRepairAlgo base class
  - Rationale: Flexibility to implement and test different repair strategies

* Data Structure Design:
  - Separate classes for Vertex, Route, Solution
  - RoutePool for solution management
  - Rationale: Clean separation of concerns and data encapsulation

## Implementation Standards

* Modern C++ Usage:
  - Class member access via this->
  - Implementation in .cpp files
  - Header guards and clear class interfaces

* Build System:
  - CMake with presets
  - Organized output structure
  - Rationale: Reproducible builds and clear organization

## Quality Assurance

* Test Organization:
  - Mirror of source structure
  - Consistent naming (*Test suffix)
  - Rationale: Easy navigation and maintenance

* Validation Strategy:
  - Dedicated Validators class
  - Comprehensive logging system
  - Rationale: Ensure solution correctness and debug capability

## Future Decisions Needed

* Performance optimization priorities
* Parallelization strategy
* Memory management optimization
* Instance set handling improvements
