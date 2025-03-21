import base64
from pathlib import Path

from dash import Dash, Input, Output, callback, dcc, html
from data_loader import load_solution_with_data
from plotly_viz import PlotlyRenderer
from visualize_solution import find_dat_file

app = Dash()

# Requires Dash 2.17.0 or later
app.layout = [
    html.H1(children="Title of Dash App", style={"textAlign": "center"}),
    dcc.Dropdown(["canada"], "Canada", id="sol_file_selector"),
    dcc.Upload(
        id="sol_file",
        children=html.Div(["Drag and Drop or ", html.A("Select Files")]),
        style={
            "width": "100%",
            "height": "60px",
            "lineHeight": "60px",
            "borderWidth": "1px",
            "borderStyle": "dashed",
            "borderRadius": "5px",
            "textAlign": "center",
            "margin": "10px",
        },
        multiple=False,
    ),
    dcc.Graph(figure={}, id="graph-content"),
]


@callback(
    Output("graph-content", "figure"),
    Input("sol_file", "contents"),
    Input("sol_file", "filename"),
)
def update_figure(content: str, name: str):
    if not name:
        return {}
    content_string = content.split(",")[1]
    decoded = base64.b64decode(content_string).decode("utf-8")
    sol_data = decoded.splitlines()

    solution_file = Path("/nas/dev/2EVRP/out/params/Set2a") / name
    dat_file, set_name, instance_name = find_dat_file(solution_file)
    solution, cost, time = load_solution_with_data(dat_file, sol_data)
    renderer = PlotlyRenderer(solution)
    return renderer.render(
        instance_name=f"{set_name}/{instance_name}", cost=cost, time=time
    )


if __name__ == "__main__":
    app.run(debug=True, port=8052)
