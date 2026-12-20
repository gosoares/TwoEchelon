from dataclasses import asdict, dataclass, field
from typing import Any, Self
from pathlib import Path

import numpy as np


@dataclass
class Vertex:
    x: float
    y: float

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: dict[str, Any]) -> Self:
        return cls(**data)


@dataclass
class Depot(Vertex):
    pass


@dataclass
class Satellite(Vertex):
    handling_cost: float = 0.0


@dataclass
class Customer(Vertex):
    demand: int


@dataclass
class VehicleSpecs:
    count: int
    max_per_location: int  # Only used for city freighters
    capacity: int
    cost_per_distance: float
    fixed_cost: float

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: dict[str, Any]) -> Self:
        return cls(**data)


@dataclass
class Instance:
    """Class representing an instance of the 2EVRP problem."""

    set: str
    name: str

    depot: Depot
    satellites: dict[int, Satellite]
    customers: dict[int, Customer]

    trucks: VehicleSpecs
    city_freighters: VehicleSpecs

    distances: np.ndarray = field(init=False, repr=False)

    def __post_init__(self):
        """Calculate the distance matrix after instance initialization."""
        size = self.nb_vertices()
        self.distances = np.zeros((size, size))

        for i in range(size):
            for j in range(i + 1, size):
                # if i is depot and j is customer (or vice-versa),
                # distance is infinity
                if (i == 0 and j > len(self.satellites)) or (
                    j == 0 and i > len(self.satellites)
                ):
                    dist = float("inf")
                else:
                    # Calculate Euclidean distance
                    x1, y1 = self[i].x, self[i].y
                    x2, y2 = self[j].x, self[j].y
                    dist = np.sqrt((x1 - x2) ** 2 + (y1 - y2) ** 2)

                self.distances[i, j] = dist
                self.distances[j, i] = dist

    def __getitem__(self, index: int) -> Customer:
        """Get a customer by its index."""
        if index == 0:
            return self.depot
        elif index in self.satellites:
            return self.satellites[index]
        elif index in self.customers:
            return self.customers[index]
        else:
            raise KeyError(f"Invalid index: {index}")

    def nb_vertices(self) -> int:
        """Return the number of vertices in the instance."""
        return 1 + len(self.satellites) + len(self.customers)

    @staticmethod
    def _parse_truck_line(line: str) -> VehicleSpecs:
        """Parse truck specification line from .dat file."""
        count, capacity, cost_dist, fixed_cost = map(float, line.strip().split(","))
        return VehicleSpecs(
            count=int(count),
            max_per_location=0,  # Not used for trucks
            capacity=int(capacity),
            cost_per_distance=cost_dist,
            fixed_cost=fixed_cost,
        )

    @staticmethod
    def _parse_city_freighter_line(line: str) -> VehicleSpecs:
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

    def to_dict(self) -> dict[str, Any]:
        return {
            "set": self.set,
            "name": self.name,
            "depot": self.depot.to_dict(),
            "satellites": {k: v.to_dict() for k, v in self.satellites.items()},
            "customers": {k: v.to_dict() for k, v in self.customers.items()},
            "trucks": self.trucks.to_dict(),
            "city_freighters": self.city_freighters.to_dict(),
        }

    @classmethod
    def from_dict(cls, data: dict[str, Any]) -> Self:
        return cls(
            set=data["set"],
            name=data["name"],
            depot=Depot.from_dict(data["depot"]),
            satellites={
                int(k): Satellite.from_dict(v) for k, v in data["satellites"].items()
            },
            customers={
                int(k): Customer.from_dict(v) for k, v in data["customers"].items()
            },
            trucks=VehicleSpecs.from_dict(data["trucks"]),
            city_freighters=VehicleSpecs.from_dict(data["city_freighters"]),
        )

    @classmethod
    def from_file(cls, set_name: str, instance_name: str, path: str | Path) -> Self:
        """Load an instance from a .dat file."""
        path = Path(path)
        if not path.exists():
            raise FileNotFoundError(f"Instance file not found: {path}")

        with open(path) as f:
            lines = [
                line.strip() for line in f if line.strip() and not line.startswith("!")
            ]

        if len(lines) != 4:
            raise ValueError(
                f"Invalid .dat file format. Expected 4 data lines, got {len(lines)}"
            )

        # Parse vehicles
        trucks = cls._parse_truck_line(lines[0])
        city_freighters = cls._parse_city_freighter_line(lines[1])

        # Parse locations
        locations = []
        for coord_pair in lines[2].strip().split():
            coords = coord_pair.strip().split(",")
            if len(coords) == 2:
                locations.append((float(coords[0]), float(coords[1])))
            elif len(coords) == 3:
                locations.append((float(coords[0]), float(coords[1]), float(coords[2])))
            else:
                raise ValueError(
                    f"Invalid coordinate format: {coord_pair}. Expected 'x,y' or 'x,y,handling_cost'"
                )
        depot = Depot(locations[0][0], locations[0][1])
        satellites = {i: Satellite(*s) for i, s in enumerate(locations[1:], 1)}

        # Parse customers
        customer_data = [c.strip().split(",") for c in lines[3].strip().split()]
        if set_name == "Set7":
            # Set7 files list two customer records beyond the instance size; the published reference solutions
            # leave the last two unserved, so they are dropped (99/199/299 customers), as in the solver reader.
            customer_data = customer_data[:-2]
        customer_data = [
            Customer(float(x), float(y), int(d)) for x, y, d in customer_data
        ]
        customers = {
            i: data for i, data in enumerate(customer_data, 1 + len(satellites))
        }

        return cls(
            set=set_name,
            name=instance_name,
            depot=depot,
            satellites=satellites,
            customers=customers,
            trucks=trucks,
            city_freighters=city_freighters,
        )
