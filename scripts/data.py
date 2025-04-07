import csv
import re
from dataclasses import dataclass
from pathlib import Path

script_dir = Path(__file__).parent
project_root = script_dir.parent


@dataclass(frozen=True)
class Instance:
    """Basic data of an instance."""

    set: str
    name: str
    bks: float
    optimal: bool
    instance_path: Path


def read_data() -> list[Instance]:
    """Read the instances from the instances folder and their BKS values from bks.csv if available."""
    instances_folder = project_root / "instances"
    instances = []

    # Read CSV data into a dictionary for quick lookup
    bks_data = {}
    with (project_root / "instances" / "bks.csv").open("r") as f:
        reader = csv.DictReader(f)
        for row in reader:
            bks_data[(row["set"], row["name"])] = {
                "bks": float(row["bks"]),
                "optimal": row["optimal"].lower() == "true",
            }

    # Get sorted set directories
    set_dirs = sorted(
        [
            d
            for d in instances_folder.iterdir()
            # Excluding set6b because algorithm does not currently support handling cost
            if d.is_dir() and d.stem.lower() != "set6b"
        ],
        key=lambda x: x.name,
    )

    # Scan all instance files
    for set_dir in set_dirs:
        # Sort instance files by all their numeric values
        instance_files = sorted(
            set_dir.glob("*.dat"), key=lambda x: natural_sort_key(x.stem)
        )

        for instance_file in instance_files:
            instance_name = instance_file.stem
            set_name = set_dir.name

            # Look up BKS data if available, otherwise use defaults
            data = bks_data.get(
                (set_name, instance_name), {"bks": float("inf"), "optimal": False}
            )

            instance = Instance(
                set=set_name,
                name=instance_name,
                bks=data["bks"],
                optimal=data["optimal"],
                instance_path=instance_file,
            )
            instances.append(instance)
    return instances


def natural_sort_key(s):
    """Split string into list of strings and numbers for natural sorting"""
    return [
        int(text) if text.isdigit() else text.lower()
        for text in re.split("([0-9]+)", str(s))
    ]


@dataclass(frozen=True)
class ExecutionOptions:
    """Options for the execution of the instances."""

    output_folder: Path
    nb_executions: str  # How many times execute each instance
    intra_moves: list[str] | None = None
    inter_moves: list[str] | None = None


def get_output_file(
    instance: Instance, options: ExecutionOptions, exec_id: int
) -> Path:
    """Get the output file for the execution."""
    return options.output_folder / instance.set / f"{instance.name}_{exec_id}.json"
