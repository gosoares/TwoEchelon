"""Solution data models for the 2EVRP problem."""

from dataclasses import dataclass
from typing import Self
from models.instance import Instance


@dataclass
class Route:
    """A route in either echelon."""

    source: int
    vertices: list[int]

    # Demands delivered for each satellite (first echelon only)
    demands: list[int] | None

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

    def get_load(self, instance: Instance) -> float:
        """Calculate total load of the route."""
        return sum(instance[v].demand for v in self.vertices)

    def get_cost(self, instance: Instance) -> float:
        """Calculate total cost of the route."""
        cost = 0
        prev = self.source
        for v in self.vertices:
            cost += instance.distances[prev, v]
            prev = v
        cost += instance.distances[prev, self.source]  # Return to source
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
class MoveStatistics:
    """Statistics for a move."""

    nb_apply_intra: dict[str, int] | None  # Number of times each intra move was applied
    nb_apply_inter: dict[str, int] | None  # Number of times each inter move was applied

    @staticmethod
    def from_dict(data: dict | None) -> Self | None:
        """Create a MoveStatistics instance from a dictionary."""

        if data is None:
            return None

        return MoveStatistics(
            nb_apply_intra=data.get("intra", None),
            nb_apply_inter=data.get("inter", None),
        )

    def to_dict(self) -> dict | None:
        """Convert the MoveStatistics to a dictionary."""
        return {
            "intra": self.nb_apply_intra,
            "inter": self.nb_apply_inter,
        }


@dataclass
class SolutionHistoryItem:
    """A solution improvement found during ILS."""

    algo: str  # which algorithm produced the solution
    time: int  # in milliseconds
    solution: Solution
    fe_move_stats: MoveStatistics
    se_move_stats: MoveStatistics

    def from_sp(self) -> bool:
        """Check if the solution is from the SP algorithm."""
        return self.algo == "SP"

    @staticmethod
    def from_dict(data: dict) -> Self:
        """Create an SolutionHistoryItem instance from a dictionary."""
        move_stats = data.get("move_statistics", {})
        return SolutionHistoryItem(
            algo=data["algo"],
            time=data["time"],
            solution=Solution.from_dict(data["solution"]),
            fe_move_stats=MoveStatistics.from_dict(move_stats.get("fe", None)),
            se_move_stats=MoveStatistics.from_dict(move_stats.get("se", None)),
        )

    def to_dict(self) -> dict:
        """Convert the solution history item to a dictionary."""

        data = {
            "algo": self.algo,
            "time": self.time,
            "solution": self.solution.to_dict(),
        }

        if self.fe_move_stats or self.se_move_stats:
            data["move_statistics"] = {
                "fe": self.fe_move_stats.to_dict() if self.fe_move_stats else None,
                "se": self.se_move_stats.to_dict() if self.se_move_stats else None,
            }
        return data


@dataclass
class ExecutionParams:
    """Parameters used for the execution."""

    seed: int
    max_iterations: int
    max_no_improvement_iterations: int
    time_limit: int  # in milliseconds

    @staticmethod
    def from_dict(data: dict | None) -> Self | None:
        """Create an ExecutionParams instance from a dictionary."""
        if data is None:
            return None
        return ExecutionParams(
            seed=data["seed"],
            max_iterations=data["max_iterations"],
            max_no_improvement_iterations=data["max_no_improvement_iterations"],
            time_limit=data["time_limit"],
        )

    def to_dict(self) -> dict:
        """Convert the parameters to a dictionary."""
        return {
            "seed": self.seed,
            "max_iterations": self.max_iterations,
            "max_no_improvement_iterations": self.max_no_improvement_iterations,
            "time_limit": self.time_limit,
        }


