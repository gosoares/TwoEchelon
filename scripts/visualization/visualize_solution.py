"""2ECVRP solution visualization script."""

import os
import platform
import sys
import webbrowser
from pathlib import Path
from typing import Tuple

# Add project root to Python path
project_root = Path(__file__).parent.parent.parent
sys.path.append(str(project_root))

try:
    import plotly
except ImportError:
    print("Error: plotly package is required. Install it with:")
    print("pip install plotly")
    sys.exit(1)

from scripts.visualization.data_loader import load_solution
from scripts.visualization.plotly_viz import PlotlyRenderer


def get_chrome_path():
    """Get the Chrome browser path based on the operating system."""
    system = platform.system()
    if system == "Linux":
        chrome_paths = [
            "/usr/bin/google-chrome",
            "/usr/bin/google-chrome-stable",
            "/usr/bin/chromium-browser",
            "/usr/bin/chromium",
        ]
    elif system == "Darwin":  # macOS
        chrome_paths = [
            "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
            "/Applications/Chromium.app/Contents/MacOS/Chromium",
        ]
    elif system == "Windows":
        chrome_paths = [
            r"C:\Program Files\Google\Chrome\Application\chrome.exe",
            r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe",
        ]
    else:
        return None

    # Return the first existing Chrome path
    for path in chrome_paths:
        if os.path.exists(path):
            return path

    return None


def open_in_chrome(file_path: str):
    """Open a file in Chrome browser."""
    chrome_path = get_chrome_path()
    if chrome_path:
        # Register Chrome as a browser
        browser = webbrowser.get(f"{chrome_path} %s")
        browser.open(f"file://{file_path}")
    else:
        print("Warning: Chrome not found, using default browser")
        webbrowser.open(f"file://{file_path}")


def find_dat_file(solution_file: Path) -> Tuple[Path, str, str]:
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

    # Check common instance directories
    instance_dirs = [
        project_root / "instances" / "Set2a",
        project_root / "instances" / "Set2b",
        project_root / "instances" / "Set2c",
        project_root / "instances" / "Set3",
        project_root / "instances" / "Set4a",
        project_root / "instances" / "Set4b",
        project_root / "instances" / "Set5",
        project_root / "instances" / "Set6",
        project_root / "instances" / "Set7",
    ]

    # Try exact match first
    for dir_path in instance_dirs:
        dat_file = dir_path / f"{instance_name}.dat"
        if dat_file.exists():
            set_name = dir_path.name
            return dat_file, set_name, instance_name

    # Check for variations (e.g., with 'b' suffix)
    variations = [f"{instance_name}.dat", f"{instance_name}b.dat"]

    for dir_path in instance_dirs:
        if dir_path.exists():
            # List all .dat files in directory
            dat_files = list(dir_path.glob("*.dat"))

            # Try variations
            for variant in variations:
                dat_file = dir_path / variant
                if dat_file.exists():
                    set_name = dir_path.name
                    return dat_file, set_name, instance_name

            # Try partial match if no exact match found
            base_name = instance_name.lower()
            for dat_file in dat_files:
                if base_name in dat_file.stem.lower():
                    set_name = dir_path.name
                    return dat_file, set_name, dat_file.stem

    # If no file found, provide detailed error
    error_msg = [
        f"Could not find .dat file for instance {instance_name}",
        "Searched in directories:",
    ]
    error_msg.extend(f"- {dir_path}" for dir_path in instance_dirs)
    error_msg.append("\nTried variations:")
    error_msg.extend(f"- {var}" for var in variations)

    raise FileNotFoundError("\n".join(error_msg))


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

        # Open in Chrome browser
        open_in_chrome(str(output_file))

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
