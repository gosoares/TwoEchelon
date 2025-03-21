from dash import Input, Output, State, dcc, html
from models.instance import Instance


def InstanceSelector(app, sets_instances):
    """Show the instance selector view"""

    register_callbacks(app, sets_instances)

    return html.Div(
        [
            dcc.Store(id="selected_instance_name", storage_type="session"),
            dcc.Store(id="selected_instance"),
            html.Div(
                [
                    SetSelectorView(list(sets_instances.keys())),
                    InstanceSelectorView(),
                    InstanceDetailsView(),
                ],
                style={"display": "flex", "justifyContent": "center", "gap": "40px"},
            ),
        ]
    )


def SetSelectorView(sets: list[str]):
    return html.Div(
        [
            html.H3("Sets", style=TITLE_STYLE),
            html.Div(
                [
                    html.Div(
                        dcc.RadioItems(
                            id="set-selector",
                            options=[{"label": name, "value": name} for name in sets],
                            value=sets[0],
                            className="radio-item",
                            persistence=True,
                            persistence_type="session",
                            style={
                                "display": "flex",
                                "flexDirection": "column",
                                "gap": "4px",
                            },
                        ),
                        style=LIST_CONTAINER_STYLE,
                    )
                ],
                style=LIST_CONTAINER_STYLE,
            ),
        ],
        style=PANEL_STYLE,
    )


def InstanceSelectorView():
    return html.Div(
        [
            html.H3("Instances", style=TITLE_STYLE),
            html.Div(
                [
                    html.Div(
                        dcc.RadioItems(
                            id="instance-selector",
                            className="radio-item",
                            persistence=True,
                            persistence_type="session",
                            style={
                                "display": "flex",
                                "flexDirection": "column",
                                "gap": "4px",
                            },
                        ),
                        style=LIST_CONTAINER_STYLE,
                    )
                ],
                style=LIST_CONTAINER_STYLE,
            ),
        ],
        style=PANEL_STYLE,
    )


def InstanceDetailsView():
    return html.Div(
        [
            html.H3("Instance Details", style=TITLE_STYLE),
            html.Div(
                id="instance-details",
                style=DETAILS_STYLE,
            ),
        ],
        style=PANEL_STYLE,
    )


def render_instance_details(selected_set: str, selected_instance: str):
    instance = Instance.read(selected_set, selected_instance)

    return html.Div(
        [
            html.Div(
                [
                    html.Strong("Network Size"),
                    html.Div(
                        [
                            html.Div(f"Satellites: {len(instance.satellites)}"),
                            html.Div(f"Customers: {len(instance.customers)}"),
                        ],
                        style=DETAILS_SECTION_STYLE,
                    ),
                ],
                style=DETAILS_GROUP_STYLE,
            ),
            html.Div(
                [
                    html.Strong("First Echelon (Trucks)"),
                    html.Div(
                        [
                            html.Div(f"Vehicles: {instance.trucks.count}"),
                            html.Div(f"Capacity: {instance.trucks.capacity}"),
                            html.Div(
                                f"Cost per distance: {instance.trucks.cost_per_distance}"
                            ),
                            html.Div(f"Fixed cost: {instance.trucks.fixed_cost}"),
                        ],
                        style=DETAILS_SECTION_STYLE,
                    ),
                ],
                style=DETAILS_GROUP_STYLE,
            ),
            html.Div(
                [
                    html.Strong("Second Echelon (City Freighters)"),
                    html.Div(
                        [
                            html.Div(f"Vehicles: {instance.city_freighters.count}"),
                            html.Div(
                                f"Max per satellite: {instance.city_freighters.max_per_location}"
                            ),
                            html.Div(f"Capacity: {instance.city_freighters.capacity}"),
                            html.Div(
                                f"Cost per distance: {instance.city_freighters.cost_per_distance}"
                            ),
                            html.Div(
                                f"Fixed cost: {instance.city_freighters.fixed_cost}"
                            ),
                        ],
                        style=DETAILS_SECTION_STYLE,
                    ),
                ],
                style=DETAILS_GROUP_STYLE,
            ),
        ]
    )


def register_callbacks(app, sets_instances):
    @app.callback(
        [
            Output("instance-selector", "options"),
            Output("instance-selector", "value"),
        ],
        Input("set-selector", "value"),
        State("selected_instance_name", "data"),
    )
    def update_instances(selected_set: str, selected_instance: str):
        instances = sets_instances[selected_set]
        options = [
            {"label": inst.removesuffix(".dat"), "value": inst} for inst in instances
        ]

        print(selected_set)
        print(selected_instance)
        if selected_instance and selected_instance in instances:
            # If there's a valid persisted instance selection, keep it
            return options, selected_instance

        # Other cases, like loading the page for the first time, or selecting a new set
        # reset the selected instance
        return options, instances[0]

    @app.callback(
        [
            Output("selected_instance_name", "data"),
            Output("selected_instance", "data"),
            Output("instance-details", "children"),
        ],
        [
            Input("instance-selector", "value"),
            State("set-selector", "value"),
        ],
    )
    def update_instance_selection(selected_instance: str, selected_set: str):
        return (
            selected_instance,
            Instance.read(selected_set, selected_instance).to_dict(),
            render_instance_details(selected_set, selected_instance),
        )


# Define styles
PANEL_STYLE = {
    "padding": "20px",
    "borderRadius": "12px",
    "backgroundColor": "white",
    "boxShadow": "0 4px 6px rgba(0,0,0,0.1)",
    "width": "400px",
    "height": "500px",
    "display": "flex",
    "flexDirection": "column",
}

TITLE_STYLE = {
    "color": "#1a365d",
    "marginBottom": "20px",
    "fontSize": "24px",
    "fontWeight": "500",
}

LIST_CONTAINER_STYLE = {
    "flex": "1",
    "overflowY": "auto",
    "overflowX": "hidden",
    "marginTop": "10px",
}

DETAILS_STYLE = {
    "padding": "15px",
    "backgroundColor": "#f8fafc",
    "borderRadius": "8px",
    "height": "100%",
    "overflowY": "auto",
}

DETAILS_GROUP_STYLE = {
    "marginBottom": "20px",
}

DETAILS_SECTION_STYLE = {
    "marginLeft": "15px",
    "marginTop": "8px",
    "display": "flex",
    "flexDirection": "column",
    "gap": "4px",
}
