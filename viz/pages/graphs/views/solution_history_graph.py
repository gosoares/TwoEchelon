import plotly.graph_objects as go
from dash import Input, Output, State, callback, dcc, no_update, html
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
from models.bks import BKS
from models.solution_data import SolutionHistoryItem
from models.selected_instance import SelectedInstance
from pages.graphs.views.iteration_selector import IterationSelector
import dash_mantine_components as dmc

from store_ids import (
    SELECTED_INSTANCE_STORE,
    SELECTED_SOLUTION_INDEX_STORE,
    COLOR_SCHEME_STORE,
)


class SolutionHistoryGraph(html.Div):
    class ids:
        graph = {
            "type": "graph",
            "index": "solution-history",
        }

    def __init__(self):
        """Initialize the history graph component."""
        super().__init__(
            id="sol-history-graph-container",
            hidden=True,
            style={"width": "100%", "height": "min(calc(100vw * 0.6), 500px)"},
            children=dmc.Card(
                withBorder=True,
                p=0,
                children=dcc.Graph(
                    id=self.ids.graph,
                    config={
                        "displayModeBar": True,
                        "scrollZoom": False,
                        "modeBarButtonsToAdd": [
                            "drawopenpath",
                            "eraseshape",
                        ],
                    },
                    style={"width": "100%", "height": "100%"},
                ),
                h="100%",
                w="100%",
            ),
        )

    # Update graph when selected solution changes
    @callback(
        Output(ids.graph, "figure"),
        Output("sol-history-graph-container", "hidden"),
        Input(SELECTED_SOLUTION_INDEX_STORE, "data"),
        State(SELECTED_INSTANCE_STORE, "data"),
        State(IterationSelector.ids.only_improved_checkbox, "checked"),
        State(COLOR_SCHEME_STORE, "data"),
        prevent_initial_call=True,
    )
    def update_figure(
        sol_index: int,
        selected_instance: dict,
        only_improved: bool,
        color_scheme: str,
    ):
        if sol_index is None:
            return None, True  # Not enough info

        selected_instance = SelectedInstance.from_dict(selected_instance)
        solution_data = SolutionDataRepository.get_selected(selected_instance)
        if len(solution_data.solutions) <= 1:
            # hide the graph if only one solution
            return None, True

        bks = InstanceRepository.bks(selected_instance.set, selected_instance.name)

        to_show = (
            solution_data.get_only_improved()
            if only_improved
            else dict(enumerate(solution_data.solutions))
        )

        return SolutionHistoryFig(to_show, sol_index, bks, color_scheme), False

    # Add callback for graph clicks
    @callback(
        Output(IterationSelector.ids.slider, "value", allow_duplicate=True),
        Input(ids.graph, "clickData"),
        prevent_initial_call=True,
    )
    def handle_graph_click(click_data: dict):
        if not click_data:
            return no_update  # Not enough info

        clicked_point = click_data["points"][0]
        iteration = clicked_point["customdata"][1]  # Get iteration from custom data
        return iteration  # Update the slider value to the clicked iteration


class SolutionHistoryFig(go.Figure):
    """Visualizes the history of solution cost over time."""

    def __init__(
        self,
        solutions: dict[int, SolutionHistoryItem],
        selected_solution_index: int,
        bks: BKS | None,
        color_scheme: str,
    ):
        super().__init__()
        # Extract data points including final solution
        times = [s.time / 1000 for s in solutions.values()]
        costs = [round(s.solution.cost, 2) for s in solutions.values()]
        data = [  # label and iteration
            (i + 1 if not s.from_sp() else "SP", i + 1) for i, s in solutions.items()
        ]

        # Calculate axis padding
        time_range = times[-1] - times[0]
        padding = time_range * 0.05  # 5% padding
        min_cost, max_cost = min(costs), max(costs)
        if bks:
            min_cost = min(min_cost, bks.value)

        cost_padding = max(max_cost - min_cost, 1) * 0.05  # 5% padding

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
                    "Iteration: %{customdata[0]}<extra></extra>"
                ),
                customdata=data,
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
                "range": [times[0] - padding, times[-1] + padding],
            },
            yaxis={
                "range": [min_cost - cost_padding, max_cost + cost_padding],
            },
            hovermode="closest",
            clickmode="event",
            margin={"t": 50, "b": 50, "l": 50, "r": 20},
            legend={
                "yanchor": "top",
                "y": 0.99,
                "xanchor": "left",
                "x": 0.01,
                "font": {"size": 12},
            },
            autosize=True,
            template="mantine_light" if color_scheme == "light" else "mantine_dark",
        )

        # Add best solution line
        best_cost = round(min(s.solution.cost for s in solutions.values()), 2)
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
        for i in solutions.keys():
            if i == selected_solution_index:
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
