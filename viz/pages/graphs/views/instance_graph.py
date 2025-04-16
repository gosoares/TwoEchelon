from itertools import chain
from operator import attrgetter

from dash import Input, Output, State, callback, dcc, html
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
from models.instance import Instance
from models.solution_data import Route, Solution
from plotly import graph_objects as go
import dash_mantine_components as dmc

from models.selected_instance import SelectedInstance

from store_ids import (
    SELECTED_INSTANCE_STORE,
    SELECTED_SOLUTION_INDEX_STORE,
    COLOR_SCHEME_STORE,
)


class InstanceGraph(dmc.Card):
    """Visualizes the instance graph for the 2EVRP problem."""

    class ids:
        instance_graph = {
            "type": "graph",
            "index": "InstanceGraph",
        }

    def __init__(self):
        super().__init__(
            withBorder=True,
            p=0,
            children=[
                html.Div(
                    [
                        dmc.LoadingOverlay(
                            visible=False,
                            id="instance-graph-loading",
                            overlayProps={"blur": 4},
                            zIndex=10,
                        ),
                        dcc.Graph(
                            id=self.ids.instance_graph,
                            config={
                                "displayModeBar": True,
                                "scrollZoom": False,
                                "modeBarButtonsToAdd": [
                                    "drawopenpath",
                                    "eraseshape",
                                ],
                            },
                            style={"width": "100%", "height": "100%"},
                        ),
                        html.Div(
                            id="solution-toggle-container",
                            hidden=True,
                            children=dmc.CheckboxCard(
                                id="solution-toggle",
                                px="xs",
                                py=3,
                                w="auto",
                                checked=True,
                                children=dmc.Group(
                                    gap="xs",
                                    children=[
                                        dmc.CheckboxIndicator(size="xs"),
                                        dmc.Text("Solution", c="indigo", size="sm"),
                                    ],
                                ),
                            ),
                            style={
                                "position": "absolute",
                                "bottom": "10px",
                                "right": "10px",
                                "z-index": 1000,
                            },
                        ),
                    ],
                    id="instance-graph-div",
                    style={
                        "position": "relative",
                        "width": "100%",
                        "height": "min(calc(100vw * 0.8), 600px)",
                    },
                ),
            ],
        )

    @callback(
        Output(ids.instance_graph, "figure"),
        Output("instance-graph-div", "hidden"),
        Output("solution-toggle-container", "hidden"),
        Output("instance-graph-loading", "overlayProps"),
        Input(SELECTED_SOLUTION_INDEX_STORE, "data"),
        Input("solution-toggle", "checked"),
        Input("window-dimensions", "data"),
        State(SELECTED_INSTANCE_STORE, "data"),
        State(COLOR_SCHEME_STORE, "data"),
        running=[(Output("instance-graph-loading", "visible"), True, False)],
        prevent_initial_call=True,
    )
    def update_selected_info(
        solution_index: int | None,
        show_solution: bool,
        window_dimensions: dict,
        instance_data: dict,
        color_scheme: str,
    ):
        """Update the instance graph based on the selected solution identifier and index."""
        selected_instance = SelectedInstance.from_dict(instance_data)

        instance = InstanceRepository.get(selected_instance.set, selected_instance.name)

        solution = None
        if selected_instance.solution_data is not None and solution_index is not None:
            solution_data = SolutionDataRepository.get_selected(selected_instance)
            solution = solution_data.solutions[solution_index].solution

        # Generate the graph figure
        instance_graph = InstanceGraphFig(
            instance,
            solution if show_solution else None,
            color_scheme,
            window_dimensions=window_dimensions,
        )
        overlay_props = {"opacity": 0}  # no blurring after the first load

        return (
            instance_graph,
            False,
            (selected_instance.solution_data is None),
            overlay_props,
        )

    class marker_styles:
        depot = dict(
            color="#00bfff",
            size=15,
            symbol="star",
        )

        satellite = dict(
            color="#ff8c00",
            size=12,
            symbol="square",
        )

        customer = dict(
            color="#4169e1",
            size=8,
            symbol="circle",
        )

    class route_styles:
        class fe:
            width = 3
            dash = "dash"
            colors = [
                "#1f77b4",
                "#d62728",
                "#2ca02c",
                "#9467bd",
                "#8c564b",
                "#e377c2",
                "#7f7f7f",
                "#bcbd22",
                "#17becf",
                "#ff7f0e",
            ]

        class se:
            width = 2
            dash = "solid"
            colors = [
                "#4e79a7",
                "#f28e2c",
                "#59a14f",
                "#e15759",
                "#76b7b2",
                "#edc949",
                "#af7aa1",
                "#ff9da7",
                "#9c755f",
                "#bab0ab",
                "#22577a",
                "#38a3a5",
                "#57cc99",
                "#80ed99",
                "#c7f9cc",
                "#e63946",
                "#a8dadc",
                "#457b9d",
                "#1d3557",
                "#006466",
                "#065a60",
                "#0b525b",
                "#144552",
                "#1b3a4b",
            ]


