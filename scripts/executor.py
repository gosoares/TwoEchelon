from __future__ import annotations

import argparse
import concurrent.futures
import subprocess
from pathlib import Path

from printers import ExecutionPrinter, LogPrinter, ParallelExecutionPrinter

from data import ExecutionOptions, Instance, get_output_file, read_data
from util import build_project, save_git_commit_hash


def main():
    parser = argparse.ArgumentParser(description="Run all instances of TSPrd.")
    parser.add_argument(
        "output_folder",
        action="store",
        type=str,
        help="Which folder to save the output files.",
    )
    parser.add_argument(
        "n_threads",
        nargs="?",
        type=int,
        default=1,
        help="Number of threads to execute concurrently (default: 1).",
    )
    parser.add_argument(
        "--set",
        type=str,
        default="all",
        help="Which instance set to execute (default: all).",
    )
    parser.add_argument(
        "--executions",
        "-e",
        type=int,
        default=5,
        help="Number of times to execute each instance (default: 5).",
    )
    parser.add_argument(
        "--parallel",
        "-p",
        action="store_true",
        help="Use parallel printer to show execution progress.",
    )
    args = parser.parse_args()
    option = ExecutionOptions(Path(args.output_folder), nb_executions=args.executions)
    execute_all_from([option], args.n_threads, args.parallel, args.set)


def execute_all_from(
    options: list[ExecutionOptions],
    n_threads: int,
    use_parallel: bool,
    instance_set: str,
):
    """Execute all instances with each of given options using n_threads."""
    setup_executions(options)
    instances = read_data()
    if instance_set.lower() != "all":
        instances = [i for i in instances if i.set.lower() == instance_set.lower()]
    execute_all(options, instances, n_threads, use_parallel)


def execute_all(
    exec_options: list[ExecutionOptions],
    instances: list[Instance],
    n_threads: int,
    use_parallel: bool,
):
    FilePrinterClass = ExecutionPrinter if True else LogPrinter
    results = (
        ParallelExecutionPrinter(exec_options, instances, FilePrinterClass)
        if use_parallel
        else FilePrinterClass(exec_options, instances)
    )

    execs = [
        (instance, options, i + 1)
        for options in exec_options
        for instance in instances
        for i in range(options.nb_executions)
    ]

    with concurrent.futures.ThreadPoolExecutor(max_workers=n_threads) as executor:
        for result in executor.map(lambda x: execute_instance(*x), execs):
            try:
                results.notify(*result)
            except Exception as e:
                print(f"\nError during execution: {str(e)}")


def execute_instance(instance: Instance, options: ExecutionOptions, exec_id: int):
    """Execute the instance and save the output."""
    output_file: Path = get_output_file(instance, options, exec_id)
    output_file.parent.mkdir(parents=True, exist_ok=True)

    binary_path = Path(__file__).parent.parent / "out/build/release/2ECVRP"

    args = [
        str(binary_path),
        "-t",
        str(get_time_limit(instance)),
        "-o",
        str(output_file),
        str(instance.instance_path),
    ]

    if not output_file.exists():  # Skip if output file exists
        try:
            process = subprocess.run(args, capture_output=True, text=True)
            if process.returncode != 0:
                _log_error(instance, options, " ".join(args), process=process)
        except subprocess.SubprocessError as e:
            _log_error(instance, options, " ".join(args), error=e)

    return instance, options, exec_id


def get_time_limit(instance: Instance) -> int:
    with open(instance.instance_path, "r") as f:
        lines = [
            line.strip() for line in f if line.strip() and not line.startswith("!")
        ]

    nb_customers = len(lines[3].split())

    if nb_customers <= 50:
        return 60
    else:
        return 900


def _log_error(
    instance: Instance,
    options: ExecutionOptions,
    run_command: str,
    process=None,
    error=None,
):
    error_file = options.output_folder / "errors.txt"
    with error_file.open("a") as f:
        f.write(f"\n{'='*80}\n")
        f.write(f"Error running instance: {instance.name}\n")
        f.write(f"Command: {run_command}\n")
        if process:
            f.write(f"Return code: {process.returncode}\n")
            f.write("\nStandard Output:\n")
            f.write(process.stdout or "(no output)")
            f.write("\n\nStandard Error:\n")
            f.write(process.stderr or "(no error output)")
            f.write("\n")
        if error:
            f.write(f"Error: {error}\n")
    raise Exception(
        f"Failed to execute {instance.name}: {str(error)}. "
        f"Check {error_file} for details."
    )


def setup_executions(options: list[ExecutionOptions]):
    """Setup the execution and return the list of execution items"""
    build_project()

    for option in options:
        output_path = option.output_folder
        output_path.mkdir(parents=True, exist_ok=True)
        save_git_commit_hash(output_path)
        with (output_path / "options.txt").open("w") as f:
            print(option.__dict__, file=f)


if __name__ == "__main__":
    main()
