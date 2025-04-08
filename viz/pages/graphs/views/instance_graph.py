from itertools import chain
from operator import attrgetter

from dash import Input, Output, State, callback, dcc, html
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
from models.instance import Instance
from models.solution_data import Route, Solution
from models.solution_identifier import SolutionIdentifier
from plotly import graph_objects as go

from ..store_ids import (
    SELECTED_INSTANCE_STORE,
    SELECTED_SOLUTION_INDEX_STORE,
    SOLUTION_DATA_ID_VALUE,
)

FE_ROUTES_COLORS = [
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

SE_ROUTES_COLORS = [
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


class InstanceGraph(html.Div):
    """Visualizes the instance graph for the 2EVRP problem."""

    def __init__(self):
        super().__init__(
            [
                dcc.Loading(
                    type="circle",
                    children=[
                        html.Div(
                            [
                                dcc.Graph(
                                    id="instance-graph",
                                    config={
                                        "displayModeBar": True,
                                        "scrollZoom": False,
                                        "modeBarButtonsToAdd": [
                                            "drawopenpath",
                                            "eraseshape",
                                        ],
                                    },
                                    style={
                                        "width": "100%",
                                        "height": "min(calc(100vw * 0.8), 600px)",
                                    },
                                ),
                                html.Div(
                                    id="solution-toggle-container",
                                    hidden=True,
                                    children=dcc.Checklist(
                                        id="solution-toggle",
                                        options=[
                                            {"label": " Solution", "value": "show"}
                                        ],
                                        value=["show"],
                                        persistence=True,
                                        persistence_type="session",
                                        className="checkbox-container custom-checklist",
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
                            className="graph-wrapper",
                            style={"position": "relative"},
                            hidden=True,
                        ),
                    ],
                    overlay_style={"visibility": "visible"},
                ),
            ],
            className="graph-section",
        )


class InstanceGraphFig(go.Figure):
    """Visualizes the instance graph for the 2EVRP problem."""

    def __init__(
        self,
        instance: Instance,
        solution: Solution | None = None,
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
                "gridcolor": "#EEEEEE",
                "zerolinecolor": "#EEEEEE",
                "zerolinewidth": 3,
                "dtick": dtick,
            },
            yaxis={
                "showgrid": True,
                "gridcolor": "#EEEEEE",
                "zerolinecolor": "#EEEEEE",
                "zerolinewidth": 3,
                "dtick": dtick,
            },
            plot_bgcolor="#f8fafc",
            paper_bgcolor="#f8fafc",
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
                    **self.STYLE["customer"],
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
                marker=self.STYLE["satellite"],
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
                marker=self.STYLE["depot"],
                hovertemplate="Depot (0)<br>x: %{x}<br>y: %{y}<extra></extra>",
            )
        )

    def _add_first_echelon_routes(self, routes: list[Route]):
        """Add first echelon routes to the visualization."""
        for i, route in enumerate(routes, 1):
            x_coords, y_coords = zip(*self._get_route_points(route))
            color = FE_ROUTES_COLORS[i % len(FE_ROUTES_COLORS)]
            style = {**self.ROUTE_STYLE["first_echelon"], "color": color}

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
        for i, route in enumerate(routes, 1):
            x_coords, y_coords = zip(*self._get_route_points(route))
            color = SE_ROUTES_COLORS[i % len(SE_ROUTES_COLORS)]
            style = {**self.ROUTE_STYLE["second_echelon"], "color": color}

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

    STYLE = {
        "first_echelon": {"color": "#ff0000", "width": 3},
        "second_echelon": {"color": "#0000ff", "width": 1},
        "depot": {"symbol": "star", "size": 15, "color": "#000000"},
        "satellite": {"symbol": "square", "size": 12, "color": "#ff8c00"},
        "customer": {"symbol": "circle", "size": 8, "color": "#4169e1"},
    }

    ROUTE_STYLE = {
        "first_echelon": {"width": 3, "dash": "dash"},
        "second_echelon": {"width": 2, "dash": "solid"},
        "selected": {"width": 4, "dash": None},
        "unselected": {"width": 1, "dash": "dot"},
    }


@callback(
    Output("instance-graph", "figure"),
    Output("instance-graph-div", "hidden"),
    Output("solution-toggle-container", "hidden"),
    Input(SELECTED_SOLUTION_INDEX_STORE, "data"),
    Input("window-dimensions", "data"),
    State(SELECTED_INSTANCE_STORE, "data"),
    State(SOLUTION_DATA_ID_VALUE, "value"),
    prevent_initial_call=True,
)
def update_selected_info(
    solution_index: int | None,
    window_dimensions: dict,
    instance_data: dict | None,
    solution_id: str | None,
):
    """Update the instance graph based on the selected solution identifier and index."""
    # Basic validation
    if not instance_data or solution_index is None or solution_id is None:
        return go.Figure(), True, True  # Return empty figure, hide graph and toggle

    instance_set = instance_data["set"]
    instance_name = instance_data["name"]

    # Check if instance exists (though should be guaranteed by selector)
    if not InstanceRepository.exists(instance_set, instance_name):
        return go.Figure(), True, True

    instance = InstanceRepository.get(instance_set, instance_name)

    solution = None
    if solution_id is not None:
        solution_data = SolutionDataRepository.get(
            instance_set, instance_name, solution_id
        )
        solution = solution_data.solutions[solution_index].solution

    # Generate the graph figure
    instance_graph = InstanceGraphFig(
        instance,
        solution,
        window_dimensions=window_dimensions,
    )

    return instance_graph, False, (solution_id is None)
