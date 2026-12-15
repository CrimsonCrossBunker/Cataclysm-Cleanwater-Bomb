--- Persistent scheduled task migrations for cata_Delight (owner `"cata_delight"`).
local task_migrations = require("std.task_migrations")

local BUFF_TIMERS = {
    { "tick_strength", "cata_delight:food_buffs.tick_strength" },
    { "tick_dexterity", "cata_delight:food_buffs.tick_dexterity" },
    { "tick_perception", "cata_delight:food_buffs.tick_perception" },
    { "tick_intelligence", "cata_delight:food_buffs.tick_intelligence" },
    { "tick_detoxification", "cata_delight:food_buffs.tick_detoxification" },
    { "tick_focus", "cata_delight:food_buffs.tick_focus" },
    { "tick_satiety", "cata_delight:food_buffs.tick_satiety" },
    { "tick_nourishment", "cata_delight:food_buffs.tick_nourishment" },
}

for _, spec in ipairs(BUFF_TIMERS) do
    task_migrations.migrate_task("cata_delight", spec[1], spec[2])
end
