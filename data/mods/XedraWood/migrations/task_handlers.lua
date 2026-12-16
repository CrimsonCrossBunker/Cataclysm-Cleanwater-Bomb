local task_migrations = require("std.task_migrations")

local WORLD_TIMERS = {
    { "eoc_glob:EOC_XEDRAWOOD_LIZARDFOLK_HAVE_NO_HAIR_GLOBAL_NPCS", "xedrawood:wilderness_magic.lizardfolk_have_no_hair_global_npcs" },
    { "eoc_glob:EOC_XEDRAWOOD_HOLLOW_ONES_RESET_RELATIONS", "xedrawood:wilderness_magic.hollow_ones_reset_relations" },
    { "eoc_glob:EOC_SWAMP_TRAVEL_GHOST_LIGHT_SPAWN", "xedrawood:wilderness_magic.swamp_travel_ghost_light_spawn" },
    { "eoc_glob:EOC_XedraWood_RandEnc_remove", "xedrawood:wilderness_magic.randenc_remove" },
    { "eoc_glob:EOC_XEDRAWOOD_LIZARDFOLK_HUNTING_PARTY_SWAMP_RANDENC", "xedrawood:wilderness_magic.lizardfolk_hunting_party_swamp_randenc" },
}

local SCHEDULED_TASKS = {
    { "lose_whisper_leaves_due", "xedrawood:forest_rituals.lose_whisper_leaves" },
}

for _, spec in ipairs(SCHEDULED_TASKS) do
    task_migrations.migrate_task("xedra_evolved_innawoods", spec[1], spec[2])
end

for _, spec in ipairs(WORLD_TIMERS) do
    task_migrations.migrate_task("xedra_evolved_innawoods", spec[1], spec[2], {
        map_args = function()
            return { __ccb_every_tick = true }
        end,
    })
end
