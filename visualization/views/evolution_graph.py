"""Evolution graph component for visualizing solution cost over time."""

from typing import List, Tuple

import plotly.graph_objects as go
from models.solution_data import SolutionData


class EvolutionGraph(go.Figure):
    """Visualizes the evolution of solution cost over time."""

    def __init__(self, solution_data: SolutionData):
        """Initialize the evolution graph."""
        super().__init__()
        self._solution_data = solution_data

        """Set up the initial graph layout and traces."""
        # Extract data points including final solution
        times, costs, iterations = self._get_data_points()

        # Calculate x-axis padding
        time_range = max(times) - min(times)
        padding = time_range * 0.05  # 5% padding
        x_min = min(times) - padding
        x_max = max(times) + padding

        marker_colors = ["#6b7280"] * (len(times) - 1)
        marker_symbols = ["circle"] * (len(times) - 1)
        marker_colors.append("#059669")  # Final solution marker color
        marker_symbols.append("star")  # Final solution marker symbol

        # Add cost evolution line
        self.add_trace(
            go.Scatter(
                x=times,
                y=costs,
                mode="lines+markers",
                marker={"symbol": marker_symbols, "color": marker_colors, "size": 8},
                name="Cost Evolution",
                line=self.STYLE["cost_line"],
                hovertemplate="Time: %{x:.2f}s<br>"
                "Cost: %{y:.2f}<br>"
                "Iteration: %{customdata}<extra></extra>",
                customdata=iterations,
            )
        )

        # Configure layout with adjusted axis ranges
        self.update_layout(
            title={
                "text": "Solution Evolution",
                "x": 0.5,
                "xanchor": "center",
                "yanchor": "top",
                "font": {"size": 20},
            },
            xaxis={
                "title": "Time (seconds)",
                "gridcolor": "#e5e7eb",
                "zerolinecolor": "#d1d5db",
                "range": [x_min, x_max],
            },
            yaxis={
                "title": "Solution Cost",
                "gridcolor": "#e5e7eb",
                "zerolinecolor": "#d1d5db",
            },
            plot_bgcolor="white",
            paper_bgcolor="white",
            hovermode="closest",
            margin={"t": 50, "b": 50, "l": 50, "r": 50},
            showlegend=True,
            legend={
                "yanchor": "top",
                "y": 0.99,
                "xanchor": "left",
                "x": 0.01,
            },
        )

        # Add a shape to highlight the best solution
        self.add_hline(
            y=solution_data.solution.cost,
            line={"color": "#059669", "width": 1, "dash": "dash"},
            annotation={
                "text": f"Best: {solution_data.solution.cost:.2f}",
                "align": "right",
                "yshift": 10,
                "font": {"color": "#059669"},
            },
        )

    def _get_data_points(self) -> Tuple[List[float], List[float], List[int]]:
        """Extract time and cost data points from solution data.

        Returns:
            Tuple containing:
            - List of times in seconds
            - List of solution costs
            - List of iteration numbers
        """
        times = [s.time / 1000 for s in self._solution_data.ils_solutions]
        costs = [s.solution.cost for s in self._solution_data.ils_solutions]
        iterations = [s.iteration for s in self._solution_data.ils_solutions]
        times.append(self._solution_data.execution_time / 1000)
        costs.append(self._solution_data.solution.cost)
        iterations.append("SP")
        return times, costs, iterations

    STYLE = {
        "cost_line": {
            "color": "#2563eb",
            "width": 2,
        },
        "best_marker": {
            "color": "#059669",
            "size": 12,
            "symbol": "star",
        },
        "selected_marker": {
            "color": "#dc2626",
            "size": 10,
            "symbol": "circle",
        },
        "unselected_marker": {
            "color": "#6b7280",
            "size": 8,
            "symbol": "circle",
        },
    }
