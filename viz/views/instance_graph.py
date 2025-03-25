from itertools import chain
from operator import attrgetter

from dash import Dash, Input, Output, State, dcc, html
from models.instance import Instance
from models.solution_data import Route, Solution
from plotly import graph_objects as go


class InstanceGraph(html.Div):
    """Visualizes the instance graph for the 2EVRP problem."""

    def __init__(self, app: Dash, instance_store: str, solution_store: str):
        super().__init__(
            [
                html.Div(id="window-width-store", style={"display": "none"}),
                dcc.Loading(
                    type="circle",
                    children=[
                        html.Div(
                            [
                                dcc.Graph(
                                    id="instance-graph",
                                    config={
                                        "displayModeBar": True,
                                        "scrollZoom": True,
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
                        html.Div(id="solution-details", className="solution-details"),
                    ],
                    overlay_style={"visibility": "visible"},
                ),
            ],
            className="graph-section",
        )

        # Track window width
        app.clientside_callback(
            """
            function() {
                function updateWidth() {
                    return window.innerWidth;
                }
                window.onresize = function() {
                    if (!window.preventUpdate) {
                        window.preventUpdate = true;
                        setTimeout(function() {
                            window.preventUpdate = false;
                            updateWidth();
                        }, 100);
                    }
                };
                return updateWidth();
            }
            """,
            Output("window-width-store", "children"),
            Input("instance-graph-div", "id"),
        )

        @app.callback(
            Output("instance-graph", "figure"),
            Output("instance-graph-div", "hidden"),
            Output("solution-details", "children"),
            Output("solution-toggle-container", "hidden"),
            Input(solution_store, "data"),
            Input("window-width-store", "children"),
            Input("solution-toggle", "value"),
            State(instance_store, "data"),
        )
        def update_selected_info(
            solution_dict: dict | None,
            window_width: str | None,
            toggle_value: list,
            instance_dict: dict,
        ):
            instance = Instance.from_dict(instance_dict)
            solution = (
                Solution.from_dict(solution_dict)
                if solution_dict and ("show" in (toggle_value or []))
                else None
            )

            # Show legend only if window width is greater than 768px
            show_legend = True
            if window_width is not None and int(window_width) <= 768:
                show_legend = False

            instance_graph = InstanceGraphFig(
                instance, solution, showlegend=show_legend
            )
            solution_details = SolutionDetails(instance, solution)
            return instance_graph, False, solution_details, (solution_dict is None)


class SolutionDetails(html.Div):
    """Displays details about the selected solution."""

    def __init__(self, instance: Instance, solution: Solution | None):
        if not solution:
            super().__init__()
            return

        fe_routes = self._create_route_elements(
            solution.fe_routes,
            instance,
            InstanceGraphFig.FIRST_ECHELON_COLORS,
            is_first_echelon=True,
        )
        se_routes = self._create_route_elements(
            solution.se_routes,
            instance,
            InstanceGraphFig.SECOND_ECHELON_COLORS,
            is_first_echelon=False,
        )

        super().__init__(
            html.Details(
                [
                    html.Summary("Routes", className="routes-summary"),
                    html.Div(
                        [
                            html.H3("First Echelon", className="route-section-title"),
                            html.Div(fe_routes, className="routes-list"),
                            html.H3("Second Echelon", className="route-section-title"),
                            html.Div(se_routes, className="routes-list"),
                        ],
                        className="routes-content",
                    ),
                ],
                open=False,
                className="routes-details",
            ),
        )

    def _create_route_elements(
        self,
        routes: list[Route],
        instance: Instance,
        color_palette: list[str],
        is_first_echelon: bool,
    ) -> list:
        """Create route elements with consistent styling."""
        route_elements = []
        for i, route in enumerate(routes, 1):
            color = color_palette[i % len(color_palette)]

            if is_first_echelon:
                vertices_str = " → ".join(
                    map(lambda x: f"{x[0]}[{x[1]}]", zip(route.vertices, route.demands))
                )
                load = sum(route.demands)
            else:
                vertices_str = " → ".join(map(str, route.vertices))
                load = route.get_load(instance)

            vertices_str = f"{route.source} → {vertices_str} → {route.source}"

            route_elements.append(
                html.Div(
                    [
                        html.Span(
                            "■", className="route-indicator", style={"color": color}
                        ),
                        html.Span(
                            [
                                html.Div(
                                    f"Route {i}  -  Cost: {route.get_cost(instance):.2f}    Load: {load}",
                                    className="route-header",
                                ),
                                html.Div(vertices_str, className="route-vertices"),
                            ],
                            className="route-text",
                        ),
                    ],
                    className="route-item",
                )
            )
        return route_elements


class InstanceGraphFig(go.Figure):
    """Visualizes the instance graph for the 2EVRP problem."""

    def __init__(
        self,
        instance: Instance,
        solution: Solution | None = None,
        showlegend: bool = True,
    ):
        super().__init__()
        self._instance = instance

        if solution:
            self._add_first_echelon_routes(solution.fe_routes)
            self._add_second_echelon_routes(solution.se_routes)

        self._add_depot()
        self._add_customers()
        self._add_satellites()  # Satellites added last to appear on top

        min_x, max_x, min_y, max_y = self._range_x_y()
        x_range = max_x - min_x
        y_range = max_y - min_y
        dtick = int(max(x_range, y_range) / 15)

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
            legend={"groupclick": "toggleitem"},
            margin={"t": 50, "b": 20, "l": 20, "r": 20},
        )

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
                    "Satellite %{customdata}<br>" "x: %{x}<br>" "y: %{y}<extra></extra>"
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
            color = self.FIRST_ECHELON_COLORS[i % len(self.FIRST_ECHELON_COLORS)]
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
            color = self.SECOND_ECHELON_COLORS[i % len(self.SECOND_ECHELON_COLORS)]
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

    FIRST_ECHELON_COLORS = [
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

    SECOND_ECHELON_COLORS = [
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

    ROUTE_STYLE = {
        "first_echelon": {"width": 3, "dash": "dash"},
        "second_echelon": {"width": 2, "dash": "solid"},
        "selected": {"width": 4, "dash": None},
        "unselected": {"width": 1, "dash": "dot"},
    }
