local ccb = require("ccb")
local services = ccb.services

local M = {}

local MAX_INT32 = 2147483647

local function char_enchant_val(actor, key, base)
    if not actor then
        return base
    end
    local r = services.characters.enchantment_value(actor, key, base)
    if not r.ok then
        return base
    end
    return r.value or base
end

function M.immortal_path_qi_max(actor)
    return char_enchant_val(actor, "qi_max", 100)
end

function M.immortal_path_qi_power(actor)
    return char_enchant_val(actor, "qi_power", 100)
end

local POLARIZATION_PHASES = {
    "fire",
    "metal",
    "wood",
    "water",
    "earth",
    "ice",
    "wind",
    "lightning",
}

for _, phase in ipairs(POLARIZATION_PHASES) do
    local key = "polarization_" .. phase
    M["immortal_path_" .. key] = function(actor)
        return char_enchant_val(actor, key, 1)
    end
end

function M.immortal_path_realm_exp_for_level(level)
    local l = math.max(0, tonumber(level) or 0)
    return 86 * l * (l + 1)
end

function M.immortal_path_realm_get_level(experience)
    local exp = math.max(0, tonumber(experience) or 0)
    return math.max(0, math.floor((-86 + math.sqrt(7396 + 344 * exp)) / 172))
end

function M.immortal_path_fatigue_mult(fatigue)
    local f = tonumber(fatigue) or 0
    return math.max(0, 1 - f / 80)
end

ccb.runtime.handler("immortal_path_realm_exp_for_level", function(ctx)
    local level = (type(ctx) == "table" and (ctx.level or ctx.input)) or 0
    return math.min(MAX_INT32, math.max(0, M.immortal_path_realm_exp_for_level(level)))
end)

ccb.runtime.handler("immortal_path_realm_get_level", function(ctx)
    local exp = (type(ctx) == "table" and (ctx.experience or ctx.input)) or 0
    return math.min(MAX_INT32, math.max(0, M.immortal_path_realm_get_level(exp)))
end)

return M
