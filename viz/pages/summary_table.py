from dash import Input, Output, callback, dcc, html, register_page, clientside_callback
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
import dash_ag_grid as dag
from data.cache import cache

register_page(
    __name__, path="/summary", title="Two Echelon Vehicle Routing Problem", order=10
)


def layout():
    columnDefs, data = get_data()
    dataTypeDefinitions = {
        "percentage": {
            "extendsDataType": "number",
            "baseDataType": "number",
            "valueFormatter": {
                "function": "params.value == null ? '' :  d3.format('+.2%')(params.value)"
            },
        },
        "number": {
            "baseDataType": "number",
            "extendsDataType": "number",
            "columnTypes": "rightAligned",
            "appendColumnTypes": True,
        },
        "cost": {
            "extendsDataType": "number",
            "baseDataType": "number",
            "valueFormatter": {
                "function": "params.value == null ? '' : d3.format('.2f')(params.value)"
            },
        },
    }

    return html.Div(
        [
            dcc.Location(id="url-summary-table", refresh=True),
            dag.AgGrid(
                id="summary-table",
                rowData=data,
                columnDefs=columnDefs,
                getRowId="params.data.id",
                defaultColDef={
                    "filter": True,
                    "resizable": True,
                    "sortable": True,
                    "minWidth": 100,
                    "autoHeaderHeight": True,
                },
                columnSize="autoSize",
                dashGridOptions={
                    "dataTypeDefinitions": dataTypeDefinitions,
                    "domLayout": "normal",
                    "tooltipShowDelay": 500,
                    "skipHeaderOnAutoSize": False,
                    "autoSizeStrategy": {
                        "type": "fitCellContents",
                        "paddingCorrection": 20,
                    },
                    "suppressHorizontalScroll": True,
                },
                style={"width": "100%", "height": "100%"},
                className="ag-theme-quartz",
                dangerously_allow_code=True,
                rowClassRules={
                    "highlight-gap-positive": "params.data.Heuristic && params.data.Heuristic.gap != null && params.data.Heuristic.gap > 0",
                    "highlight-gap-negative": "params.data.Heuristic && params.data.Heuristic.gap != null && params.data.Heuristic.gap < 0",
                },
            ),
        ],
        id="summary-table-container",
    )


