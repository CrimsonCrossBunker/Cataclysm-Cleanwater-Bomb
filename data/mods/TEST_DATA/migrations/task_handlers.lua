local task_migrations = require("std.task_migrations")

task_migrations.migrate_task(
    "test_data",
    "eoc:EOC_FACTION_SUCCESSION_CHANGE_REINIT",
    "dda:refugee_factions.faction_succession_change_reinit",
    { owner = "ccb" }
)
