from dataclasses import dataclass
from typing import Dict, List, Tuple


@dataclass
class VehicleSpecs:
    count: int
    max_per_location: int  # Only used for city freighters
    capacity: int
    cost_per_distance: float
    fixed_cost: float


@dataclass
class VehicleRoute:
    vehicle_id: int
    nodes: List[int]


@dataclass
class TwoEchelonSolution:
    # Vehicle specifications
    trucks: VehicleSpecs
    city_freighters: VehicleSpecs

    # Location data
    depot: Tuple[float, float]
    satellites: Dict[int, Tuple[float, float]]
    customers: Dict[int, Tuple[float, float, float]]  # (x, y, demand)

    # Route data
    first_echelon: List[VehicleRoute]
    second_echelon: List[VehicleRoute]