@cache.cached(key_prefix="summary_table")
def get_data() -> tuple[list[dict], list[dict]]:
    # Define columns
    columnDefs = [
        dict(
            headerName="",
            field="id",
            cellRenderer="InstanceGraphLink",
            resizable=False,
            sortable=False,
            filter=False,
            maxWidth=30,
        ),
        dict(
            headerName="Instance Info",
            children=[
                dict(field="Instance.set", headerName="Set"),
                dict(field="Instance.name", headerName="Name"),
                dict(
                    field="Instance.nb_satellites",
                    headerName="Satellites",
                    columnGroupShow="open",
                    headerTooltip="Number of Satellites",
                ),
                dict(
                    field="Instance.nb_customers",
                    headerName="Customers",
                    columnGroupShow="open",
                    headerTooltip="Number of Customers",
                ),
                dict(
                    field="Instance.nb_fe_vehicles",
                    headerName="FE Vehicles",
                    columnGroupShow="open",
                    headerTooltip="Number of Trucks",
                ),
                dict(
                    field="Instance.fe_capacity",
                    headerName="FE Capacity",
                    columnGroupShow="open",
                    headerTooltip="Truck Capacity",
                ),
                dict(
                    field="Instance.nb_se_vehicles",
                    headerName="SE Vehicles",
                    columnGroupShow="open",
                    headerTooltip="Number of City Freighters",
                ),
                dict(
                    field="Instance.se_capacity",
                    headerName="SE Capacity",
                    columnGroupShow="open",
                    headerTooltip="City Freighter Capacity",
                ),
                dict(
                    field="Instance.avg_demand",
                    headerName="Avg Demand",
                    columnGroupShow="open",
                    headerTooltip="Average Demand of Customers",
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
                    valueGetter={
                        "function": "params.data.BKS.value == null ? '' : (d3.format('.2f')(params.data.BKS.value) + (params.data.BKS.optimal ? ' ' : '*'))"
                    },
                    type="rightAligned",
                ),
                dict(
                    field="BKS.optimal",
                    headerName="Optimal",
                    columnGroupShow="open",
                    headerTooltip="Whether the BKS value is proven optimal",
                ),
                dict(
                    field="BKS.fe_routes",
                    headerName="FE Routes",
                    columnGroupShow="open",
                    headerTooltip="Number of First Echelon Routes in the Best Known Solution",
                ),
                dict(
                    field="BKS.se_routes",
                    headerName="SE Routes",
                    columnGroupShow="open",
                    headerTooltip="Number of Second Echelon Routes in the Best Known Solution",
                ),
            ],
        ),
        dict(
            headerName="Heuristic Result",
            children=[
                dict(
                    field="Heuristic.cost",
                    headerName="Cost",
                    headerTooltip="Cost of the Solution",
                    cellDataType="cost",
                ),
                dict(
                    field="Heuristic.gap",
                    headerName="GAP",
                    headerTooltip="Gap to BKS",
                    cellDataType="percentage",
                ),
                dict(
                    field="Heuristic.time_total",
                    headerName="Total Time",
                    headerTooltip="Total Execution Time",
                ),
                dict(
                    field="Heuristic.time_best",
                    headerName="Time Best",
                    headerTooltip="Time to Find the Best Solution",
                ),
                dict(
                    field="Heuristic.fe_routes",
                    headerName="FE Routes",
                    headerTooltip="Number of First Echelon Routes in the Solution",
                ),
                dict(
                    field="Heuristic.se_routes",
                    headerName="SE Routes",
                    headerTooltip="Number of Second Echelon Routes in the Solution",
                ),
            ],
        ),
    ]

    # Add data
    data = []
    for set_name in InstanceRepository.set_names():
        for instance_name in InstanceRepository.instance_names(set_name):
            bks_info = get_bks_information(set_name, instance_name)
            data.append(
                {
                    "id": f"{set_name}/{instance_name}",
                    "Instance": get_instance_information(set_name, instance_name),
                    "BKS": bks_info,
                    "Heuristic": get_heuristic_information(
                        set_name, instance_name, bks_info.get("value")
                    ),
                }
            )

    return columnDefs, data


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


def get_bks_information(set_name: str, instance__name: str) -> dict:
    names = SolutionDataRepository.names(set_name, instance__name)
    if "Optimal" in names:
        solution_name = "Optimal"
        optimal = True
    elif "Marques" in names:
        solution_name = "Marques"
        optimal = False
    else:
        return {}

    solution_data = SolutionDataRepository.get(set_name, instance__name, solution_name)
    solution = solution_data.get_min_cost_solution()

    return {
        "value": solution.cost,
        "optimal": optimal,
        "fe_routes": len(solution.fe_routes),
        "se_routes": len(solution.se_routes),
    }


def get_heuristic_information(
    set_name: str, instance_name: str, bks_value: float | None
) -> dict:
    if not "Heuristic" in SolutionDataRepository.names(set_name, instance_name):
        return {}

    solution_data = SolutionDataRepository.get(set_name, instance_name, "Heuristic")
    best_solution_it = min(solution_data.solutions, key=lambda s: s.solution.cost)
    best_solution = best_solution_it.solution
    cost = best_solution.cost

    # Calculate gap if we have a valid BKS
    gap = ((cost - bks_value) / cost) if bks_value and abs(bks_value) > 1e-9 else None

    return dict(
        cost=cost,
        gap=gap if gap and abs(gap) > 1e-3 else None,
        fe_routes=len(best_solution.fe_routes),
        se_routes=len(best_solution.se_routes),
        time_total=solution_data.execution_time,
        time_best=best_solution_it.time,
    )
