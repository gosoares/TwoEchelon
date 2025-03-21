"""2ECVRP solution visualization script."""

import sys
import webbrowser
from pathlib import Path

from data_loader import load_solution
from plotly_viz import PlotlyRenderer

project_root = Path(__file__).parent.parent.parent


def find_dat_file(solution_file: Path) -> tuple[Path, str, str]:
    """
    Find the corresponding .dat file for a solution file.

    Returns:
        Tuple containing:
        - Path to the .dat file
        - Set name (e.g., 'Set2a')
        - Instance name without set prefix
    """
    # Extract instance name from solution file
    instance_name = solution_file.stem
    if "_" in instance_name:
        instance_name = instance_name.rsplit("_", 1)[0]
    set_name = solution_file.parent.name

    dat_file = project_root / "instances" / set_name / f"{instance_name}.dat"

    if not dat_file.exists():
        raise FileNotFoundError(
            f"Instance {instance_name} not found in {set_name} directory."
        )

    return dat_file, set_name, instance_name


def visualize_solution(solution_path: str):
    """
    Create and display visualization for a solution file.

    Args:
        solution_path: Path to the .sol file
    """
    sol_file = Path(solution_path)
    if not sol_file.exists():
        print(f"Error: Solution file not found: {solution_path}")
        sys.exit(1)

    try:
        # Find corresponding .dat file
        dat_file, set_name, instance_name = find_dat_file(sol_file)

        print(f"Solution file: {sol_file}")
        print(f"Instance file: {dat_file}")
        print(f"Instance: {set_name}/{instance_name}")

        # Load solution
        solution, cost, time = load_solution(str(dat_file), str(sol_file))

        # Validation info
        print("\nValidation:")
        print(f"- Solution cost: {cost:.2f}")
        print(f"- Execution time: {time:.2f}s")
        print(f"- Depot coordinates: {solution.depot}")
        print(f"- Number of satellites: {len(solution.satellites)}")
        print(f"- Number of customers: {len(solution.customers)}")
        print(f"- First echelon routes: {len(solution.first_echelon)}")
        print(f"- Second echelon routes: {len(solution.second_echelon)}")

        # Create visualization
        print("\nCreating visualization...")
        renderer = PlotlyRenderer(solution)
        fig = renderer.render(
            instance_name=f"{set_name}/{instance_name}", cost=cost, time=time
        )

        # Save output
        output_dir = project_root / "out" / "visualization"
        output_dir.mkdir(parents=True, exist_ok=True)
        output_file = output_dir / f"{sol_file.stem}.html"

        fig.write_html(str(output_file), include_plotlyjs="cdn", full_html=True)

        print(f"\nVisualization saved to: {output_file}")

        webbrowser.open(f"file://{output_file}")

    except Exception as e:
        print(f"Error during visualization: {e}", file=sys.stderr)
        raise


def print_usage():
    """Print script usage instructions."""
    print("Usage: python visualize_solution.py <solution_file>")
    print(
        "Example: python visualize_solution.py out/params3/Set2a/E-n22-k4-s6-17_0.sol"
    )


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print_usage()
        sys.exit(1)

    visualize_solution(sys.argv[1])
