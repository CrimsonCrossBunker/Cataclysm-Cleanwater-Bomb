--- Persistent scheduled task migrations for Limb_WIP (owner `"limb_wip"`).
local task_migrations = require("std.task_migrations")

local LIMB_CHECKS = {
    { "check_missing_right_leg", "limb_wip:limb_traits.check_missing_right_leg" },
    { "check_missing_left_leg", "limb_wip:limb_traits.check_missing_left_leg" },
    { "check_missing_right_arm", "limb_wip:limb_traits.check_missing_right_arm" },
    { "check_missing_left_arm", "limb_wip:limb_traits.check_missing_left_arm" },
}

for _, spec in ipairs(LIMB_CHECKS) do
    task_migrations.migrate_task("limb_wip", spec[1], spec[2])
end
