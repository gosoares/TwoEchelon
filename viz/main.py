import os
import threading
import logging
from pathlib import Path

from dash import Dash, html, page_container, dcc, clientside_callback, Input, Output
from data.cache import init_cache
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
from data.summary_table_data import get_summary_table_data

logging.basicConfig(
    level=logging.INFO, format="%(asctime)s - %(levelname)s - %(message)s"
)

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
should_preload = init_cache(app, debug)


def preload_data_async():
    """Preloads instance, solution, and summary data."""
    logging.info(f"Background data preloading started by worker {os.getpid()}.")
    try:
        instance_ids = InstanceRepository.preload()
        SolutionDataRepository.preload(instance_ids)
        get_summary_table_data()
        logging.info(
            f"Background data preloading completed successfully by worker {os.getpid()}."
        )
    except Exception as e:
        logging.error(
            f"Error during background data preloading by worker {os.getpid()}: {e}",
            exc_info=True,
        )


# Check Werkzeug reloader AND if this worker acquired the lock (should_preload is True)
if (not debug or os.environ.get("WERKZEUG_RUN_MAIN") == "true") and should_preload:
    # Avoid starting the thread twice when Flask's reloader is active
    # Only start if this worker is designated to preload
    logging.info(f"Worker {os.getpid()} starting data preloading thread.")
    thread = threading.Thread(target=preload_data_async, daemon=True)
    thread.start()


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
