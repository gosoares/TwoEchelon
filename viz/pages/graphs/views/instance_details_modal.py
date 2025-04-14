from dash import dcc, html, callback, Input, Output, State
import dash_mantine_components as dmc
from models.selected_instance import SelectedInstance
from data.instance_repository import InstanceRepository
from models.instance import Instance, VehicleSpecs
from store_ids import SELECTED_INSTANCE_STORE
import dash_ag_grid as dag
import numpy as np
import plotly.graph_objects as go
from store_ids import COLOR_SCHEME_STORE


class InstanceDetailsModal(dmc.Modal):
    class ids:
        instance_details = {
            "component": "InstanceDetailsModal",
            "subcomponent": "instance-details",
        }
        vertices_data_grid = {"type": "AgGrid", "index": "vertices-data-grid"}
        distance_matrix_graph = {
            "type": "graph",
            "index": "distance-matrix-graph",
        }

    def __init__(self, selected_instance: SelectedInstance):
        """Initialize the instance details modal."""

        instance = InstanceRepository.get(selected_instance.set, selected_instance.name)

        tabs_options = [
            dmc.TabsTab(
                "Instance Details",
                value="instance-details",
            ),
            dmc.TabsTab(
                "Vertices",
                value="vertices-data",
            ),
            dmc.TabsTab(
                "Distance Matrix",
                value="distance-matrix",
            ),
        ]

        instance_details = dmc.Group(
            id=self.ids.instance_details,
            children=self._render_instance_details(instance),
            gap="md",
            pt="sm",
            style={
                "display": "grid",
                "gridTemplateColumns": "repeat(auto-fit, minmax(280px, 1fr))",
                "gap": "1rem",
                "width": "100%",
            },
        )

        vertices_data = dag.AgGrid(
            id=self.ids.vertices_data_grid,
            columnDefs=[
                {
                    "headerName": "Vertex",
                    "field": "vertex",
                    "valueFormatter": {
                        "function": "params.data.type + params.data.vertex",
                    },
                    "headerClass": "center-aligned-header",
                    "cellClass": "center-aligned-cell",
                },
                {
                    "headerName": "Demand",
                    "field": "demand",
                    "headerClass": "center-aligned-header",
                    "cellClass": "center-aligned-cell",
                },
                {
                    "headerName": "X",
                    "field": "x",
                    "headerClass": "center-aligned-header",
                    "cellClass": "center-aligned-cell",
                },
                {
                    "headerName": "Y",
                    "field": "x",
                    "headerClass": "center-aligned-header",
                    "cellClass": "center-aligned-cell",
                },
            ],
            rowData=self._get_vertices_data(instance),
            columnSize="responsiveSizeToFit",
            className="ag-theme-quartz",
            defaultColDef={
                "filter": True,
                "resizable": True,
                "sortable": True,
            },
        )

        distance_matrix = (
            html.Div(
                dcc.Graph(
                    id=self.ids.distance_matrix_graph,
                    config={"displayModeBar": False},
                    figure=self._render_distance_matrix(instance),
                ),
            ),
        )

        super().__init__(
            id="instance-details-modal",
            size="98%",
            withCloseButton=False,
            children=dmc.Tabs(
                [
                    dmc.TabsList(tabs_options),
                    dmc.TabsPanel(
                        instance_details,
                        value="instance-details",
                    ),
                    dmc.TabsPanel(
                        vertices_data,
                        value="vertices-data",
                    ),
                    dmc.TabsPanel(
                        distance_matrix,
                        value="distance-matrix",
                    ),
                ],
                value="instance-details",
            ),
        )

    @classmethod
    def _get_vertices_data(cls, instance: Instance) -> list[dict]:
        """Get vertices data for the grid."""
        return (
            [
                {
                    "vertex": 0,
                    "type": "D",
                    "x": instance.depot.x,
                    "y": instance.depot.y,
                }
            ]
            + [
                {
                    "vertex": id,
                    "type": "S",
                    "x": sat.x,
                    "y": sat.y,
                }
                for id, sat in instance.satellites.items()
            ]
            + [
                {
                    "vertex": id,
                    "type": "C",
                    "demand": customer.demand,
                    "x": customer.x,
                    "y": customer.y,
                }
                for id, customer in instance.customers.items()
            ]
        )

    @classmethod
    def _render_instance_details(cls, instance: Instance) -> list:
        color = "light-dark(var(--mantine-color-dark-4), var(--mantine-color-dark-1))"

        def _render_panel(title: str, items: list[str]) -> dmc.Card:
            return dmc.Card(
                withBorder=True,
                shadow="sm",
                radius="md",
                style={"height": "100%", "boxSizing": "border-box"},
                children=[
                    dmc.CardSection(
                        withBorder=True,
                        inheritPadding=True,
                        py="xs",
                        children=dmc.Text(title, fw=600, c="title"),
                    ),
                    *[
                        dmc.Text(
                            item,
                            mt="xs",
                            size="md",
                            c=color,
                        )
                        for item in items
                    ],
                ],
            )

        return [
            _render_panel(
                "Network Size",
                [
                    f"Satellites: {len(instance.satellites)}",
                    f"Customers: {len(instance.customers)}",
                ],
            ),
            _render_panel(
                "First Echelon",
                cls._get_vehicle_specs(instance.trucks, "Trucks", False),
            ),
            _render_panel(
                "Second Echelon",
                cls._get_vehicle_specs(
                    instance.city_freighters, "City Freighters", True
                ),
            ),
        ]

    @classmethod
    def _render_distance_matrix(cls, instance: Instance) -> list:
        """Render the distance matrix."""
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

        return fig

    @staticmethod
    def _get_vehicle_specs(
        specs: VehicleSpecs, vehicle_name: str, sat_limit: bool
    ) -> list[str]:
        """Format vehicle specifications for display."""
        data = [
            f"{vehicle_name}: {specs.count}",
            f"Cap.: {specs.capacity}",
        ]
        if sat_limit:
            data.insert(1, f"Max/sat.: {specs.max_per_location}")
        if abs(specs.cost_per_distance - 1) > 1e-5:
            data.append(f"Cost/dist.: {specs.cost_per_distance}")
        if abs(specs.fixed_cost) > 1e-5:
            data.append(f"Fixed: {specs.fixed_cost}")
        return data

    @callback(
        Output(ids.instance_details, "children"),
        Output(ids.vertices_data_grid, "rowData"),
        Output(ids.distance_matrix_graph, "figure"),
        Output(ids.vertices_data_grid, "className"),
        Output(ids.distance_matrix_graph, "template"),
        Input(SELECTED_INSTANCE_STORE, "data"),
        State(COLOR_SCHEME_STORE, "data"),
        prevent_initial_call=True,
    )
    def update_instance_details(selected_instance: dict, color_scheme: str) -> list:
        """Update the instance details when a new instance is selected."""
        selected_instance = SelectedInstance(**selected_instance)
        instance = InstanceRepository.get_selected(selected_instance)
        instance_details = InstanceDetailsModal._render_instance_details(instance)
        vertices_data = InstanceDetailsModal._get_vertices_data(instance)
        distance_matrix = InstanceDetailsModal._render_distance_matrix(instance)

        if color_scheme == "light":
            grid_theme = "ag-theme-quartz"
            matrix_theme = "mantine_light"
        else:
            grid_theme = "ag-theme-alpine-dark"
            matrix_theme = "mantine_dark"

        return (
            instance_details,
            vertices_data,
            distance_matrix,
            grid_theme,
            matrix_theme,
        )