class InstanceGraphFig(go.Figure):
    """Visualizes the instance graph for the 2EVRP problem."""

    def __init__(
        self,
        instance: Instance,
        solution: Solution | None = None,
        color_scheme: str | None = None,
        window_dimensions: dict | None = None,
    ):
        super().__init__()
        self._instance = instance

        if solution:
            # Sort routes before adding them to ensure consistent coloring
            fe_routes = sorted(solution.fe_routes, key=self._get_route_sort_key)
            se_routes = sorted(solution.se_routes, key=self._get_route_sort_key)
            self._add_first_echelon_routes(fe_routes)
            self._add_second_echelon_routes(se_routes)

        self._add_depot()
        self._add_customers()
        self._add_satellites()  # Satellites added last to appear on top

        min_x, max_x, min_y, max_y = self._range_x_y()
        x_range = max_x - min_x
        y_range = max_y - min_y
        dtick = int(max(x_range, y_range) / 15)

        # Adjust margins and legend visibility based on screen width
        margin = {"t": 50, "b": 20, "l": 20, "r": 20}
        showlegend = True
        showlegend = True

        if window_dimensions and window_dimensions.get("width"):
            if window_dimensions["width"] < 768:
                showlegend = False
                margin["r"] = 5  # Minimal right margin on mobile
            else:
                margin["r"] = 100  # Space for legend on desktop

        self.update_layout(
            title={
                "text": f"{self._instance.set}/{self._instance.name.removesuffix('.dat')}",
                "xanchor": "center",
                "yanchor": "top",
                "x": 0.5,
                "y": 0.95,
                "font": {"size": 20},
            },
            xaxis={
                "showgrid": True,
                "zerolinewidth": 3,
                "dtick": dtick,
            },
            yaxis={
                "showgrid": True,
                "zerolinewidth": 3,
                "dtick": dtick,
            },
            autosize=True,
            showlegend=showlegend,
            legend={
                "groupclick": "toggleitem",
                "yanchor": "top",
                "y": 1,
                "xanchor": "left",
                "x": 1,
            },
            margin=margin,
            template="mantine_light" if color_scheme == "light" else "mantine_dark",
        )

    @staticmethod
    def _get_route_sort_key(route: Route) -> tuple:
        """Get a sort key for consistent route ordering."""
        vertices = route.vertices
        if len(route.vertices) > 2:
            # In instances with customer at a satellite location, it is equivalent to have it in the first or last position
            # So we remove the first and last vertices for sorting  to ensure consistent coloring
            vertices = vertices[1:-1]

        if vertices[0] < vertices[-1]:
            return route.source, tuple(vertices)
        else:
            return route.source, tuple(reversed(vertices))

    def _add_customers(self):
        """Add customer markers to the visualization."""
        x_coords, y_coords, demands = zip(
            *(map(attrgetter("x", "y", "demand"), self._instance.customers.values()))
        )
        self.add_trace(
            go.Scatter(
                x=x_coords,
                y=y_coords,
                mode="markers",
                name="Customers",
                legendgroup="vertices",
                legendgrouptitle_text="Locations",
                legendrank=3,  # Show after satellites in legend
                marker={
                    **InstanceGraph.marker_styles.customer,
                    "size": [demand * 0.005 + 8 for demand in demands],
                },
                hovertemplate=(
                    "Customer %{customdata[0]}<br>"
                    "x: %{x}<br>"
                    "y: %{y}<br>"
                    "Demand: %{customdata[1]}<extra></extra>"
                ),
                customdata=list(zip(list(self._instance.customers.keys()), demands)),
            )
        )

    def _add_satellites(self):
        """Add satellite markers (rendered last for visibility)."""
        x_coords, y_coords = zip(
            *(map(attrgetter("x", "y"), self._instance.satellites.values()))
        )
        satellite_ids = list(self._instance.satellites.keys())
        self.add_trace(
            go.Scatter(
                x=list(x_coords),
                y=list(y_coords),
                mode="markers",
                name="Satellites",
                marker=InstanceGraph.marker_styles.satellite,
                opacity=0.6,
                legendgroup="vertices",
                legendgrouptitle_text="Locations",
                legendrank=2,  # After depot (1), before customers (3)
                hovertemplate=(
                    "Satellite %{customdata}<br>x: %{x}<br>y: %{y}<extra></extra>"
                ),
                customdata=satellite_ids,
            )
        )

    def _add_depot(self):
        """Add depot marker."""
        self.add_trace(
            go.Scatter(
                x=[self._instance.depot.x],
                y=[self._instance.depot.y],
                mode="markers",
                name="Depot",
                legendgroup="vertices",
                legendgrouptitle_text="Locations",
                legendrank=1,  # Show first in legend
                marker=InstanceGraph.marker_styles.depot,
                hovertemplate="Depot (0)<br>x: %{x}<br>y: %{y}<extra></extra>",
            )
        )

    def _add_first_echelon_routes(self, routes: list[Route]):
        """Add first echelon routes to the visualization."""
        styles = InstanceGraph.route_styles.fe
        for i, route in enumerate(routes, 1):
            x_coords, y_coords = zip(*self._get_route_points(route))
            style = {
                "width": styles.width,
                "dash": styles.dash,
                "color": styles.colors[i % len(styles.colors)],
            }

            self.add_trace(
                go.Scatter(
                    x=list(x_coords),
                    y=list(y_coords),
                    mode="lines",
                    name=f"Route {i}",
                    line=style,
                    legendgroup="fe",
                    legendgrouptitle_text="First Echelon",
                    showlegend=True,
                )
            )

    def _add_second_echelon_routes(self, routes: list[Route]):
        """Add second echelon routes to the visualization."""
        styles = InstanceGraph.route_styles.se
        for i, route in enumerate(routes, 1):
            x_coords, y_coords = zip(*self._get_route_points(route))
            style = {
                "width": styles.width,
                "dash": styles.dash,
                "color": styles.colors[i % len(styles.colors)],
            }

            self.add_trace(
                go.Scatter(
                    x=list(x_coords),
                    y=list(y_coords),
                    mode="lines",
                    name=f"Route {i}",
                    line=style,
                    legendgroup="se",
                    legendgrouptitle_text="Second Echelon",
                    showlegend=True,
                )
            )

    def _get_route_points(self, route: Route) -> list[tuple[float, float]]:
        """Get coordinates for a route's vertices."""
        return [
            (self._instance[route.source].x, self._instance[route.source].y),  # Start
            *[
                (self._instance[v].x, self._instance[v].y) for v in route.vertices
            ],  # Path
            (self._instance[route.source].x, self._instance[route.source].y),  # End
        ]

    def _range_x_y(self):
        """Calculate x and y coordinate ranges."""
        locations = chain(
            [self._instance.depot],
            self._instance.satellites.values(),
            self._instance.customers.values(),
        )
        x_coords, y_coords = zip(*[(loc.x, loc.y) for loc in locations])
        return min(x_coords), max(x_coords), min(y_coords), max(y_coords)
