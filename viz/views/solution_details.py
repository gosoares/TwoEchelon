from dash import Dash, Input, Output, State, html
from models.instance import Instance
from models.solution_data import Route, Solution

from .instance_graph import FE_ROUTES_COLORS, SE_ROUTES_COLORS


class SolutionDetails(html.Div):

    def __init__(self, app: Dash, instance_store: str, selected_solution_store: str):
        super().__init__(
            id="solutions-details",
            hidden=True,
        )

        @app.callback(
            Output("solution-details", "children"),
            Output("solution-details", "hidden"),
            Input(selected_solution_store, "data"),
            State(instance_store, "data"),
        )
        def update_solution_details(selected_solution: str, instance: str):
            """Update the solution details based on the selected solution."""
            if not selected_solution or not instance:
                return None, True

            return (
                SolutionDetailsView(
                    Instance.from_dict(instance),
                    Solution.from_dict(selected_solution["solution"]),
                ),
                False,
            )


class SolutionDetailsView(html.Details):
    """Displays details about the selected solution."""

    def __init__(self, instance: Instance, solution: Solution | None):
        if not solution:
            super().__init__()
            return

        fe_routes = self._create_route_elements(
            solution.fe_routes,
            instance,
            FE_ROUTES_COLORS,
            is_first_echelon=True,
        )
        se_routes = self._create_route_elements(
            solution.se_routes,
            instance,
            SE_ROUTES_COLORS,
            is_first_echelon=False,
        )

        super().__init__(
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
