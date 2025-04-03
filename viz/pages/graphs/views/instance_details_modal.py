from dash import dash_table, dcc, html


class InstanceDetailsModal(html.Div):
    def __init__(self):
        """Initialize the instance details modal."""
        super().__init__(
            html.Div(
                html.Div(
                    [
                        html.Div(
                            [
                                html.Button(
                                    "×",
                                    id="modal-close-btn",
                                    className="modal-close-btn",
                                ),
                            ],
                            className="modal-header",
                        ),
                        dcc.Tabs(
                            [
                                dcc.Tab(
                                    html.Div(
                                        id="instance-details",
                                        className="instance-details-container info-panels",
                                    ),
                                    label="Instance Details",
                                    className="custom-tab",
                                    selected_className="custom-tab--selected",
                                ),
                                dcc.Tab(
                                    [
                                        dash_table.DataTable(
                                            id="demand-table",
                                            columns=[
                                                {"name": "Customer", "id": "customer"},
                                                {"name": "Demand", "id": "demand"},
                                            ],
                                            sort_action="native",
                                            sort_mode="single",
                                            style_table={
                                                "height": "100%",
                                                "overflowY": "auto",
                                            },
                                            style_cell={
                                                "textAlign": "center",
                                                "padding": "8px",
                                                "minWidth": "100px",
                                            },
                                            style_header={
                                                "backgroundColor": "#f8fafc",
                                                "fontWeight": "bold",
                                                "border": "1px solid #e2e8f0",
                                            },
                                            style_data={
                                                "border": "1px solid #e2e8f0",
                                            },
                                            style_data_conditional=[
                                                {
                                                    "if": {"row_index": "odd"},
                                                    "backgroundColor": "#f8fafc",
                                                }
                                            ],
                                        ),
                                    ],
                                    label="Customer Demands",
                                    className="custom-tab",
                                    selected_className="custom-tab--selected",
                                ),
                                dcc.Tab(
                                    [
                                        html.Div(
                                            dcc.Graph(
                                                id="distance-matrix",
                                                config={"displayModeBar": False},
                                            ),
                                            className="matrix-container",
                                        ),
                                    ],
                                    label="Distance Matrix",
                                    className="custom-tab",
                                    selected_className="custom-tab--selected",
                                ),
                            ],
                            className="custom-tabs",
                        ),
                    ],
                    className="modal-content",
                ),
                id="modal-container",
                className="modal-container",
                style={"display": "none"},
            )
        )