@dataclass
class SPResult:
    """Result of the SP algorithm."""

    status: str
    execution_time: int  # in milliseconds
    nb_fe_routes: int
    nb_se_routes: int

    @staticmethod
    def from_dict(data: dict | None) -> Self | None:
        """Create an SPResult instance from a dictionary."""
        if data is None:
            return None
        return SPResult(
            status=data["status"],
            execution_time=data["execution_time"],
            nb_fe_routes=data["nb_fe_routes"],
            nb_se_routes=data["nb_se_routes"],
        )

    def to_dict(self) -> dict:
        """Convert the SPResult to a dictionary."""
        return {
            "status": self.status,
            "execution_time": self.execution_time,
            "nb_fe_routes": self.nb_fe_routes,
            "nb_se_routes": self.nb_se_routes,
        }


@dataclass
class SolutionData:
    """Complete solution data including execution information."""

    set: str
    name: str
    execution_time: int  # in milliseconds
    params: ExecutionParams | None
    sp_result: SPResult | None
    intra_move_names: list[str] | None
    inter_move_names: list[str] | None
    solutions: list[SolutionHistoryItem]

    def __post_init__(self):
        for s in self.solutions:
            s.solution.fe_routes.sort(key=self._get_route_sort_key)
            s.solution.se_routes.sort(key=self._get_route_sort_key)

    def get_only_improved(self) -> dict[int, SolutionHistoryItem]:
        """Get only improved solutions."""
        best_cost = float("inf")
        only_improved = {}
        for i, s in enumerate(self.solutions):
            if s.solution.cost < best_cost - 1e-6:
                only_improved[i] = s
                best_cost = s.solution.cost
        return only_improved

    def get_min_cost_solution(self) -> Solution:
        """Get the solution with the minimum cost."""
        return min(self.solutions, key=lambda s: s.solution.cost).solution

    def get_best_sol_index(self) -> int:
        """Get the index of the best solution."""
        index = 0
        for i, s in enumerate(self.solutions):
            if s.solution.cost < self.solutions[index].solution.cost - 1e-6:
                index = i
        return index

    @staticmethod
    def get_best_index(only_improved: dict[int, SolutionHistoryItem]) -> int:
        """Get the index of the best solution from a dictionary."""
        index = 0
        for i, s in only_improved.items():
            if s.solution.cost < only_improved[index].solution.cost - 1e-6:
                index = i
        return index

    @staticmethod
    def _get_route_sort_key(route: Route) -> tuple:
        """Get a sort key for consistent route ordering."""
        vertices = route.vertices
        if len(route.vertices) > 2:
            # In instances with customer at a satellite location, it is equivalent to have it in the first or last position
            # So we remove the first and last vertices for sorting  to ensure consistent coloring
            vertices = vertices[1:-1]

        if vertices[0] < vertices[-1]:
            return route.source, tuple(vertices)
        else:
            return route.source, tuple(reversed(vertices))

    def to_dict(self) -> dict:
        """Convert the solution data to a dictionary."""
        return {
            k: v
            for k, v in {
                "set": self.set,
                "name": self.name,
                "execution_time": self.execution_time,
                "params": self.params.to_dict() if self.params else None,
                "sp_result": self.sp_result.to_dict() if self.sp_result else None,
                "move_names": (
                    {
                        "intra": self.intra_move_names,
                        "inter": self.inter_move_names,
                    }
                    if self.intra_move_names or self.inter_move_names
                    else None
                ),
                "solutions": [s.to_dict() for s in self.solutions],
            }.items()
            if v is not None
        }

    @staticmethod
    def from_dict(data: dict) -> Self:
        """Create a SolutionData instance from a dictionary."""

        move_names = data.get("move_names", {})
        return SolutionData(
            set=data["set"],
            name=data["name"],
            execution_time=data["execution_time"],
            params=ExecutionParams.from_dict(data.get("params")),
            sp_result=SPResult.from_dict(data.get("sp_result")),
            intra_move_names=move_names.get("intra"),
            inter_move_names=move_names.get("inter"),
            solutions=[SolutionHistoryItem.from_dict(s) for s in data["solutions"]],
        )
