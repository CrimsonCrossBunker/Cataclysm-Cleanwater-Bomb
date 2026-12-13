local transition = require("ccb_hooks_transition")

local function with_every_tick(args)
    local out = {}
    for k, v in pairs(args) do
        out[k] = v
    end
    out.__ccb_every_tick = true
    return out
end

transition.migrate_task("defense_mode", "eoc_glob:DEFENSE_MODE_FORTRESS_TRAP", "defense_mode:defense_waves.fortress_trap", {
    map_args = with_every_tick,
})
transition.migrate_task("defense_mode", "eoc_glob:DEFENSE_MODE_WAVE_CONTROL", "defense_mode:defense_waves.wave_control", {
    map_args = with_every_tick,
})
transition.migrate_task("defense_mode", "eoc_glob:defense_mode_caravan_spawn", "defense_mode:defense_waves.caravan_spawn", {
    map_args = with_every_tick,
})
