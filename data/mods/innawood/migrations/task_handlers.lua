local transition = require("ccb_hooks_transition")

transition.migrate_task(
    "innawood",
    "eoc:EOC_BALTHAZAR_CHECK_PROGRESS",
    "innawood:exodii_robofac.balthazar_check_progress"
)
transition.retire_task("innawood", "eoc:EOC_LIEUTENANT_ACTIVATE_SHADOW")
transition.retire_task("innawood", "eoc:EOC_LIEUTENANT_SHADOW_WARN")
