from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
import json
from pathlib import Path


def get_summary_table_data() -> list[dict]:
    # Get heuristic sets directly from the repository
    extra_sol_sets = SolutionDataRepository.heuristics.sol_sets()

    all_instances = [
        (set_name, instance_name)
        for set_name in InstanceRepository.set_names()
        for instance_name in InstanceRepository.instance_names(set_name)
    ]
    bks_data = get_bks_data(all_instances)
    heu_data = {
        sol_set: get_heu_summary_data(all_instances, sol_set, bks_data)
        for sol_set in extra_sol_sets
    }

    # Add data
    data = []
    for set_name, instance_name in all_instances:
        instance_data = {
            "id": f"/s/{set_name}/{instance_name}",
            "Instance": get_instance_information(set_name, instance_name),
            "BKS": bks_data.get((set_name, instance_name), {}),
        }
        # Calculate info for each heuristic set defined in columns
        for sol_set in extra_sol_sets:
            instance_data[sol_set] = heu_data[sol_set].get(
                (set_name, instance_name), {}
            )

        data.append(instance_data)

    return data


def get_summary_table_col_defs() -> list[dict]:
    extra_sol_sets = SolutionDataRepository.heuristics.sol_sets()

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
        column_defs.extend(get_heuristic_set_headers(sol_set))
    return column_defs


def get_heuristic_set_headers(sol_set: str) -> list[dict]:
    return [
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
                    headerComponentParams=dict(template=header_icon("fa fa-stopwatch")),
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
                    headerComponentParams=dict(template=header_icon("fa fa-stopwatch")),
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
                    headerComponentParams=dict(template=header_icon("fa fa-car-side")),
                    headerTooltip="Number of Second Echelon Routes in the Best Solution",
                    columnGroupShow="open",
                    width=75,
                    headerClass="center-aligned-header",
                    cellClass="center-aligned-cell",
                ),
            ],
        ),
    ]


def data_type_definitions():
    return {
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
        "gap": {
            "extendsDataType": "number",
            "baseDataType": "number",
            "valueFormatter": {
                "function": "params.value == null  ? '' :  d3.format('+.2%')(params.value)"
            },
        },
        "execution_time": {
            "extendsDataType": "number",
            "baseDataType": "number",
            "valueFormatter": {
                "function": "params.value == null ? '' : (params.value < 1000 ? params.value + ' ms' : params.value < 60000 ? d3.format('.2~g')(params.value / 1000) + ' s ' : d3.format('.2~g')(params.value / 60000) + ' m ')"
            },
        },
    }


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


def get_bks_data(instances: list[tuple[str, str]]) -> dict[tuple[str, str], dict]:
    """Get Best Known Solution information"""

    sol_sets = SolutionDataRepository.bks.sol_sets()
    data = {
        sol_set: get_bks_sol_set_summary(instances, sol_set) for sol_set in sol_sets
    }

    bks_data: dict[tuple[str, str], dict] = {}
    for set_name, instance_name in instances:
        for sol_set in sol_sets:
            if (set_name, instance_name) in data[sol_set]:
                bks_data[(set_name, instance_name)] = data[sol_set][
                    (set_name, instance_name)
                ]
                break  # get only the solution from the first set
    return bks_data


def get_bks_sol_set_summary(
    instances: list[tuple[str, str]], sol_set: str
) -> dict[tuple[str, str], dict]:
    """Get Best Known Solution information for a specific solution set."""

    # Check if summary file already exists
    summary_file = get_summary_file(sol_set)
    if summary_file.exists():
        data = json.loads(summary_file.read_text())
        return {_instance_str_to_tuple(k): v for k, v in data.items()}

    # If not, calculate summary data
    data = {}
    for set_name, instance_name in instances:
        sol_ids = SolutionDataRepository.bks.sol_ids(set_name, instance_name, sol_set)
        if not sol_ids:
            continue

        sol_id = sol_ids[0]  # bks should have only one solution
        solution_data = SolutionDataRepository.get(set_name, instance_name, sol_id)
        solution = solution_data.get_min_cost_solution()

        data[(set_name, instance_name)] = {
            "value": solution.cost,
            "optimal": sol_id.set_name == "Optimal",
            "fe_routes": len(solution.fe_routes),
            "se_routes": len(solution.se_routes),
        }

    # Save summary data to file
    summary_file.write_text(
        json.dumps({_instance_tuple_to_str(k): v for k, v in data.items()}, indent=4)
    )
    return data


