from pathlib import Path

from dash import Dash, Input, Output, callback, dcc, html
from models.instance import Instance
from models.solution_data import SolutionData
from views.evolution_graph import EvolutionGraph
from views.instance_graph import InstanceGraph
from views.instance_selector import InstanceSelector

# Configure app with assets folder
assets_path = (Path(__file__).parent / "assets").resolve()
app = Dash(__name__, assets_folder=str(assets_path))

# Create layout
app.layout = html.Div(
    [
        html.H1(
            "Two-Echelon Vehicle Routing Problem",
            style={"color": "#1e40af", "textAlign": "center", "marginBottom": "40px"},
        ),
        InstanceSelector(app, instance_store="selected_instance"),
        html.Div(
            [
                dcc.Loading(
                    [
                        html.Div(
                            ("No instance selected"),
                            id="selected-instance-info",
                        ),
                    ]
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
        ),
        html.Div(id="evo-graph"),
    ],
    style={
        "maxWidth": "1200px",
        "margin": "0 auto",
        "padding": "20px",
        "fontFamily": '"Segoe UI", Roboto, sans-serif',
    },
)


@callback(
    Output("selected-instance-info", "children"),
    Output("evo-graph", "children"),
    Input("selected_instance", "data"),
)
def update_selected_info(instance_dict: dict):
    instance = Instance.from_dict(instance_dict)
    graph = InstanceGraph(instance)

    sol_file = instance.get_default_solution_file()
    evo_graph = []
    if sol_file.exists():
        solution_data = SolutionData.from_file(sol_file)
        graph.add_solution(solution_data.solution)
        evo_graph = dcc.Graph(
            figure=EvolutionGraph(solution_data),
        )

    return (
        dcc.Graph(
            figure=graph,
            style={"width": "100%", "aspectRatio": "1.3"},
        ),
        evo_graph,
    )


if __name__ == "__main__":
    app.run(debug=True, port=8052, host="0.0.0.0")
