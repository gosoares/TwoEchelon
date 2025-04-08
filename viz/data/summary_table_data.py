from data.cache import cache
from data.solution_data_repository import SolutionDataRepository
from data.instance_repository import InstanceRepository


@cache.cached(key_prefix="summary_table")
def get_summary_table_data() -> tuple[list[dict], list[dict]]:
    # Get heuristic sets directly from the repository
    extra_sol_sets = SolutionDataRepository.heuristic_sol_sets()

    column_defs = get_column_defs(extra_sol_sets)

    # Add data
    data = []
    for set_name in InstanceRepository.set_names():
        for instance_name in InstanceRepository.instance_names(set_name):
            bks_info = get_bks_information(set_name, instance_name)
            instance_data = {
                "id": f"{set_name}/{instance_name}",
                "Instance": get_instance_information(set_name, instance_name),
                "BKS": bks_info,
            }
            for sol_set in extra_sol_sets:
                instance_data[sol_set] = get_sol_set_information(
                    set_name, instance_name, sol_set, bks_info.get("value")
                )

            data.append(instance_data)

    return column_defs, data


def get_column_defs(extra_sol_sets: list[str]) -> list[dict]:
    column_defs = [
        dict(
            headerName="",
            field="id",
            cellRenderer="InstanceGraphLink",
            resizable=False,
            sortable=False,
            filter=False,
            maxWidth=35,
        ),
        dict(
            headerName="Instance Info",
            children=[
                dict(field="Instance.set", headerName="Set"),
                dict(field="Instance.name", headerName="Name"),
                dict(
                    field="Instance.nb_satellites",
                    headerName="",
                    headerComponentParams=dict(template=header_icon("fa fa-warehouse")),
                    columnGroupShow="open",
                    headerTooltip="Number of Satellites",
                    width=75,
                    headerClass="center-aligned-header",
                    cellClass="center-aligned-cell",
                ),
                dict(
                    field="Instance.nb_customers",
                    headerName="",
                    headerComponentParams=dict(template=header_icon("fa fa-user")),
                    columnGroupShow="open",
                    headerTooltip="Number of Customers",
                    width=75,
                    headerClass="center-aligned-header",
                    cellClass="center-aligned-cell",
                ),
                dict(
                    field="Instance.nb_fe_vehicles",
                    valueFormatter={
                        "function": "params.value + ' (' + params.data.Instance.fe_capacity + ')'"
                    },
                    headerName="",
                    headerComponentParams=dict(
                        template=header_icon("fa fa-truck-moving")
                    ),
                    columnGroupShow="open",
                    headerTooltip="Number of Trucks (Capacity)",
                    width=120,
                    headerClass="center-aligned-header",
                    cellClass="center-aligned-cell",
                ),
                dict(
                    field="Instance.nb_se_vehicles",
                    valueFormatter={
                        "function": "params.value + ' (' + params.data.Instance.se_capacity + ')'"
                    },
                    headerName="",
                    headerComponentParams=dict(template=header_icon("fa fa-car-side")),
                    columnGroupShow="open",
                    headerTooltip="Number of City Freighters (Capacity)",
                    width=120,
                    headerClass="center-aligned-header",
                    cellClass="center-aligned-cell",
                ),
                dict(
                    field="Instance.avg_demand",
                    headerName="Avg Demand",
                    columnGroupShow="open",
                    headerTooltip="Average Customers Demand",
                    cellDataType="cost",
                    width=110,
                ),
            ],
        ),
        dict(
            headerName="BKS",
            headerTooltip="Best Known Solution",
            children=[
                dict(
                    headerName="BKS",
                    headerTooltip="Best Known Solution Value",
                    field="BKS.value",
                    valueFormatter={
                        "function": "params.value == null ? '' : (d3.format('.2f')(params.value) + (params.data.BKS.optimal ? ' ' : '*'))"
                    },
                    type="rightAligned",
                ),
                dict(
                    field="BKS.optimal",
                    headerName="Optimal",
                    columnGroupShow="open",
                    headerTooltip="Whether the BKS value is proven optimal",
                    width=90,
                ),
                dict(
                    field="BKS.fe_routes",
                    headerName="",
                    headerComponentParams=dict(
                        template=header_icon("fa fa-truck-moving")
                    ),
                    columnGroupShow="open",
                    headerTooltip="Number of First Echelon Routes in the Best Known Solution",
                    width=75,
                    headerClass="center-aligned-header",
                    cellClass="center-aligned-cell",
                ),
                dict(
                    field="BKS.se_routes",
                    headerName="",
                    headerComponentParams=dict(template=header_icon("fa fa-car-side")),
                    columnGroupShow="open",
                    headerTooltip="Number of Second Echelon Routes in the Best Known Solution",
                    width=75,
                    headerClass="center-aligned-header",
                    cellClass="center-aligned-cell",
                ),
            ],
        ),
    ]

    for sol_set in extra_sol_sets:
        column_defs.extend(
            (
                dict(
                    headerName=f"{sol_set} Average Result",
                    headerTooltip="Average result of all executions",
                    children=[
                        dict(
                            field=f"{sol_set}.Avg.cost",
                            headerName="Cost",
                            headerTooltip="Average Solution Cost",
                            cellDataType="cost",
                        ),
                        dict(
                            field=f"{sol_set}.Avg.gap",
                            headerName="GAP",
                            headerTooltip="GAP from average cost to BKS",
                            cellDataType="gap",
                        ),
                        dict(
                            field=f"{sol_set}.Avg.total_time",
                            headerName="Total",
                            headerComponentParams=dict(
                                template=header_icon("fa fa-stopwatch")
                            ),
                            headerTooltip="Averages of Total Execution Time",
                            cellDataType="execution_time",
                        ),
                    ],
                ),
                dict(
                    headerName=f"{sol_set} Best Result",
                    children=[
                        dict(
                            field=f"{sol_set}.Best.cost",
                            headerName="Cost",
                            headerTooltip="Cost of the Best Solution",
                            cellDataType="cost",
                        ),
                        dict(
                            field=f"{sol_set}.Best.gap",
                            headerName="GAP",
                            headerTooltip="GAP from best cost to BKS",
                            cellDataType="gap",
                        ),
                        dict(
                            field=f"{sol_set}.Best.total_time",
                            headerName="Total",
                            headerComponentParams=dict(
                                template=header_icon("fa fa-stopwatch")
                            ),
                            headerTooltip="Total Execution Time",
                            cellDataType="execution_time",
                        ),
                        dict(
                            field=f"{sol_set}.Best.fe_routes",
                            headerName="",
                            headerComponentParams=dict(
                                template=header_icon("fa fa-truck-moving")
                            ),
                            headerTooltip="Number of First Echelon Routes in the Best Solution",
                            columnGroupShow="open",
                            width=75,
                            headerClass="center-aligned-header",
                            cellClass="center-aligned-cell",
                        ),
                        dict(
                            field=f"{sol_set}.Best.se_routes",
                            headerName="",
                            headerComponentParams=dict(
                                template=header_icon("fa fa-car-side")
                            ),
                            headerTooltip="Number of Second Echelon Routes in the Best Solution",
                            columnGroupShow="open",
                            width=75,
                            headerClass="center-aligned-header",
                            cellClass="center-aligned-cell",
                        ),
                    ],
                ),
            )
        )

    return column_defs


