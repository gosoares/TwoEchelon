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

    _sols_base_folder = Path(__file__).parent.parent / "solutions"
    _bks_folder = _sols_base_folder / "bks"
    _heuristics_folder = _sols_base_folder / "heuristics"

    @classmethod
    @cache.memoize()
    def _get_sol_set_path(cls, sol_set: str) -> Path | None:
        """Find the path to a solution set directory within bks or heuristics."""
        bks_path = cls._bks_folder / sol_set
        if bks_path.is_dir():
            return bks_path
        heuristics_path = cls._heuristics_folder / sol_set
        if heuristics_path.is_dir():
            return heuristics_path
        return None

    @classmethod
    @cache.memoize()
    def bks_sol_sets(cls) -> list[str]:
        """Get all BKS solution set names."""
        if not cls._bks_folder.exists():
            return []
        return sorted([s.name for s in cls._bks_folder.iterdir() if s.is_dir()])

    @classmethod
    @cache.memoize()
    def heuristic_sol_sets(cls) -> list[str]:
        """Get all heuristic solution set names."""
        if not cls._heuristics_folder.exists():
            return []
        return sorted([s.name for s in cls._heuristics_folder.iterdir() if s.is_dir()])

    @classmethod
    @cache.memoize()
    def all_sol_sets(cls) -> list[str]:
        """Get all solution data set names, with priority order for specific sets."""
        priority_sets = [
            "Heuristic",
            "Optimal",
            "Marques",
        ]  # Heuristic first for default selection

        def sort_key(x: str) -> tuple[int, str]:
            try:
                # Give defined sets priority, others sorted alphabetically after
                return (priority_sets.index(x), x)
            except ValueError:
                return (len(priority_sets), x)

        # Combine sets from both folders
        all_sets = set(cls.bks_sol_sets()) | set(cls.heuristic_sol_sets())
        names = sorted(list(all_sets), key=sort_key)

        names.append("Uploaded")  # Add Uploaded option last
        return names

    @classmethod
    def _get_names_in_folder(
        cls, folder_path: Path, instance_set: str, instance: str
    ) -> list[str]:
        """Helper to find solution names within a specific base folder (bks or heuristics)."""
        names = []
        if not folder_path.exists():
            return names

        for sol_set_dir in folder_path.iterdir():
            if not sol_set_dir.is_dir():
                continue
            sol_set = sol_set_dir.name
            instance_set_folder = sol_set_dir / instance_set
            if not instance_set_folder.exists():
                continue

            sol_names = [
                str(SolID(sol_set, match.group(2)))
                for file in instance_set_folder.glob(f"{instance}*.json")
                if (match := re.fullmatch(rf"{instance}(_(\d+))?.json", file.name))
            ]
            sol_names.sort()  # Sort executions for a given set
            names.extend(sol_names)
        return names

    @classmethod
    @cache.memoize()
    def bks_names(cls, instance_set: str, instance: str) -> list[str]:
        """Get BKS solution names (format 'sol_set(_id)?') for a given instance."""
        return cls._get_names_in_folder(cls._bks_folder, instance_set, instance)

    @classmethod
    @cache.memoize()
    def heuristic_names(cls, instance_set: str, instance: str) -> list[str]:
        """Get Heuristic solution names (format 'sol_set(_id)?') for a given instance."""
        return cls._get_names_in_folder(cls._heuristics_folder, instance_set, instance)

    @classmethod
    @cache.memoize()
    def names(cls, instance_set: str, instance: str) -> list[str]:
        """Get all solution names (BKS + Heuristics + Uploaded) for a given instance, sorted."""
        # Combine BKS and Heuristic names
        combined_names = set(cls.bks_names(instance_set, instance)) | set(
            cls.heuristic_names(instance_set, instance)
        )

        # Define the sort key based on all_sol_sets' priority
        all_sets_order = {
            name: i for i, name in enumerate(cls.all_sol_sets()) if name != "Uploaded"
        }

        def sort_key(sol_name_str: str) -> tuple[int, str]:
            sol_id = SolID.from_str(sol_name_str)
            priority = all_sets_order.get(sol_id.sol_set, len(all_sets_order))
            # Sort by set priority, then by execution ID (numerically if possible)
            exec_id_sort = float("inf")
            if sol_id.exec_id:
                try:
                    exec_id_sort = int(sol_id.exec_id)
                except ValueError:
                    exec_id_sort = float("inf")  # Keep non-numeric exec_ids last

            return (priority, exec_id_sort, sol_name_str)

        sorted_names = sorted(list(combined_names), key=sort_key)

        # Check cache for uploaded solution and append if exists
        if cache.get(f"solution_data_{instance_set}_{instance}") is not None:
            if "Uploaded" not in sorted_names:  # Ensure not duplicated
                sorted_names.append("Uploaded")

        return sorted_names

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
        sol_set_path = cls._get_sol_set_path(sol_id.sol_set)
        if not sol_set_path:
            raise FileNotFoundError(
                f"Solution set '{sol_id.sol_set}' not found in bks or heuristics."
            )

        file_path = sol_set_path / instance_set / sol_id.filename(instance)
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
