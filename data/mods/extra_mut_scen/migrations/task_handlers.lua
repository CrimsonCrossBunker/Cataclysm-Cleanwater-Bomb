--- Persistent scheduled task migrations for extra_mut_scen (owner `"extra_mut_scens"`).
local task_migrations = require("std.task_migrations")

task_migrations.migrate_task(
    "extra_mut_scens",
    "extra_mut_scen_gland_setup_due",
    "extra_mut_scens:mutagen_gland.setup_due"
)
