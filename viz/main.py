import os
from pathlib import Path

from dash import Dash, html, page_container, dcc, clientside_callback, Input, Output
from data.cache import init_cache
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
from data.summary_table_data import get_summary_table_data

app = Dash(
    __name__,
    title="Two-Echelon Vehicle Routing Problem",
    assets_folder=str((Path(__file__).parent / "assets").resolve()),
    use_pages=True,
    external_scripts=[
        "https://cdnjs.cloudflare.com/ajax/libs/font-awesome/6.5.1/js/all.min.js"
    ],
    suppress_callback_exceptions=True,
)
server = app.server  # Explicit server reference for Gunicorn

debug = os.environ.get("DEBUG", "true").lower() == "true"
init_cache(app, debug)

# Preload data for caching
instance_ids = InstanceRepository.preload()
SolutionDataRepository.preload(instance_ids)
get_summary_table_data()


# Create layout with window dimensions store
app.layout = html.Div(
    [
        dcc.Store(id="window-dimensions", data={"width": None, "height": None}),
        page_container,
    ],
    className="app-wrapper",
)

# Client-side callback to update window dimensions
clientside_callback(
    """
    function(trigger) {
        return window.dash_clientside.clientside.updateWindowDimensions();
    }
    """,
    Output("window-dimensions", "data"),
    Input("window-dimensions", "id"),
)


if __name__ == "__main__":
    app.run(debug=debug, port=8052, host="0.0.0.0")
