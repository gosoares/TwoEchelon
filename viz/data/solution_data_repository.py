import json
from pathlib import Path

from data.cache import cache
from models.solution_data import SolutionData


class SolutionDataRepository:
    """Repository for managing solution data files and their parsing."""

    _sols_folder = Path(__file__).parent.parent / "solutions"

    @classmethod
    @cache.memoize()
    def all_names(cls) -> list[str]:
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
        """Get all solution data set names for a given instance."""
        cached = cache.get(f"solution_data_names_{instance_set}_{instance}")
        if cached is not None:
            return cached

        names = [
            sol_name
            for sol_name in cls.all_names()
            if (
                cls._sols_folder / sol_name / instance_set / f"{instance}.json"
            ).exists()
        ]
        cache.set(f"solution_data_names_{instance_set}_{instance}", names)
        return names

    @classmethod
    @cache.memoize()
    def available_in(cls, solution_set: str) -> list[tuple[str, str]]:
        """Get all instance names with available solutions."""

        # uploaded solutions are stored exclusively in the cache
        if solution_set == "Uploaded":
            return cache.get("uploaded_solutions") or []

        dir = cls._sols_folder / solution_set
        if not dir.exists() or not dir.is_dir():
            raise ValueError(f"Solution set folder does not exist: {dir}")

        return [
            (set_dir.stem, file.stem)
            for set_dir in dir.iterdir()
            if set_dir.is_dir()
            for file in set_dir.glob("*.json")
        ]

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

        file_path = cls._sols_folder / sol_name / instance_set / f"{instance}.json"
        if not file_path.exists():
            raise FileNotFoundError(f"Solution file not found: {file_path}")

        with open(file_path, "r") as file:
            data = json.load(file)
        return SolutionData.from_dict(data)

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

        # update available_in cache
        available = cls.available_in("Uploaded")
        if (solution_data.set, solution_data.name) not in available:
            available.append((solution_data.set, solution_data.name))
            cache.set("uploaded_solutions", available)
            cache.delete_memoized(cls.available_in, cls, "Uploaded")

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

        # delete from available_in
        available = cache.get("uploaded_solutions")
        available.remove((set_name, instance_name))
        cache.set("uploaded_solutions", available)
        cache.delete_memoized(cls.available_in, cls, "Uploaded")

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

        cache.set("uploaded_solutions", [])
