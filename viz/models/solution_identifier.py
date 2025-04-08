from enum import Enum, auto
from dataclasses import dataclass
from typing import Self

# Define the ID separator and category codes
_ID_SEPARATOR = ":"


class SolutionCategory(Enum):
    """Enumeration for the different categories of solutions."""

    BKS = "B"
    Heuristic = "H"
    Uploaded = "U"


@dataclass(frozen=True)  # Frozen makes it hashable for caching keys/dict keys
class SolutionIdentifier:
    """
    Uniquely identifies a solution result, combining its category,
    set name, and execution ID (if applicable).
    """

    category: SolutionCategory
    set_name: str  # e.g., "Optimal", "Marques", "Heuristic", "Uploaded"
    exec_id: str | None = None  # e.g., "1", "2", None

    def display_name(self) -> str:
        """Generate a user-friendly display name."""
        if self.exec_id:
            return f"{self.set_name}:{self.exec_id}"
        return self.set_name

    def __str__(self) -> str:
        """
        Serialize the identifier into a unique, parseable string.
        Format: C:SetName:ExecID where C is a single-letter category code.
        If exec_id is None, omits the last separator.
        Example: 'H:Heuristic:1' or 'B:Optimal'
        """
        if self.exec_id is not None:
            return f"{self.category.value}{_ID_SEPARATOR}{self.set_name}{_ID_SEPARATOR}{self.exec_id}"
        return f"{self.category.value}{_ID_SEPARATOR}{self.set_name}"

    @classmethod
    def from_str(cls, string_id: str | None) -> Self | None:
        """
        Deserialize the identifier from its string representation.
        Returns None if the string_id is None or invalid.
        """
        if string_id is None:
            return None

        # Split but handle cases with and without exec_id
        parts = string_id.split(_ID_SEPARATOR)
        if len(parts) not in (2, 3):
            # Or raise ValueError("Invalid string_id format")
            print(f"Warning: Could not parse SolutionIdentifier string_id: {string_id}")
            return None

        category = SolutionCategory(parts[0])
        set_name_str = parts[1]
        exec_id = parts[2] if len(parts) == 3 else None

        return cls(category=category, set_name=set_name_str, exec_id=exec_id)
