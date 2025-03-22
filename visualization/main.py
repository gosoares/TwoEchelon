from pathlib import Path

from dash import Dash, Input, Output, State, callback, dcc, html, no_update
from models.instance import Instance
from models.solution_data import Solution, SolutionData
from views.evolution_graph import EvolutionGraph
from views.instance_graph import InstanceGraph
from views.instance_selector import InstanceSelector

# Configure app with assets folder
assets_path = (Path(__file__).parent / "assets").resolve()
app = Dash(__name__, assets_folder=str(assets_path))
app.title = "Two-Echelon Vehicle Routing Problem"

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
                html.Div(
                    [
                        html.Div(
                            [
                                dcc.Graph(
                                    id="instance-graph",
                                    style={
                                        "width": "100%",
                                        "aspectRatio": "1.3",
                                        "display": "none",
                                    },
                                ),
                                dcc.Loading(
                                    id="instance-graph-loading",
                                    type="circle",
                                    children=html.Div(),
                                    style={},
                                ),
                                dcc.Loading(
                                    id="instance-graph-loading-corner",
                                    type="circle",
                                    children=html.Div(),
                                    style={},
                                ),
                            ],
                            style={"position": "relative"},
                        ),
                        dcc.Store(id="instance-first-load", data=True),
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
        dcc.Store(id="solution_data", storage_type="session"),
        dcc.Store(id="selected_solution", storage_type="session"),
        EvolutionGraph(
            app,
            solution_data_store="solution_data",
            selected_solution_store="selected_solution",
        ),
    ],
    style={
        "maxWidth": "1200px",
        "margin": "0 auto",
        "padding": "20px",
        "fontFamily": '"Segoe UI", Roboto, sans-serif',
    },
)


# Update instance graph when a new instance is selected
@callback(
    [
        Output("instance-graph", "figure"),
        Output("instance-graph", "style"),
        Output("solution_data", "data"),
        Output("instance-graph-loading", "style"),
        Output("instance-graph-loading-corner", "style"),
        Output("instance-first-load", "data"),
    ],
    Input("selected_instance", "data"),
    State("instance-first-load", "data"),
)
def update_selected_info(instance_dict: dict, is_first_load: bool):
    center_loading_style = {
        "position": "absolute",
        "top": "50%",
        "left": "50%",
        "transform": "translate(-50%, -50%)",
        "pointerEvents": "none",
        "zIndex": 1000,
        "display": "block" if is_first_load else "none",
    }
    corner_loading_style = {
        "position": "absolute",
        "bottom": "15px",
        "right": "25px",
        "transform": "scale(0.6)",
        "pointerEvents": "none",
        "zIndex": 1000,
        "display": "block" if not is_first_load else "none",
    }

    instance = Instance.from_dict(instance_dict)
    sol_file = instance.get_default_solution_file()
    solution_data = None

    if sol_file.exists():
        solution_data = SolutionData.from_file(sol_file)
        return (
            InstanceGraph(instance, solution_data.solution),
            {"width": "100%", "aspectRatio": "1.3", "display": "block"},
            solution_data.to_dict(),
            center_loading_style,
            corner_loading_style,
            False,
        )

    return (
        InstanceGraph(instance),
        {"width": "100%", "aspectRatio": "1.3", "display": "block"},
        None,
        center_loading_style,
        corner_loading_style,
        False,
    )


# Update instance graph when a new solution is selected
@callback(
    [
        Output("instance-graph", "figure", allow_duplicate=True),
        Output("instance-graph", "style", allow_duplicate=True),
    ],
    State("solution_data", "data"),
    Input("selected_solution", "data"),
    State("selected_instance", "data"),
    prevent_initial_call=True,
)
def update_selected_solution(
    solution_data: dict, selected_solution_index: int, instance_dict: dict
):
    """Update the selected solution based on the graph click event."""

    if not solution_data:
        return [no_update, no_update]

    selected_solution_dict = (
        solution_data["solution"]
        if selected_solution_index == len(solution_data["ils_solutions"])
        else solution_data["ils_solutions"][selected_solution_index]["solution"]
    )
    selected_solution = Solution.from_dict(selected_solution_dict)

    return [
        InstanceGraph(Instance.from_dict(instance_dict), selected_solution),
        {"width": "100%", "aspectRatio": "1.3", "display": "block"},
    ]


if __name__ == "__main__":
    app.run(debug=True, port=8052, host="0.0.0.0")
