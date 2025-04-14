import dash_mantine_components as dmc

from dash import (
    callback,
    Input,
    Output,
    State,
    page_container,
    page_registry,
)
from components.theme_switch import ThemeSwitch

from dash_iconify import DashIconify


def create_app_shell() -> dmc.AppShell:
    return dmc.AppShell(
        id="appshell",
        children=[
            dmc.AppShellHeader(_header()),
            dmc.AppShellNavbar(_navbar_items()),
            dmc.AppShellMain(page_container),
        ],
        # withBorder=False,
        header={"height": 40},
        navbar={
            "width": 200,
            "breakpoint": "sm",
            "collapsed": {"mobile": True, "desktop": True},
        },
        padding="0px",
    )


def _header():
    return dmc.Stack(
        justify="center",
        h="100%",
        children=dmc.Grid(
            justify="space-between",
            align="center",
            children=[
                dmc.GridCol(
                    span="content",
                    children=dmc.Group(
                        [
                            dmc.Burger(
                                id="burger",
                                size="sm",
                                opened=False,
                            ),
                            dmc.Anchor("2EVRP", size="xl", href="/", underline=False),
                        ]
                    ),
                ),
                dmc.GridCol(
                    span="auto",
                    children=dmc.Group(
                        justify="flex-end",
                        children=ThemeSwitch(),
                    ),
                ),
            ],
            px="md",
        ),
    )


def _navbar_items():
    pages = page_registry.values()
    return [
        dmc.NavLink(
            id={"type": "navlink", "index": page["relative_path"]},
            leftSection=DashIconify(icon=drawer_icon, width=20),
            label=page["name"],
            href=page["path"],
            active="partial",
        )
        for page in pages
        if (drawer_icon := page.get("drawer_icon"))
    ]


# Update navbar visibility based on burger menu state
@callback(
    Output("appshell", "navbar"),
    Input("burger", "opened"),
    State("appshell", "navbar"),
)
def toggle_navbar(opened: bool, navbar: dict):
    navbar["collapsed"] = {"mobile": not opened, "desktop": not opened}
    return navbar


# Close the navbar when a link is clicked
@callback(
    Output("burger", "opened"),
    Input("url", "pathname"),
    prevent_initial_call=True,
)
def close_navbar(_):
    """Close the navbar when a link is clicked."""
    return False
