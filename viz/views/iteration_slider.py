from dash import Dash, Input, Output, State, ctx, dcc, html, no_update
from models.solution_data import SolutionHistoryItem


class IterationSlider(html.Div):

    def __init__(
        self,
        app: Dash,
        solutions_store: str,
        selected_solution_store: str,
        only_improved_checkbox: dcc.Checklist,
    ):
        """Initialize the IterationSlider component."""

        super().__init__(
            id="iteration-slider",
            hidden=True,
            className="iteration-controls",
            children=[
                # Navigation group
                html.Div(
                    [
                        html.Button(
                            "◄",
                            id="prev-solution",
                            className="nav-button prev-button",
                        ),
                        html.Button(
                            "►",
                            id="next-solution",
                            className="nav-button next-button",
                        ),
                        html.Div(
                            id="iteration-display",
                            className="iteration-display",
                        ),
                        only_improved_checkbox,
                    ],
                    className="nav-group",
                ),
                # Slider
                html.Div(
                    dcc.Slider(
                        id="sol-it-slider",
                        min=0,
                        max=100,
                        step=None,
                        disabled=True,
                        marks=None,
                        tooltip={"always_visible": False},
                        updatemode="drag",
                        className="custom-slider",
                    ),
                    className="slider-container",
                ),
            ],
        )

        ##### Callbacks #####

        # Update slider when solutions change
        @app.callback(
            Output("sol-it-slider", "max"),
            Output("sol-it-slider", "marks"),
            Output("sol-it-slider", "value"),
            Output("sol-it-slider", "disabled"),
            Output("iteration-slider", "hidden"),
            Input(solutions_store, "data"),
            prevent_initial_call=True,
        )
        def update_slider(solutions_dict: dict):
            """Update the slider and visibility based on the selected instance."""
            if not solutions_dict:
                return None, None, None, True, True

            solutions = [SolutionHistoryItem.from_dict(s) for s in solutions_dict]

            max_iterations = solutions[-1].iteration
            if solutions[-1].from_sp():
                max_iterations = (
                    solutions[-2].iteration + 1 if len(solutions) > 1 else 1
                )
            n_labels = min(8, len(solutions))  # Show at most 8 labels
            step = max(1, len(solutions) // n_labels)

            # Create marks with selective labeling
            slider_marks = {
                s.iteration: {
                    "label": (
                        str(s.iteration)
                        if i == 1
                        or i == max_iterations
                        or (i % step == 0 and (max_iterations - s.iteration) > step)
                        else ""
                    ),
                    "style": {"fontSize": 11},
                }
                for i, s in enumerate(solutions, 1)
                if not s.from_sp()
            }

            # Add special point mark
            if solutions[-1].from_sp():
                slider_marks[max_iterations] = {
                    "label": "SP",
                    "style": {
                        "fontSize": 11,
                        "color": "#059669",
                        "fontWeight": "500",
                    },
                }

            # select the iteration of the solution with the lowest cost
            selected_iteration = SolutionHistoryItem.select_min_cost(
                solutions
            ).iteration
            if selected_iteration == -1:
                selected_iteration = max_iterations

            return (
                max_iterations,
                slider_marks,
                selected_iteration,
                False,
                False,
            )

        # update the selected solution and iteration display when the slider value changes
        @app.callback(
            Output(selected_solution_store, "data", allow_duplicate=True),
            Output("iteration-display", "children", allow_duplicate=True),
            Input("sol-it-slider", "value"),
            State("sol-it-slider", "marks"),
            State(solutions_store, "data"),
            prevent_initial_call=True,
        )
        def update_figure(selected_iteration: int, marks: dict, solutions_dict: dict):
            """Update the selected solution and iteration display."""

            if not marks:
                return None, None

            if (
                selected_iteration == -1
                or marks[str(selected_iteration)]["label"] == "SP"
            ):
                selected_sol = solutions_dict[-1]
                selected_iteration = "SP"
            else:
                selected_sol = next(
                    x for x in solutions_dict if x["iteration"] == selected_iteration
                )

            return selected_sol, f"Iteration: {selected_iteration}"

        # Add callback for navigation buttons
        @app.callback(
            Output("sol-it-slider", "value", allow_duplicate=True),
            [Input("prev-solution", "n_clicks"), Input("next-solution", "n_clicks")],
            [State("sol-it-slider", "value"), State("sol-it-slider", "marks")],
            prevent_initial_call=True,
        )
        def handle_navigation(prev_clicks, next_clicks, current_value, marks):
            if not marks or current_value is None:
                return no_update

            mark_values = sorted(
                [int(x) if x.isdigit() else len(marks) - 1 for x in marks.keys()]
            )
            current_idx = mark_values.index(current_value)

            if ctx.triggered_id == "prev-solution":
                new_idx = max(0, current_idx - 1)
            elif ctx.triggered_id == "next-solution":
                new_idx = min(len(mark_values) - 1, current_idx + 1)
            else:
                return no_update

            return mark_values[new_idx]
