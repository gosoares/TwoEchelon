import dash_mantine_components as dmc

from dash import (
    html,
    callback,
    dcc,
    Input,
    Output,
    State,
    clientside_callback,
    page_container,
    page_registry,
    ALL,
)

from dash_iconify import DashIconify


def create_app_shell() -> dmc.AppShell:
    return dmc.MantineProvider(
        [
            dcc.Location(id="url", refresh=False),
            dcc.Store(id="window-dimensions", data={"width": None, "height": None}),
            dmc.AppShell(
                [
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
                id="appshell",
            ),
        ],
    )


def _header():
    return dmc.Group(
        [
            dmc.Burger(
                id="burger",
                size="sm",
                opened=True,
            ),
            dmc.Title("2EVRP", c="#1e40af", order=2),
        ],
        h="100%",
        px="md",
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
    print("Navbar closed")
    return False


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
