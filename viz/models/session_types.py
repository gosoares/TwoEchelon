from dataclasses import dataclass
from typing import Self


@dataclass
class SelectedInstance:
    """Class representing an instance of the 2EVRP problem."""

    set: str
    name: str

    def to_dict(self) -> dict[str, any]:
        return {
            "set": self.set,
            "name": self.name,
        }

    @classmethod
    def from_dict(cls, data: dict[str, any]) -> Self:
        return cls(**data)
