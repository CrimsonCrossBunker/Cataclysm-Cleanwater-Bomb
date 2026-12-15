--- Persistent scheduled task migrations for immortal_path (owner `"immortal_path"`).
local task_migrations = require("std.task_migrations")

local CULTIVATION_TASKS = {
    { "immortal_path_ensure_realm_trait_due", "immortal_path:cultivation.ensure_realm_trait_due" },
    { "immortal_path_ensure_basic_elixir_recipe_due", "immortal_path:cultivation.ensure_basic_elixir_recipe_due" },
    { "immortal_path_qi_clamp_due", "immortal_path:cultivation.qi_clamp_due" },
}

for _, spec in ipairs(CULTIVATION_TASKS) do
    task_migrations.migrate_task("immortal_path", spec[1], spec[2])
end
