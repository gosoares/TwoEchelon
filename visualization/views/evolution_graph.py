"""Evolution graph component for visualizing solution cost over time."""

from typing import List, Tuple

import dash
import plotly.graph_objects as go
from dash import Dash, Input, Output, State, dcc, html, no_update
from models.solution_data import SolutionData


class EvolutionGraph(html.Div):
    def __init__(
        self, app: Dash, solution_data_store: str, selected_solution_store: str
    ):
        """Initialize the evolution graph component."""

        super().__init__(
            [
                dcc.Store(id="evolution-graph-visible", data=False),
                html.Div(
                    html.Div(
                        [
                            html.Button(
                                "◄",
                                id="prev-solution",
                                style={
                                    "backgroundColor": "#3b82f6",
                                    "color": "white",
                                    "border": "none",
                                    "borderRadius": "4px",
                                    "padding": "8px 16px",
                                    "cursor": "pointer",
                                    "marginRight": "10px",
                                    "transform": "translateY(-12px)",  # Align with slider bar
                                },
                            ),
                            html.Div(
                                dcc.Slider(
                                    id="sol-evo-slider",
                                    min=0,
                                    max=100,
                                    step=None,
                                    disabled=True,
                                    marks=None,
                                    tooltip={
                                        "always_visible": True,
                                        "template": "Iteration: {value}",
                                        "placement": "top",
                                    },
                                    updatemode="drag",
                                    className="custom-slider",
                                ),
                                style={
                                    "flex": 1,
                                    "paddingTop": "8px",  # Reduced top padding
                                    "paddingBottom": "20px",  # Increased bottom padding for marks
                                },
                            ),
                            html.Button(
                                "►",
                                id="next-solution",
                                style={
                                    "backgroundColor": "#3b82f6",
                                    "color": "white",
                                    "border": "none",
                                    "borderRadius": "4px",
                                    "padding": "8px 16px",
                                    "cursor": "pointer",
                                    "marginLeft": "10px",
                                    "transform": "translateY(-12px)",  # Align with slider bar
                                },
                            ),
                        ],
                        style={
                            "width": "95%",
                            "margin": "20px auto",
                            "display": "flex",
                            "alignItems": "center",
                            "justifyContent": "center",
                            "gap": "10px",
                            "minHeight": "60px",  # Ensure consistent height with marks
                        },
                    ),
                ),
                dcc.Graph(id="sol-evo-graph"),
            ],
            id="evolution-graph-container",
            style={
                "marginTop": "20px",
                "padding": "20px",
                "borderRadius": "12px",
                "backgroundColor": "#f0f9ff",
                "border": "1px solid #bae6fd",
                "color": "#0c4a6e",
                "fontSize": "16px",
                "display": "none",
            },
        )

        # Update visibility and slider when solution data changes
        @app.callback(
            [
                Output("evolution-graph-container", "style"),
                Output("sol-evo-slider", "max"),
                Output("sol-evo-slider", "marks"),
                Output("sol-evo-slider", "value"),
                Output("sol-evo-slider", "disabled"),
            ],
            Input(solution_data_store, "data"),
            State("evolution-graph-container", "style"),
            State("sol-evo-slider", "value"),
            prevent_initial_call=True,
        )
        def update_slider(
            solution_data_dict: dict, style: dict, current_value: int | None
        ):
            """Update the slider and visibility based on the selected instance."""
            if not solution_data_dict:
                style["display"] = "none"
                return style, no_update, no_update, no_update, no_update

            solution_data = SolutionData.from_dict(solution_data_dict)

            max_iterations = solution_data.params.max_iterations + 1
            iterations = [s.iteration for s in solution_data.ils_solutions]
            n_labels = min(9, len(iterations))  # Show at most 8 labels
            step = max(1, (len(iterations) + 1) // (n_labels - 1))

            # Create marks for all iterations with selective labeling
            slider_marks = {
                it: {
                    "label": (
                        str(it)
                        if (i == 1 or i % step == 0) and (max_iterations - it) > step
                        else ""
                    ),
                    "style": {
                        "fontSize": "11px",
                        "color": "#4b5563",
                        "marginTop": "8px",
                    },
                }
                for i, it in enumerate(iterations, 1)
            }

            # Add special point mark
            slider_marks[max_iterations] = {
                "label": "SP",
                "style": {
                    "fontSize": "11px",
                    "marginTop": "8px",
                    "color": "#059669",
                    "fontWeight": "500",
                },
            }
            style["display"] = "block"
            return (
                style,
                max_iterations,
                slider_marks,
                max_iterations,
                False,
            )

        # Update graph when slider value changes
        @app.callback(
            [
                Output("sol-evo-graph", "figure"),
                Output(selected_solution_store, "data"),
            ],
            Input("sol-evo-slider", "value"),
            State("sol-evo-graph", "figure"),
            State(solution_data_store, "data"),
            prevent_initial_call=True,
        )
        def update_figure(
            selected_iteration: int, figure: go.Figure, solution_data_dict: dict
        ):
            if not solution_data_dict:
                return no_update, no_update

            solution_data = SolutionData.from_dict(solution_data_dict)
            solution_index = (
                len(solution_data.ils_solutions)
                if selected_iteration == solution_data.params.max_iterations + 1
                or selected_iteration == 0
                else next(
                    i
                    for i, x in enumerate(solution_data.ils_solutions)
                    if x.iteration == selected_iteration
                )
            )

            if not figure or not isinstance(figure, EvolutionGraphFig):
                figure = EvolutionGraphFig(solution_data)
            figure.update_selected_marker(solution_index)
            return figure, solution_index

        # Add callback for graph clicks
        @app.callback(
            Output("sol-evo-slider", "value", allow_duplicate=True),
            Input("sol-evo-graph", "clickData"),
            State(solution_data_store, "data"),
            prevent_initial_call=True,
        )
        def handle_graph_click(click_data, solution_data_dict):
            if not click_data or not solution_data_dict:
                return no_update

            solution_data = SolutionData.from_dict(solution_data_dict)
            clicked_point = click_data["points"][0]
            point_index = clicked_point["pointIndex"]

            # Handle special point click
            if point_index == len(solution_data.ils_solutions):
                return solution_data.params.max_iterations + 1

            # Handle regular solution click
            return solution_data.ils_solutions[point_index].iteration

        # Add callback for navigation buttons and keyboard events
        @app.callback(
            Output("sol-evo-slider", "value", allow_duplicate=True),
            [Input("prev-solution", "n_clicks"), Input("next-solution", "n_clicks")],
            [State("sol-evo-slider", "value"), State("sol-evo-slider", "marks")],
            prevent_initial_call=True,
        )
        def handle_navigation(prev_clicks, next_clicks, current_value, marks):
            if not marks or current_value is None:
                return no_update

            triggered = dash.callback_context.triggered
            if not triggered:
                return no_update

            trigger_id = triggered[0]["prop_id"].split(".")[0]

            mark_values = sorted(
                [int(x) if x.isdigit() else len(marks) - 1 for x in marks.keys()]
            )
            current_idx = mark_values.index(current_value)

            if trigger_id == "prev-solution":
                new_idx = max(0, current_idx - 1)
            elif trigger_id == "next-solution":
                new_idx = min(len(mark_values) - 1, current_idx + 1)
            else:
                return no_update

            return mark_values[new_idx]


class EvolutionGraphFig(go.Figure):
    """Visualizes the evolution of solution cost over time."""

    def __init__(self, solution_data: SolutionData):
        """Initialize the evolution graph."""
        super().__init__()
        self._solution_data = solution_data
        self._n_markers = len(solution_data.ils_solutions) + 1

        """Set up the initial graph layout and traces."""
        self.update_layout(clickmode="event")  # Enable click events
        # Extract data points including final solution
        times, costs, iterations = self._get_data_points()

        # Calculate x-axis padding
        time_range = times[-1] - times[0]
        padding = time_range * 0.05  # 5% padding

        # calculate y-axis padding
        min_cost, max_cost = min(costs), max(costs)
        cost_padding = (max_cost - min_cost) * 0.05  # 5% padding

        # Add cost evolution line
        self.add_trace(
            go.Scatter(
                x=times,
                y=costs,
                mode="lines+markers",
                name="Cost Evolution",
                line=self.STYLE["cost_line"],
                hovertemplate="Time: %{x:.2f}s<br>"
                "Cost: %{y:.2f}<br>"
                "Iteration: %{customdata}<extra></extra>",
                customdata=iterations,
            )
        )

        # Configure layout with adjusted axis ranges and slider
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
                "range": [times[0] - padding, times[-1] + padding],
            },
            yaxis={
                "title": "Solution Cost",
                "gridcolor": "#e5e7eb",
                "zerolinecolor": "#d1d5db",
                "range": [min_cost - cost_padding, max_cost + cost_padding],
            },
            plot_bgcolor="white",
            paper_bgcolor="white",
            hovermode="closest",
            clickmode="event",
            margin={"t": 50, "b": 100, "l": 50, "r": 50},
            legend={
                "yanchor": "top",
                "y": 0.99,
                "xanchor": "left",
                "x": 0.01,
            },
        )

        # Add a shape to highlight the best solution
        best_cost = round(solution_data.solution.cost, 2)
        self.add_hline(
            y=best_cost,
            line={"color": "#059669", "width": 1, "dash": "dash"},
            annotation={
                "text": f"Best: {best_cost:.2f}",
                "align": "right",
                "yshift": 10,
                "font": {"color": "#059669"},
            },
        )

    def update_selected_marker(self, index: int):
        marker_colors = []
        marker_symbols = []
        marker_sizes = []
        for i in range(self._n_markers):
            if i == index:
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

    def _get_data_points(self) -> Tuple[List[float], List[float], List[int]]:
        """Extract time and cost data points from solution data.

        Returns:
            Tuple containing:
            - List of times in seconds
            - List of solution costs
            - List of iteration numbers
        """
        times = [s.time / 1000 for s in self._solution_data.ils_solutions]
        costs = [round(s.solution.cost, 2) for s in self._solution_data.ils_solutions]
        iterations = [s.iteration for s in self._solution_data.ils_solutions]
        times.append(self._solution_data.execution_time / 1000)
        costs.append(round(self._solution_data.solution.cost, 2))
        iterations.append("SP")
        return times, costs, iterations

    STYLE = {
        "cost_line": {
            "color": "#2563eb",
            "width": 2,
        },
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
