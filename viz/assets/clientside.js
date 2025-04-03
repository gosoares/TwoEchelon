if (!window.dash_clientside) {
    window.dash_clientside = {};
}

window.dash_clientside.clientside = {
    updateWindowDimensions: function () {
        return {
            width: window.innerWidth,
            height: window.innerHeight
        };
    }
};
