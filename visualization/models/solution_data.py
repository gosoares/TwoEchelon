import json
from dataclasses import dataclass
from pathlib import Path
from typing import Self


@dataclass
class Route:
    source: int
    vertices: list[int]


@dataclass
class Solution:
    cost: float
    se_routes: list[Route]
    fe_routes: list[Route]


@dataclass
class IlsImprovedSolution:
    iteration: int
    time: int  # in milliseconds
    solution: Solution


@dataclass
class ExecutionParams:
    seed: int
    max_iterations: int
    max_no_improvement_iterations: int


@dataclass
class SolutionData:
    set: str
    name: str
    execution_time: int  # in milliseconds
    solution: Solution
    params: ExecutionParams
    route_pool_size: tuple[int, int]
    ils_solutions: list[IlsImprovedSolution]

    @staticmethod
    def from_file(file_path: str) -> Self:
        path = Path(file_path)

        if not path.exists():
            raise FileNotFoundError(f"Solution file not found: {file_path}")

        with open(path) as f:
            data = json.load(f)

        # Parse routes from solution
        fe_routes = [Route(**route) for route in data["solution"]["fe_routes"]]
        se_routes = [Route(**route) for route in data["solution"]["se_routes"]]

        # Create Solution object
        solution = Solution(
            cost=data["solution"]["cost"], fe_routes=fe_routes, se_routes=se_routes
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
                Route(**route) for route in ils_data["solution"]["fe_routes"]
            ]
            ils_se_routes = [
                Route(**route) for route in ils_data["solution"]["se_routes"]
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
