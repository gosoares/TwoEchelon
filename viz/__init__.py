"""
2ECVRP Solution Visualization Tool

This package provides tools for visualizing Two-Echelon Capacitated Vehicle Routing Problem (2ECVRP) solutions.

Main components:
- Data loading and parsing (.dat and .sol files)
- Solution data model with clear type hints
- Interactive visualization using Plotly
- Extension system for custom overlays

Example usage:
    from visualization.data_loader import load_solution
    from visualization.plotly_viz import PlotlyRenderer

    # Load solution data
    solution = load_solution("instance.dat", "solution.sol")

    # Create visualization
    renderer = PlotlyRenderer(solution)
    fig = renderer.render()

    # Save or display
    fig.write_html("visualization.html")
"""

from .data_loader import load_solution, parse_dat_file, parse_sol_file
from .models import TwoEchelonSolution, VehicleRoute, VehicleSpecs
from .plotly_viz import PlotlyRenderer

__all__ = [
    "VehicleSpecs",
    "VehicleRoute",
    "TwoEchelonSolution",
    "load_solution",
    "parse_dat_file",
    "parse_sol_file",
    "PlotlyRenderer",
]
