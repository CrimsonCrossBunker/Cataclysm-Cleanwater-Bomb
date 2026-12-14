local task_migrations = require("std.task_migrations")

task_migrations.migrate_task(
    "desertpack",
    "eoc:EOC_CANCEL_DUST_STORM",
    "desert_region:desert_weather.cancel_dust_storm"
)
task_migrations.migrate_task(
    "desertpack",
    "eoc:EOC_CAUSE_DUST_STORM",
    "desert_region:desert_weather.cause_dust_storm"
)

local WORLD_TIMERS = {
    { "eoc_glob:EOC_DUST_STORM_WARN_OR_CAUSE_RECURRING", "desert_region:desert_weather.dust_storm_warn_or_cause_recurring" },
    { "eoc_glob:EOC_DUST_EARLY_MESSAGES", "desert_region:desert_weather.dust_early_messages" },
    { "eoc_glob:EOC_DUST_WIND", "desert_region:desert_weather.dust_wind" },
    { "eoc_glob:EOC_DUST_SMOKE", "desert_region:desert_weather.dust_smoke" },
    { "eoc_glob:EOC_DUST_WIND_STRONG", "desert_region:desert_weather.dust_wind_strong" },
}

for _, spec in ipairs(WORLD_TIMERS) do
    task_migrations.migrate_task("desertpack", spec[1], spec[2], {
        map_args = function()
            return { __ccb_every_tick = true }
        end,
    })
end
