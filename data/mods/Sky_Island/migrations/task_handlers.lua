--- Persistent scheduled task migrations for Sky_Island (owner `"skyisland"`).
local task_migrations = require("std.task_migrations")

local TASK_MIGRATIONS = {
    { "sky_island_climate_due", "skyisland:island_timer.sky_island_climate_due" },
    { "sky_raid_sickness_due", "skyisland:island_timer.sky_raid_sickness_due" },
    { "sky_island_start_due", "skyisland:island_start.start_due" },
    { "sky_portal_highlands_return_due", "skyisland:dimension_returns.highlands_return_due" },
    { "sky_portal_radiosphere_return_due", "skyisland:dimension_returns.radiosphere_return_due" },
    { "sky_portal_cabins_return_due", "skyisland:dimension_returns.cabins_return_due" },
    { "sky_portal_string_dimension_return_due", "skyisland:dimension_returns.string_dimension_return_due" },
    { "sky_raid_horde_warning", "skyisland:raid_challenge.warning_horde" },
    { "sky_raid_city_warning", "skyisland:raid_challenge.warning_city" },
    { "sky_raid_hot_warning", "skyisland:raid_challenge.warning_hot" },
    { "sky_raid_cold_warning", "skyisland:raid_challenge.warning_cold" },
    { "sky_raid_short_warning", "skyisland:raid_challenge.warning_short" },
    { "sky_raid_slow_warning", "skyisland:raid_challenge.warning_slow" },
    { "sky_raid_horde_signal", "skyisland:raid_challenge.horde_signal" },
    { "sky_raid_horde_due", "skyisland:raid_challenge.horde_due" },
    { "sky_return_home_due", "skyisland:raid_death.return_home_due" },
    { "sky_raid_storm_due", "skyisland:raid_teleport.storm_due" },
}

for _, spec in ipairs(TASK_MIGRATIONS) do
    task_migrations.migrate_task("skyisland", spec[1], spec[2])
end
