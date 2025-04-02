from typing import List, Tuple

import plotly.graph_objects as go
from dash import Dash, Input, Output, State, dcc, html, no_update
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
from models.bks import BKS
from models.solution_data import SolutionHistoryItem


class SolutionHistoryGraph(html.Div):
    def __init__(
        self,
        app: Dash,
        solution_data_name_value: str,
        only_improved_value: str,
        selected_solution_index_store: str,
        instance_store: str,
    ):
        """Initialize the history graph component."""
        super().__init__(
            id="sol-history-graph-container",
            hidden=True,
            children=dcc.Graph(
                id="sol-history-graph",
                config={
                    "displayModeBar": True,
                    "scrollZoom": True,
                    "modeBarButtonsToAdd": [
                        "drawopenpath",
                        "eraseshape",
                    ],
                },
                style={
                    "width": "100%",
                    "height": "min(calc(100vw * 0.6), 500px)",
                    "margin": "0",
                    "padding": "0",
                },
                className="graph-content",
            ),
        )

        ##### Callbacks #####

        # Update graph when selected solution changes
        @app.callback(
            Output("sol-history-graph", "figure"),
            Output("sol-history-graph-container", "hidden"),
            Input(selected_solution_index_store, "data"),
            State(solution_data_name_value, "value"),
            State(only_improved_value, "value"),
            State(instance_store, "data"),
            prevent_initial_call=True,
        )
        def update_figure(
            sol_index: int,
            solution_data_name: str,
            only_improved: list[str],
            instance_id: dict,
        ):
            if sol_index is None or solution_data_name is None:
                return None, True

            solution_data = SolutionDataRepository.get(
                instance_id["set"], instance_id["name"], solution_data_name
            )
            solutions = (
                solution_data.only_improved
                if "improved" in only_improved
                else solution_data.solutions
            )
            selected_solution = solutions[sol_index]
            bks = InstanceRepository.bks(instance_id["set"], instance_id["name"])

            return (
                SolutionHistoryFig(
                    solutions,
                    selected_solution,
                    bks,
                ),
                False,
            )

        # Add callback for graph clicks
        @app.callback(
            Output("sol-it-slider", "value", allow_duplicate=True),
            Input("sol-history-graph", "clickData"),
            State(solution_data_name_value, "value"),
            State(instance_store, "data"),
            State(only_improved_value, "value"),
            prevent_initial_call=True,
        )
        def handle_graph_click(
            click_data: dict,
            solution_data_name: dict,
            instance_id: dict,
            only_improved: list[str],
        ):
            if not click_data or not solution_data_name:
                return no_update, no_update

            clicked_point = click_data["points"][0]
            point_index = clicked_point["pointIndex"]
            solution_data = SolutionDataRepository.get(
                instance_id["set"], instance_id["name"], solution_data_name
            )
            solutions = (
                solution_data.only_improved
                if "improved" in only_improved
                else solution_data.solutions
            )
            iteration = solutions[point_index].iteration

            return iteration


class SolutionHistoryFig(go.Figure):
    """Visualizes the history of solution cost over time."""

    def __init__(
        self,
        solutions: list[SolutionHistoryItem],
        selected_solution: SolutionHistoryItem,
        bks: BKS | None,
    ):
        super().__init__()
        # Extract data points including final solution
        times, costs, iterations = self._get_data_points(solutions)

        # Calculate axis padding
        time_range = times[-1] - times[0]
        padding = time_range * 0.05  # 5% padding
        min_cost, max_cost = min(costs), max(costs)
        if bks:
            min_cost = min(min_cost, bks.value)

        cost_padding = (max_cost - min_cost) * 0.05  # 5% padding

        # Add cost history line
        self.add_trace(
            go.Scatter(
                x=times,
                y=costs,
                mode="lines+markers",
                name="Cost History",
                line=self.STYLE["cost_line"],
                hovertemplate=(
                    "Time: %{x:.2f}s<br>"
                    "Cost: %{y:.2f}<br>"
                    "Iteration: %{customdata}<extra></extra>"
                ),
                customdata=iterations,
            )
        )

        # Configure layout
        self.update_layout(
            title={
                "text": "Solution History",
                "x": 0.5,
                "xanchor": "center",
                "yanchor": "top",
                "font": {"size": 20},
            },
            xaxis={
                "title": {
                    "text": "Time (seconds)",
                    "font": {"size": 14},
                },
                "gridcolor": "#e5e7eb",
                "zerolinecolor": "#d1d5db",
                "range": [times[0] - padding, times[-1] + padding],
            },
            yaxis={
                "gridcolor": "#e5e7eb",
                "zerolinecolor": "#d1d5db",
                "range": [min_cost - cost_padding, max_cost + cost_padding],
            },
            plot_bgcolor="#f8fafc",
            paper_bgcolor="#f8fafc",
            hovermode="closest",
            clickmode="event",
            margin={"t": 50, "b": 50, "l": 50, "r": 20},
            legend={
                "yanchor": "top",
                "y": 0.99,
                "xanchor": "left",
                "x": 0.01,
                "font": {"size": 12},
                "bgcolor": "rgba(255, 255, 255, 0.8)",
            },
            autosize=True,
        )

        # Add best solution line
        best_cost = round(min(s.solution.cost for s in solutions), 2)
        self.add_hline(
            y=best_cost,
            line={"color": "#059669", "width": 1, "dash": "dash"},
            annotation={
                "text": f"Best: {best_cost:.2f}",
                "align": "right",
                "yshift": 10,
                "font": {"color": "#059669", "size": 12},
            },
        )

        # Add BKS/Optimal line if available
        if bks:
            bks_value = round(float(bks.value), 2)
            label = "Optimal" if bks.optimal else "BKS"
            self.add_hline(
                y=bks_value,
                line={"color": "#9333ea", "width": 1, "dash": "dot"},
                annotation={
                    "text": f"{label}: {bks_value:.2f}",
                    "align": "right",
                    "yshift": -20,
                    "font": {"color": "#9333ea", "size": 12},
                },
            )

        # Add markers for each solution
        marker_colors = []
        marker_symbols = []
        marker_sizes = []
        for s in solutions:
            if s.iteration == selected_solution.iteration:
                marker_colors.append(self.STYLE["selected_marker"]["color"])
                marker_symbols.append(self.STYLE["selected_marker"]["symbol"])
                marker_sizes.append(self.STYLE["selected_marker"]["size"])
            else:
                marker_colors.append(self.STYLE["default_marker"]["color"])
                marker_symbols.append(self.STYLE["default_marker"]["symbol"])
                marker_sizes.append(self.STYLE["default_marker"]["size"])

        self.update_traces(
            marker={
                "color": marker_colors,
                "symbol": marker_symbols,
                "size": marker_sizes,
            },
            selector=dict(type="scatter"),
            overwrite=True,
        )

    def _get_data_points(
        self, solutions: list[SolutionHistoryItem]
    ) -> Tuple[List[float], List[float], List[int]]:
        """Extract time and cost data points from solution data."""
        times = [s.time / 1000 for s in solutions]
        costs = [round(s.solution.cost, 2) for s in solutions]
        iterations = [s.iteration if not s.from_sp() else "SP" for s in solutions]
        return times, costs, iterations

    STYLE = {
        "cost_line": {"color": "#2563eb", "width": 2},
        "default_marker": {
            "color": "#6b7280",
            "size": 8,
            "symbol": "circle",
        },
        "selected_marker": {
            "color": "#dc2626",
            "size": 12,
            "symbol": "diamond",
        },
    }
