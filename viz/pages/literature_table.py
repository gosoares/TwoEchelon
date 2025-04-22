from dash import html, register_page
from data.summary_table_data import get_lit_table_data, data_type_definitions
import dash_ag_grid as dag


def layout():
    col_defs, data = get_lit_table_data()

    return html.Div(
        id="lit-table-container",
        children=dag.AgGrid(
            id={"type": "AgGrid", "index": "LitTable"},
            rowData=data,
            columnDefs=col_defs,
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
        ),
    )


register_page(
    "Literature",
    path="/lit",
    title="Two Echelon Vehicle Routing Problem",
    layout=layout,
    order=20,
    drawer_icon="quill:paper",
)
