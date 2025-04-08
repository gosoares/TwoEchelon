from dash import Input, Output, State, callback, ctx, dcc, html, no_update
from data.solution_data_repository import SolutionDataRepository
from models.solution_data import SolutionHistoryItem
from models.solution_identifier import SolutionIdentifier

from ..store_ids import (
    ONLY_IMPROVED_VALUE,
    SELECTED_INSTANCE_STORE,
    SELECTED_SOLUTION_INDEX_STORE,
    SOLUTION_DATA_ID_VALUE,
)


class IterationSlider(html.Div):

    def __init__(self):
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
                        dcc.Checklist(
                            id=ONLY_IMPROVED_VALUE,
                            options=[
                                {
                                    "label": "Only improved",
                                    "value": "improved",
                                }
                            ],
                            value=[],
                            persistence=True,
                            persistence_type="session",
                            className="checkbox-container custom-checklist",
                        ),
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


# Update slider when solutions change
@callback(
    Output("sol-it-slider", "max"),
    Output("sol-it-slider", "marks"),
    Output("sol-it-slider", "value"),
    Output("sol-it-slider", "disabled"),
    Output("iteration-slider", "hidden"),
    Input(SOLUTION_DATA_ID_VALUE, "value"),
    Input(ONLY_IMPROVED_VALUE, "value"),
    State(SELECTED_INSTANCE_STORE, "data"),
    prevent_initial_call=True,
)
def update_slider(
    solution_id: str | None, only_improved: list[str], instance_data: dict | None
):
    """Update the slider and visibility based on the selected instance."""
    if solution_id is None or instance_data is None:
        # No solution selected or instance data missing
        return None, None, None, True, True

    solution_data = SolutionDataRepository.get(
        instance_data["set"], instance_data["name"], solution_id
    )
    solutions = (
        solution_data.only_improved
        if "improved" in only_improved
        else solution_data.solutions
    )

    max_iterations = solutions[-1].iteration
    if solutions[-1].from_sp():
        max_iterations = solutions[-2].iteration + 1 if len(solutions) > 1 else 1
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
    else:
        slider_marks[max_iterations]["label"] = str(max_iterations)

    # select the iteration of the solution with the lowest cost
    selected_iteration = SolutionHistoryItem.select_min_cost(solutions).iteration
    if selected_iteration == -1:
        selected_iteration = max_iterations

    return (
        max_iterations,
        slider_marks,
        selected_iteration,
        False,
        len(solutions) <= 1,  # hide if only one solution
    )


# update the selected solution and iteration display when the slider value changes
@callback(
    Output(SELECTED_SOLUTION_INDEX_STORE, "data", allow_duplicate=True),
    Output("iteration-display", "children", allow_duplicate=True),
    Input("sol-it-slider", "value"),
    State("sol-it-slider", "marks"),
    State(SOLUTION_DATA_ID_VALUE, "value"),
    State(SELECTED_INSTANCE_STORE, "data"),
    prevent_initial_call=True,
)
def update_figure(
    selected_iteration: int,
    marks: dict | None,
    solution_id: str | None,
    instance_id: dict,
):
    """Update the selected solution and iteration display."""

    if not marks or not solution_id or not instance_id:
        return None, None  # Not enough info

    solution_data = SolutionDataRepository.get(
        instance_id["set"], instance_id["name"], solution_id
    )

    if selected_iteration == -1 or marks[str(selected_iteration)]["label"] == "SP":
        selected_sol_index = len(solution_data.solutions) - 1
        selected_iteration = "SP"
    else:
        selected_sol_index = next(
            i
            for i, x in enumerate(solution_data.solutions)
            if x.iteration == selected_iteration
        )

    return selected_sol_index, f"Iteration: {selected_iteration}"


# Add callback for navigation buttons
@callback(
    Output("sol-it-slider", "value", allow_duplicate=True),
    Input("prev-solution", "n_clicks"),
    Input("next-solution", "n_clicks"),
    State("sol-it-slider", "value"),
    State("sol-it-slider", "marks"),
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
