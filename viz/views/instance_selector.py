from pathlib import Path

import pandas as pd
from dash import Dash, Input, Output, State, callback_context, dcc, html
from models.instance import Instance, VehicleSpecs


class InstanceSelector(html.Div):
    def __init__(self, app: Dash, instance_store: str):
        """Initialize the instance selector view."""
        self._sets_instances = Instance.get_set_names()
        self._instance_store = instance_store

        # Read BKS data
        bks_file = Path(__file__).parent.parent / "solutions" / "bks.csv"
        df = pd.read_csv(bks_file)
        df.set_index(["set", "Name"], inplace=True)
        self._bks = df.to_dict(orient="index")

        set_names = list(self._sets_instances.keys())

        super().__init__(
            [
                # Hidden selector for maintaining state
                dcc.Loading(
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
                                    html.Span(">", className="breadcrumb-separator"),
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
                            # BKS display
                            html.Div(
                                [
                                    html.Div(id="bks-display", className="bks-display"),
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
                    type="circle",
                    overlay_style={"visibility": "visible"},
                ),
                # Instance details panels
                html.Div(
                    id="instance-details",
                    className="instance-details-container info-panels",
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
        def update_instances(selected_set: str, selected_instance: dict):
            """Update the instance selector options and value based on the selected set."""
            if not callback_context.triggered and selected_instance:
                # on page load, if there's a persisted instance, get the set from it
                selected_set = selected_instance["set"]

            options = self._sets_instances[selected_set]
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
            Output(self._instance_store, "data"),
            Output("instance-details", "children"),
            Output("bks-display", "children"),
            Input("instance-dropdown", "value"),
            State("set-dropdown", "value"),
            prevent_initial_call=True,
        )
        def handle_instance_selection(selected_instance: str, selected_set: str):
            instance = Instance.read(selected_set, selected_instance)
            instance_dict = instance.to_dict()

            # Add BKS info to instance data
            bks_data = self._bks.get((selected_set, selected_instance), None)
            if bks_data:
                instance_dict["bks"] = {
                    "value": float(bks_data["BKS"]),
                    "is_optimal": bks_data["optimal"],
                }

            return (
                instance_dict,
                self._render_instance_details(instance),
                self._render_bks_display(bks_data),
            )

    def _render_bks_display(self, bks_data: dict | None) -> html.Div:
        if not bks_data:
            return html.Div()

        return html.Div(
            f"{'Optimal' if bks_data['optimal'] else 'BKS'}: {bks_data['BKS']}",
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
