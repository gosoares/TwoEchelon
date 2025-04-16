"""Static display component for solution route details."""

from dash import callback, Input, Output, State, no_update
import dash_mantine_components as dmc

from models.solution_data import Solution, SolutionData, Route
from models.instance import Instance, Vertex, Satellite, Depot
from models.selected_instance import SelectedInstance
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository

from store_ids import SELECTED_INSTANCE_STORE, SELECTED_SOLUTION_INDEX_STORE


from .instance_graph import InstanceGraph


class SolutionDetailsView(dmc.Stack):
    """Main container for displaying solution details."""

    class ids:
        sol_routes_container = "sol-routes-container"
        execution_info_container = "execution-info-container"
        moves_info_container = "moves-info-container"
        sp_info_container = "sp-info-container"

    def __init__(self):
        super().__init__(
            children=[
                dmc.Box(id=self.ids.sol_routes_container),
                dmc.SimpleGrid(
                    cols={"base": 1, "sm": 2},
                    spacing="md",
                    children=[
                        dmc.Box(id=self.ids.execution_info_container, h="100%"),
                        dmc.Box(id=self.ids.sp_info_container, h="100%"),
                    ],
                ),
                # Moves Info below
                dmc.Box(id=self.ids.moves_info_container),
            ],
            id="solution-details-view",
            gap="md",
        )

    @callback(
        Output(ids.sol_routes_container, "children"),
        Output(ids.execution_info_container, "children"),
        Output(ids.moves_info_container, "children"),
        Output(ids.sp_info_container, "children"),
        Input(SELECTED_SOLUTION_INDEX_STORE, "data"),
        State(SELECTED_INSTANCE_STORE, "data"),
        prevent_initial_call=True,
    )
    def update_solution_display(solution_index, instance_data):
        """Update the solution display when the selected solution changes."""
        if solution_index is None or instance_data is None:
            return [no_update] * 4  # Return no_update for all outputs

        selected_instance = SelectedInstance.from_dict(instance_data)
        instance = InstanceRepository.get(selected_instance.set, selected_instance.name)
        solution_data = SolutionDataRepository.get_selected(selected_instance)
        solution = solution_data.solutions[solution_index].solution

        # Return all updates
        return (
            SolutionRoutesCard(instance, solution),
            ExecutionInfoCard(solution_data),
            NeighborhoodMovesCard(solution_data),
            SetPartitioningCard(solution_data),
        )


class SolutionRoutesCard(dmc.Card):
    """Card containing route displays for both echelons."""

    def __init__(self, instance: Instance, solution: Solution):
        self._instance = instance
        super().__init__(
            children=dmc.Stack(
                gap="md",
                children=[
                    EchelonRoutesSection(instance, solution.fe_routes, fe=True),
                    EchelonRoutesSection(instance, solution.se_routes, fe=False),
                ],
            ),
            withBorder=True,
        )