def get_instance_information(set_name: str, instance_name: str) -> dict:
    """Get instance information for a given set and instance name."""
    instance = InstanceRepository.get(set_name, instance_name)
    return {
        "set": set_name,
        "name": instance_name,
        "nb_satellites": len(instance.satellites),
        "nb_customers": len(instance.customers),
        "nb_fe_vehicles": instance.trucks.count,
        "fe_capacity": instance.trucks.capacity,
        "nb_se_vehicles": instance.city_freighters.count,
        "se_capacity": instance.city_freighters.capacity,
        "avg_demand": (
            sum(c.demand for c in instance.customers.values()) / len(instance.customers)
            if instance.customers
            else 0
        ),
    }


def get_bks_information(set_name: str, instance_name: str) -> dict:
    """Get Best Known Solution information, prioritizing Optimal, then any other BKS."""
    # Get only BKS names directly from the repository
    instance_bks_names = SolutionDataRepository.bks_names(set_name, instance_name)

    solution_name = None
    optimal = False

    # Prioritize Optimal if it exists for this instance
    if "Optimal" in instance_bks_names:
        solution_name = "Optimal"
        optimal = True
    else:
        # Find the first available non-Optimal BKS set for this instance
        other_bks_names = [name for name in instance_bks_names if name != "Optimal"]
        if other_bks_names:
            # Sort to ensure deterministic selection if multiple non-optimal BKS exist
            other_bks_names.sort()
            solution_name = other_bks_names[0]
            optimal = False  # It's a BKS, but not proven optimal

    if solution_name is None:
        return {}  # No BKS found for this instance

    solution_data = SolutionDataRepository.get(set_name, instance_name, solution_name)
    solution = solution_data.get_min_cost_solution()

    return {
        "value": solution.cost,
        "optimal": optimal,
        "fe_routes": len(solution.fe_routes),
        "se_routes": len(solution.se_routes),
    }


