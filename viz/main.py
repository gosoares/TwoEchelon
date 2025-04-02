import base64
import json
import os
from pathlib import Path

from dash import Dash, Input, Output, callback, dcc, html, no_update
from data.cache import cache
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
from models.session_types import SelectedInstance
from models.solution_data import SolutionData
from views.instance_graph import InstanceGraph
from views.instance_selector import InstanceSelector
from views.iteration_slider import IterationSlider
from views.solution_details import SolutionDetails
from views.solution_history_graph import SolutionHistoryGraph

app = Dash(
    __name__,
    title="Two-Echelon Vehicle Routing Problem",
    assets_folder=str((Path(__file__).parent / "assets").resolve()),
    external_scripts=[
        "https://cdnjs.cloudflare.com/ajax/libs/font-awesome/6.5.1/js/all.min.js"
    ],
)
server = app.server  # Explicit server reference for Gunicorn
cache.init_app(server)
instance_ids = InstanceRepository.preload()
SolutionDataRepository.preload(instance_ids)


SOLUTION_DATA_NAME_VALUE = "selected-solution-data-value"
ONLY_IMPROVED_VALUE = "only-improved-value"

# Create layout
app.layout = html.Div(
    [
        SELECTED_INSTANCE_STORE := dcc.Store(
            id="selected_instance1", storage_type="session"
        ),
        SELECTED_SOLUTION_INDEX_STORE := dcc.Store(
            id="selected_solution-index", storage_type="session"
        ),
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
                    InstanceSelector(
                        app,
                        instance_store=SELECTED_INSTANCE_STORE,
                        solution_value=SOLUTION_DATA_NAME_VALUE,
                    ),
                    InstanceGraph(
                        app,
                        instance_store=SELECTED_INSTANCE_STORE,
                        solution_data_value=SOLUTION_DATA_NAME_VALUE,
                        solution_index_store=SELECTED_SOLUTION_INDEX_STORE,
                    ),
                    IterationSlider(
                        app,
                        instance_id_store=SELECTED_INSTANCE_STORE,
                        solution_data_name_value=SOLUTION_DATA_NAME_VALUE,
                        selected_solution_index_store=SELECTED_SOLUTION_INDEX_STORE,
                        only_improved_value=ONLY_IMPROVED_VALUE,
                    ),
                    SolutionHistoryGraph(
                        app,
                        solution_data_name_value=SOLUTION_DATA_NAME_VALUE,
                        only_improved_value=ONLY_IMPROVED_VALUE,
                        selected_solution_index_store=SELECTED_SOLUTION_INDEX_STORE,
                        instance_store=SELECTED_INSTANCE_STORE,
                    ),
                    SolutionDetails(
                        app,
                        instance_store=SELECTED_INSTANCE_STORE,
                        solution_data_name_value=SOLUTION_DATA_NAME_VALUE,
                        selected_solution_index_store=SELECTED_SOLUTION_INDEX_STORE,
                    ),
                ],
                className="main-container",
            ),
        ),
    ]
)


# Update solution_data when a new solution is uploaded
@callback(
    Output("set-dropdown", "value", allow_duplicate=True),
    Output(SELECTED_INSTANCE_STORE, "data", allow_duplicate=True),
    Output(SOLUTION_DATA_NAME_VALUE, "value", allow_duplicate=True),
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

    if not InstanceRepository.exists(solution_data.set, solution_data.name):
        # If the instance does not exist, we cannot load the solution
        # TODO show error message?
        return no_update, no_update, no_update

    SolutionDataRepository.upload(solution_data)
    selected_instance = SelectedInstance(set=solution_data.set, name=solution_data.name)

    return (
        solution_data.set,
        selected_instance.to_dict(),
        "Uploaded",
    )


if __name__ == "__main__":
    # Debug mode is True by default in development, False in production
    debug = os.environ.get("DEBUG", "true").lower() == "true"
    app.run(debug=debug, port=8052, host="0.0.0.0")
