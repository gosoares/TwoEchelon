from dash import dcc, html, register_page
import dash_ag_grid as dag
from data.summary_table_data import get_summary_table_data, get_summary_table_col_defs


def layout():
    columnDefs = get_summary_table_col_defs()
    data = get_summary_table_data()

    return dcc.Loading(
        html.Div(
            [
                dcc.Location(id="url-summary-table", refresh=True),
                dag.AgGrid(
                    id={"type": "AgGrid", "index": "SummaryTable"},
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
                        "dataTypeDefinitions": data_type_definitions(),
                        "domLayout": "normal",
                        "tooltipShowDelay": 500,
                        "skipHeaderOnAutoSize": False,
                        "autoSizeStrategy": {
                            "type": "fitCellContents",
                            "paddingCorrection": 20,
                        },
                        "suppressHorizontalScroll": False,
                    },
                    style={"width": "100%", "height": "100%"},
                    className="ag-theme-quartz",
                    dangerously_allow_code=True,
                    rowClassRules={
                        "highlight-gap-positive": "params.data && params.data.Heuristic && params.data.Heuristic.Avg && params.data.Heuristic.Avg.gap != null && params.data.Heuristic.Avg.gap > 1e-4",
                        "highlight-gap-negative": "params.data && params.data.Heuristic && params.data.Heuristic.Avg && params.data.Heuristic.Avg.gap != null && params.data.Heuristic.Avg.gap < -1e-4",
                    },
                ),
            ],
            id="summary-table-container",
        ),
        # overlay_style={"visibility": "visible"},
    )


register_page(
    "Summary",
    path="/summary",
    title="Two Echelon Vehicle Routing Problem",
    layout=layout,
    order=10,
    drawer_icon="material-symbols:table",
)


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
