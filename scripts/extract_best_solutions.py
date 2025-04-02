#!/usr/bin/env python3

import argparse
import json
import os
import re
import shutil
from collections import defaultdict


def extract_cost_from_sol_file(file_path):
    """Extract the solution cost from a .json JSON file."""
    try:
        with open(file_path, "r") as f:
            data = json.load(f)
            return min(float(s["solution"]["cost"]) for s in data["solutions"])
    except Exception as e:
        print(f"Error reading file {file_path}: {e}")
        return float("inf")


def get_instance_name(filename):
    """Extract instance name without the execution suffix (_x)."""
    return re.sub(r"_\d+\.json$", ".json", filename)


def find_best_solutions(source_dir):
    """Find the best solution for each instance."""
    best_solutions = {}  # {instance_path: (cost, source_file)}

    # Walk through all files in the source directory
    for root, _, files in os.walk(source_dir):
        # Group files by instance name in this directory
        instance_files = defaultdict(list)

        for file in files:
            if file.endswith(".json"):
                instance_name = get_instance_name(file)
                instance_path = os.path.join(
                    os.path.relpath(root, source_dir), instance_name
                )
                source_path = os.path.join(root, file)
                instance_files[instance_path].append(source_path)

        # Find best solution for each instance in this directory
        for instance_path, file_list in instance_files.items():
            best_cost = float("inf")
            best_file = None

            for file_path in file_list:
                cost = extract_cost_from_sol_file(file_path)
                if cost < best_cost:
                    best_cost = cost
                    best_file = file_path

            if best_file:
                best_solutions[instance_path] = (best_cost, best_file)

    return best_solutions


def copy_best_solutions(best_solutions, dest_dir):
    """Copy the best solutions to the destination directory."""
    for dest_rel_path, (cost, src_file) in best_solutions.items():
        # Construct destination path
        dest_file = os.path.join(dest_dir, dest_rel_path)

        # Create destination directory if it doesn't exist
        os.makedirs(os.path.dirname(dest_file), exist_ok=True)

        # Copy the file
        shutil.copy2(src_file, dest_file)
        instance_name = os.path.basename(dest_rel_path)
        print(f"Copied best solution (cost: {cost:.2f}) for {instance_name}")


def main():
    parser = argparse.ArgumentParser(
        description="Extract best solutions from multiple runs."
    )
    parser.add_argument("source_dir", help="Source directory containing .json files")
    parser.add_argument(
        "--output-dir",
        default=None,
        help='Output directory for best solutions (default: source_dir + "_best")',
    )

    args = parser.parse_args()

    source_dir = os.path.abspath(args.source_dir)
    if args.output_dir:
        dest_dir = os.path.abspath(args.output_dir)
    else:
        dest_dir = source_dir + "_best"

    if not os.path.exists(source_dir):
        print(f"Error: Source directory {source_dir} does not exist!")
        return 1

    print(f"Finding best solutions in {source_dir}")
    best_solutions = find_best_solutions(source_dir)

    if not best_solutions:
        print("No solution files found!")
        return 1

    print(f"\nCopying best solutions to {dest_dir}")
    copy_best_solutions(best_solutions, dest_dir)
    print(f"\nDone! Best solutions copied to {dest_dir}")
    return 0


if __name__ == "__main__":
    exit(main())