def get_heu_summary_data(
    instances: list[tuple[str, str]],
    sol_set: str,
    bks_data: dict[tuple[str, str], float],
) -> dict[tuple[str, str], dict]:
    # Check if summary file already exists
    summary_file = get_summary_file(sol_set)
    if summary_file.exists():
        data = json.loads(summary_file.read_text())
        return {_instance_str_to_tuple(k): v for k, v in data.items()}

    # If not, calculate summary data
    summary_data = {}
    for set_name, instance_name in instances:
        summary_data[(set_name, instance_name)] = get_heu_information(
            set_name,
            instance_name,
            sol_set,
            bks_data.get((set_name, instance_name), {}).get("value"),
        )

    # Save summary data to file
    summary_file.write_text(
        json.dumps(
            {_instance_tuple_to_str(k): v for k, v in summary_data.items()}, indent=4
        )
    )
    return summary_data


def get_heu_information(
    set_name: str, instance_name: str, sol_set: str, bks_value: float | None
) -> dict:
    """Calculate Best/Avg stats for a specific heuristic solution set."""

    sol_ids = SolutionDataRepository.heuristics.sol_ids(
        set_name, instance_name, sol_set
    )
    if not sol_ids:
        return {}

    data = {
        "Best": {
            "cost": float("inf"),
        },
        "Avg": {
            "cost": 0.0,
            "total_time": 0.0,
            "time_best": 0.0,
        },
    }

    for sol_id in sol_ids:
        solution_data = SolutionDataRepository.get(set_name, instance_name, sol_id)
        best_solution_it = min(solution_data.solutions, key=lambda s: s.solution.cost)
        best_solution = best_solution_it.solution

        data["Avg"]["cost"] += best_solution.cost
        data["Avg"]["total_time"] += solution_data.execution_time
        data["Avg"]["time_best"] += best_solution_it.time

        if best_solution.cost < data["Best"]["cost"]:
            data["Best"]["cost"] = best_solution.cost
            data["Best"]["total_time"] = solution_data.execution_time
            data["Best"]["fe_routes"] = len(best_solution.fe_routes)
            data["Best"]["se_routes"] = len(best_solution.se_routes)

    # Calculate averages
    data["Avg"]["cost"] /= len(sol_ids)
    data["Avg"]["total_time"] /= len(sol_ids)
    data["Avg"]["time_best"] /= len(sol_ids)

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


summaries_folder = Path(__file__).parent.parent.parent / "out" / "viz_summaries"
if not summaries_folder.exists():
    summaries_folder.mkdir(parents=True)


def get_summary_file(sol_set: str) -> str:
    """Get the summary file path for a given solution set."""
    return summaries_folder / f"{sol_set}.json"


def _instance_str_to_tuple(instance_str: str) -> tuple[str, str]:
    """Convert instance string to tuple of set name and instance name."""
    parts = instance_str.split("/")
    if len(parts) != 2:
        raise ValueError(f"Invalid instance string format: {instance_str}")
    return parts[0], parts[1]


def _instance_tuple_to_str(instance_tuple: tuple[str, str]) -> str:
    """Convert instance tuple to string format."""
    return f"{instance_tuple[0]}/{instance_tuple[1]}"


