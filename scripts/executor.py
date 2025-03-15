from __future__ import annotations

import argparse
import concurrent.futures
import os
import subprocess
import time
from os import cpu_count, getloadavg, makedirs

from data import ExecutionOptions, Instance, read_data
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
        "--executions",
        "-e",
        type=int,
        default=5,
        help="Number of times to execute each instance (default: 5).",
    )
    args = parser.parse_args()
    option = ExecutionOptions(args.output_folder, nb_executions=args.executions)
    execute_all_from([option], args.n_threads)


def execute_all_from(options: list[ExecutionOptions], n_threads: int):
    """Execute all instances with each of given options using n_threads."""
    setup_executions(options)
    execute_all(options, read_data(), n_threads)


def execute_all(
    exec_options: list[ExecutionOptions], instances: list[Instance], n_threads: int
):
    """Execute all items using n_threads."""
    with concurrent.futures.ThreadPoolExecutor(max_workers=n_threads) as executor:
        total_elements = sum(
            options.nb_executions * len(instances) for options in exec_options
        )
        current_element = 0
        start_time = time.time()

        print("\r Executed  |   Time   |  Load   | Last Instance")
        futures = set()

        for options in exec_options:
            for instance in instances:
                for i in range(options.nb_executions):
                    futures.add(executor.submit(execute_instance, instance, options, i))

        for future in concurrent.futures.as_completed(futures):
            instance, exec_id = future.result()

            total_cores = cpu_count()
            current_element += 1
            current_time = time.time() - start_time

            print(
                "\r {:4d}/{:4d} | {:02d}:{:02d}:{:02d} | {:2.2f}/{:<2d} | {}".format(
                    current_element,
                    total_elements,
                    int(current_time / 3600),
                    int(current_time / 60 % 60),
                    int(current_time % 60),
                    getloadavg()[0],
                    total_cores,
                    f"{instance.set}/{instance.name}({exec_id})",
                ),
                end="   ",
                flush=True,
            )


def execute_instance(instance: Instance, options: ExecutionOptions, exec_id: int):
    """Execute the instance and save the output."""

    output_file = os.path.join(
        options.output_folder, instance.set, f"{instance.name}_{exec_id}.txt"
    )
    makedirs(output_file.rsplit("/", 1)[0], exist_ok=True)
    binary_path = os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "../out/build/release/2ECVRP"
    )
    run_command = "{} -l info -o {} {}".format(
        binary_path, output_file, instance.instance_path
    )

    if not os.path.exists(
        output_file
    ):  # Skip execution if output file already exists (assumed to be complete)
        try:
            process = subprocess.run(
                [run_command], shell=True, capture_output=True, text=True
            )
            if process.returncode != 0:
                _log_error(instance, options, run_command, process=process)
        except subprocess.SubprocessError as e:
            _log_error(instance, options, run_command, error=e)

    return instance, exec_id


def _log_error(
    instance: Instance,
    options: ExecutionOptions,
    run_command: str,
    process=None,
    error=None,
):
    error_file = os.path.join(options.output_folder, "errors.txt")
    with open(error_file, "a") as f:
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
        f"Failed to execute {exec.instance.name}: {str(error)}. "
        f"Check {error_file} for details."
    )


def setup_executions(options: list[ExecutionOptions]):
    """Setup the execution and return the list of execution items"""
    build_project()

    for option in options:
        makedirs(option.output_folder, exist_ok=True)
        save_git_commit_hash(option.output_folder)
        with open(os.path.join(option.output_folder, "options.txt"), "w") as f:
            print(option.__dict__, file=f)


if __name__ == "__main__":
    main()
