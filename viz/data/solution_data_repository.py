import json
import re
from pathlib import Path
import logging

from data.cache import cache
from models.solution_data import SolutionData
from models.solution_identifier import SolutionIdentifier, SolutionCategory
from util import sort_with_priority
from models.selected_instance import SelectedInstance


class _CategoryManager:
    """Manager for solution categories."""

    solutions_folder = Path(__file__).parent.parent / "solutions"

    _sets_priority = {
        SolutionCategory.Uploaded: ["Uploaded"],
        SolutionCategory.Heuristic: ["Heuristic"],
        SolutionCategory.BKS: ["Optimal"],
    }

    def __init__(self, category: SolutionCategory):
        self.category = category

    def sol_sets(self) -> list[str]:
        """Get all solution set names in the specified folder."""
        return self.cached_sol_sets(self.category)

    def ids(self, instance_set: str, instance: str) -> list[SolutionIdentifier]:
        """Get all solution identifiers for a given instance set and instance."""
        return self.cached_ids(self.category, instance_set, instance)

    def sol_ids(
        self, instance_set: str, instance: str, sol_set: str
    ) -> list[SolutionIdentifier]:
        """Get all solution identifiers for a given instance set, instance, and solution set."""
        return self.cached_set_ids(self.category, instance_set, instance, sol_set)

    def get(
        self, instance_set: str, instance: str, identifier: SolutionIdentifier
    ) -> SolutionData:
        """Get solution data for a given instance set and identifier."""
        return self.cached_get(instance_set, instance, identifier)

    def best_sol_cost(
        self, instance_set: str, instance: str, identifier: SolutionIdentifier
    ) -> float:
        """Get the cost of the best solution for a given instance."""
        return self.cached_best_sol_cost(instance_set, instance, identifier)

    def get_set_path(self, sol_set: str) -> Path:
        """Get the path to a specific solution set folder."""
        return self.get_category_folder(self.category) / sol_set

    @classmethod
    @cache.memoize()
    def cached_sol_sets(cls, category: SolutionCategory) -> list[str]:
        """Get all solution set names in the specified folder."""
        folder = cls.get_category_folder(category)
        return sorted(
            [s.name for s in folder.iterdir() if s.is_dir()],
            key=sort_with_priority(cls._sets_priority[category]),
        )

    @classmethod
    @cache.memoize()
    def cached_set_ids(
        cls, category: SolutionCategory, instance_set: str, instance: str, sol_set: str
    ):
        folder = cls.get_category_folder(category) / sol_set / instance_set
        sol_ids = [
            SolutionIdentifier(
                category=category,
                set_name=sol_set,
                exec_id=match.group(2),
            )
            for file in folder.glob(f"{instance}*.json")
            if (match := re.fullmatch(rf"{instance}(_(\d+))?.json", file.name))
        ]
        sol_ids.sort(key=lambda x: x.exec_id)
        return sol_ids

    @classmethod
    @cache.memoize()
    def cached_ids(
        cls, category: SolutionCategory, instance_set: str, instance: str
    ) -> list[SolutionIdentifier]:
        ids = []
        for sol_set in cls.cached_sol_sets(category):
            ids.extend(cls.cached_set_ids(category, instance_set, instance, sol_set))
        return ids

    @classmethod
    @cache.memoize()
    def cached_get(
        cls, instance_set: str, instance: str, identifier: SolutionIdentifier | str
    ) -> SolutionData:
        """Get all solution identifiers for a given instance set and instance."""
        if isinstance(identifier, str):
            identifier = SolutionIdentifier.from_str(identifier)

        suffix = f"_{identifier.exec_id}" if identifier.exec_id else ""
        file_path = (
            cls.get_category_folder(identifier.category)
            / identifier.set_name
            / instance_set
            / f"{instance}{suffix}.json"
        )
        if not file_path.exists():
            raise FileNotFoundError(f"Solution file not found: {file_path}")

        with open(file_path, "r") as file:
            data = json.load(file)
        return SolutionData.from_dict(data)

    @classmethod
    @cache.memoize()
    def cached_best_sol_cost(
        cls, instance_set: str, instance: str, identifier: SolutionIdentifier
    ) -> float:
        """Get the cost of the best solution for a given instance."""
        sol_data = cls.cached_get(instance_set, instance, identifier)
        return min(s.solution.cost for s in sol_data.solutions)

    @classmethod
    def get_category_folder(cls, category: SolutionCategory) -> Path:
        """Get the folder path for a specific solution category."""
        return cls.solutions_folder / category.name.lower()


