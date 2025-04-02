from dataclasses import asdict, dataclass
from typing import Self


@dataclass
class BKS:
    """Class representing the best known solution (BKS) for a problem instance."""

    value: float
    optimal: bool

    def to_dict(self) -> dict[str, float | bool]:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: dict[str, float | bool] | None) -> Self | None:
        if data is None:
            return None
        return cls(**data)


@dataclass
class SelectedInstance:
    """Class representing an instance of the 2EVRP problem."""

    set: str
    name: str
    bks: BKS | None = None

    def to_dict(self) -> dict[str, any]:
        return {
            "set": self.set,
            "name": self.name,
            "bks": self.bks.to_dict() if self.bks else None,
        }

    @classmethod
    def from_dict(cls, data: dict[str, any]) -> Self:
        return cls(**data)
