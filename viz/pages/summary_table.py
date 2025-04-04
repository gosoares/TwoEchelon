from dash import Input, Output, callback, dcc, html, register_page, clientside_callback
from data.instance_repository import InstanceRepository
from data.solution_data_repository import SolutionDataRepository
import dash_ag_grid as dag
from data.cache import cache
from data.summary_table_data import get_summary_table_data

register_page(
    __name__, path="/summary", title="Two Echelon Vehicle Routing Problem", order=10
)


def layout():
    columnDefs, data = get_summary_table_data()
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
