from pathlib import Path

import numpy as np
import pandas as pd
import plotly.graph_objects as go
from dash import Dash, Input, Output, State, callback_context, dcc, html, no_update
from data.instance_repository import InstanceRepository
from models.instance import Instance, VehicleSpecs
from models.session_types import BKS, SelectedInstance
from views.instance_details_modal import InstanceDetailsModal


class InstanceSelector(html.Div):
    def __init__(self, app: Dash, instance_store: str):
        """Initialize the instance selector view."""

        # Read BKS data
        bks_file = Path(__file__).parent.parent / "solutions" / "bks.csv"
        df = pd.read_csv(bks_file)
        df.set_index(["set", "name"], inplace=True)
        bks = df.to_dict(orient="index")

        set_names = InstanceRepository.set_names()
        modal = InstanceDetailsModal()

        super().__init__(
            [
                modal,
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
                                            persistence_type="session",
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
                                            persistence_type="session",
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
                        # Instance details panels
                        html.Div(
                            id="instance-details",
                            className="instance-details-container info-panels",
                        ),
                    ],
                    type="circle",
                    overlay_style={"visibility": "visible"},
                ),
            ]
        )

        ##### Callbacks #####

        # When a set is selected, update the instance selector options and value.
        @app.callback(
            Output("set-dropdown", "value"),
            Output("instance-dropdown", "options"),
            Output("instance-dropdown", "value"),
            Input("set-dropdown", "value"),
            State(instance_store, "data"),
        )
        def update_instances(selected_set: str, selected_instance: dict | None):
            """Update the instance selector options and value based on the selected set."""
            if not callback_context.triggered and selected_instance:
                # on page load, if there's a persisted instance, get the set from it
                selected_set = selected_instance["set"]

            options = InstanceRepository.instance_names(selected_set)
            selected_instance_name = (
                selected_instance["name"] if selected_instance else None
            )
            select_instance = (
                selected_instance_name
                if selected_instance_name in options
                else options[0]
            )
            return selected_set, options, select_instance

        # When an instance is selected, update the instance details and store the selected instance.
        @app.callback(
            Output(instance_store, "data"),
            Output("instance-details", "children"),
            Output("bks-display", "children"),
            Input("instance-dropdown", "value"),
            State("set-dropdown", "value"),
            prevent_initial_call=True,
        )
        def handle_instance_selection(
            selected_instance_name: dict, selected_set_name: str
        ):

            # Add BKS info to instance data
            bks_data = bks.get((selected_set_name, selected_instance_name), None)
            bks_obj = (
                BKS(
                    value=bks_data["bks"],
                    optimal=bool(bks_data["optimal"]),
                )
                if bks_data
                else None
            )

            selected_instance = SelectedInstance(
                set=selected_set_name, name=selected_instance_name, bks=bks_obj
            )

            instance = InstanceRepository.get(selected_set_name, selected_instance_name)
            return (
                selected_instance.to_dict(),
                self._render_instance_details(instance),
                self._render_bks_display(bks_data),
            )

        # Modal Visibility Callback
        @app.callback(
            Output("modal-container", "style"),
            Input("show-details-button", "n_clicks"),
            Input("modal-close-btn", "n_clicks"),
            prevent_initial_call=True,
        )
        def toggle_modal(show_clicks, close_clicks):
            if not callback_context.triggered:
                return no_update

            button_id = callback_context.triggered[0]["prop_id"].split(".")[0]
            return {"display": "flex" if button_id == "show-details-button" else "none"}

        # Modal Content Callback
        @app.callback(
            Output("demand-table", "data"),
            Output("distance-matrix", "figure"),
            Input(instance_store, "data"),
        )
        def update_modal_content(instance_data: dict | None):
            if not instance_data:
                return no_update, no_update

            instance = InstanceRepository.get(
                instance_data["set"], instance_data["name"]
            )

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
                    height=600,
                    xaxis=dict(side="top"),
                    yaxis=dict(autorange="reversed"),
                    margin=dict(l=50, r=50, t=50, b=50),
                ),
            )

            # Handle inf values in colorscale
            max_finite = np.max(distance_matrix[np.isfinite(distance_matrix)])
            fig.data[0].zmax = max_finite
            fig.data[0].zmid = max_finite / 2

            return demand_data, fig

    def _render_bks_display(self, bks_data: dict | None) -> html.Div:
        if not bks_data:
            return html.Div()

        return html.Div(
            f"{'Optimal' if bks_data['optimal'] else 'BKS'}: { round(float(bks_data['bks']), 2)}",
            className="bks-info",
        )

    def _get_vehicle_specs(
        self, specs: VehicleSpecs, vehicle_name: str, sat_limit: bool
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

    def _render_instance_details(self, instance: Instance) -> list:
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
                        self._get_vehicle_specs(instance.trucks, "Trucks", False),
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
                        self._get_vehicle_specs(
                            instance.city_freighters, "City Freighters", True
                        ),
                        className="panel-content",
                    ),
                ],
                className="info-panel",
            ),
        ]
