--- Native Lua formula helpers for BombasticPerks.
local ccb = require("ccb")
local services = ccb.services

local M = {}

local SPEEDBALL_EFFECTS = {
    "jetinjector",
    "stimpack",
    "adrenaline",
    "meth",
    "cig",
    "high",
    "weed_high",
    "drunk",
    "betablock",
    "stim",
    "stim_overdose",
    "datura",
}

function M.speedball_counter(actor)
    if not actor then
        return 0
    end
    local total = 0
    for _, effect_name in ipairs(SPEEDBALL_EFFECTS) do
        local ok, gid = pcall(services.types.id, "effect", effect_name)
        if ok and gid and gid:is_valid() then
            local r = services.effects.exact_intensity(actor, gid)
            if r.ok and r.value ~= nil and r.value > 0 then
                total = total + 3
            end
        end
    end
    return total
end

return M
