from dash import Input, Output, State, callback, ctx, html, no_update
from data.solution_data_repository import SolutionDataRepository
from models.selected_instance import SelectedInstance
import dash_mantine_components as dmc
from dash_iconify import DashIconify

from store_ids import SELECTED_INSTANCE_STORE


class IterationSelector(html.Div):
    class ids:
        slider = {
            "component": "iteration-selector",
            "subcomponent": "slider",
        }
        only_improved_checkbox = {
            "component": "iteration-slider",
            "subcomponent": "only_improved_checkbox",
        }

    def __init__(self, selected_instance: SelectedInstance):
        marks, selected, max_value, should_hide = IterationSelector._get_marks(
            selected_instance
        )
        label = self._get_label(marks, selected)

        controls = dmc.Group(
            children=[
                dmc.ActionIcon(
                    id="prev-solution-btn",
                    children=DashIconify(
                        icon="material-symbols:chevron-left", width=26
                    ),
                    size="xl",
                ),
                dmc.ActionIcon(
                    id="next-solution-btn",
                    children=DashIconify(
                        icon="material-symbols:chevron-right",
                        width=26,
                    ),
                    size="xl",
                ),
                dmc.Text(
                    id="iteration-label",
                    children=label,
                    fw=600,
                    c="indigo",
                ),
            ]
        )

        only_improved_check = dmc.CheckboxCard(
            id=self.ids.only_improved_checkbox,
            px="xs",
            py=3,
            w="auto",
            children=dmc.Group(
                [
                    dmc.CheckboxIndicator(),
                    dmc.Text("Only Improved", c="indigo"),
                ]
            ),
        )

        slider = dmc.Slider(
            id=self.ids.slider,
            marks=marks,
            value=selected,
            min=1,
            max=max_value,
            restrictToMarks=True,
            label=None,
            mx="md",
            mb="lg",
        )

        super().__init__(
            children=dmc.Card(
                withBorder=True,
                children=dmc.Stack(
                    children=[
                        dmc.Group(
                            justify="space-between",
                            children=[
                                controls,
                                only_improved_check,
                            ],
                        ),
                        slider,
                    ],
                ),
            ),
            id="iteration-selector-container",
            hidden=should_hide,
        )

    @staticmethod
    def _get_marks(
        selected_instance: SelectedInstance, only_improved: bool = False
    ) -> tuple[dict, int]:
        solution_data = SolutionDataRepository.get_selected(selected_instance)

        if only_improved:
            solutions = solution_data.get_only_improved()
            selected_index = solution_data.get_best_index(solutions)
            solutions = list(solutions.items())
        else:
            solutions = list(enumerate(solution_data.solutions))
            selected_index = solution_data.get_best_sol_index()

        n_labels = min(8, len(solutions))  # Show at most 8 labels
        step = max(1, len(solutions) // n_labels)

        # Create marks with selective labeling
        marks = []
        for i, s in solutions:
            label = "SP" if s.from_sp() else str(i + 1)
            show_label = (
                i == 0
                or i == solutions[-1][0]
                or ((i + 1) % step == 0 and (len(solutions) - i) > step)
            )
            marks.append(
                {
                    "value": i + 1,
                    "label": label if show_label else "",
                    "real_label": label,
                }
            )

        selected_iteration = selected_index + 1
        max_value = solutions[-1][0] + 1
        should_hide = len(solution_data.solutions) <= 1
        return marks, selected_iteration, max_value, should_hide

    @staticmethod
    def _get_label(marks: list[dict], selected_iteration: str) -> str:
        """Get the label for the selected iteration."""
        si = int(selected_iteration)
        label = next(m["real_label"] for m in marks if m["value"] == si)
        return f"Iteration: {label}"

    # Update slider when solutions change
    @callback(
        Output(ids.slider, "marks"),
        Output(ids.slider, "value"),
        Output(ids.slider, "max"),
        Output("iteration-selector-container", "hidden"),
        Input(SELECTED_INSTANCE_STORE, "data"),
        Input(ids.only_improved_checkbox, "checked"),
        prevent_initial_call=True,
    )
    def update_slider(selected_instance: dict, only_improved: bool):
        """Update the slider and visibility based on the selected instance."""
        selected_instance = SelectedInstance.from_dict(selected_instance)
        return IterationSelector._get_marks(selected_instance, only_improved)

    @callback(
        Output("iteration-label", "children", allow_duplicate=True),
        Input(ids.slider, "value"),
        State(ids.slider, "marks"),
        prevent_initial_call=True,
    )
    def update_label(selected_iteration: int, marks: dict):
        """Update iteration label"""
        return IterationSelector._get_label(marks, selected_iteration)

    # Add callback for navigation buttons
    @callback(
        Output(ids.slider, "value", allow_duplicate=True),
        Input("prev-solution-btn", "n_clicks"),
        Input("next-solution-btn", "n_clicks"),
        State(ids.slider, "value"),
        State(ids.slider, "marks"),
        prevent_initial_call=True,
    )
    def handle_navigation(_, __, current_value: int, marks: list[dict]):
        idx = next(i for i, m in enumerate(marks) if m["value"] == current_value)
        if ctx.triggered_id == "prev-solution-btn":
            return marks[idx - 1]["value"] if idx > 0 else no_update
        elif ctx.triggered_id == "next-solution-btn":
            return marks[idx + 1]["value"] if idx < len(marks) - 1 else no_update
        else:
            return no_update
