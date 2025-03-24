"""Solution data models for the 2EVRP problem."""

import json
from dataclasses import dataclass
from typing import TYPE_CHECKING, Self

if TYPE_CHECKING:
    from models.instance import Instance


@dataclass
class Route:
    """A route in either echelon."""

    source: int
    vertices: list[int]
    demands: (
        list[int] | None
    )  # Demands delivered for each satellite (first echelon only)

    @staticmethod
    def from_dict(data: dict) -> Self:
        """Create a Route instance from a dictionary."""
        return Route(
            source=data["source"],
            vertices=data["vertices"],
            demands=data.get("demands", None),
        )

    def to_dict(self) -> dict:
        """Convert the route to a dictionary."""
        return {
            "source": self.source,
            "vertices": self.vertices,
            "demands": self.demands,
        }

    def get_load(self, instance: "Instance") -> float:
        """Calculate total load of the route."""
        return sum(instance[v].demand for v in self.vertices)

    def get_cost(self, instance: "Instance") -> float:
        """Calculate total cost of the route."""
        cost = 0
        prev = self.source
        for v in self.vertices:
            cost += instance.get_distance(prev, v)
            prev = v
        cost += instance.get_distance(prev, self.source)  # Return to source
        return cost

    def get_sequence_str(self) -> str:
        """Get route sequence as a string, including source at start/end."""
        return f"{self.source} → {' → '.join(map(str, self.vertices))} → {self.source}"


@dataclass
class Solution:
    """A complete solution containing both echelon routes."""

    cost: float
    se_routes: list[Route]
    fe_routes: list[Route]

    @staticmethod
    def from_dict(data: dict) -> Self:
        """Create a Solution instance from a dictionary."""
        se_routes = [Route.from_dict(route_data) for route_data in data["se_routes"]]
        fe_routes = [Route.from_dict(route_data) for route_data in data["fe_routes"]]

        return Solution(
            cost=data["cost"],
            se_routes=se_routes,
            fe_routes=fe_routes,
        )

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

    @staticmethod
    def from_dict(data: dict) -> Self:
        """Create an IlsImprovedSolution instance from a dictionary."""
        return IlsImprovedSolution(
            iteration=data["iteration"],
            time=data["time"],
            solution=Solution.from_dict(data["solution"]),
        )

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

    @staticmethod
    def from_dict(data: dict) -> Self:
        """Create an ExecutionParams instance from a dictionary."""
        return ExecutionParams(
            seed=data["seed"],
            max_iterations=data["max_iterations"],
            max_no_improvement_iterations=data["max_no_improvement_iterations"],
        )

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
            "nb_route_pool": {
                "fe": self.route_pool_size[0],
                "se": self.route_pool_size[1],
            },
            "ils_solutions": [s.to_dict() for s in self.ils_solutions],
        }

    @staticmethod
    def from_file(file_path: str) -> Self:
        with open(file_path, "r") as file:
            data = json.load(file)
        return SolutionData.from_dict(data)

    @staticmethod
    def from_dict(data: dict) -> Self:
        """Create a SolutionData instance from a dictionary."""

        return SolutionData(
            set=data["set"],
            name=data["name"],
            execution_time=data["execution_time"],
            solution=Solution.from_dict(data["solution"]),
            params=ExecutionParams.from_dict(data["params"]),
            route_pool_size=(data["nb_route_pool"]["fe"], data["nb_route_pool"]["se"]),
            ils_solutions=[
                IlsImprovedSolution.from_dict(ils_data)
                for ils_data in data["ils_solutions"]
            ],
        )
