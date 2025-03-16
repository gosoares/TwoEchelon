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
    option = ExecutionOptions(args.output_folder, nb_executions=args.executions)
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
    """Execute all items using n_threads."""
    with concurrent.futures.ThreadPoolExecutor(max_workers=n_threads) as executor:
        results = (
            ParallelExecutionPrinter(exec_options, instances)
            if use_parallel
            else ExecutionPrinter(exec_options, instances)
        )

        execs = [
            (instance, options, i)
            for options in exec_options
            for instance in instances
            for i in range(options.nb_executions)
        ]

        for result in executor.map(lambda x: execute_instance(*x), execs):
            try:
                results.notify(*result)
            except Exception as e:
                print(f"\nError during execution: {str(e)}")


class ExecutionPrinter:
    def __init__(
        self,
        exec_options: list[ExecutionOptions],
        instances: list[Instance],
        print_to_terminal: bool = True,
    ):
        # results[(instance, options)] = [(time, cost)...]
        self.results: dict[
            tuple[ExecutionOptions, Instance], list[tuple[int, float]]
        ] = {
            (options, instance): []
            for options in exec_options
            for instance in instances
        }
        self.print_to_terminal = print_to_terminal

        header = "{:<25} | {:>10} | {:>10} | {:>9} | {:>10} | {:>9} | {:>8}".format(
            "Instance",
            "BKS",
            "Best Sol",
            "Best Gap",
            "Avg Sol",
            "Avg Gap",
            "Time(ms)",
        )

        if self.print_to_terminal:
            print("\r" + header)

        # Create summary file with header
        for options in exec_options:
            summary_file = os.path.join(options.output_folder, "summary.txt")
            with open(summary_file, "w") as f:
                f.write(header + "\n")

    def notify(self, instance: Instance, options: ExecutionOptions, exec_id: int):
        """Notify the completion of a execution"""
        output_file = get_output_file(instance, options, exec_id)
        if not os.path.exists(output_file):
            raise FileNotFoundError(f"Output file {output_file} not found.")

        with open(output_file, "r") as f:
            time = None
            cost = None
            for line in f:
                if line.startswith("TIME"):
                    time = int(line.split()[1])
                elif line.startswith("COST"):
                    cost = float(line.split()[1])
                    break

            if time is None or cost is None:
                raise ValueError(f"Invalid output file format: {output_file}")

            key = (options, instance)
            self.results[key].append((time, cost))

            times, costs = zip(*self.results[key])
            best_cost = min(costs)
            avg_cost = sum(costs) / len(costs)
            best_gap = (round(best_cost, 2) - instance.bks) / instance.bks * 100
            avg_gap = (round(avg_cost, 2) - instance.bks) / instance.bks * 100

            best_gap_str = " " if abs(best_gap) < 1e-2 else f"{best_gap:.2f}%"
            avg_gap_str = " " if abs(avg_gap) < 1e-2 else f"{avg_gap:.2f}%"
            result_line = "{:<25} | {:>10.2f} | {:>10.2f} | {:>9} | {:>10.2f} | {:>9} | {:>8d}".format(
                f"{instance.set}/{instance.name}",
                instance.bks,
                best_cost,
                best_gap_str,
                avg_cost,
                avg_gap_str,
                int(sum(times) / len(times)),
            )

            nb_executed = len(self.results[key])
            finished_instance = (
                nb_executed == options.nb_executions
            )  # whether all executions of that instance are finished

            if self.print_to_terminal:
                print(
                    f"\r{result_line}",
                    end=(
                        "                         \n"
                        if finished_instance
                        else f"  {nb_executed}/{options.nb_executions}"
                    ),
                    flush=True,
                )

            # Write header to all output folders summary files
            if finished_instance:
                summary_file = os.path.join(options.output_folder, "summary.txt")
                with open(summary_file, "a") as f:
                    f.write(result_line + "\n")


class ParallelExecutionPrinter:
    def __init__(
        self,
        exec_options: list[ExecutionOptions],
        instances: list[Instance],
    ):
        self.file_printer = ExecutionPrinter(exec_options, instances, False)
        self.current_element = 0
        self.total_elements = sum(
            options.nb_executions * len(instances) for options in exec_options
        )
        self.start_time = time.time()
        self.cpu_count = cpu_count()

        print("\r Executed  |   Time   |  Load   | Last Instance")

    def notify(self, instance: Instance, options: ExecutionOptions, exec_id: int):
        """Notify the completion of a execution"""
        self.file_printer.notify(instance, options, exec_id)

        self.current_element += 1
        current_time = time.time() - self.start_time

        print(
            "\r {:4d}/{:4d} | {:02d}:{:02d}:{:02d} | {:2.2f}/{:<2d} | {}".format(
                self.current_element,
                self.total_elements,
                int(current_time / 3600),
                int(current_time / 60 % 60),
                int(current_time % 60),
                getloadavg()[0],
                self.cpu_count,
                f"{instance.set}/{instance.name}  ({exec_id+1}/{options.nb_executions})",
            ),
            end="                              ",
            flush=True,
        )


def execute_instance(instance: Instance, options: ExecutionOptions, exec_id: int):
    """Execute the instance and save the output."""

    output_file = get_output_file(instance, options, exec_id)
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

    return instance, options, exec_id


def get_output_file(instance: Instance, options: ExecutionOptions, exec_id: int) -> str:
    """Get the output file for the execution."""
    return os.path.join(
        options.output_folder, instance.set, f"{instance.name}_{exec_id}.sol"
    )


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
        f"Failed to execute {instance.name}: {str(error)}. "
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
