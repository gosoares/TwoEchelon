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
                html.Div(
                    dcc.Graph(
                        id="instance-graph",
                        style={
                            "width": "100%",
                            "aspectRatio": "1.3",
                        },
                    ),
                    id="instance-graph-div",
                    style={
                        "display": "none",
                    },
                ),
                html.Div(
                    dcc.Loading(
                        type="circle",
                        children=html.Div(),
                        style={
                            "position": "absolute",
                            "top": "50%",
                            "left": "50%",
                            "transform": "translate(-50%, -50%)",
                            "pointerEvents": "none",
                            "zIndex": 1000,
                        },
                    ),
                    id="instance-graph-loading",
                ),
            ],
            style={
                "marginTop": "20px",
                "padding": "20px",
                "borderRadius": "12px",
                "backgroundColor": "#f0f9ff",
                "border": "1px solid #bae6fd",
                "color": "#0c4a6e",
                "fontSize": "16px",
            },
        )

        # Update instance graph when a new solution is selected
        @app.callback(
            [
                Output("instance-graph", "figure"),
                Output("instance-graph-div", "style"),
                Output("instance-graph-loading", "style"),
            ],
            Input(solution_store, "data"),
            State(instance_store, "data"),
        )
        def update_selected_info(solution_dict: dict | None, instance_dict: dict):
            instance = Instance.from_dict(instance_dict)
            solution = Solution.from_dict(solution_dict) if solution_dict else None
            instance_graph = InstanceGraphFig(instance, solution)

            return (
                instance_graph,
                dict(display="block"),
                dict(display="none"),
            )


class InstanceGraphFig(go.Figure):
    """Visualizes the instance graph for the 2EVRP problem."""

    STYLE = {
        "first_echelon": {"color": "#ff0000", "width": 3},
        "second_echelon": {"color": "#0000ff", "width": 1},
        "depot": {"symbol": "star", "size": 15, "color": "#000000"},
        "satellite": {"symbol": "square", "size": 12, "color": "#ff8c00"},
        "customer": {"symbol": "circle", "size": 8, "color": "#4169e1"},
    }

    def __init__(self, instance: Instance, solution: Solution | None = None):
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
                "text": f"{instance.set}/{instance.name.removesuffix('.dat')}",
                "xanchor": "center",
                "yanchor": "top",
                "x": 0.5,
                "y": 0.95,
                "font": {
                    "size": 20,
                    "weight": "bold",
                },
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
            plot_bgcolor="white",
            paper_bgcolor="white",
            xaxis_range=[min_x - 0.1 * x_range, max_x + 0.1 * x_range],
            yaxis_range=[min_y - 0.1 * y_range, max_y + 0.1 * y_range],
            legend={"groupclick": "toggleitem"},
        )

    def _add_customers(self):
        x_coords, y_coords, demands = zip(
            *(map(attrgetter("x", "y", "demand"), self._instance.customers.values()))
        )
        self.add_trace(
            go.Scatter(
                x=x_coords,
                y=y_coords,
                mode="markers",
                name="Customers",
                legendrank=3,  # Show after satellites in legend
                marker={
                    **self.STYLE["customer"],
                    "size": [demand * 0.005 + 8 for demand in demands],
                },
                hovertemplate="Customer %{customdata[0]}<br>"
                "x: %{x}<br>"
                "y: %{y}<br>"
                "Demand: %{customdata[1]}<extra></extra>",
                customdata=list(zip(list(self._instance.customers.keys()), demands)),
            )
        )

    def _add_satellites(self):
        """Add satellite markers to the visualization (rendered last for visibility)."""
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
                legendrank=2,  # After depot (1), before customers (3)
                hovertemplate="Satellite %{customdata}<br>"
                "x: %{x}<br>"
                "y: %{y}<extra></extra>",
                customdata=satellite_ids,
            )
        )

    def _add_depot(self):
        """Add depot marker to the visualization."""
        self.add_trace(
            go.Scatter(
                x=[self._instance.depot.x],
                y=[self._instance.depot.y],
                mode="markers",
                name="Depot",
                legendrank=1,  # Show first in legend
                marker=self.STYLE["depot"],
                hovertemplate="Depot (0)<br>" "x: %{x}<br>" "y: %{y}<extra></extra>",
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
        """Get the coordinates for a route's vertices."""
        points = []

        points.append(
            (self._instance[route.source].x, self._instance[route.source].y)
        )  # Start at source

        # Add intermediate vertices
        for vertex in route.vertices:
            points.append((self._instance[vertex].x, self._instance[vertex].y))

        points.append(points[0])  # Close the route
        return points

    def _range_x_y(self):
        """Calculate the range of x and y coordinates."""
        x_coords = [self._instance.depot.x] + [
            loc.x
            for loc in chain(
                self._instance.satellites.values(), self._instance.customers.values()
            )
        ]
        y_coords = [self._instance.depot.y] + [
            loc.y
            for loc in chain(
                self._instance.satellites.values(),
                self._instance.customers.values(),
                [self._instance.depot],
            )
        ]
        return min(x_coords), max(x_coords), min(y_coords), max(y_coords)

    # Color palettes for routes
    FIRST_ECHELON_COLORS = [
        # Dark, strong colors for first echelon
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
        # Broader palette for second echelon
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
        "first_echelon": {
            "width": 3,
            "dash": "dash",
        },
        "second_echelon": {
            "width": 2,
            "dash": "solid",
        },
        "selected": {
            "width": 4,
            "dash": None,
        },
        "unselected": {
            "width": 1,
            "dash": "dot",
        },
    }