class EchelonRoutesSection(dmc.Stack):
    """Container for displaying routes of a specific echelon."""

    def __init__(self, instance: Instance, routes: list[Route], fe: bool):
        """Display container for routes of a specific echelon."""

        self._instance = instance
        self._routes = routes
        self._fe = fe

        # get styling from instance graph
        self._route_styles = (
            InstanceGraph.route_styles.fe if fe else InstanceGraph.route_styles.se
        )

        title = "FE" if fe else "SE"
        total_cost = sum(route.get_cost(instance) for route in routes)

        super().__init__(
            children=[
                # Header with stats
                dmc.Group(
                    [
                        dmc.Title(f"{title.upper()} Routes", order=3),
                        dmc.Badge(
                            children=f"Total Cost: {total_cost:.2f}",
                            color="blue",
                            size="lg",
                        ),
                    ],
                    justify="space-between",
                ),
                dmc.Stack(
                    children=[
                        self.create_route_display_card(r) for r in range(len(routes))
                    ],
                    gap="md",
                    w="100%",
                ),
            ],
        )

    def create_route_display_card(self, r: int) -> dmc.Card:
        """Create a display card for a route with vertices in a horizontal layout."""
        instance = self._instance
        route = self._routes[r]

        cost = route.get_cost(self._instance)
        demands = (
            route.demands if self._fe else [instance[v].demand for v in route.vertices]
        )
        load = sum(demands)
        route_color = self._route_styles.colors[r % len(self._route_styles.colors)]

        vertex_displays = [
            RouteVertexDisplay(v, instance[v], d if self._fe else None)
            for v, d in zip(route.vertices, demands)
        ]

        # Create source vertex that appears at start and end (no demands for source)
        source_vertex = RouteVertexDisplay(route.source, instance[route.source])
        route_sequence = [source_vertex] + vertex_displays + [source_vertex]

        route_title = dmc.Group(
            [
                dmc.Paper(  # Color indicator box
                    w=16,
                    h=16,
                    bg=route_color,
                    radius="xs",
                    style={
                        "border": f"2px {self._route_styles.dash} rgba(0,0,0,0.1)",
                    },
                ),
                dmc.Text(f"Route {r + 1}", size="sm", fw=500),
            ],
            gap="xs",
        )

        badges = dmc.Group(
            [
                dmc.Badge(f"Load: {load}", size="sm", variant="light", color="green"),
                dmc.Badge(
                    f"Cost: {cost:.2f}", size="sm", variant="light", color="blue"
                ),
            ],
            gap="xs",
        )

        vertices = dmc.Group(
            children=[
                # Group each vertex with its following arrow
                dmc.Flex(
                    [
                        vertex,
                        dmc.Flex(
                            dmc.Text("→", c="dimmed", size="sm"),
                            h=28,
                            align="center",
                            mx=4,
                        )
                        if i < len(route_sequence) - 1
                        else None,
                    ],
                    align="center",
                    wrap="nowrap",
                    miw="fit-content",  # Prevent splitting vertex and its arrow
                    style={"display": "inline-flex"},
                )
                for i, vertex in enumerate(route_sequence)
            ],
            h="fit-content",
            pb=10 if self._fe else 0,  # for demand badge
            wrap="wrap",
            style={
                "alignItems": "flex-start",
                "columnGap": "0px",
                "rowGap": "md",
            },
        )

        return dmc.Card(
            bg=f"{route_color}10",
            children=[
                dmc.Group(
                    [route_title, badges],
                    justify="space-between",
                    align="center",
                    mb="sm",
                    wrap="nowrap",
                ),
                vertices,
            ],
            withBorder=True,
            shadow="sm",
            p="xs",
            mb="xs",
        )


# --- Components ---
class RouteVertexDisplay(dmc.Box):
    """Component for displaying a vertex in a route."""

    def __init__(
        self,
        vertex_id: int,
        vertex: Vertex,
        demand: int | None = None,
    ):
        if isinstance(vertex, Depot):
            bg_color = InstanceGraph.marker_styles.depot["color"]
            shape_radius = "4px"
        elif isinstance(vertex, Satellite):
            bg_color = InstanceGraph.marker_styles.satellite["color"]
            shape_radius = "4px"
        else:  # isinstance(vertex, Customer)
            bg_color = InstanceGraph.marker_styles.customer["color"]
            shape_radius = "50%"

        super().__init__(
            display="inline-flex",
            pos="relative",
            style={
                "alignItems": "center",
            },
            children=[
                # Vertex box
                dmc.Paper(
                    dmc.Text(vertex_id, fw=700, size="sm", c="white"),
                    w=28,
                    h=28,
                    radius=shape_radius,
                    bg=bg_color,
                    ta="center",
                    style={
                        "display": "flex",
                        "alignItems": "center",
                        "justifyContent": "center",
                    },
                ),
                # Demand badge (if applicable)
                dmc.Badge(
                    str(demand),
                    color="green.7",
                    size="xs",
                    px=6,
                    pos="absolute",
                    top="85%",
                    left="50%",
                    display="inline-block",
                    style={"transform": "translateX(-50%)"},
                )
                if demand is not None
                else None,
            ],
        )


