from dataclasses import dataclass


@dataclass
class BKS:
    """Class representing the best known solution (BKS) for a problem instance."""

    value: float
    optimal: bool
