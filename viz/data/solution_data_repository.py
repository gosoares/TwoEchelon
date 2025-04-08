import json
from pathlib import Path
from typing import Self

from data.cache import cache
from models.solution_data import SolutionData
from dataclasses import dataclass
import re


@dataclass
class SolID:
    sol_set: str
    exec_id: str | None = None

    def __str__(self) -> str:
        """Get the string representation of SolID."""
        if self.exec_id is None:
            return self.sol_set
        return f"{self.sol_set}_{self.exec_id}"

    @classmethod
    def from_str(cls, sol_id: str | None) -> Self | None:
        """Create a SolID from a string."""
        if sol_id is None:
            return None
        parts = sol_id.split("_")
        if len(parts) == 1:
            return cls(parts[0])
        return cls(parts[0], parts[1])

    def filename(self, instance_name: str) -> str:
        """Get the filename for the solution data."""
        if self.exec_id is None:
            return f"{instance_name}.json"
        return f"{instance_name}_{self.exec_id}.json"


class SolutionDataRepository:
    """Repository for managing solution data files and their parsing."""

    _sols_folder = Path(__file__).parent.parent / "solutions"

    @classmethod
    @cache.memoize()
    def all_sol_sets(cls) -> list[str]:
        """Get all solution data set names, with priority order for specific sets."""
        priority_sets = ["Heuristic", "Optimal", "Marques"]

        def sort_key(x: str) -> tuple[int, str]:
            try:
                return (priority_sets.index(x), x)
            except ValueError:
                return (len(priority_sets), x)

        names = sorted(
            [s.name for s in cls._sols_folder.iterdir() if s.is_dir()], key=sort_key
        )
        names.append("Uploaded")
        return names

    @classmethod
    def names(cls, instance_set: str, instance: str) -> list[str]:
        """Get all solution names (in the format 'sol_set(_id)?') for a given instance."""
        cached = cache.get(f"solution_data_names_{instance_set}_{instance}")
        if cached is not None:
            return cached

        names = []
        for sol_set in cls.all_sol_sets():
            folder = cls._sols_folder / sol_set / instance_set

            sol_names = [
                str(SolID(sol_set, match.group(2)))
                for file in folder.glob(f"{instance}*.json")
                if (match := re.fullmatch(rf"{instance}(_(\d+))?.json", file.name))
            ]
            sol_names.sort()
            names.extend(sol_names)

        cache.set(f"solution_data_names_{instance_set}_{instance}", names)
        return names

    @classmethod
    @cache.memoize()
    def get(cls, instance_set: str, instance: str, sol_name: str) -> SolutionData:
        """Load all solution files for a given instance."""

        if sol_name == "Uploaded":
            cached = cache.get(f"solution_data_{instance_set}_{instance}")
            if cached is None:
                cls.remove_uploaded(instance_set, instance)
                raise ValueError(
                    f"Uploaded solution data not found in cache for {instance_set} and {instance}"
                )
            return SolutionData.from_dict(cached)

        sol_id = SolID.from_str(sol_name)
        file_path = (
            cls._sols_folder / sol_id.sol_set / instance_set / sol_id.filename(instance)
        )
        if not file_path.exists():
            raise FileNotFoundError(f"Solution file not found: {file_path}")

        with open(file_path, "r") as file:
            data = json.load(file)
        return SolutionData.from_dict(data)

    @classmethod
    @cache.memoize()
    def best_sol_cost(cls, instance_set: str, instance: str, sol_name: str) -> float:
        """Get the cost of the best solution for a given instance."""
        sol_data = cls.get(instance_set, instance, sol_name)
        return min(s.solution.cost for s in sol_data.solutions)

    @classmethod
    def upload(cls, solution_data: SolutionData) -> None:
        """
        Upload solution data to the repository.
        Uploaded solutions are store exclusively in the cache.
        This method updates the caches to insert the new solution data.
        """

        # Update solution names cache
        names = cls.names(solution_data.set, solution_data.name)
        if "Uploaded" not in names:
            names.append("Uploaded")
            cache.set(
                f"solution_data_names_{solution_data.set}_{solution_data.name}", names
            )

        # Save the solution data to the cache
        cache.delete_memoized(
            cls.get, cls, solution_data.set, solution_data.name, "Uploaded"
        )
        cache.set(
            f"solution_data_{solution_data.set}_{solution_data.name}",
            solution_data.to_dict(),
        )

    @classmethod
    def remove_uploaded(cls, set_name: str, instance_name: str):
        """Remove uploaded solution data from the cache."""
        # delete solution_data
        cache.delete(f"solution_data_{set_name}_{instance_name}")
        cache.delete_memoized(cls.get, cls, set_name, instance_name, "Uploaded")

        # delete from names
        names = cache.get(f"solution_data_names_{set_name}_{instance_name}")
        names.remove("Uploaded")
        cache.set(f"solution_data_names_{set_name}_{instance_name}", names)

    @classmethod
    def preload(cls, instance_ids: list[tuple[str, str]]) -> None:
        """Preload all solution data for a list of instance IDs."""
        for instance_set, instance in instance_ids:
            for sol_name in cls.names(instance_set, instance):
                cls.get(instance_set, instance, sol_name)
                cls.best_sol_cost(instance_set, instance, sol_name)
        cache.set("uploaded_solutions", [])
