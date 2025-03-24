import os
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
server = app.server  # Explicit server reference for Gunicorn
app.title = "Two-Echelon Vehicle Routing Problem"

SOLUTION_DATA_STORE = "solution_data"
SELECTED_SOLUTION_STORE = "selected_solution"
SELECTED_INSTANCE_STORE = "selected_instance"

# Create layout
app.layout = html.Div(
    [
        html.H1(
            "Two-Echelon Vehicle Routing Problem",
            style={
                "color": "#1e40af",
                "textAlign": "center",
                "marginBottom": "40px",
                "fontSize": "clamp(24px, 5vw, 32px)",  # Responsive font size
            },
        ),
        dcc.Store(id=SELECTED_SOLUTION_STORE, storage_type="session"),
        dcc.Store(id=SOLUTION_DATA_STORE, storage_type="session"),
        InstanceSelector(app, instance_store=SELECTED_INSTANCE_STORE),
        InstanceGraph(
            app,
            instance_store=SELECTED_INSTANCE_STORE,
            solution_store=SELECTED_SOLUTION_STORE,
        ),
        EvolutionGraph(
            app,
            solution_data_store=SOLUTION_DATA_STORE,
            selected_solution_store=SELECTED_SOLUTION_STORE,
        ),
    ],
    className="main-container",
)


# Update solution_data and selected_solution when instance is selected
@callback(
    Output(SOLUTION_DATA_STORE, "data"),
    Output(SELECTED_SOLUTION_STORE, "data"),
    Input(SELECTED_INSTANCE_STORE, "data"),
)
def update_solution_data(instance_dict: dict):
    instance = Instance.from_dict(instance_dict)
    sol_file = instance.get_default_solution_file()

    if sol_file.exists():
        solution_data = SolutionData.from_file(sol_file)
        return solution_data.to_dict(), solution_data.solution.to_dict()
    else:
        return None, None


if __name__ == "__main__":
    # Debug mode is True by default in development, False in production
    debug = os.environ.get("DEBUG", "true").lower() == "true"
    app.run(debug=debug, port=8052, host="0.0.0.0")
