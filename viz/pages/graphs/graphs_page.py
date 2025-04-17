import base64
import json

from dash import Input, Output, callback, dcc, html, no_update, register_page, State
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
from models.solution_identifier import SolutionIdentifier, SolutionCategory
from models.selected_instance import SelectedInstance
from models.solution_data import SolutionData

from store_ids import SELECTED_INSTANCE_STORE, SELECTED_SOLUTION_INDEX_STORE
from .views.instance_graph import InstanceGraph
from .views.instance_selector import InstanceSelector
from .views.iteration_selector import IterationSelector
from .views.solution_history_graph import SolutionHistoryGraph
from .views.solution_details_display import SolutionDetailsView
import dash_mantine_components as dmc


def layout(
    set_name: str = None,
    instance_name: str = None,
    solution_name: str = None,
    **params: dict,
):
    """Main visualization layout with error handling for invalid parameters."""

    set_names = InstanceRepository.set_names()
    if set_name is None:
        set_name = set_names[0]

    instance_names = InstanceRepository.instance_names(set_name)
    if instance_name is None or instance_name not in instance_names:
        instance_name = instance_names[0]

    sol_ids = SolutionDataRepository.ids(set_name, instance_name)
    if all(str(sol) != solution_name for sol in sol_ids):
        solution_name = str(sol_ids[0]) if sol_ids else None

    selected_instance = SelectedInstance(set_name, instance_name, solution_name)

    selected_solution_index = None
    if solution_name:
        sol_data = SolutionDataRepository.get_selected(selected_instance)
        selected_solution_index = sol_data.get_best_sol_index()

    return dmc.Container(
        [
            dcc.Store(
                id=SELECTED_INSTANCE_STORE,
                data=selected_instance.to_dict(),
                storage_type="memory",
            ),
            dcc.Store(
                id=SELECTED_SOLUTION_INDEX_STORE,
                data=selected_solution_index,
                storage_type="memory",
            ),
            dcc.Upload(
                id="solution-upload",
                disable_click=True,
                multiple=False,
                children=dmc.SimpleGrid(
                    cols={"base": 1, "xxl": 2},
                    children=[
                        dmc.Stack(
                            gap="md",
                            children=[
                                html.Div(
                                    [
                                        InstanceSelector(
                                            set_names,
                                            instance_names,
                                            sol_ids,
                                            selected_instance,
                                        ),
                                        dmc.Divider(),
                                    ]
                                ),
                                IterationSelector(selected_instance),
                                InstanceGraph(),
                                SolutionHistoryGraph(),
                            ],
                        ),
                        dmc.Box(SolutionDetailsView(), pt={"base": 0, "xxl": "xs"}),
                    ],
                ),
            ),
        ],
        pb="xl",
        maw=2000,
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


# URL navigation callback
@callback(
    Output("url", "href"),
    Input(SELECTED_INSTANCE_STORE, "data"),
    prevent_initial_call=True,
)
def update_url(selected_instance: dict):
    """Update URL when any selection changes."""
    si = SelectedInstance.from_dict(selected_instance)
    return f"/s/{si.set}/{si.name}{f'/{si.solution_data}' if si.solution_data else ''}"


# Update selected instance when selection changes
@callback(
    Output(SELECTED_INSTANCE_STORE, "data"),
    Input(InstanceSelector.ids.solution_dropdown, "value"),
    State(InstanceSelector.ids.set_dropdown, "value"),
    State(InstanceSelector.ids.instance_dropdown, "value"),
    prevent_initial_call=True,
)
def update_selected_instance(solution: str, set_name: str, instance_name: str):
    """Update selected instance when selection changes."""
    return SelectedInstance(set_name, instance_name, solution).to_dict()


# Updates the selected solution index when the slider value changes
# This is responsible for triggering other callbacks that loads the solution at startup
@callback(
    Output(SELECTED_SOLUTION_INDEX_STORE, "data"),
    Input(IterationSelector.ids.slider, "value"),
)
def update_figure(selected_iteration: int):
    """Update the selected solution and iteration display."""
    return selected_iteration - 1 if selected_iteration else None


# Update selected solution when solution is uploaded
@callback(
    Output(InstanceSelector.ids.set_dropdown, "value", allow_duplicate=True),
    Output(InstanceSelector.ids.instance_dropdown, "data", allow_duplicate=True),
    Output(InstanceSelector.ids.solution_dropdown, "value", allow_duplicate=True),
    Output("error-notify", "data"),
    Input("solution-upload", "contents"),  # upload via drag
    Input(InstanceSelector.ids.upload_button, "contents"),  # upload via button
    prevent_initial_call=True,
)
def update_output(drag_contents: str, button_contents: str):
    contents = drag_contents if drag_contents else button_contents
    if not contents:
        return no_update, no_update, no_update, no_update

    decoded = base64.b64decode(contents.split(",")[1])
    try:
        solution_data = SolutionData.from_dict(json.loads(decoded))
    except Exception:
        return no_update, no_update, no_update, "Error decoding solution data"

    if not InstanceRepository.exists(solution_data.set, solution_data.name):
        return (
            no_update,
            no_update,
            no_update,
            f"Instance {solution_data.name}/{solution_data.set} not found.",
        )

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
        no_update,
    )
