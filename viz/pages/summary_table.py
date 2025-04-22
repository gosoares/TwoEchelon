from dash import dcc, html, register_page
import dash_ag_grid as dag
from data.summary_table_data import (
    get_summary_table_data,
    get_summary_table_col_defs,
    data_type_definitions,
)


def layout():
    columnDefs = get_summary_table_col_defs()
    data = get_summary_table_data()

    return dcc.Loading(
        html.Div(
            [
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
    order=5,
    drawer_icon="material-symbols:table",
)
