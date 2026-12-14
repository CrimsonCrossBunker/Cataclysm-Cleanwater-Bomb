--- Native Lua wave-spawn formula for Defense Mode.
local ccb = require("ccb")
local services = ccb.services

local M = {}

local function global_num(key)
    local r = services.variables.get_global_number(key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return 0
end

function M.wave_spawn_number()
    return math.max(1, global_num("wave_number") * global_num("diffulty_modifier"))
end

return M
