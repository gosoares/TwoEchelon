from pathlib import Path
from typing import Dict, List, NamedTuple, Tuple

from models import TwoEchelonSolution, VehicleRoute, VehicleSpecs


class SolutionMetrics(NamedTuple):
    time: float
    cost: float
    first_echelon: List[VehicleRoute]
    second_echelon: List[VehicleRoute]


def parse_truck_line(line: str) -> VehicleSpecs:
    """Parse truck specification line from .dat file."""
    count, capacity, cost_dist, fixed_cost = map(float, line.strip().split(","))
    return VehicleSpecs(
        count=int(count),
        max_per_location=0,  # Not used for trucks
        capacity=int(capacity),
        cost_per_distance=cost_dist,
        fixed_cost=fixed_cost,
    )


def parse_city_freighter_line(line: str) -> VehicleSpecs:
    """Parse city freighter specification line from .dat file."""
    max_per_sat, count, capacity, cost_dist, fixed_cost = map(
        float, line.strip().split(",")
    )
    return VehicleSpecs(
        count=int(count),
        max_per_location=int(max_per_sat),
        capacity=int(capacity),
        cost_per_distance=cost_dist,
        fixed_cost=fixed_cost,
    )


def parse_coordinate_pair(coord_str: str) -> Tuple[float, float]:
    """Parse a single coordinate pair in the format 'x,y'."""
    x, y = map(float, coord_str.strip().split(","))
    return x, y


def parse_coordinates(line: str) -> List[Tuple[float, float]]:
    """Parse space-separated coordinate pairs."""
    # Split by spaces to get coordinate pairs
    coord_pairs = line.strip().split()
    return [parse_coordinate_pair(pair) for pair in coord_pairs]


def parse_customer_point(point_str: str) -> Tuple[float, float, float]:
    """Parse a customer point in the format 'x,y,demand'."""
    x, y, demand = map(float, point_str.strip().split(","))
    return x, y, demand


def parse_customer_data(line: str) -> List[Tuple[float, float, float]]:
    """Parse customer coordinates and demands."""
    # Split by spaces to get points
    points = line.strip().split()
    return [parse_customer_point(point) for point in points]


def parse_dat_file(file_path: str) -> Dict:
    """
    Parse a 2ECVRP instance file (.dat format).

    File structure:
    - Line 1: First echelon vehicle specs (trucks)
    - Line 2: Second echelon vehicle specs (city freighters)
    - Line 3: Depot and satellite coordinates (x,y pairs)
    - Line 4: Customer coordinates and demands (x,y,demand triplets)

    Returns:
        Dict containing:
        - trucks: VehicleSpecs
        - city_freighters: VehicleSpecs
        - depot: Tuple[float, float]
        - satellites: Dict[int, Tuple[float, float]]
        - customers: Dict[int, Tuple[float, float, float]]
    """
    path = Path(file_path)
    if not path.exists():
        raise FileNotFoundError(f"Instance file not found: {file_path}")

    with open(path) as f:
        lines = [
            line.strip() for line in f if line.strip() and not line.startswith("!")
        ]

    if len(lines) != 4:
        raise ValueError(
            f"Invalid .dat file format. Expected 4 data lines, got {len(lines)}"
        )

    # Parse vehicles
    trucks = parse_truck_line(lines[0])
    city_freighters = parse_city_freighter_line(lines[1])

    # Parse locations
    locations = parse_coordinates(lines[2])
    if not locations:
        raise ValueError("No depot/satellite coordinates found")

    depot = locations[0]
    satellites = {i + 1: coord for i, coord in enumerate(locations[1:])}

    # Parse customers
    customer_data = parse_customer_data(lines[3])
    customers = {i + 1: data for i, data in enumerate(customer_data)}

    return {
        "trucks": trucks,
        "city_freighters": city_freighters,
        "depot": depot,
        "satellites": satellites,
        "customers": customers,
    }


def parse_sol_file(file_path: str) -> SolutionMetrics:
    """
    Parse solution file (.sol format) containing route information.

    File structure:
    - TIME <time_value>
    - COST <cost_value>
    - FEROUTES <num_routes>
    - <route1_nodes>
    - <route2_nodes>
    - SEROUTES <num_routes>
    - <route1_nodes>
    - <route2_nodes>
    ...

    Returns:
        SolutionMetrics containing:
        - time: execution time
        - cost: solution cost
        - first_echelon: List[VehicleRoute]
        - second_echelon: List[VehicleRoute]
    """
    path = Path(file_path)
    if not path.exists():
        raise FileNotFoundError(f"Solution file not found: {file_path}")

    with open(path) as f:
        lines = [line.strip() for line in f if line.strip()]

    return parse_sol_file_content(lines)


def parse_sol_file_content(lines: List[str]) -> SolutionMetrics:
    # Parse metrics
    time = float(lines[0].split()[1])
    cost = float(lines[1].split()[1])

    fe_routes = []
    se_routes = []
    current_section = None

    for line in lines[2:]:  # Skip TIME and COST lines
        if line.startswith("FEROUTES"):
            current_section = "fe"
            continue

        if line.startswith("SEROUTES"):
            current_section = "se"
            continue

        # Parse route: space-separated node IDs
        nodes = [int(x) for x in line.split()]
        route = VehicleRoute(
            vehicle_id=len(fe_routes if current_section == "fe" else se_routes) + 1,
            nodes=nodes,
        )

        if current_section == "fe":
            fe_routes.append(route)
        elif current_section == "se":
            se_routes.append(route)

    return SolutionMetrics(time, cost, fe_routes, se_routes)


def load_solution(
    dat_path: str, sol_path: str
) -> Tuple[TwoEchelonSolution, float, float]:
    """
    Load and combine instance and solution data.

    Args:
        dat_path: Path to instance file (.dat)
        sol_path: Path to solution file (.sol)

    Returns:
        Tuple containing:
        - TwoEchelonSolution object with all problem data and routes
        - Solution cost
        - Execution time
    """
    instance_data = parse_dat_file(dat_path)
    solution_data = parse_sol_file(sol_path)

    solution = TwoEchelonSolution(
        trucks=instance_data["trucks"],
        city_freighters=instance_data["city_freighters"],
        depot=instance_data["depot"],
        satellites=instance_data["satellites"],
        customers=instance_data["customers"],
        first_echelon=solution_data.first_echelon,
        second_echelon=solution_data.second_echelon,
    )

    return solution, solution_data.cost, solution_data.time


def load_solution_with_data(
    dat_path: str, sol_data: list[str]
) -> Tuple[TwoEchelonSolution, float, float, Dict]:
    instance_data = parse_dat_file(dat_path)
    solution_data = parse_sol_file_content(sol_data)

    solution = TwoEchelonSolution(
        trucks=instance_data["trucks"],
        city_freighters=instance_data["city_freighters"],
        depot=instance_data["depot"],
        satellites=instance_data["satellites"],
        customers=instance_data["customers"],
        first_echelon=solution_data.first_echelon,
        second_echelon=solution_data.second_echelon,
    )

    return solution, solution_data.cost, solution_data.time
