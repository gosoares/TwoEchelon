import csv
import os
from dataclasses import dataclass

script_dir = os.path.dirname(os.path.abspath(__file__))
project_root = os.path.dirname(script_dir)


@dataclass(frozen=True)
class Instance:
    """Basic data of an instance."""

    set: str
    name: str
    bks: float
    optimal: bool
    instance_path: str


def read_data() -> list[Instance]:
    """Read the data containing the instances and the BKS values."""
    instances = []
    with open(os.path.join(script_dir, "ref_data.csv"), "r") as f:
        reader = csv.DictReader(f)
        for row in reader:
            instance_path = os.path.join(
                project_root, "instances", row["set"], f"{row["Name"]}.dat"
            )
            if os.path.exists(instance_path):
                instance = Instance(
                    set=row["set"],
                    name=row["Name"],
                    bks=float(row["BKS"]),
                    optimal=row["optimal"].lower() == "true",
                    instance_path=instance_path,
                )
                instances.append(instance)

    return instances


@dataclass(frozen=True)
class ExecutionOptions:
    """Options for the execution of the instances."""

    output_folder: str
    nb_executions: str  # How many times execute each instance
    intra_moves: list[str] | None = None
    inter_moves: list[str] | None = None


@dataclass(frozen=True)
class InstanceExec:
    """Execution settings for a instance."""

    instance: Instance
    options: ExecutionOptions

    def output_file(self, exec_id: int) -> str:
        """Output file for the execution."""
        return os.path.join(
            self.options.output_folder,
            self.instance.set,
            f"{self.instance.name}_{exec_id}.txt",
        )
