local task_migrations = require("std.task_migrations")

task_migrations.migrate_task(
    "backrooms",
    "eoc:EOC_BALTHAZAR_CHECK_PROGRESS",
    "dda:exodii_robofac.balthazar_check_progress",
    { owner = "ccb" }
)
