"""Solution details view components."""

from dash import Input, Output, State, callback, html
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
from models.instance import Instance
from models.solution_data import Route, Solution, SolutionData
from models.solution_identifier import SolutionIdentifier

from ..store_ids import (
    SELECTED_INSTANCE_STORE,
    SELECTED_SOLUTION_INDEX_STORE,
    SOLUTION_DATA_ID_VALUE,
)
from .instance_graph import FE_ROUTES_COLORS, SE_ROUTES_COLORS


class SolutionDetails(html.Div):
    """Container for solution details."""

    def __init__(self):
        super().__init__(
            id="solutions-details",
            hidden=True,
        )


class SolutionDetailsView(html.Details):
    """Displays details about the selected solution."""

    def __init__(
        self,
        instance: Instance,
        solution: Solution | None,
        solution_data: SolutionData,
    ):
        if not solution:
            super().__init__()
            return

        info_sections = []
        if solution_data.params:
            info_sections.append(self._create_execution_section(solution_data))
        if solution_data.sp_result:
            info_sections.append(self._create_sp_section(solution_data))

        sections = [self._create_routes_section(instance, solution)]
        if info_sections:
            sections.append(
                html.Div(
                    info_sections,
                    className="info-sections",
                )
            )
        if solution_data.intra_move_names:
            sections.append(self._create_moves_section(solution_data))

        super().__init__(
            [
                html.Summary("Solution Details", className="solution-summary"),
                html.Div(sections, className="solution-content"),
            ],
            open=True,
            className="solution-details",
        )

    def _calculate_move_counts(self, solution_data: SolutionData) -> dict:
        """Pre-calculate move counts for both echelons."""
        counts = {"intra": {"fe": {}, "se": {}}, "inter": {"fe": {}, "se": {}}}

        # Initialize counts
        for move in solution_data.intra_move_names:
            counts["intra"]["fe"][move] = 0
            counts["intra"]["se"][move] = 0
        for move in solution_data.inter_move_names:
            counts["inter"]["fe"][move] = 0
            counts["inter"]["se"][move] = 0

        # Calculate counts in a single pass
        for solution in solution_data.solutions:
            # First echelon counts
            if solution.fe_move_stats:
                if solution.fe_move_stats.nb_apply_intra:
                    for move, count in solution.fe_move_stats.nb_apply_intra.items():
                        counts["intra"]["fe"][move] += count
                if solution.fe_move_stats.nb_apply_inter:
                    for move, count in solution.fe_move_stats.nb_apply_inter.items():
                        counts["inter"]["fe"][move] += count

            # Second echelon counts
            if solution.se_move_stats:
                if solution.se_move_stats.nb_apply_intra:
                    for move, count in solution.se_move_stats.nb_apply_intra.items():
                        counts["intra"]["se"][move] += count
                if solution.se_move_stats.nb_apply_inter:
                    for move, count in solution.se_move_stats.nb_apply_inter.items():
                        counts["inter"]["se"][move] += count

        return counts

    def _calculate_echelon_total(self, routes: list[Route], instance: Instance) -> float:
        """Calculate total cost for an echelon's routes."""
        return sum(route.get_cost(instance) for route in routes)

    def _create_routes_section(
        self, instance: Instance, solution: Solution
    ) -> html.Div:
        """Create the routes section."""
        fe_total = self._calculate_echelon_total(solution.fe_routes, instance)
        se_total = self._calculate_echelon_total(solution.se_routes, instance)

        return html.Div(
            [
                html.H3("Routes", className="section-title"),
                html.Div(
                    [
                        html.H4("First Echelon", className="subsection-title"),
                        html.Div(
                            [
                                html.Div(
                                    [
                                        "Total Cost: ",
                                        html.Span(
                                            f"{fe_total:.2f}",
                                            className="total-value"
                                        )
                                    ],
                                    className="echelon-total"
                                ),
                                *self._create_route_elements(
                                    solution.fe_routes,
                                    instance,
                                    FE_ROUTES_COLORS,
                                    is_first_echelon=True,
                                )
                            ],
                            className="routes-list",
                        ),
                        html.H4("Second Echelon", className="subsection-title"),
                        html.Div(
                            [
                                html.Div(
                                    [
                                        "Total Cost: ",
                                        html.Span(
                                            f"{se_total:.2f}",
                                            className="total-value"
                                        )
                                    ],
                                    className="echelon-total"
                                ),
                                *self._create_route_elements(
                                    solution.se_routes,
                                    instance,
                                    SE_ROUTES_COLORS,
                                    is_first_echelon=False,
                                )
                            ],
                            className="routes-list",
                        ),
                    ],
                    className="section-content",
                ),
            ],
            className="details-section",
        )

    def _create_execution_section(self, solution_data: SolutionData) -> html.Div:
        """Create the execution information section."""
        return html.Div(
            [
                html.H3("Execution Information", className="section-title"),
                html.Div(
                    [
                        html.Div(
                            f"Total Time: {self._parse_execution_time(solution_data.execution_time)}"
                        ),
                        html.Div(
                            f"Max Iterations: {solution_data.params.max_iterations}"
                        ),
                        html.Div(
                            f"No Improvement Limit: {solution_data.params.max_no_improvement_iterations}"
                        ),
                        html.Div(
                            f"Time Limit: {self._parse_execution_time(solution_data.params.time_limit)}"
                        ),
                        html.Div(f"Seed: {solution_data.params.seed}"),
                    ],
                    className="section-content",
                ),
            ],
            className="details-section",
        )

    def _create_moves_section(self, solution_data: SolutionData) -> html.Div:
        """Create the neighborhood moves section."""

        move_counts = self._calculate_move_counts(solution_data)

        def create_move_li(move: str, move_type: str) -> html.Li:
            """Create a list item for a move with both echelon counts."""
            return html.Li(
                [
                    html.Span(move),
                    html.Div(
                        [
                            html.Span(
                                str(move_counts[move_type]["fe"][move]),
                                className="move-count fe",
                            ),
                            html.Span(
                                str(move_counts[move_type]["se"][move]),
                                className="move-count se",
                            ),
                        ],
                        className="move-counts",
                    ),
                ]
            )

        return html.Div(
            [
                html.H3("Neighborhood Moves", className="section-title"),
                html.Div(
                    className="moves-groups section-content",
                    children=[
                        html.Div(
                            [
                                html.H4("Intra-Route"),
                                html.Ul(
                                    [
                                        create_move_li(move, "intra")
                                        for move in solution_data.intra_move_names
                                    ]
                                ),
                            ],
                            className="moves-group",
                        ),
                        html.Div(
                            [
                                html.H4("Inter-Route"),
                                html.Ul(
                                    [
                                        create_move_li(move, "inter")
                                        for move in solution_data.inter_move_names
                                    ]
                                ),
                            ],
                            className="moves-group",
                        ),
                    ],
                ),
            ],
            className="details-section",
        )

    def _parse_execution_time(self, execution_time: int) -> str:
        """Parse the execution time into a human-readable format."""
        if execution_time < 1000:
            return f"{execution_time} ms"
        elif execution_time < 60000:
            return f"{execution_time / 1000:.2g} s"
        else:
            return f"{execution_time / 60000:.2g} m"

    def _create_sp_section(self, solution_data: SolutionData) -> html.Div:
        """Create the set partitioning results section."""
        return html.Div(
            [
                html.H3("Set Partitioning", className="section-title"),
                html.Div(
                    [
                        html.Div(f"Status: {solution_data.sp_result.status}"),
                        html.Div(
                            f"Execution Time: {self._parse_execution_time(solution_data.sp_result.execution_time)}"
                        ),
                        html.Div(
                            f"First Echelon Routes: {solution_data.sp_result.nb_fe_routes}"
                        ),
                        html.Div(
                            f"Second Echelon Routes: {solution_data.sp_result.nb_se_routes}"
                        ),
                    ],
                    className="section-content",
                ),
            ],
            className="details-section",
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
                                    [
                                        html.Span(f"Route {i}"),
                                        html.Span(
                                            f"Cost: {route.get_cost(instance):.2f}",
                                            className="route-cost"
                                        ),
                                        html.Span(
                                            f"Load: {load}",
                                            className="route-load"
                                        )
                                    ],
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


@callback(
    Output("solutions-details", "children"),
    Output("solutions-details", "hidden"),
    Input(SELECTED_SOLUTION_INDEX_STORE, "data"),
    State(SELECTED_INSTANCE_STORE, "data"),
    State(SOLUTION_DATA_ID_VALUE, "value"),
    prevent_initial_call=True,
)
def update_solution_details(
    selected_solution_index: int | None,
    instance_id: dict | None,
    solution_id: str | None,
):
    """Update the solution details based on the selected solution."""
    if selected_solution_index is None or instance_id is None or solution_id is None:
        return None, True  # Not enough info

    instance = InstanceRepository.get(instance_id["set"], instance_id["name"])
    solution_data = SolutionDataRepository.get(instance.set, instance.name, solution_id)

    solution = solution_data.solutions[selected_solution_index].solution

    return (
        SolutionDetailsView(instance, solution, solution_data),
        False,
    )