class ExecutionInfoCard(dmc.Box):
    """Card displaying execution parameters."""

    def __init__(self, solution_data: SolutionData):
        if not solution_data or not solution_data.params:
            super().__init__(display="none")
            return

        data = [
            dmc.Group(
                [
                    dmc.Text(label, fw=500, w=180),
                    dmc.Text(value),
                ]
            )
            for label, value in [
                ("Total Time:", _parse_execution_time(solution_data.execution_time)),
                ("Max Iterations:", str(solution_data.params.max_iterations)),
                (
                    "No Improvement Limit:",
                    str(solution_data.params.max_no_improvement_iterations),
                ),
                ("Time Limit:", _parse_execution_time(solution_data.params.time_limit)),
                ("Seed:", str(solution_data.params.seed)),
            ]
        ]

        super().__init__(
            w="100%",  # Ensure full width
            h="100%",  # Ensure full height
            children=dmc.Card(
                children=[
                    dmc.Title("Execution Information", order=3, mb="md"),
                    dmc.Stack(
                        gap="xs",
                        children=data,
                    ),
                ],
                withBorder=True,
                shadow="sm",
                p="md",
                h="100%",
            ),
        )


class NeighborhoodMovesCard(dmc.Box):
    """Card displaying neighborhood move statistics."""

    def __init__(self, solution_data: SolutionData):
        if not solution_data.inter_move_names and not solution_data.intra_move_names:
            super().__init__(display="none")
            return

        move_counts = self._calculate_move_counts(solution_data)
        intra_table = self.create_move_table(
            solution_data, move_counts, "intra", "Intra-Route Moves"
        )
        inter_table = self.create_move_table(
            solution_data, move_counts, "inter", "Inter-Route Moves"
        )

        super().__init__(
            children=dmc.Card(
                children=[
                    dmc.Title("Neighborhood Moves", order=3, mb="md"),
                    dmc.SimpleGrid(
                        cols={"base": 1, "sm": 2},  # 1 column on mobile, 2 on desktop
                        spacing="lg",
                        children=[
                            intra_table
                            if intra_table
                            else dmc.Text("No intra-route moves."),
                            inter_table
                            if inter_table
                            else dmc.Text("No inter-route moves."),
                        ],
                    ),
                ],
                withBorder=True,
                shadow="sm",
                p="md",
                style={"height": "100%"},  # Ensure cards have same height in grid
            ),
        )

    def create_move_table(
        self, solution_data: SolutionData, move_counts: dict, move_type: str, title: str
    ):
        if not solution_data:
            return None

        move_names = (
            solution_data.intra_move_names
            if move_type == "intra"
            else solution_data.inter_move_names
        )
        if not move_names:
            return None

        # Create header row
        header = dmc.Grid(
            children=[
                dmc.GridCol(dmc.Text("Move Type", fw=500, size="sm"), span=6),
                dmc.GridCol(dmc.Text("FE", fw=500, size="sm", ta="center"), span=3),
                dmc.GridCol(dmc.Text("SE", fw=500, size="sm", ta="center"), span=3),
            ],
            p="xs",
        )

        # Create rows for each move
        move_rows = []
        for move in move_names:
            fe_count = (
                move_counts[move_type]["fe"].get(move, 0)
                if "fe" in move_counts[move_type]
                else 0
            )
            se_count = (
                move_counts[move_type]["se"].get(move, 0)
                if "se" in move_counts[move_type]
                else 0
            )
            move_rows.append(
                dmc.Grid(
                    children=[
                        dmc.GridCol(dmc.Text(move, size="sm"), span=6),
                        dmc.GridCol(
                            dmc.Badge(
                                str(fe_count), variant="light", color="blue", size="sm"
                            ),
                            span=3,
                            ta="center",
                        ),
                        dmc.GridCol(
                            dmc.Badge(
                                str(se_count), variant="light", color="green", size="sm"
                            ),
                            span=3,
                            ta="center",
                        ),
                    ],
                    gutter="xs",
                    p="xs",
                )
            )

        return dmc.Stack(
            [
                dmc.Title(title, order=4, mb="xs"),
                dmc.Paper(
                    dmc.Stack(children=[header] + move_rows, gap=0),
                    withBorder=True,
                    shadow="xs",
                ),
            ],
            gap="xs",
        )

    def _calculate_move_counts(self, solution_data: SolutionData) -> dict:
        """Pre-calculate move counts for both echelons."""
        counts = {"intra": {"fe": {}, "se": {}}, "inter": {"fe": {}, "se": {}}}

        # Initialize counts
        for move in solution_data.intra_move_names or []:
            counts["intra"]["fe"][move] = 0
            counts["intra"]["se"][move] = 0
        for move in solution_data.inter_move_names or []:
            counts["inter"]["fe"][move] = 0
            counts["inter"]["se"][move] = 0

        # Calculate counts in a single pass
        for solution in solution_data.solutions:
            # First echelon counts
            if solution.fe_move_stats:
                if solution.fe_move_stats.nb_apply_intra:
                    for move, count in solution.fe_move_stats.nb_apply_intra.items():
                        if move in counts["intra"]["fe"]:
                            counts["intra"]["fe"][move] += count
                if solution.fe_move_stats.nb_apply_inter:
                    for move, count in solution.fe_move_stats.nb_apply_inter.items():
                        if move in counts["inter"]["fe"]:
                            counts["inter"]["fe"][move] += count

            # Second echelon counts
            if solution.se_move_stats:
                if solution.se_move_stats.nb_apply_intra:
                    for move, count in solution.se_move_stats.nb_apply_intra.items():
                        if move in counts["intra"]["se"]:
                            counts["intra"]["se"][move] += count
                if solution.se_move_stats.nb_apply_inter:
                    for move, count in solution.se_move_stats.nb_apply_inter.items():
                        if move in counts["inter"]["se"]:
                            counts["inter"]["se"][move] += count

        return counts


