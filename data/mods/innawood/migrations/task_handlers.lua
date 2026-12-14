local task_migrations = require("std.task_migrations")

task_migrations.migrate_task(
    "innawood",
    "eoc:EOC_BALTHAZAR_CHECK_PROGRESS",
    "dda:exodii_robofac.balthazar_check_progress",
    { owner = "ccb" }
)
task_migrations.retire_task("innawood", "eoc:EOC_LIEUTENANT_ACTIVATE_SHADOW")
task_migrations.retire_task("innawood", "eoc:EOC_LIEUTENANT_SHADOW_WARN")
