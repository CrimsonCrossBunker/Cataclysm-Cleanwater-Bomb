local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local M = {}

local function char_intel(actor)
    if actor == nil or (actor.subtype ~= "avatar" and actor.subtype ~= "npc" and actor.subtype ~= "character") then
        return 0
    end
    local r = services.characters.snapshot(actor)
    if not r.ok or not r.value or not r.value.stats then
        return 0
    end
    return r.value.stats.intelligence or 0
end

function M.scaling_factor(val)
    return math.min((val + 10) / 20, 1.25)
end

function M.int_to_level(actor, mult)
    return math.min((char_intel(actor) * 1.5) * (mult or 1), 20)
end

hooks.override("mom:math.scaling_factor", {
    run = function(p)
        return M.scaling_factor(p.value)
    end,
})

hooks.override("mom:math.int_to_level", {
    run = function(p)
        local intel = p.intelligence
        if intel == nil then
            intel = char_intel(p.actor)
        end
        return math.min((intel * 1.5) * (p.mult or 1), 20)
    end,
})

return M
