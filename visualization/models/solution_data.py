"""Solution data models for the 2EVRP problem."""

import json
from dataclasses import dataclass
from typing import Self


@dataclass
class Route:
    """A route in either echelon."""

    source: int
    vertices: list[int]

    def to_dict(self) -> dict:
        """Convert the route to a dictionary."""
        return {
            "source": self.source,
            "vertices": self.vertices,
        }


@dataclass
class Solution:
    """A complete solution containing both echelon routes."""

    cost: float
    se_routes: list[Route]
    fe_routes: list[Route]

    def to_dict(self) -> dict:
        """Convert the solution to a dictionary."""
        return {
            "cost": self.cost,
            "se_routes": [r.to_dict() for r in self.se_routes],
            "fe_routes": [r.to_dict() for r in self.fe_routes],
        }


@dataclass
class IlsImprovedSolution:
    """A solution improvement found during ILS."""

    iteration: int
    time: int  # in milliseconds
    solution: Solution

    def to_dict(self) -> dict:
        """Convert the ILS solution to a dictionary."""
        return {
            "iteration": self.iteration,
            "time": self.time,
            "solution": self.solution.to_dict(),
        }


@dataclass
class ExecutionParams:
    """Parameters used for the execution."""

    seed: int
    max_iterations: int
    max_no_improvement_iterations: int

    def to_dict(self) -> dict:
        """Convert the parameters to a dictionary."""
        return {
            "seed": self.seed,
            "max_iterations": self.max_iterations,
            "max_no_improvement_iterations": self.max_no_improvement_iterations,
        }


@dataclass
class SolutionData:
    """Complete solution data including execution information."""

    set: str
    name: str
    execution_time: int  # in milliseconds
    solution: Solution
    params: ExecutionParams
    route_pool_size: tuple[int, int]
    ils_solutions: list[IlsImprovedSolution]

    def to_dict(self) -> dict:
        """Convert the solution data to a dictionary."""
        return {
            "set": self.set,
            "name": self.name,
            "execution_time": self.execution_time,
            "solution": self.solution.to_dict(),
            "params": self.params.to_dict(),
            "route_pool_size": self.route_pool_size,
            "ils_solutions": [s.to_dict() for s in self.ils_solutions],
        }

    @staticmethod
    def from_file(file_path: str) -> Self:
        with open(file_path, "r") as file:
            data = json.load(file)
        return SolutionData.from_dict(data)

    @staticmethod
    def from_dict(data: dict) -> Self:
        """Create a SolutionData instance from a dictionary.

        Args:
            data: Dictionary containing solution data

        Returns:
            A new SolutionData instance
        """
        # Parse routes from solution
        fe_routes = [
            Route(**route_data) for route_data in data["solution"]["fe_routes"]
        ]
        se_routes = [
            Route(**route_data) for route_data in data["solution"]["se_routes"]
        ]

        # Create Solution object
        solution = Solution(
            cost=data["solution"]["cost"],
            fe_routes=fe_routes,
            se_routes=se_routes,
        )

        # Parse execution params
        params = ExecutionParams(
            seed=data["params"]["seed"],
            max_iterations=data["params"]["maxIterations"],
            max_no_improvement_iterations=data["params"]["maxNoImprovementIterations"],
        )

        # Parse ILS solutions
        ils_solutions = []
        for ils_data in data["ils_solutions"]:
            # Parse routes for each ILS solution
            ils_fe_routes = [
                Route(**route_data) for route_data in ils_data["solution"]["fe_routes"]
            ]
            ils_se_routes = [
                Route(**route_data) for route_data in ils_data["solution"]["se_routes"]
            ]

            ils_solution = Solution(
                cost=ils_data["solution"]["cost"],
                fe_routes=ils_fe_routes,
                se_routes=ils_se_routes,
            )

            ils_solutions.append(
                IlsImprovedSolution(
                    iteration=ils_data["iteration"],
                    time=ils_data["time"],
                    solution=ils_solution,
                )
            )

        return SolutionData(
            set=data["set"],
            name=data["name"],
            execution_time=data["execution_time"],
            solution=solution,
            params=params,
            route_pool_size=(data["nb_route_pool"]["fe"], data["nb_route_pool"]["se"]),
            ils_solutions=ils_solutions,
        )
