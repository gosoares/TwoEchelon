from itertools import chain
from operator import attrgetter

from models.instance import Instance
from models.solution_data import Route, Solution
from plotly import graph_objects as go


class InstanceGraph(go.Figure):
    """Visualizes the instance graph for the 2EVRP problem."""

    STYLE = {
        "first_echelon": {"color": "#ff0000", "width": 3},
        "second_echelon": {"color": "#0000ff", "width": 1},
        "depot": {"symbol": "star", "size": 15, "color": "#000000"},
        "satellite": {"symbol": "square", "size": 12, "color": "#ff8c00"},
        "customer": {"symbol": "circle", "size": 8, "color": "#4169e1"},
    }

    def __init__(self, instance: Instance):
        super().__init__()
        self._instance = instance
        self._solution_traces = []  # Store solution traces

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
                "showticklabels": True,
                "showgrid": True,
                "gridcolor": "#EEEEEE",
                "title": None,
                "dtick": dtick,
            },
            yaxis={
                "showticklabels": True,
                "showgrid": True,
                "gridcolor": "#EEEEEE",
                "title": None,
                "dtick": dtick,
                # "scaleanchor": "x",  # Make y-axis scale match x-axis
                # "scaleratio": 1,  # 1:1 ratio between x and y
            },
            plot_bgcolor="white",
            paper_bgcolor="white",
            xaxis_range=[min_x - 0.1 * x_range, max_x + 0.1 * x_range],
            yaxis_range=[min_y - 0.1 * y_range, max_y + 0.1 * y_range],
            legend={"groupclick": "toggleitem"},
        )

    def add_solution(self, solution: Solution):
        """Add solution routes to the visualization."""

        self._solution = solution
        # Clear any existing solution routes
        for trace in self._solution_traces:
            self.delete_trace(trace)
        self._solution_traces.clear()

        # Add new solution routes
        self._add_first_echelon_routes(solution.fe_routes)
        self._add_second_echelon_routes(solution.se_routes)

    def update_route_visibility(
        self,
        fe_visible_routes: list[int] | None = None,
        se_visible_routes: list[int] | None = None,
    ):
        """Update the visibility of routes.

        Args:
            fe_visible_routes: List of visible first echelon route indices
            se_visible_routes: List of visible second echelon route indices
        """
        # Update first echelon routes
        if fe_visible_routes is not None:
            for i in range(len(self._solution.fe_routes)):
                visible = i + 1 in fe_visible_routes
                self.update_traces(
                    visible=visible,
                    line={
                        **self.ROUTE_STYLE["first_echelon"],
                        **(
                            self.ROUTE_STYLE["selected"]
                            if visible
                            else self.ROUTE_STYLE["unselected"]
                        ),
                    },
                    selector=dict(name=f"FE Route {i + 1}"),
                )

        # Update second echelon routes
        if se_visible_routes is not None:
            for i in range(len(self._solution.se_routes)):
                visible = i + 1 in se_visible_routes
                self.update_traces(
                    visible=visible,
                    line={
                        **self.ROUTE_STYLE["second_echelon"],
                        **(
                            self.ROUTE_STYLE["selected"]
                            if visible
                            else self.ROUTE_STYLE["unselected"]
                        ),
                    },
                    selector=dict(name=f"SE Route {i + 1}"),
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

        edges_count = {}  # track edges for curve rendering
        for route in routes:
            prev = 0
            for v in route.vertices:
                edge = (prev, v)
                edges_count[edge] = edges_count.get(edge, 0) + 1
                prev = v
            edge = (prev, route.source)
            edges_count[edge] = edges_count.get(edge, 0) + 1

        for i, route in enumerate(routes, 1):
            x_coords, y_coords = zip(*self._get_route_points(route))

            trace = self.add_trace(
                go.Scatter(
                    x=list(x_coords),
                    y=list(y_coords),
                    mode="lines",
                    name=f"Route {i}",
                    line={**self.ROUTE_STYLE["first_echelon"]},
                    legendgroup="fe",
                    legendgrouptitle_text="First Echelon",
                    showlegend=True,
                )
            )
            self._solution_traces.append(trace)

    def _add_second_echelon_routes(self, routes: list[Route]):
        """Add second echelon routes to the visualization."""
        for i, route in enumerate(routes, 1):
            x_coords, y_coords = zip(*self._get_route_points(route))

            trace = self.add_trace(
                go.Scatter(
                    x=list(x_coords),
                    y=list(y_coords),
                    mode="lines",
                    name=f"Route {i}",
                    line={**self.ROUTE_STYLE["second_echelon"]},
                    legendgroup="se",
                    legendgrouptitle_text="Second Echelon",
                    showlegend=True,
                )
            )
            self._solution_traces.append(trace)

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

    ROUTE_STYLE = {
        "first_echelon": {
            "color": "#ff0000",
            "width": 3,
            "dash": None,
        },
        "second_echelon": {
            "color": "#0000ff",
            "width": 2,
            "dash": None,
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
