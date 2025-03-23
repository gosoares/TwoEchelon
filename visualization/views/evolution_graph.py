"""Evolution graph component for visualizing solution cost over time."""

from typing import List, Tuple

import dash
import plotly.graph_objects as go
from dash import Dash, Input, Output, State, dcc, html, no_update
from models.solution_data import IlsImprovedSolution, SolutionData


class EvolutionGraph(html.Div):
    def __init__(
        self, app: Dash, solution_data_store: str, selected_solution_store: str
    ):
        """Initialize the evolution graph component."""

        super().__init__(
            [
                html.Div(
                    [
                        dcc.Store(id="evolution-graph-solutions", data=[]),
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
                        html.Div(
                            [
                                dcc.Checklist(
                                    id="only-improved-checkbox",
                                    options=[
                                        {"label": "Only improved", "value": "improved"}
                                    ],
                                    value=[],
                                    className="custom-checklist",
                                    inputStyle={"marginRight": "8px"},
                                    style={
                                        "color": "#2563eb",
                                        "backgroundColor": "rgba(255, 255, 255, 0.8)",
                                        "padding": "4px 8px",
                                        "borderRadius": "4px",
                                        "zIndex": "1000",
                                    },
                                ),
                                dcc.Graph(id="sol-evo-graph"),
                            ],
                            style={"position": "relative"},
                        ),
                    ],
                    style={
                        "marginTop": "20px",
                        "padding": "20px",
                        "borderRadius": "12px",
                        "backgroundColor": "#f0f9ff",
                        "border": "1px solid #bae6fd",
                        "color": "#0c4a6e",
                        "fontSize": "16px",
                    },
                ),
            ],
            id="evolution-graph-container",
            style={"display": "none"},
        )

        ##### Callbacks #####

        # Update evo solutions when solution_data or only_improved changes
        @app.callback(
            Output("evolution-graph-solutions", "data"),
            Output("evolution-graph-container", "style"),
            Input(solution_data_store, "data"),
            Input("only-improved-checkbox", "value"),
        )
        def update_evo_solutions(solution_data_dict: dict, only_improved: list):
            """Update the solutions for the evolution graph."""
            if not solution_data_dict:
                return [], dict(display="none")
            solution_data = SolutionData.from_dict(solution_data_dict)

            # Filter solutions based on the checkbox
            if "improved" in only_improved:
                solutions = []
                best_cost = float("inf")
                for sol in solution_data.ils_solutions:
                    if sol.solution.cost + 1e-6 < best_cost:
                        best_cost = sol.solution.cost
                        solutions.append(sol)

            else:
                solutions = solution_data.ils_solutions.copy()

            solutions.append(  # add the final solution from model
                IlsImprovedSolution(
                    iteration=solution_data.params.max_iterations + 1,
                    time=solution_data.execution_time,
                    solution=solution_data.solution,
                )
            )

            return [s.to_dict() for s in solutions], dict(display="block")

        # Update slider when solutions changes
        @app.callback(
            [
                Output("sol-evo-slider", "max"),
                Output("sol-evo-slider", "marks"),
                Output("sol-evo-slider", "value"),
                Output("sol-evo-slider", "disabled"),
            ],
            Input("evolution-graph-solutions", "data"),
            prevent_initial_call=True,
        )
        def update_slider(solutions_dict: dict):
            """Update the slider and visibility based on the selected instance."""
            if not solutions_dict:
                return no_update, no_update, no_update, no_update

            solutions = [IlsImprovedSolution.from_dict(s) for s in solutions_dict]

            max_iterations = solutions[-1].iteration
            iterations = [s.iteration for s in solutions]
            n_labels = min(9, len(iterations))  # Show at most 9 labels
            step = max(1, len(iterations) // (n_labels - 1))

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
                        "marginTop": "8px",
                        "color": "#4b5563",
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
            return (
                max_iterations,
                slider_marks,
                max_iterations,
                False,
            )

        # Update graph when slider value changes
        @app.callback(
            Output("sol-evo-graph", "figure"),
            Output(selected_solution_store, "data", allow_duplicate=True),
            Input("sol-evo-slider", "value"),
            State("evolution-graph-solutions", "data"),
            prevent_initial_call=True,
        )
        def update_figure(
            selected_iteration: int,
            solutions_dict: dict,
        ):
            if not solutions_dict:
                return no_update, no_update

            solutions = [IlsImprovedSolution.from_dict(s) for s in solutions_dict]
            selected_solution_index = next(
                i for i, x in enumerate(solutions) if x.iteration == selected_iteration
            )

            figure = EvolutionGraphFig(solutions, selected_solution_index)
            return figure, solutions[selected_solution_index].solution.to_dict()

        # Add callback for graph clicks
        @app.callback(
            Output("sol-evo-slider", "value", allow_duplicate=True),
            Input("sol-evo-graph", "clickData"),
            State("evolution-graph-solutions", "data"),
            prevent_initial_call=True,
        )
        def handle_graph_click(click_data, solutions_dict: dict):
            if not click_data or not solutions_dict:
                return no_update

            clicked_point = click_data["points"][0]
            point_index = clicked_point["pointIndex"]

            return solutions_dict[point_index]["iteration"]

        # Add callback for navigation buttons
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

    def __init__(self, solutions: list[IlsImprovedSolution], selected_index: int):
        super().__init__()
        # Extract data points including final solution
        times, costs, iterations = self._get_data_points(solutions)

        # Calculate axis padding
        time_range = times[-1] - times[0]
        padding = time_range * 0.05  # 5% padding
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
        best_cost = round(solutions[-1].solution.cost, 2)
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

        # Add markers for each solution
        marker_colors = []
        marker_symbols = []
        marker_sizes = []
        for i in range(len(solutions)):
            if i == selected_index:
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
        self, solutions: list[IlsImprovedSolution]
    ) -> Tuple[List[float], List[float], List[int]]:
        """Extract time and cost data points from solution data."""
        times = [s.time / 1000 for s in solutions]
        costs = [round(s.solution.cost, 2) for s in solutions]
        iterations = [s.iteration for s in solutions]
        iterations[-1] = "SP"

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
