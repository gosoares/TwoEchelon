from dash import Input, Output, State, callback, dcc, html
from data.instance_repository import InstanceRepository

from data.solution_data_repository import SolutionDataRepository

from .instance_details_modal import InstanceDetailsModal
import dash_mantine_components as dmc
from models.solution_identifier import SolutionIdentifier
from models.selected_instance import SelectedInstance
from dash_iconify import DashIconify


class InstanceSelector(html.Div):
    class ids:
        set_dropdown = {
            "component": "InstanceSelector",
            "subcomponent": "set_dropdown",
        }
        instance_dropdown = {
            "component": "InstanceSelector",
            "subcomponent": "instance_dropdown",
        }
        solution_dropdown = {
            "component": "InstanceSelector",
            "subcomponent": "solution-dropdown",
        }
        upload_button = {
            "component": "InstanceSelector",
            "subcomponent": "upload-button",
        }

    # Receives initial instance and solution to be selected
    def __init__(
        self,
        sets: list[str],
        instances: list[str],
        solutions: list[SolutionIdentifier],
        selected_instance: SelectedInstance,
    ):
        """Initialize the instance selector view."""

        super().__init__(
            [
                dcc.Loading(
                    [
                        # Breadcrumb navigation
                        dmc.Flex(
                            justify="space-between",
                            wrap={"base": "wrap", "sm": "nowrap"},
                            py="xs",
                            gap="xs",
                            children=[
                                self.selectors(
                                    sets, instances, solutions, selected_instance
                                ),
                                self.additional_info(selected_instance),
                            ],
                        ),
                    ],
                    type="circle",
                    overlay_style={"visibility": "visible"},
                ),
                InstanceDetailsModal(selected_instance=selected_instance),
            ]
        )

    def selectors(
        self,
        sets: list[str],
        instances: list[str],
        solutions: list[SolutionIdentifier],
        selected_instance: SelectedInstance,
    ):
        separator = dmc.Text("/", visibleFrom="xs", c="#94a3b8", mx=4)
        return dmc.Flex(
            wrap={"base": "wrap", "xs": "nowrap"},
            rowGap="xs",
            align="center",
            children=[
                # Set selector dropdown
                dmc.Select(
                    id=self.ids.set_dropdown,
                    placeholder="Select a set",
                    data=sets,
                    value=selected_instance.set,
                    clearable=False,
                    allowDeselect=False,
                    checkIconPosition="right",
                    w={"base": "100%", "xs": 100},
                ),
                separator,
                # Instance selector dropdown
                dmc.Select(
                    id=self.ids.instance_dropdown,
                    nothingFoundMessage="No instances found",
                    placeholder="Select an instance",
                    data=instances,
                    value=selected_instance.name,
                    checkIconPosition="right",
                    clearable=False,
                    allowDeselect=False,
                    w={"base": "100%", "xs": 200},
                ),
                separator,
                # Solution selector dropdown
                dmc.Select(
                    id=self.ids.solution_dropdown,
                    data=self._get_sol_options(
                        selected_instance.set, selected_instance.name, solutions
                    ),
                    value=selected_instance.solution_data,
                    checkIconPosition="right",
                    clearable=False,
                    allowDeselect=False,
                    w={"base": "100%", "xs": 200},
                ),
            ],
        )

    def additional_info(self, selected_instance: SelectedInstance):
        return dmc.Group(
            # Apply auto left margin only on 'base' breakpoint to push right when wrapped
            ml={"base": "auto", "sm": 0},
            wrap="nowrap",
            w={"base": "100%", "xs": "auto"},
            gap="xs",
            children=[
                html.Div(
                    id="instance-bks-info",
                    children=self._get_bks_info(
                        selected_instance.set, selected_instance.name
                    ),
                    style={"flex": 1, "whiteSpace": "nowrap"},
                ),
                dmc.ActionIcon(
                    DashIconify(icon="material-symbols:info-outline"),
                    id="show-details-button",
                    variant="default",
                    size=36,
                ),
                dcc.Upload(
                    id=self.ids.upload_button,
                    children=dmc.ActionIcon(
                        DashIconify(icon="material-symbols:upload"),
                        variant="default",
                        size=36,
                    ),
                ),
            ],
        )

    @staticmethod
    def _get_sol_options(
        set_name: str, instance_name: str, sol_ids: list[SolutionIdentifier]
    ) -> list[dict]:
        return [
            {
                "label": f"{sol_id.display_name()} ({SolutionDataRepository.best_sol_cost(set_name, instance_name, sol_id):.2f})",
                "value": str(sol_id),
            }
            for sol_id in sol_ids
        ]

    @staticmethod
    def _get_bks_info(set_name: str, instance_name: str) -> html.Div | None:
        """Get the BKS information for a specific instance."""
        if (bks := InstanceRepository.bks(set_name, instance_name)) is None:
            return None

        return (
            dmc.Card(
                dmc.Stack(
                    justify="center",
                    h="100%",
                    children=[
                        dmc.Text(
                            f"{'Optimal' if bks.optimal else 'BKS'}: {round(float(bks.value), 2)}",
                            fw=500,
                            c="light-dark(var(--mantine-color-teal-9), var(--mantine-color-teal-6))",
                        )
                    ],
                ),
                withBorder=True,
                h=36,
                px="calc(calc(2.25rem * 1) / 3)",
            ),
        )

    # When a set is selected, update the instance selector options and value.
    @callback(
        Output(ids.instance_dropdown, "data"),
        Output(ids.instance_dropdown, "value"),
        Input(ids.set_dropdown, "value"),
        prevent_initial_call=True,
    )
    def update_instances(selected_set: str):
        """Update the instance selector options and value based on the selected set."""
        options = InstanceRepository.instance_names(selected_set)
        return options, options[0]

    # When an instance is selected, update the instance details and store the selected instance.
    @callback(
        Output("instance-bks-info", "children"),
        Input(ids.instance_dropdown, "value"),
        State(ids.set_dropdown, "value"),
        prevent_initial_call=True,
    )
    def handle_instance_selection(selected_instance_name: dict, selected_set_name: str):
        return InstanceSelector._get_bks_info(selected_set_name, selected_instance_name)

    # When the selected instance changes, update the solution selector options.
    @callback(
        Output(ids.solution_dropdown, "data"),
        Output(ids.solution_dropdown, "value"),
        Input(ids.instance_dropdown, "value"),
        State(ids.set_dropdown, "value"),
        prevent_initial_call=True,
    )
    def update_solution_selector(instance_name: str, set_name: str):
        """Update the solution selector options based on the selected instance."""
        sol_ids = SolutionDataRepository.ids(set_name, instance_name)
        if not sol_ids:
            return [], None  # Return empty options and no value

        sol_ids = SolutionDataRepository.ids(set_name, instance_name)
        options = InstanceSelector._get_sol_options(set_name, instance_name, sol_ids)
        selected = options[0]["value"] if sol_ids else None
        return options, selected

    # Modal Visibility Callback
    @callback(
        Output("instance-details-modal", "opened"),
        Input("show-details-button", "n_clicks"),
    )
    def toggle_modal(n_clicks):
        """Toggle the visibility of the instance details modal."""
        if n_clicks:
            return True
        return False
