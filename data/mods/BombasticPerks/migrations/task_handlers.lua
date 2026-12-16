--- Persistent scheduled task migrations for BombasticPerks legacy EOC timers.
local task_migrations = require("std.task_migrations")

task_migrations.migrate_task(
    "bombastic_perks",
    "eoc:EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DEACTIVATE_FUTURE",
    "bombastic_perks:perk_combat.closet_storage_travel_to_closetland_deactivate_future"
)

task_migrations.migrate_task(
    "bombastic_perks",
    "eoc:EOC_bombastic_perks_try_configure",
    "bombastic_perks:perk_combat.try_configure"
)

task_migrations.migrate_task(
    "bombastic_perks",
    "perk_grit_your_teeth_deactivate",
    "bombastic_perks:mutation_abilities.grit_your_teeth_deactivate"
)
