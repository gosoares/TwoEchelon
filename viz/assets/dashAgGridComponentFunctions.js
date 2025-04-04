var dagcomponentfuncs = (window.dashAgGridComponentFunctions = window.dashAgGridComponentFunctions || {});

dagcomponentfuncs.InstanceGraphLink = function (props) {
    return React.createElement(
        'a',
        { href: '/' + props.value },
        React.createElement('i', { className: 'fa-solid fa-chart-line' })
    );
};
