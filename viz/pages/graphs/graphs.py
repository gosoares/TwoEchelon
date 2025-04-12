import base64
import json

from dash import Input, Output, callback, dcc, html, no_update, register_page
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
from models.solution_identifier import SolutionIdentifier, SolutionCategory
from models.session_types import SelectedInstance
from models.solution_data import SolutionData

from .store_ids import (
    SELECTED_INSTANCE_STORE,
    SELECTED_SOLUTION_INDEX_STORE,
    SOLUTION_DATA_ID_VALUE,
)
from .views.instance_graph import InstanceGraph
from .views.instance_selector import InstanceSelector
from .views.iteration_slider import IterationSlider
from .views.solution_details import SolutionDetails
from .views.solution_history_graph import SolutionHistoryGraph


def layout(
    set_name: str = None,
    instance_name: str = None,
    solution_name: str = None,
    **params: dict,
):
    """Main visualization layout with error handling for invalid parameters."""

    error_message = check_params(set_name, instance_name, solution_name, **params)
    if set_name is None:
        set_name = InstanceRepository.set_names()[0]
    if instance_name is None:
        instance_name = InstanceRepository.instance_names(set_name)[0]
    if solution_name is None:
        ids = SolutionDataRepository.ids(set_name, instance_name)
        solution_name = str(ids[0]) if ids else None

    return html.Div(
        [
            dcc.Store(
                id=SELECTED_INSTANCE_STORE,
                data=SelectedInstance(set_name, instance_name).to_dict(),
                storage_type="memory",
            ),
            dcc.Store(id=SELECTED_SOLUTION_INDEX_STORE, storage_type="memory"),
            dcc.Upload(
                id="solution-upload",
                disable_click=True,
                multiple=False,
                children=html.Div(
                    [
                        html.Div(
                            id="error-message-display",
                            style={"color": "red"},
                            children=error_message,
                            hidden=True,
                        ),
                        InstanceSelector(initial_solution=solution_name),
                        IterationSlider(),
                        InstanceGraph(),
                        SolutionHistoryGraph(),
                        SolutionDetails(),
                    ],
                    className="main-container",
                    style={"position": "relative"},
                ),
            ),
        ]
    )


title = "Two-Echelon Vehicle Routing Problem"
register_page(
    "Graphs",
    path="/s",
    layout=layout,
    title=title,
    order=1,
    drawer_icon="material-symbols:graph-3",
)
register_page(
    "Graphs Root",
    path="/",
    layout=layout,
    title=title,
    order=2,
)
register_page(
    "Graphs Sol",
    path_template="/s/<set_name>/<instance_name>/<solution_name>",
    title=title,
    layout=layout,
    order=4,
)
register_page(
    "Graphs Instance",
    path_template="/s/<set_name>/<instance_name>",
    title=title,
    layout=layout,
    order=5,
)


def check_params(
    set_name: str, instance_name: str, solution_id: str | None, **params: dict
) -> str | None:
    """Check if parameters are valid."""
    if (
        set_name
        and instance_name
        and not InstanceRepository.exists(set_name, instance_name)
    ):
        return f"Instance not found: {set_name}/{instance_name}"

    if solution_id is not None and solution_id not in (
        str(s) for s in SolutionDataRepository.ids(set_name, instance_name)
    ):
        return f"Solution not found: {solution_id}"

    return None


# URL navigation callback
@callback(
    Output("url", "href"),
    Input("set-dropdown", "value"),
    Input("instance-dropdown", "value"),
    Input(SOLUTION_DATA_ID_VALUE, "value"),
    prevent_initial_call=True,
)
def update_url(set_name: str, instance_name: str, solution_id: str | None):
    """Update URL when any selection changes."""

    if set_name is None or instance_name is None:
        return no_update

    # Validate selection
    if not InstanceRepository.exists(set_name, instance_name):
        return no_update

    sol_id = SolutionIdentifier.from_str(solution_id)
    if sol_id not in SolutionDataRepository.ids(set_name, instance_name):
        return no_update

    return f"/s/{set_name}/{instance_name}{f'/{solution_id}' if solution_id else ''}"


# Update solution_data when a new solution is uploaded
@callback(
    Output("set-dropdown", "value", allow_duplicate=True),
    Output(SELECTED_INSTANCE_STORE, "data", allow_duplicate=True),
    Output(SOLUTION_DATA_ID_VALUE, "value", allow_duplicate=True),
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
    # Return the string ID for the "Uploaded" solution
    uploaded_identifier = SolutionIdentifier(
        category=SolutionCategory.Uploaded, set_name="Uploaded", exec_id=None
    )

    return (
        solution_data.set,
        selected_instance.to_dict(),
        str(uploaded_identifier),  # Return the string ID
    )
