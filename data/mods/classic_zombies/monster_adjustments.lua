local ccb = require("ccb")
local content = ccb.content

local monster_adjustments = {
    { species = "ZOMBIE", stat = "speed", stat_adjust = 0.95, flag = "REVIVES", flag_val = false },
    { species = "ZOMBIE", stat = "hp", stat_adjust = 5, flag = "DEADLY_VIRUS", flag_val = true },
    { species = "ZOMBIE", stat = "bleed_rate", stat_adjust = 0 },
}

for _, spec in ipairs(monster_adjustments) do
    content.add(content.MonsterAdjustment(spec))
end
