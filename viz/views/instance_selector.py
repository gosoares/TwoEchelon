from pathlib import Path

import pandas as pd
from dash import Dash, Input, Output, State, dcc, html
from models.instance import Instance


class InstanceSelector(html.Div):
    def __init__(self, app: Dash, instance_store: str = "selected_instance"):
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
                dcc.Store(id=instance_store, storage_type="session"),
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
                                        options=[
                                            {"label": k, "value": k} for k in set_names
                                        ],
                                        clearable=False,
                                        searchable=False,
                                        className="selector-dropdown",
                                    ),
                                    html.Span(">", className="breadcrumb-separator"),
                                    # Instance selector dropdown
                                    dcc.Dropdown(
                                        id="instance-dropdown",
                                        clearable=False,
                                        searchable=False,
                                        className="selector-dropdown",
                                    ),
                                ],
                                className="selector-group",
                            ),
                            # BKS display
                            html.Div(id="bks-display", className="bks-display"),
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
            if not selected_set:  # Initial load
                # if there's a persisted instance selection, use it
                if selected_instance:
                    selected_set = selected_instance["set"]
                else:  # default to the first set
                    selected_set = list(self._sets_instances.keys())[0]

            instances = self._sets_instances[selected_set]
            options = [
                {"label": inst.removesuffix(".dat"), "value": inst}
                for inst in instances
            ]

            if selected_instance and selected_instance["name"] in instances:
                # If there's a valid persisted instance selection, keep it
                return selected_set, options, selected_instance["name"]

            # Other cases, like loading the page for the first time, or selecting a new set
            return selected_set, options, instances[0]  # reset the selected instance

        # When an instance is selected, update the instance details and store the selected instance.
        @app.callback(
            [
                Output(self._instance_store, "data"),
                Output("instance-details", "children"),
                Output("bks-display", "children"),
            ],
            Input("instance-dropdown", "value"),
            State("set-dropdown", "value"),
        )
        def handle_instance_selection(selected_instance: str, selected_set: str):
            instance = Instance.read(selected_set, selected_instance)
            bks_data = self._bks.get(
                (selected_set, selected_instance.removesuffix(".dat")), None
            )

            return (
                instance.to_dict(),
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
                        [
                            html.Div(f"Trucks: {instance.trucks.count}"),
                            html.Div(f"Cap.: {instance.trucks.capacity}"),
                            html.Div(
                                f"Cost/dist.: {instance.trucks.cost_per_distance}"
                            ),
                            html.Div(f"Fixed: {instance.trucks.fixed_cost}"),
                        ],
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
                        [
                            html.Div(
                                f"City Freighters: {instance.city_freighters.count}"
                            ),
                            html.Div(
                                f"Max/sat.: {instance.city_freighters.max_per_location}"
                            ),
                            html.Div(f"Cap.: {instance.city_freighters.capacity}"),
                            html.Div(
                                f"Cost/dist.: {instance.city_freighters.cost_per_distance}"
                            ),
                            html.Div(f"Fixed: {instance.city_freighters.fixed_cost}"),
                        ],
                        className="panel-content",
                    ),
                ],
                className="info-panel",
            ),
        ]