def get_sol_set_information(
    set_name: str, instance_name: str, sol_set: str, bks_value: float | None
) -> dict:
    executions_names = [
        name
        for name in SolutionDataRepository.names(set_name, instance_name)
        if name.startswith(sol_set)
    ]
    if not executions_names:
        return {}

    data = {
        "Best": {
            "cost": float("inf"),
        },
        "Avg": {
            "cost": 0.0,
            "total_time": 0.0,
        },
    }

    for name in executions_names:
        solution_data = SolutionDataRepository.get(set_name, instance_name, name)
        best_solution_it = min(solution_data.solutions, key=lambda s: s.solution.cost)
        best_solution = best_solution_it.solution

        data["Avg"]["cost"] += best_solution.cost
        data["Avg"]["total_time"] += solution_data.execution_time

        if best_solution.cost < data["Best"]["cost"]:
            data["Best"]["cost"] = best_solution.cost
            data["Best"]["total_time"] = solution_data.execution_time
            data["Best"]["fe_routes"] = len(best_solution.fe_routes)
            data["Best"]["se_routes"] = len(best_solution.se_routes)

    # Calculate averages
    data["Avg"]["cost"] /= len(executions_names)
    data["Avg"]["total_time"] /= len(executions_names)

    # Calculate gap if we have a valid BKS
    if bks_value and abs(bks_value) > 1e-9:
        if (avg_gap := (data["Avg"]["cost"] - bks_value) / data["Avg"]["cost"]) > 1e-4:
            data["Avg"]["gap"] = avg_gap

        if (
            gap_best := (data["Best"]["cost"] - bks_value) / data["Best"]["cost"]
        ) > 1e-4:
            data["Best"]["gap"] = gap_best

    return data


def header_icon(icon_class: str) -> str:
    return f"""
    <div class="ag-cell-label-container" role="presentation">
        <span ref="eMenu" class="ag-header-icon ag-header-cell-menu-button"></span>
        <span ref="eFilterButton" class="ag-header-icon ag-header-cell-filter-button"></span>
        <div ref="eLabel" class="ag-header-cell-label" role="presentation">
            <span ref="eSortOrder" class="ag-header-icon ag-sort-order ag-hidden"></span>
            <span ref="eSortAsc" class="ag-header-icon ag-sort-ascending-icon ag-hidden"></span>
            <span ref="eSortDesc" class="ag-header-icon ag-sort-descending-icon ag-hidden"></span>
            <span ref="eSortMixed" class="ag-header-icon ag-sort-mixed-icon ag-hidden"></span>
            <span ref="eSortNone" class="ag-header-icon ag-sort-none-icon ag-hidden"></span>   
            <i class="{icon_class}"></i>     
            <span ref="eText" class="ag-header-cell-text" role="columnheader"></span>       
            <span ref="eFilter" class="ag-header-icon ag-filter-icon"></span>
        </div>
    </div>
    """
