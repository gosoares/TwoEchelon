import numpy as np
import plotly.graph_objects as go
from dash import Input, Output, State, callback, callback_context, dcc, html, no_update
from data.instance_repository import InstanceRepository

from data.solution_data_repository import SolutionDataRepository
from models.solution_identifier import SolutionIdentifier
from models.bks import BKS
from models.instance import Instance, VehicleSpecs
from models.session_types import SelectedInstance

from ..store_ids import SELECTED_INSTANCE_STORE, SOLUTION_DATA_ID_VALUE
from .instance_details_modal import InstanceDetailsModal


class InstanceSelector(html.Div):
    def __init__(
        self,
        initial_solution: str | None = None,
    ):
        """Initialize the instance selector view."""

        set_names = InstanceRepository.set_names()
        super().__init__(
            [
                dcc.Loading(
                    [
                        # Breadcrumb navigation
                        html.Div(
                            [
                                # Selector group (set and instance)
                                html.Div(
                                    [
                                        # Set selector dropdown
                                        dcc.Dropdown(
                                            id="set-dropdown",
                                            options=set_names,
                                            value=set_names[0],
                                            persistence=True,
                                            persistence_type="memory",
                                            clearable=False,
                                            searchable=False,
                                            className="selector-dropdown",
                                        ),
                                        html.Span(
                                            ">", className="breadcrumb-separator"
                                        ),
                                        # Instance selector dropdown
                                        dcc.Dropdown(
                                            id="instance-dropdown",
                                            persistence=True,
                                            persistence_type="memory",
                                            clearable=False,
                                            searchable=False,
                                            className="selector-dropdown",
                                        ),
                                        html.Span(
                                            ">", className="breadcrumb-separator"
                                        ),
                                        # Solution selector dropdown
                                        dcc.Dropdown(
                                            id=SOLUTION_DATA_ID_VALUE,
                                            persistence=True,
                                            persistence_type="memory",
                                            value=initial_solution,
                                            clearable=False,
                                            searchable=False,
                                            className="selector-dropdown",
                                        ),
                                    ],
                                    className="selector-group",
                                ),
                                # Info, Details and Upload buttons group
                                html.Div(
                                    [
                                        html.Div(
                                            id="bks-display", className="bks-display"
                                        ),
                                        html.Button(
                                            html.I(className="fas fa-info-circle"),
                                            id="show-details-button",
                                            className="icon-button",
                                            title="Show Instance Details",
                                        ),
                                        dcc.Upload(
                                            id="upload-solution-button",
                                            children=html.I(className="fas fa-upload"),
                                            className="upload-button",
                                        ),
                                    ],
                                    className="info-upload-group",
                                ),
                            ],
                            className="breadcrumb-nav",
                        ),
                    ],
                    type="circle",
                    overlay_style={"visibility": "visible"},
                ),
                # Modal
                InstanceDetailsModal(),
            ]
        )

    @staticmethod
    def _render_bks_display(bks: BKS | None) -> html.Div:
        if not bks:
            return html.Div()

        return html.Div(
            f"{'Optimal' if bks.optimal else 'BKS'}: { round(float(bks.value), 2)}",
            className="bks-info",
        )

    @staticmethod
    def _get_vehicle_specs(
        specs: VehicleSpecs, vehicle_name: str, sat_limit: bool
    ) -> list[html.Div]:
        """Format vehicle specifications for display."""
        divs = [
            html.Div(f"{vehicle_name}: {specs.count}"),
            html.Div(f"Cap.: {specs.capacity}"),
        ]
        if sat_limit:
            divs.insert(1, html.Div(f"Max/sat.: {specs.max_per_location}"))
        if abs(specs.cost_per_distance - 1) > 1e-5:
            divs.append(html.Div(f"Cost/dist.: {specs.cost_per_distance}"))
        if abs(specs.fixed_cost) > 1e-5:
            divs.append(html.Div(f"Fixed: {specs.fixed_cost}"))
        return divs

    @classmethod
    def _render_instance_details(cls, instance: Instance) -> list:
        return [
            # Network Size Panel
            html.Div(
                [
                    html.H3("Network Size"),
                    html.Div(
                        [
                            html.Div(f"Satellites: {len(instance.satellites)}"),
                            html.Div(f"Customers: {len(instance.customers)}"),
                        ],
                        className="panel-content",
                    ),
                ],
                className="info-panel",
            ),
            # First Echelon Panel
            html.Div(
                [
                    html.H3("First Echelon"),
                    html.Div(
                        cls._get_vehicle_specs(instance.trucks, "Trucks", False),
                        className="panel-content",
                    ),
                ],
                className="info-panel",
            ),
            # Second Echelon Panel
            html.Div(
                [
                    html.H3("Second Echelon"),
                    html.Div(
                        cls._get_vehicle_specs(
                            instance.city_freighters, "City Freighters", True
                        ),
                        className="panel-content",
                    ),
                ],
                className="info-panel",
            ),
        ]


