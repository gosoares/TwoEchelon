import json
import os
import time
from os import cpu_count, getloadavg

from data import ExecutionOptions, Instance, get_output_file


class LogPrinter:
    """Reads from the log file and print more detailed information for each individual execution"""

    def __init__(
        self,
        exec_options: list[ExecutionOptions],
        instances: list[Instance],
        print_to_terminal: bool = True,
    ):
        self.print_to_terminal = print_to_terminal

        header = (
            "{:<25} | {:>10} | {:>10} | {:>10} | {:>9} | {:>9} | {:>9} | {:>9}".format(
                "Instance",
                "BKS",
                "ILS Cost",
                "SP Cost",
                "Gap",
                "ILS Time",
                "SP Time",
                "Total",
            )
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
            data = json.load(f)

            ils_time = data["ils_solutions"][-1]["time"]
            ils_cost = data["ils_solutions"][-1]["solution"]["cost"]
            total_time = data["execution_time"]
            final_cost = data["solution"]["cost"]

            # Calculate SP time as total - ILS time
            sp_time = total_time - ils_time

            # Calculate gap in relation to SP cost
            gap = (round(final_cost, 2) - instance.bks) / instance.bks * 100
            gap_str = " " if abs(gap) < 1e-2 else f"{gap:.2f}%"

            result_line = "{:<25} | {:>10.2f} | {:>10.2f} | {:>10.2f} | {:>9} | {:>9d} | {:>9d} | {:>9d}".format(
                f"{instance.set}/{instance.name}",
                instance.bks,
                ils_cost,
                final_cost,
                gap_str,
                ils_time,
                sp_time,
                total_time,
            )

            if self.print_to_terminal:
                print(f"\r{result_line}")

            # Write to summary file
            summary_file = os.path.join(options.output_folder, "summary.txt")
            with open(summary_file, "a") as f:
                f.write(result_line + "\n")


class ParallelExecutionPrinter:
    """Shows the progress of the parallel execution"""

    def __init__(
        self,
        exec_options: list[ExecutionOptions],
        instances: list[Instance],
        FilePrinterClass=LogPrinter,
    ):
        self.file_printer = FilePrinterClass(exec_options, instances, False)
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


class ExecutionPrinter:
    """Reads from the output file and print the summary of all executions"""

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
            data = json.load(f)
            time = data["execution_time"]
            cost = min(s["solution"]["cost"] for s in data["solutions"])

            key = (options, instance)
            self.results[key].append((time, cost))

            times, costs = zip(*self.results[key])
            best_cost = min(costs)
            avg_cost = sum(costs) / len(costs)
            best_gap = (round(best_cost, 2) - instance.bks) / instance.bks * 100
            avg_gap = (round(avg_cost, 2) - instance.bks) / instance.bks * 100

            best_gap_str = f"{best_gap:.2f}%"
            avg_gap_str = f"{avg_gap:.2f}%"
            result_line = "{:<25} | {:>10.2f} | {:>10.2f} | {:>9} | {:>10.2f} | {:>9} | {:>8d}".format(
                f"{instance.set}/{instance.name}",
                instance.bks,
                best_cost,
                " " if best_gap_str in ("0.00%", "-0.00%") else best_gap_str,
                avg_cost,
                " " if avg_gap_str in ("0.00%", "-0.00%") else avg_gap_str,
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