def get_lit_execution_results() -> tuple[list, dict[tuple[str, str], dict]]:
    """Get the execution results for the literature."""

    file = get_summary_file("lit")
    file.parent.mkdir(parents=True, exist_ok=True)
    if file.exists():
        cached_data = json.loads(file.read_text())
        return cached_data["papers"], {
            _instance_str_to_tuple(k): v for k, v in cached_data["data"].items()
        }

    with (SolutionDataRepository.get_solutions_folder() / "lit.json").open("r") as f:
        data = json.load(f)

    papers = {
        k: set() for k in data.keys()
    }  # paper: set of columns with data for at least one instance

    processed_data = {}
    for paper, paper_data in data.items():
        for instance, results in paper_data.items():
            for k in results.keys():
                papers[paper].add(k)

            if instance not in processed_data:
                processed_data[instance] = {}
            if "time_best" in results:
                results["time_best"] *= 1000
            if "time_total" in results:
                results["time_total"] *= 1000
            processed_data[instance][paper] = results

    to_cache = {
        "papers": {p: list(s) for p, s in papers.items()},
        "data": processed_data,
    }
    file.write_text(json.dumps(to_cache, indent=2))
    return papers, {_instance_str_to_tuple(k): v for k, v in processed_data.items()}


def get_lit_table_data() -> tuple[list[dict], list[dict]]:
    """Get the literature table data."""
    all_instances = [
        (set_name, instance_name)
        for set_name in InstanceRepository.set_names()
        for instance_name in InstanceRepository.instance_names(set_name)
    ]
    papers, lit_data = get_lit_execution_results()
    bks_data = get_bks_data(all_instances)
    heu_data = get_heu_summary_data(all_instances, "Heuristic", bks_data)

    data = []
    for set_name, instance_name in all_instances:
        heu = heu_data.get((set_name, instance_name), {})
        heu_d = {
            "best": heu.get("Best", {}).get("cost"),
            "avg": heu.get("Avg", {}).get("cost"),
            "time_best": heu.get("Avg", {}).get("time_best"),
            "time_total": heu.get("Avg", {}).get("total_time"),
        }

        instance_data = {
            "id": f"/s/{set_name}/{instance_name}",
            "Instance": {"set": set_name, "name": instance_name},
            "BKS": bks_data.get((set_name, instance_name), {}),
            "Heuristic": heu_d,
            **lit_data.get((set_name, instance_name), {}),
        }
        data.append(instance_data)

    col_defs = get_lit_table_col_defs(papers)
    return col_defs, data


def get_lit_table_col_defs(papers: list[str]) -> list[dict]:
    """Get the column definitions for the literature table."""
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
                    headerName="BKS",
                    headerTooltip="Best Known Solution Value",
                    field="BKS.value",
                    valueFormatter={
                        "function": "params.value == null ? '' : (d3.format('.2f')(params.value) + (params.data.BKS.optimal ? ' ' : '*'))"
                    },
                    type="rightAligned",
                ),
            ],
        ),
    ]

    column_defs.extend(
        get_lit_paper_headers("Heuristic", ["best", "avg", "time_best", "time_total"])
    )
    for paper_name, columns in papers.items():
        column_defs.extend(get_lit_paper_headers(paper_name, columns))
    return column_defs


def get_lit_paper_headers(paper: str, columns: list[str]) -> list[dict]:
    """Get the column definitions for a specific paper."""
    cols = []

    if "best" in columns:
        cols.append(
            dict(
                field=f"{paper}.best",
                headerName="Best",
                headerTooltip="Best Solution Cost",
                cellRenderer="CostComparison",
                cellDataType="cost",
            )
        )

    if "avg" in columns:
        cols.append(
            dict(
                field=f"{paper}.avg",
                headerName="Avg",
                headerTooltip="Average Solution Cost",
                cellRenderer="CostComparison",
                cellDataType="cost",
            )
        )

    if "time_best" in columns:
        cols.append(
            dict(
                field=f"{paper}.time_best",
                headerName="Best",
                headerComponentParams=dict(template=header_icon("fa fa-stopwatch")),
                headerTooltip="Average time to find the best solution",
                cellDataType="execution_time",
            )
        )

    if "time_total" in columns:
        cols.append(
            dict(
                field=f"{paper}.time_total",
                headerName="Total",
                headerComponentParams=dict(template=header_icon("fa fa-stopwatch")),
                headerTooltip="Average total execution time",
                cellDataType="execution_time",
            )
        )

    return [
        dict(
            headerName=paper,
            children=cols,
        )
    ]
