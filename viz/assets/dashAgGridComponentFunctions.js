var dagcomponentfuncs = (window.dashAgGridComponentFunctions = window.dashAgGridComponentFunctions || {});

// Helper function to format numbers with 2 decimal places
function formatNumber(value) {
    return Number(value).toFixed(2);
}

dagcomponentfuncs.InstanceGraphLink = function (props) {
    return React.createElement(
        'a',
        { href: '/' + props.value },
        React.createElement('i', { className: 'fa-solid fa-chart-line' })
    );
};

dagcomponentfuncs.CostComparison = function (props) {
    if (props.value == null) return '';

    // Get BKS value from the row data
    const bks = props.data.BKS.value;
    if (bks == null) {
        // If no BKS available, just show the value with padding for alignment
        return React.createElement(
            'div',
            {
                style: {
                    display: 'flex',
                    alignItems: 'center',
                    justifyContent: 'flex-end',
                    paddingRight: '18px' // Compensate for missing arrow
                }
            },
            formatNumber(props.value)
        );
    }

    // Calculate difference percentage
    const diff = (props.value - bks) / bks;

    // Only show difference if it's significant (more than 0.01%)
    const showDiff = Math.abs(diff) > 0.0001;

    // Determine icon and color
    let icon = '';
    let color = '';
    if (showDiff) {
        icon = diff > 0 ? '↑' : '↓';  // Up arrow if worse (higher cost), down if better (lower cost)
        color = diff > 0 ? '#e74c3c' : '#2ecc71';
    }

    // Create tooltip text
    const tooltipText = showDiff
        ? `Difference from BKS: ${(diff * 100).toFixed(2)}%`
        : 'Equal to BKS';

    // Return the React element
    return React.createElement(
        'div',
        {
            style: {
                display: 'flex',
                alignItems: 'center',
                justifyContent: 'flex-end',
                paddingRight: showDiff ? '0' : '18px' // Add padding when no arrow for alignment
            },
            title: tooltipText
        },
        React.createElement('span', null, formatNumber(props.value)),
        showDiff && React.createElement(
            'span',
            {
                style: {
                    color: color,
                    marginLeft: '4px',
                    width: '14px', // Fixed width for the arrow
                    fontSize: '14px',
                    fontWeight: 'bold',
                    textAlign: 'center'
                }
            },
            icon
        )
    );
};