# Ensure the uploaded category folder exists
_CategoryManager.get_category_folder(SolutionCategory.Uploaded).mkdir(
    parents=True, exist_ok=True
)


class SolutionDataRepository:
    """Repository for managing solution data files and their parsing."""

    bks = _CategoryManager(SolutionCategory.BKS)
    heuristics = _CategoryManager(SolutionCategory.Heuristic)
    uploaded = _CategoryManager(SolutionCategory.Uploaded)

    _managers = {
        SolutionCategory.Uploaded: uploaded,
        SolutionCategory.Heuristic: heuristics,
        SolutionCategory.BKS: bks,
    }

    @classmethod
    @cache.memoize()
    def ids(cls, instance_set: str, instance: str) -> list[SolutionIdentifier]:
        """Get all solution identifiers for a given instance set and instance."""
        ids = []
        for category in cls._managers.values():
            ids.extend(category.ids(instance_set, instance))
        return ids

    @classmethod
    def get(
        cls, instance_set: str, instance: str, identifier: SolutionIdentifier | str
    ) -> SolutionData:
        """Load solution data for a given instance and identifier."""
        return _CategoryManager.cached_get(instance_set, instance, identifier)

    @classmethod
    def get_selected(cls, selected_instance: SelectedInstance) -> SolutionData:
        return cls.get(
            selected_instance.set,
            selected_instance.name,
            selected_instance.solution_data,
        )

    @classmethod
    def best_sol_cost(
        cls, instance_set: str, instance: str, identifier: SolutionIdentifier | str
    ) -> float:
        """Get the cost of the best solution for a given instance and identifier."""
        return _CategoryManager.cached_best_sol_cost(instance_set, instance, identifier)

    @staticmethod
    def get_solutions_folder() -> Path:
        """Get the folder path for the solutions."""
        return _CategoryManager.solutions_folder

    @classmethod
    def upload(cls, solution_data: SolutionData) -> None:
        """
        Upload solution data to the repository by saving it as a JSON file
        in the 'uploaded/Uploaded' directory.
        """
        target_path = (
            _CategoryManager.get_category_folder(SolutionCategory.Uploaded)
            / "Uploaded"
            / solution_data.set
            / f"{solution_data.name}.json"
        )
        target_path.parent.mkdir(parents=True, exist_ok=True)  # Ensure directory exists

        try:
            with open(target_path, "w") as f:
                json.dump(solution_data.to_dict(), f, indent=2)
        except IOError as e:
            logging.error(f"Error writing uploaded solution file {target_path}: {e}")
            raise

        cls.invalidate_cache(
            solution_data.set,
            solution_data.name,
            SolutionIdentifier(
                category=SolutionCategory.Uploaded,
                set_name="Uploaded",
                exec_id=None,
            ),
        )

    @classmethod
    def remove_uploaded(cls, set_name: str, instance_name: str):
        """Remove uploaded solution data file."""
        file_path = (
            _CategoryManager.get_category_folder(SolutionCategory.Uploaded)
            / "Uploaded"
            / set_name
            / f"{instance_name}.json"
        )
        if file_path.exists():
            try:
                file_path.unlink()  # Delete the file
            except OSError as e:
                # Consider adding proper logging here
                print(f"Error deleting uploaded solution file: {e}")
                # Decide if we should raise or just warn
                pass  # File deletion failed, but still invalidate cache

        cls.invalidate_cache(
            set_name,
            instance_name,
            SolutionIdentifier(
                category=SolutionCategory.Uploaded,
                set_name="Uploaded",
                exec_id=None,
            ),
        )

    @classmethod
    def invalidate_cache(
        cls,
        set_name: str,
        instance_name: str,
        identifier: SolutionIdentifier,
    ):
        """
        Invalidate cache for a specific instance set and instance.
        This is used when a file is deleted or modified.
        """
        cache.delete_memoized(
            _CategoryManager.cached_ids,
            _CategoryManager,
            identifier.category,
            set_name,
            instance_name,
        )
        cache.delete_memoized(
            _CategoryManager.cached_get,
            _CategoryManager,
            set_name,
            instance_name,
            identifier,
        )
        cache.delete_memoized(
            _CategoryManager.cached_best_sol_cost,
            _CategoryManager,
            set_name,
            instance_name,
            identifier,
        )

    @classmethod
    def preload(cls, instance_ids: list[tuple[str, str]]) -> None:
        """Preload all solution data for a list of instance IDs."""
        for instance_set, instance in instance_ids:
            for identifier in cls.ids(instance_set, instance):
                cls.get(instance_set, instance, identifier)
                cls.best_sol_cost(instance_set, instance, identifier)
