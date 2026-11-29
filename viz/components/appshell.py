import dash_mantine_components as dmc

from dash import (
    ALL,
    callback,
    callback_context,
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


def _header_tabs() -> list[dmc.Anchor]:
    """Top-level page shortcuts shown directly in the header, so the
    side menu is never required for day-to-day navigation."""
    return [
        dmc.Anchor(
            page["name"],
            href=page["path"],
            underline=False,
            size="sm",
            id={"type": "nav-tab", "index": page["path"]},
        )
        for page in page_registry.values()
        if page.get("drawer_icon")
    ]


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
                        justify="flex-start",
                        gap="lg",
                        children=_header_tabs(),
                    ),
                ),
                dmc.GridCol(
                    span="content",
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


# Highlight the active page in the header navigation tabs
@callback(
    Output({"type": "nav-tab", "index": ALL}, "style"),
    Input("url", "pathname"),
)
def highlight_active_nav_tab(pathname: str):
    """Style the header tab matching the current URL."""
    styles = []
    for output in callback_context.outputs_list:
        active = output["id"]["index"] == pathname
        styles.append(
            {
                "fontWeight": 600,
                "color": "light-dark(var(--mantine-color-indigo-7), var(--mantine-color-indigo-3))",
            }
            if active
            else None
        )
    return styles