class SetPartitioningCard(dmc.Box):
    """Card displaying Set Partitioning results."""

    def __init__(self, solution_data: SolutionData):
        if not solution_data or not solution_data.sp_result:
            super().__init__(display="none")
            return

        super().__init__(
            w="100%",  # Ensure full width
            h="100%",  # Ensure full height
            children=dmc.Card(
                children=[
                    dmc.Title("Set Partitioning", order=3, mb="md"),
                    dmc.Stack(
                        gap="xs",
                        children=[
                            dmc.Group(
                                [
                                    dmc.Text("Status:", fw=500, w=180),
                                    dmc.Text(
                                        str(solution_data.sp_result.status)
                                        if solution_data and solution_data.sp_result
                                        else "N/A"
                                    ),
                                ]
                            ),
                            dmc.Group(
                                [
                                    dmc.Text("Execution Time:", fw=500, w=180),
                                    dmc.Text(
                                        _parse_execution_time(
                                            solution_data.sp_result.execution_time
                                        )
                                        if solution_data and solution_data.sp_result
                                        else "N/A"
                                    ),
                                ]
                            ),
                            dmc.Group(
                                [
                                    dmc.Text("First Echelon Routes:", fw=500, w=180),
                                    dmc.Text(
                                        str(solution_data.sp_result.nb_fe_routes)
                                        if solution_data and solution_data.sp_result
                                        else "N/A"
                                    ),
                                ]
                            ),
                            dmc.Group(
                                [
                                    dmc.Text("Second Echelon Routes:", fw=500, w=180),
                                    dmc.Text(
                                        str(solution_data.sp_result.nb_se_routes)
                                        if solution_data and solution_data.sp_result
                                        else "N/A"
                                    ),
                                ]
                            ),
                        ],
                    ),
                ],
                withBorder=True,
                shadow="sm",
                p="md",
                style={"height": "100%"},  # Ensure cards have same height in grid
            ),
        )


# --- Helper Functions ---
def _parse_execution_time(execution_time: int) -> str:
    """Parse the execution time into a human-readable format."""
    if execution_time < 1000:
        return f"{execution_time} ms"
    elif execution_time < 60000:
        return f"{execution_time / 1000:.2g} s"
    else:
        return f"{execution_time / 60000:.2g} m"
