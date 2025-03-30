import base64
import json
import os
from pathlib import Path

from dash import Dash, Input, Output, State, callback, dcc, html, no_update
from models.instance import Instance
from models.solution_data import SolutionData
from views.instance_graph import InstanceGraph
from views.instance_selector import InstanceSelector
from views.iteration_slider import IterationSlider
from views.solution_details import SolutionDetails
from views.solution_history_graph import SolutionHistoryGraph

app = Dash(
    __name__,
    assets_folder=str((Path(__file__).parent / "assets").resolve()),
    external_scripts=[
        "https://cdnjs.cloudflare.com/ajax/libs/font-awesome/6.5.1/js/all.min.js"
    ],
)
server = app.server  # Explicit server reference for Gunicorn
app.title = "Two-Echelon Vehicle Routing Problem"

SOLUTION_DATA_STORE = "solution_data"
SOLUTIONS_TO_SHOW_STORE = "solutions_to_show"
SELECTED_SOLUTION_STORE = "selected_solution"
SELECTED_INSTANCE_STORE = "selected_instance"
ONLY_IMPROVED_CHECKBOX = "only-improved-checkbox"

# Create layout
app.layout = html.Div(
    [
        dcc.Store(id=SELECTED_INSTANCE_STORE, storage_type="session"),
        dcc.Store(id=SELECTED_SOLUTION_STORE, storage_type="session"),
        dcc.Store(id=SOLUTION_DATA_STORE, storage_type="session"),
        dcc.Store(id=SOLUTIONS_TO_SHOW_STORE, data=[]),
        dcc.Upload(
            id="solution-upload",
            disable_click=True,
            multiple=False,
            children=html.Div(
                [
                    html.H1(
                        "Two-Echelon Vehicle Routing Problem",
                        style={
                            "color": "#1e40af",
                            "textAlign": "center",
                            "marginBottom": "40px",
                            "fontSize": "clamp(24px, 5vw, 32px)",  # Responsive font size
                        },
                    ),
                    InstanceSelector(app, instance_store=SELECTED_INSTANCE_STORE),
                    InstanceGraph(
                        app,
                        instance_store=SELECTED_INSTANCE_STORE,
                        solution_store=SELECTED_SOLUTION_STORE,
                    ),
                    SolutionDetails(
                        app,
                        instance_store=SELECTED_INSTANCE_STORE,
                        selected_solution_store=SELECTED_SOLUTION_STORE,
                        solution_data_store=SOLUTION_DATA_STORE,
                    ),
                    IterationSlider(
                        app,
                        solutions_store=SOLUTIONS_TO_SHOW_STORE,
                        selected_solution_store=SELECTED_SOLUTION_STORE,
                        only_improved_checkbox=dcc.Checklist(
                            id=ONLY_IMPROVED_CHECKBOX,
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
                    ),
                    SolutionHistoryGraph(
                        app,
                        solutions_store=SOLUTIONS_TO_SHOW_STORE,
                        solution_store=SELECTED_SOLUTION_STORE,
                        instance_store=SELECTED_INSTANCE_STORE,
                    ),
                ],
                className="main-container",
            ),
        ),
    ]
)

##### CALLBACKS #####


# Update solution_data and selected_solution when instance is selected
@callback(
    Output(SOLUTION_DATA_STORE, "data"),
    Input(SELECTED_INSTANCE_STORE, "data"),
    State(SOLUTION_DATA_STORE, "data"),
)
def update_solution_data(instance: dict, solution_data: dict):
    if (
        solution_data
        and solution_data["set"] == instance["set"]
        and solution_data["name"] == instance["name"]
    ):
        # Solution already loaded, no need to reload (normally by the upload)
        return no_update

    sol_file = Instance.get_default_solution_file_from(instance)
    return SolutionData.from_file(sol_file).to_dict() if sol_file.exists() else None


# Update solution_data when a new solution is uploaded
@callback(
    Output("set-dropdown", "value", allow_duplicate=True),
    Output(SELECTED_INSTANCE_STORE, "data", allow_duplicate=True),
    Output(SOLUTION_DATA_STORE, "data", allow_duplicate=True),
    Input("solution-upload", "contents"),  # upload via drag
    Input("upload-solution-button", "contents"),  # upload via button
    prevent_initial_call=True,
)
def update_output(drag_contents: str, button_contents: str):
    contents = drag_contents if drag_contents else button_contents
    if not contents:
        return no_update, no_update, no_update

    decoded = base64.b64decode(contents.split(",")[1])
    solution_data = SolutionData.from_dict(json.loads(decoded))
    instance = Instance.read(solution_data.set, solution_data.name)

    return (
        solution_data.set,
        instance.to_dict(),
        solution_data.to_dict(),
    )


# Update solutions_to_show and selected_solution when solution_data or only_improved changes
@app.callback(
    Output(SOLUTIONS_TO_SHOW_STORE, "data"),
    Input(SOLUTION_DATA_STORE, "data"),
    Input(ONLY_IMPROVED_CHECKBOX, "value"),
    prevent_initial_call=True,
)
def update_solutions_to_show(solution_data_dict: dict, only_improved: list):
    """Update solutions_to_show and selected_solution when solution_data or only_improved changes"""

    if not solution_data_dict:
        return None, None
    solution_data = SolutionData.from_dict(solution_data_dict)

    # Filter solutions based on the checkbox
    if "improved" in only_improved:
        solutions = []
        best_cost = float("inf")
        for sol in solution_data.solutions:
            if sol.solution.cost + 1e-6 < best_cost:
                best_cost = sol.solution.cost
                solutions.append(sol)
    else:
        solutions = solution_data.solutions

    return [s.to_dict() for s in solutions]


if __name__ == "__main__":
    # Debug mode is True by default in development, False in production
    debug = os.environ.get("DEBUG", "true").lower() == "true"
    app.run(debug=debug, port=8052, host="0.0.0.0")
    app.run(debug=debug, port=8052, host="0.0.0.0")