# When a set is selected, update the instance selector options and value.
@callback(
    Output("set-dropdown", "value"),
    Output("instance-dropdown", "options"),
    Output("instance-dropdown", "value"),
    Input("set-dropdown", "value"),
    State(SELECTED_INSTANCE_STORE, "data"),
)
def update_instances(selected_set: str, selected_instance: dict | None):
    """Update the instance selector options and value based on the selected set."""
    if not callback_context.triggered and selected_instance:
        # on page load, if there's a persisted instance, get the set from it
        selected_set = selected_instance["set"]

    options = InstanceRepository.instance_names(selected_set)
    selected_instance_name = selected_instance["name"] if selected_instance else None
    select_instance = (
        selected_instance_name if selected_instance_name in options else options[0]
    )
    return selected_set, options, select_instance


# When an instance is selected, update the instance details and store the selected instance.
@callback(
    Output(SELECTED_INSTANCE_STORE, "data"),
    Output("bks-display", "children"),
    Input("instance-dropdown", "value"),
    State("set-dropdown", "value"),
    prevent_initial_call=True,
)
def handle_instance_selection(selected_instance_name: dict, selected_set_name: str):
    selected_instance = SelectedInstance(
        set=selected_set_name, name=selected_instance_name
    )
    bks = InstanceRepository.bks(selected_set_name, selected_instance_name)

    return selected_instance.to_dict(), InstanceSelector._render_bks_display(bks)


# When the selected instance changes, update the solution selector options.
@callback(
    Output(SOLUTION_DATA_ID_VALUE, "options"),
    Output(SOLUTION_DATA_ID_VALUE, "value"),
    Input(SELECTED_INSTANCE_STORE, "data"),
    State(SOLUTION_DATA_ID_VALUE, "value"),
    prevent_initial_call=True,
)
def update_solution_selector(
    selected_instance: dict | None, selected_solution: str | None
):
    """Update the solution selector options based on the selected instance."""
    if not selected_instance:
        return [], None  # Return empty options and no value

    instance_set = selected_instance["set"]
    instance_name = selected_instance["name"]
    instance = InstanceRepository.get(instance_set, instance_name)

    # Get the list of SolutionIdentifier objects
    sol_ids = SolutionDataRepository.ids(instance_set, instance_name)
    if not sol_ids:
        return [], None  # Return empty options and no value

    options = [
        {
            "label": f"{sol_id.display_name()} ({SolutionDataRepository.best_sol_cost(instance.set, instance.name, sol_id):.2f})",
            "value": str(sol_id),
        }
        for sol_id in sol_ids
    ]

    # Determine the value to select
    select_solution = (
        selected_solution
        if selected_solution in (o["value"] for o in options)
        else options[0]["value"]
    )
    return options, select_solution


# Modal Visibility Callback
@callback(
    Output("modal-container", "style"),
    Output("instance-details", "children"),
    Output("demand-table", "data"),
    Output("distance-matrix", "figure"),
    Input("show-details-button", "n_clicks"),
    Input("modal-close-btn", "n_clicks"),
    Input(SELECTED_INSTANCE_STORE, "data"),
    State("modal-container", "style"),
    prevent_initial_call=True,
)
def update_modal(show_clicks, close_clicks, instance_data: dict | None, current_style):
    triggered_id = callback_context.triggered[0]["prop_id"].split(".")[0]

    # Handle modal visibility
    if triggered_id in ["show-details-button", "modal-close-btn"]:
        display = "flex" if triggered_id == "show-details-button" else "none"
        current_style = current_style or {}
        current_style.update(
            {
                "display": display,
                "position": "fixed",
                "top": "0",
                "left": "0",
                "width": "100vw",
                "height": "100vh",
                "backgroundColor": "rgba(0, 0, 0, 0.5)",
                "zIndex": "1000",
            }
        )
        if not instance_data:
            return current_style, no_update, no_update

    # Update modal content
    if instance_data:
        instance = InstanceRepository.get(instance_data["set"], instance_data["name"])

        # Network details section
        network_details = InstanceSelector._render_instance_details(instance)

        # Create demand data
        demand_data = [
            {"customer": f"Customer {id}", "demand": c.demand}
            for id, c in instance.customers.items()
        ]

        # Process vertices and create distance matrix
        vertices = (
            ["D"]
            + [f"S{i}" for i in sorted(instance.satellites.keys())]
            + [f"C{i}" for i in sorted(instance.customers.keys())]
        )
        distance_matrix = instance.get_distance_matrix()

        # Create heatmap
        fig = go.Figure(
            data=go.Heatmap(
                z=distance_matrix,
                x=vertices,
                y=vertices,
                hoverongaps=False,
                colorscale="Viridis",
                hovertemplate="From: %{y}<br>To: %{x}<br>Distance: %{z:.2f}<extra></extra>",
            ),
            layout=go.Layout(
                height=800,  # Increased height for fullscreen
                xaxis=dict(side="top"),
                yaxis=dict(autorange="reversed"),
                margin=dict(l=50, r=50, t=50, b=50),
            ),
        )

        # Handle inf values in colorscale
        max_finite = np.max(distance_matrix[np.isfinite(distance_matrix)])
        fig.data[0].zmax = max_finite
        fig.data[0].zmid = max_finite / 2

        return current_style or no_update, network_details, demand_data, fig

    return no_update, no_update, no_update, no_update
