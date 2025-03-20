import math
from typing import Dict, List, Optional, Tuple

import plotly.graph_objects as go

from .models import TwoEchelonSolution


class PlotlyRenderer:
    """Plotly-based renderer for 2ECVRP solutions."""

    STYLE = {
        "first_echelon": {"color": "#ff0000", "width": 3},
        "second_echelon": {"color": "#0000ff", "width": 1},
        "depot": {"symbol": "star", "size": 15, "color": "#000000"},
        "satellite": {"symbol": "square", "size": 12, "color": "#ff8c00"},
        "customer": {"symbol": "circle", "size": 8, "color": "#4169e1"},
    }

    def __init__(self, solution: TwoEchelonSolution):
        self.solution = solution
        self.fig = go.Figure()
        self.edge_counts = {}  # Track edges for curve rendering

    def _count_first_echelon_edges(self):
        """Count how many times each edge appears in first echelon routes."""
        self.edge_counts = {}
        for route in self.solution.first_echelon:
            # Add depot-satellite edges
            for satellite in route.nodes:
                edge = tuple(
                    sorted([0, satellite])
                )  # Always sort for consistent counting
                self.edge_counts[edge] = self.edge_counts.get(edge, 0) + 1

    def _get_curve_points(
        self,
        start: Tuple[float, float],
        end: Tuple[float, float],
        curve_number: int,
        total_curves: int,
    ) -> List[Tuple[float, float]]:
        """Generate points for a curved line between two points."""
        # Calculate midpoint
        mid_x = (start[0] + end[0]) / 2
        mid_y = (start[1] + end[1]) / 2

        # Calculate perpendicular vector for control point
        dx = end[0] - start[0]
        dy = end[1] - start[1]
        length = math.sqrt(dx * dx + dy * dy)

        if length == 0:
            return [start, end]

        # Normalize and rotate 90 degrees
        perpendicular_x = -dy / length
        perpendicular_y = dx / length

        # Calculate curve intensity based on the number of curves needed
        base_intensity = length * 0.2  # 20% of edge length
        # Distribute curves evenly
        relative_position = (curve_number + 1) / (total_curves + 1)
        curve_intensity = base_intensity * relative_position

        # Calculate control point
        control_x = mid_x + perpendicular_x * curve_intensity
        control_y = mid_y + perpendicular_y * curve_intensity

        # Generate curve points using quadratic Bezier
        points = []
        num_points = 50  # Number of points to generate along the curve
        for i in range(num_points):
            t = i / (num_points - 1)
            # Quadratic Bezier formula
            x = (1 - t) ** 2 * start[0] + 2 * (1 - t) * t * control_x + t**2 * end[0]
            y = (1 - t) ** 2 * start[1] + 2 * (1 - t) * t * control_y + t**2 * end[1]
            points.append((x, y))

        return points

    def _calculate_distance(
        self, point1: Tuple[float, float], point2: Tuple[float, float]
    ) -> float:
        """Calculate Euclidean distance between two points."""
        return math.sqrt((point2[0] - point1[0]) ** 2 + (point2[1] - point1[1]) ** 2)

    def _calculate_route_distance(self, points: List[Tuple[float, float]]) -> float:
        """Calculate total distance of a route."""
        total = 0
        for i in range(len(points) - 1):
            total += self._calculate_distance(points[i], points[i + 1])
        return total

    def _get_node_coordinates(self, node_id: int) -> Optional[Tuple[float, float]]:
        """Get coordinates for a node."""
        if node_id == 0:
            return self.solution.depot
        elif node_id in self.solution.satellites:
            return self.solution.satellites[node_id]
        else:
            if node_id - len(self.solution.satellites) in self.solution.customers:
                customer = self.solution.customers[
                    node_id - len(self.solution.satellites)
                ]
                return (customer[0], customer[1])
        return None

    def _add_customers(self):
        """Add customer markers to the visualization."""
        points = []
        node_ids = []
        demands = []

        for cust_idx, (x, y, demand) in self.solution.customers.items():
            points.append((x, y))
            node_ids.append(len(self.solution.satellites) + cust_idx)
            demands.append(demand)

        if not points:
            return

        x_coords, y_coords = zip(*points)
        self.fig.add_trace(
            go.Scatter(
                x=list(x_coords),
                y=list(y_coords),
                mode="markers",
                name="Customers",
                marker={
                    **self.STYLE["customer"],
                    "size": [
                        d * 0.01 + 8 for d in demands
                    ],  # Scale marker size with demand
                },
                hovertemplate="Customer %{customdata[0]}<br>"
                "x: %{x}<br>"
                "y: %{y}<br>"
                "Demand: %{customdata[1]}<extra></extra>",
                customdata=list(zip(node_ids, demands)),
            )
        )

    def _add_depot(self):
        """Add depot marker to the visualization."""
        x, y = self.solution.depot
        self.fig.add_trace(
            go.Scatter(
                x=[x],
                y=[y],
                mode="markers",
                name="Depot",
                marker=self.STYLE["depot"],
                hovertemplate="Depot (0)<br>" "x: %{x}<br>" "y: %{y}<extra></extra>",
            )
        )

    def _add_satellites(self):
        """Add satellite markers to the visualization (rendered last for visibility)."""
        coords = [(x, y) for _, (x, y) in self.solution.satellites.items()]
        if not coords:
            return

        x_coords, y_coords = zip(*coords)
        self.fig.add_trace(
            go.Scatter(
                x=list(x_coords),
                y=list(y_coords),
                mode="markers",
                name="Satellites",
                marker=self.STYLE["satellite"],
                hovertemplate="Satellite %{customdata}<br>"
                "x: %{x}<br>"
                "y: %{y}<extra></extra>",
                customdata=list(self.solution.satellites.keys()),
            )
        )

    def _add_first_echelon_route(
        self, satellites: List[int], route_number: int, style: Dict, name: str
    ):
        """Add a first echelon route (depot -> satellites -> depot)."""
        if not satellites:
            return

        # Build route points with curves for shared edges
        points = []
        prev_point = self.solution.depot
        points.append(prev_point)

        for satellite in satellites:
            if satellite in self.solution.satellites:
                curr_point = self.solution.satellites[satellite]
                edge = tuple(sorted([0, satellite]))
                edge_count = self.edge_counts.get(edge, 0)

                if edge_count > 1:
                    # Use curved path
                    curve_points = self._get_curve_points(
                        prev_point, curr_point, route_number - 1, edge_count
                    )
                    points.extend(
                        curve_points[1:]
                    )  # Skip first point as it's already added
                else:
                    # Use straight line
                    points.append(curr_point)

                prev_point = curr_point

        # Return to depot
        if points:
            last_satellite = satellites[-1]
            edge = tuple(sorted([0, last_satellite]))
            edge_count = self.edge_counts.get(edge, 0)

            if edge_count > 1:
                curve_points = self._get_curve_points(
                    points[-1], self.solution.depot, route_number - 1, edge_count
                )
                points.extend(curve_points[1:])
            else:
                points.append(self.solution.depot)

        # Calculate distance
        distance = self._calculate_route_distance(points)

        # Create route name with satellite sequence
        satellite_sequence = " → ".join(map(str, satellites))

        x_coords, y_coords = zip(*points)
        self.fig.add_trace(
            go.Scatter(
                x=list(x_coords),
                y=list(y_coords),
                mode="lines",
                name=f"{name}<br><sup>Satellites: {satellite_sequence}<br>Distance: {distance:.1f}</sup>",
                line=style,
                hoverinfo="skip",
            )
        )

    def _add_second_echelon_route(self, route_nodes: List[int], style: Dict, name: str):
        """Add a second echelon route (satellite -> customers -> satellite)."""
        if not route_nodes:
            return

        # First node is the satellite
        satellite_id = route_nodes[0]
        if satellite_id not in self.solution.satellites:
            return

        points = []
        # Start at satellite
        points.append(self.solution.satellites[satellite_id])

        # Add customer points
        customer_sequence = []
        for node in route_nodes[1:]:
            customer_id = node - len(self.solution.satellites)
            if customer_id in self.solution.customers:
                customer = self.solution.customers[customer_id]
                points.append((customer[0], customer[1]))
                customer_sequence.append(str(node))

        # Return to satellite
        points.append(self.solution.satellites[satellite_id])

        if len(points) < 2:
            return

        distance = self._calculate_route_distance(points)
        sequence = (
            f"Sat {satellite_id} → "
            + " → ".join(customer_sequence)
            + f" → Sat {satellite_id}"
        )

        x_coords, y_coords = zip(*points)
        self.fig.add_trace(
            go.Scatter(
                x=list(x_coords),
                y=list(y_coords),
                mode="lines",
                name=f"{name}<br><sup>{sequence}</sup><br><sup>Distance: {distance:.1f}</sup>",
                line=style,
                hoverinfo="skip",
            )
        )

    def render(self, instance_name: str, cost: float, time: float) -> go.Figure:
        """
        Create and return the complete visualization.

        Args:
            instance_name: Instance name in format "Set/Name"
            cost: Solution cost
            time: Execution time in seconds

        Returns:
            Plotly Figure object ready for display
        """
        # Count edges in first echelon routes
        self._count_first_echelon_edges()

        # Add base layers (customers first, then routes, then depot/satellites on top)
        self._add_customers()

        # Add first echelon routes
        for i, route in enumerate(self.solution.first_echelon, 1):
            if route.nodes:
                self._add_first_echelon_route(
                    route.nodes,
                    i,
                    self.STYLE["first_echelon"],
                    f"First Echelon Route {i}",
                )

        # Add second echelon routes
        for i, route in enumerate(self.solution.second_echelon, 1):
            self._add_second_echelon_route(
                route.nodes, self.STYLE["second_echelon"], f"Second Echelon Route {i}"
            )

        # Add depot and satellites last (on top)
        self._add_depot()
        self._add_satellites()

        # Calculate appropriate margins for legend placement
        max_x = max(
            self.solution.depot[0],
            max(x for x, _ in self.solution.satellites.values()),
            max(x for x, _, _ in self.solution.customers.values()),
        )
        min_x = min(
            self.solution.depot[0],
            min(x for x, _ in self.solution.satellites.values()),
            min(x for x, _, _ in self.solution.customers.values()),
        )
        x_range = max_x - min_x

        # Update layout for better visibility
        self.fig.update_layout(
            # Title with instance and metrics
            title={
                "text": (
                    f"2ECVRP Solution - {instance_name}<br>"
                    f"<sup>Cost: {cost:.2f} | Time: {time/1000:.2f}s</sup><br>"
                    "<sup>Red: First Echelon Routes | Blue: Second Echelon Routes</sup>"
                ),
                "y": 0.95,
                "x": 0.5,
                "xanchor": "center",
                "yanchor": "top",
            },
            # Remove coordinate labels
            xaxis={
                "showticklabels": True,
                "showgrid": True,
                "gridcolor": "#EEEEEE",
                "title": None,
            },
            yaxis={
                "showticklabels": True,
                "showgrid": True,
                "gridcolor": "#EEEEEE",
                "title": None,
            },
            # Move legend outside
            legend={
                "x": 1.1,
                "y": 1,
                "xanchor": "left",
                "yanchor": "top",
                "itemsizing": "constant",
                "title": "Routes and Locations",
            },
            # Adjust margins
            margin={"r": 300, "l": 50, "t": 100, "b": 50},  # More space for legend
            plot_bgcolor="white",
            paper_bgcolor="white",
            height=800,
            width=1400,  # Wider to accommodate legend
            # Scale axes to data with padding
            xaxis_range=[min_x - 0.1 * x_range, max_x + 0.1 * x_range],
        )

        return self.fig
