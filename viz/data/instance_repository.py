import re
from pathlib import Path

import pandas as pd
from data.cache import cache
from models.bks import BKS
from models.instance import Customer, Depot, Instance
from models.session_types import SelectedInstance


class InstanceRepository:
    """Repository for managing 2EVRP instance data files and their parsing."""

    _instance_folder = Path(__file__).parent.parent.parent / "instances"

    @staticmethod
    @cache.memoize()
    def set_names() -> list[str]:
        sets = [
            s.name
            for s in InstanceRepository._instance_folder.iterdir()
            if s.is_dir() and s.name.lower().startswith("set")
        ]
        sets.sort()
        return sets

    @staticmethod
    @cache.memoize()
    def instance_names(set_name: str) -> list[str]:
        """Get all instance names for a given set name."""
        set_folder = InstanceRepository._instance_folder / set_name
        if not set_folder.exists() or not set_folder.is_dir():
            raise ValueError(f"Set folder does not exist: {set_folder}")

        instance_files = [f.stem for f in set_folder.glob("*.dat")]
        instance_files.sort(key=InstanceRepository._natural_sort_key)
        return instance_files

    @staticmethod
    @cache.memoize()
    def get(set_name: str, instance_name: str) -> Instance:
        """Load and parse a specific instance file, returning an Instance object with all problem data."""
        file_path = (
            InstanceRepository._instance_folder / set_name / f"{instance_name}.dat"
        )

        path = Path(file_path)

        if not path.exists():
            raise FileNotFoundError(f"Instance file not found: {file_path}")

        with open(path) as f:
            lines = [
                line.strip() for line in f if line.strip() and not line.startswith("!")
            ]

        if len(lines) != 4:
            raise ValueError(
                f"Invalid .dat file format. Expected 4 data lines, got {len(lines)}"
            )

        # Parse vehicles
        trucks = Instance._parse_truck_line(lines[0])
        city_freighters = Instance._parse_city_freighter_line(lines[1])

        # Parse locations
        locations = []
        for coord_pair in lines[2].strip().split():
            coords = coord_pair.strip().split(",")
            if len(coords) == 2:
                locations.append(Depot(float(coords[0]), float(coords[1])))
            elif len(coords) == 3:
                locations.append(
                    Depot(float(coords[0]), float(coords[1]), float(coords[2]))
                )
            else:
                raise ValueError(
                    f"Invalid coordinate format: {coord_pair}. Expected 'x,y' or 'x,y,handling_cost'"
                )
        depot = locations[0]
        satellites = {i: s for i, s in enumerate(locations[1:], 1)}

        # Parse customers
        customer_data = [c.strip().split(",") for c in lines[3].strip().split()]
        customer_data = [
            Customer(float(x), float(y), int(d)) for x, y, d in customer_data
        ]
        customers = {
            i: data for i, data in enumerate(customer_data, 1 + len(satellites))
        }

        return Instance(
            set=set_name,
            name=instance_name,
            depot=depot,
            satellites=satellites,
            customers=customers,
            trucks=trucks,
            city_freighters=city_freighters,
        )

    @staticmethod
    def get_selected(instance: SelectedInstance) -> Instance:
        """Load an instance using a SelectedInstance object containing set and instance names."""
        return InstanceRepository.get(instance.set, instance.name)

    @staticmethod
    def get_dict(instance: dict) -> Instance:
        """Load an instance using a dictionary containing 'set' and 'name' keys."""
        return InstanceRepository.get(instance["set"], instance["name"])

    @classmethod
    @cache.memoize()
    def exists(cls, set_name: str, instance_name: str) -> bool:
        """Verify if an instance file exists within the specified set in the repository."""
        return (cls._instance_folder / set_name / f"{instance_name}.dat").exists()

    @staticmethod
    @cache.memoize()
    def get_all_bks() -> dict[tuple[str, str], BKS]:
        """Load all BKS data for all instances in the repository."""
        bks_file = InstanceRepository._instance_folder / "bks.csv"
        df = pd.read_csv(bks_file)
        df.set_index(["set", "name"], inplace=True)
        return {
            (set, name): BKS(row["bks"], row["optimal"])
            for (set, name), row in df.iterrows()
        }

    @staticmethod
    @cache.memoize()
    def bks(set_name: str, instance_name: str) -> BKS:
        """Get BKS data for a specific instance."""
        bks_data = InstanceRepository.get_all_bks()
        return bks_data.get((set_name, instance_name))

    @classmethod
    def preload(cls) -> list[tuple[str, str]]:
        """Preload all instances into cache to improve subsequent access times."""
        ids = []
        for set_name in cls.set_names():
            for instance_name in cls.instance_names(set_name):
                cls.get(set_name, instance_name)
                ids.append((set_name, instance_name))
        cls.get_all_bks()
        return ids

    @staticmethod
    def _natural_sort_key(s: str) -> list[str | int]:
        """Convert string into list of integers and strings for natural order sorting of alphanumeric text."""
        return [
            int(text) if text.isdigit() else text.lower()
            for text in re.split("([0-9]+)", str(s))
        ]
