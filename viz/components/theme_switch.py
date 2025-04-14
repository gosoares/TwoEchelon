import dash_mantine_components as dmc
from dash_iconify import DashIconify
from dash import (
    Input,
    Output,
    clientside_callback,
    callback,
    State,
    Patch,
    ALL,
    callback_context,
)
import plotly.io as pio
from store_ids import COLOR_SCHEME_STORE
import time


class ThemeSwitch(dmc.Switch):
    def __init__(self):
        super().__init__(
            offLabel=DashIconify(
                icon="radix-icons:sun",
                width=15,
                color=dmc.DEFAULT_THEME["colors"]["yellow"][8],
            ),
            onLabel=DashIconify(
                icon="radix-icons:moon",
                width=15,
                color=dmc.DEFAULT_THEME["colors"]["yellow"][6],
            ),
            id="color-scheme-switch",
            persistence=True,
            color="grey",
            size="md",
        )


# Update the color scheme of the app based on the switch
clientside_callback(
    """
    (switchOn) => {
       document.documentElement.setAttribute('data-mantine-color-scheme', switchOn ? 'dark' : 'light');
       return window.dash_clientside.no_update
    }
    """,
    Output("color-scheme-switch", "id"),
    Input("color-scheme-switch", "checked"),
)


# Update components when color scheme is changed
@callback(
    Output(COLOR_SCHEME_STORE, "data"),
    Output({"type": "graph", "index": ALL}, "figure", allow_duplicate=True),
    Output({"type": "AgGrid", "index": ALL}, "className", allow_duplicate=True),
    Input("color-scheme-switch", "checked"),
    State({"type": "graph", "index": ALL}, "id"),
    State({"type": "AgGrid", "index": ALL}, "id"),
    prevent_initial_call="initialDuplicate",
)
def update_figure(dark_theme: bool, graph_ids: list[str], grid_ids: list[str]):
    if not callback_context.triggered:
        # on Startup, wait for elements in the DOM to be created
        time.sleep(1)
    color_scheme = "dark" if dark_theme else "light"
    fig_template = (
        pio.templates["mantine_dark"] if dark_theme else pio.templates["mantine_light"]
    )
    grid_theme = "ag-theme-alpine-dark" if color_scheme == "dark" else "ag-theme-quartz"

    patched_figures = []
    for _ in graph_ids:
        patched_fig = Patch()
        patched_fig["layout"]["template"] = fig_template
        patched_figures.append(patched_fig)

    patched_grids = [grid_theme for _ in grid_ids]

    return color_scheme, patched_figures, patched_grids
