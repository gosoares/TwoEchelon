from itertools import chain
from operator import attrgetter

from models.instance import Instance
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
        self._add_depot(instance)
        self._add_customers(instance)
        self._add_satellites(instance)  # Satellites added last to appear on top

        min_x, max_x, min_y, max_y = self._range_x_y(instance)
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
        )

    def _add_customers(self, instance: Instance):
        x_coords, y_coords, demands = zip(
            *(map(attrgetter("x", "y", "demand"), instance.customers.values()))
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
                customdata=list(zip(list(instance.customers.keys()), demands)),
            )
        )

    def _add_satellites(self, instance: Instance):
        """Add satellite markers to the visualization (rendered last for visibility)."""
        x_coords, y_coords = zip(
            *(map(attrgetter("x", "y"), instance.satellites.values()))
        )
        satellite_ids = list(instance.satellites.keys())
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

    def _add_depot(self, instance: Instance):
        """Add depot marker to the visualization."""
        self.add_trace(
            go.Scatter(
                x=[instance.depot.x],
                y=[instance.depot.y],
                mode="markers",
                name="Depot",
                legendrank=1,  # Show first in legend
                marker=self.STYLE["depot"],
                hovertemplate="Depot (0)<br>" "x: %{x}<br>" "y: %{y}<extra></extra>",
            )
        )

    def _range_x_y(self, instance: Instance):
        """Calculate the range of x and y coordinates."""
        x_coords = [instance.depot.x] + [
            loc.x
            for loc in chain(instance.satellites.values(), instance.customers.values())
        ]
        y_coords = [instance.depot.y] + [
            loc.y
            for loc in chain(
                instance.satellites.values(),
                instance.customers.values(),
                [instance.depot],
            )
        ]
        return min(x_coords), max(x_coords), min(y_coords), max(y_coords)
