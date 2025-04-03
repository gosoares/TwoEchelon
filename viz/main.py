import os
from pathlib import Path

from dash import Dash, html, page_container
from data.cache import cache
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository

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
cache.init_app(server)
instance_ids = InstanceRepository.preload()
SolutionDataRepository.preload(instance_ids)


# Create layout
app.layout = html.Div(page_container, className="app-wrapper")


if __name__ == "__main__":
    # Debug mode is True by default in development, False in production
    debug = os.environ.get("DEBUG", "true").lower() == "true"
    app.run(debug=debug, port=8052, host="0.0.0.0")
