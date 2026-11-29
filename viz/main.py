import os
import threading
import logging
from pathlib import Path

from dash import Dash, dcc, Input, Output, clientside_callback, no_update, html
from dash import _dash_renderer
from dash_ag_grid import themes as ag_themes
from data.cache import init_cache
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
from data.summary_table_data import get_summary_table_data
import dash_mantine_components as dmc
from components.appshell import create_app_shell
from dash_iconify import DashIconify
from store_ids import COLOR_SCHEME_STORE

# DMC v3 (Mantine v9) requires React 19; dash>=4.5 still defaults to React 18.3.1.
_dash_renderer._set_react_version("19.2.4")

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
    external_stylesheets=[
        *dmc.styles.ALL,
        # dash-ag-grid>=33 no longer injects legacy (CSS-only) themes from the
        # JS bundle; the app uses ag-theme-quartz / ag-theme-alpine(-dark).
        ag_themes.BASE,
        ag_themes.QUARTZ,
        ag_themes.ALPINE,
    ],
    suppress_callback_exceptions=True,
)
server = app.server  # Explicit server reference for Gunicorn

debug = os.environ.get("DEBUG", "true").lower() == "true"
should_preload = init_cache(app, debug)

dmc.add_figure_templates(default="mantine_light")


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


app.layout = dmc.MantineProvider(
    [
        dcc.Location(id="url", refresh=False),
        dcc.Store(id="window-dimensions", data={"width": None, "height": None}),
        dcc.Store(id=COLOR_SCHEME_STORE, data="light", storage_type="local"),
        dcc.Store(id="error-notify", data=None),
        dmc.NotificationProvider(position="bottom-left"),
        create_app_shell(),
        html.Div(id="notifications-container"),
    ],
    theme={
        "primaryColor": "indigo",
        "fontFamily": "'Inter', sans-serif",
        "components": {
            "Select": {
                "styles": {
                    "input": {
                        "fontWeight": 500,
                        "color": "light-dark(var(--mantine-color-indigo-9), var(--mantine-color-indigo-2))",
                    },
                },
            }
        },
        "colors": {
            "title": [
                "#eff2ff",
                "#dfe2f2",
                "#bdc2de",
                "#99a0ca",
                "#7a84b9",
                "#6672af",
                "#5c69ac",
                "#4c5897",
                "#424e88",
                "#36437a",
            ],
        },
        "breakpoints": {
            "xs": "30em",
            "sm": "48em",
            "md": "64em",
            "lg": "74em",
            "xl": "90em",
            "xxl": "120em",
        },
    },
)


# Show error notification if it exists
@app.callback(
    Output("notifications-container", "children"),
    Output("error-notify", "data", allow_duplicate=True),
    Input("error-notify", "data"),
    prevent_initial_call=True,
)
def show_error_notification(data: str | dict | None):
    """Show error notification if data is provided."""
    if not data:
        return no_update, None

    if isinstance(data, dict):
        title = data.get("title", "Error")
        message = data.get("message")
    else:
        title = "Error"
        message = data

    return dmc.Notification(
        title=title,
        message=message,
        action="show",
        icon=DashIconify(icon="icon-park-twotone:error"),
        color="red",
    ), None


# Client-side callback to update window dimensions
clientside_callback(
    """
    function(trigger) {
        return {
            width: window.innerWidth,
            height: window.innerHeight
        };
    }
    """,
    Output("window-dimensions", "data"),
    Input("window-dimensions", "id"),
)

def main() -> None:
    app.run(debug=debug, port=8052, host="0.0.0.0")


if __name__ == "__main__":
    main()
