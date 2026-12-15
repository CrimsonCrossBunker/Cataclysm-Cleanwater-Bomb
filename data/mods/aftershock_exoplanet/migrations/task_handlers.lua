local task_migrations = require("std.task_migrations")

local function with_every_tick(args)
    local out = {}
    for k, v in pairs(args) do
        out[k] = v
    end
    out.__ccb_every_tick = true
    return out
end

task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_AUGUSTMOON_SHUTTLE_RECALL", "aftershock_exoplanet:spaceship_navigation.afs_augustmoon_shuttle_recall")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_ELECTROKIN_HACKING_INTERFACE_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_electrokin_hacking_interface_maintenance")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER", "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_INV_SCANNER_FINALIZATION", "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_inv_scanner_finalization")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_ELECTROKIN_PERSONAL_BATTERY_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_electrokin_personal_battery_maintenance")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_ELECTROKIN_SEE_ELECTRICITY_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_electrokin_see_electricity_maintenance")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_LAND_AUGUSTMOON_SHUTTLE", "aftershock_exoplanet:spaceship_navigation.afs_land_augustmoon_shuttle")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_PRECOG_CRAFT_BONUS_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_precog_craft_bonus_maintenance")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_PRECOG_DANGER_SENSE_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_precog_danger_sense_maintenance")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_PRECOG_DODGE_BONUS_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_precog_dodge_bonus_maintenance")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_PRECOG_MELEE_ENHANCE_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_precog_melee_enhance_maintenance")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_PRECOG_RANGED_ENHANCE_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_precog_ranged_enhance_maintenance")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_TELEKIN_MOMENTUM_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_telekin_momentum_maintenance")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_TELEPATH_SENSE_MINDS_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_telepath_sense_minds_maintenance")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_TELEPATH_SHIELD_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_telepath_shield_maintenance")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_AFS_TELEPATH_SUGGESTION_MAINTENANCE", "aftershock_exoplanet:esper_psionics.afs_telepath_suggestion_maintenance")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_SHIP_CLEANUP", "aftershock_exoplanet:spaceship_navigation.ship_cleanup")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_SHIP_TELEPORTS", "aftershock_exoplanet:spaceship_navigation.ship_teleports")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_SHIP_VER", "aftershock_exoplanet:spaceship_navigation.ship_ver")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:EOC_augustmoon_reroll_vending_machine", "aftershock_exoplanet:spaceship_navigation.augustmoon_reroll_vending_machine")
task_migrations.migrate_task("aftershock_exoplanet", "eoc:afs_motion_sensor_eoc_end_ping", "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_eoc_end_ping")

-- `eoc:EOC_afs_hack_unlock` is registered by `std.task_migrations.install_rc5_task_migrations()`
-- with `parse_tripoint_if_string(args.furn_pos)`; do not overwrite it here (`check_fast_gate_lua.py`
-- disallows `ccb.services.coords.tripoint_abs_ms` inside `migrations/task_handlers.lua`).

task_migrations.migrate_task("aftershock_exoplanet", "eoc_glob:EOC_AFS_ESPER_CONSEQUENCES_VALUE_DECREASER", "aftershock_exoplanet:esper_psionics.afs_esper_consequences_value_decreaser", {
    map_args = with_every_tick,
})

task_migrations.migrate_task("aftershock_exoplanet", "eoc_glob:EOC_AFS_REPEATED_CHANNELING_VALUE_DECREASER", "aftershock_exoplanet:esper_psionics.afs_repeated_channeling_value_decreaser", {
    map_args = with_every_tick,
})

task_migrations.retire_task("aftershock_exoplanet", "eoc:EOC_LIEUTENANT_SPAWN_SHADOW")

-- Wave 2 Stage C procedural task migrations
task_migrations.migrate_task("aftershock_exoplanet", "esper_metaphysics_due", "aftershock_exoplanet:esper_contemplation.metaphysics_due")
task_migrations.migrate_task("aftershock_exoplanet", "esper_study_focus_due", "aftershock_exoplanet:esper_contemplation.focus_due")
task_migrations.migrate_task("aftershock_exoplanet", "process_afs_fast_blood_production", "aftershock_exoplanet:mutations.fast_blood_production_due")
task_migrations.migrate_task("aftershock_exoplanet", "scenario_ship_due", "aftershock_exoplanet:scenarios.ship_due")
task_migrations.migrate_task("aftershock_exoplanet", "scenario_crashing_ship_due", "aftershock_exoplanet:scenarios.crashing_ship_due")
task_migrations.migrate_task("aftershock_exoplanet", "scenario_crashing_ship_die", "aftershock_exoplanet:scenarios.crashing_ship_die")
task_migrations.migrate_task("aftershock_exoplanet", "scenario_afs_esper_due", "aftershock_exoplanet:scenarios.afs_esper_due")
task_migrations.migrate_task("aftershock_exoplanet", "afs_augustmoon_shuttle_recall_due", "aftershock_exoplanet:tile_interactions.augustmoon_shuttle_recall_due")
task_migrations.migrate_task("aftershock_exoplanet", "afs_augustmoon_reroll_vending_due", "aftershock_exoplanet:tile_interactions.augustmoon_reroll_vending_due")
