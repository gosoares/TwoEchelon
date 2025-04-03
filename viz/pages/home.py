from dash import Input, Output, callback, dcc, html, register_page
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository

register_page(__name__, path="/", title="Two Echelon Vehicle Routing Problem")


def layout():
    """Root page layout - redirects to the first available set/instance/solution."""
    return html.Div(
        [
            dcc.Location(id="redirect-location", refresh=True),
            dcc.Loading(
                id="loading-home",
                type="circle",
                children=html.Div(
                    [
                        html.H1(
                            "Loading...",
                            style={
                                "color": "#1e40af",
                                "textAlign": "center",
                                "marginTop": "40px",
                                "fontSize": "clamp(24px, 5vw, 32px)",
                            },
                        ),
                        html.Div(id="redirect-content"),
                    ]
                ),
            ),
        ]
    )


@callback(Output("redirect-location", "href"), Input("redirect-content", "children"))
def redirect_to_default(_):
    """Redirect to the first available set/instance/solution."""
    # Get first available set
    set_name = InstanceRepository.set_names()[0]
    instance_name = InstanceRepository.instance_names(set_name)[0]
    solution_name = SolutionDataRepository.names(set_name, instance_name)[0]

    # Construct and return the URL
    return f"/{set_name}/{instance_name}/{solution_name}"
