local ccb = require("ccb")

-- Test vehicle for dimensional travel
ccb.content.define_vehicle {
    id = "dimensional_bathyscape",
    name = ccb.content.text("Sir Pemberton Smythe's Dimensional Bathyscape"),
    grid_scale = 8,
    curb_mass = "1850 kg",
    blueprint = { { "---" }, { "+#|" }, { "---" } },
    mounts = {
        { x = 0, y = 0, parts = { "hdframe", "seat", "controls", "shell_micro" } },
        { x = -5, y = -4, parts = { "frame_narrow#vertical", "board", "roof" } },
        { x = -5, y = 0, parts = { "hdframe", { part = "tank", fuel = "gasoline" }, "roof" } },
        { x = -5, y = 4, parts = { "frame_narrow#vertical", "engine_v6", "alternator_car", "roof" } },
        { x = 0, y = -4, parts = { "frame_narrow#vertical", "door_subtile", "roof", "battery_car" } },
        { x = 0, y = 4, parts = { "frame_narrow#vertical", "roof", "dimensional_perambulator" } },
        { x = 5, y = -4, parts = { "frame_narrow#vertical", "board", "roof" } },
        { x = 5, y = 0, parts = { "hdframe", "board", "roof" } },
        { x = 5, y = 4, parts = { "frame_narrow#vertical", "board", "roof" } },
    },
}
