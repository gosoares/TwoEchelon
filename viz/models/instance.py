from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any, Self

import numpy as np


@dataclass
class Depot:  # depot or satellite
    x: float
    y: float
    handling_cost: float = 0.0

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: dict[str, Any]) -> Self:
        return cls(**data)


@dataclass
class Customer:
    x: float
    y: float
    demand: int

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: dict[str, Any]) -> Self:
        return cls(**data)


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
    satellites: dict[int, Depot]
    customers: dict[int, Customer]

    trucks: VehicleSpecs
    city_freighters: VehicleSpecs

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

    def get_distance_matrix(self) -> np.ndarray:
        """Calculate the euclidean distance matrix between all vertices.
        Distance between depot 0 and customers is set to infinity.
        """
        size = self.nb_vertices()
        matrix = np.zeros((size, size))

        for i in range(size):
            for j in range(i + 1, size):
                # if i is depot and j is customer (or vice-versa),
                # distance is infinity
                if (i == 0 and j > len(self.satellites)) or (
                    j == 0 and i > len(self.satellites)
                ):
                    dist = float("inf")
                else:
                    dist = self.get_distance(i, j)
                matrix[i, j] = dist
                matrix[j, i] = dist

        return matrix

    def get_default_solution_file(self) -> Path:
        """Return the default solution file path."""
        return (
            Path(__file__).parent.parent
            / "solutions"
            / self.set
            / f"{self.name.removesuffix('.dat')}.json"
        )

    @staticmethod
    def get_default_solution_file_from(set_name: str, instance_name: str) -> Path:
        """Return the default solution folder path."""
        return (
            Path(__file__).parent.parent
            / "solutions"
            / set_name
            / f"{instance_name}.json"
        )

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
                int(k): Depot.from_dict(v) for k, v in data["satellites"].items()
            },
            customers={
                int(k): Customer.from_dict(v) for k, v in data["customers"].items()
            },
            trucks=VehicleSpecs.from_dict(data["trucks"]),
            city_freighters=VehicleSpecs.from_dict(data["city_freighters"]),
        )

    def get_distance(self, from_idx: int, to_idx: int) -> float:
        """Calculate Euclidean distance between two vertices."""
        from_vertex = self[from_idx]
        to_vertex = self[to_idx]
        return (
            (from_vertex.x - to_vertex.x) ** 2 + (from_vertex.y - to_vertex.y) ** 2
        ) ** 0.5
