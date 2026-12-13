local transition = require("ccb_hooks_transition")

local function with_every_tick(args)
    local out = {}
    for k, v in pairs(args) do
        out[k] = v
    end
    out.__ccb_every_tick = true
    return out
end

transition.migrate_task(
    "Isolation_Protocol",
    "eoc:EOC_ISO_LAST_SCION_SPELL_GAINING_WHEN_PICK_UP_GUN_REMOVE_GUN",
    "isolation_protocol:last_scion.remove_gun"
)
transition.migrate_task(
    "Isolation_Protocol",
    "eoc:EOC_blackfire_execute",
    "isolation_protocol:balthazar.blackfire_execute"
)
transition.migrate_task(
    "Isolation_Protocol",
    "eoc:EOC_end_bcontrol",
    "isolation_protocol:balthazar.end_bcontrol"
)
transition.migrate_task(
    "Isolation_Protocol",
    "eoc:EOC_talk_balthazar_finish_integration",
    "isolation_protocol:balthazar.talk_balthazar_finish_integration"
)
transition.migrate_task("Isolation_Protocol", "eoc_glob:ISO_DANGER_CLOCK", "isolation_protocol:isolation.iso_danger_clock", {
    map_args = with_every_tick,
})
transition.migrate_task(
    "Isolation_Protocol",
    "eoc_glob:ISO_DANGER_LEVEL_SPAWNER",
    "isolation_protocol:isolation.iso_danger_level_spawner",
    { map_args = with_every_tick }
)
transition.migrate_task("Isolation_Protocol", "eoc_glob:ISO_REGEN_CLOCK", "isolation_protocol:isolation.iso_regen_clock", {
    map_args = with_every_tick,
})
