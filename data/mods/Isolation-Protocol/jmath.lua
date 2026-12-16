--- Native Lua formula helpers and magic-type handlers for Isolation Protocol.
local ccb = require("ccb")
local services = ccb.services
local std_math = require("std.math")

local M = {}

local function caster_pain(actor)
    if not actor then
        return 0
    end
    local r = services.characters.snapshot(actor)
    if r.ok and r.value and r.value.pain ~= nil then
        return r.value.pain
    end
    local cr = services.creatures.snapshot(actor)
    if cr.ok and cr.value and cr.value.pain ~= nil then
        return cr.value.pain
    end
    return 0
end

function M.iso_eldritch_sorcery_formula_get_level(experience)
    return math.max(0.0, experience or 0.0)
end

function M.iso_eldritch_sorcery_formula_exp_for_level(level)
    return math.max(0.0, level or 0.0)
end

function M.iso_eldritch_sorcery_formula_exp_per_cast(_)
    return 0.0
end

function M.iso_eldritch_sorcery_failure_chance(actor)
    if not actor then
        return 0.0
    end
    return std_math.clamp(caster_pain(actor) / 200.0, 0.0, 1.0)
end

function M.iso_balthazar_aid(delta)
    local r = services.variables.get_global_number("iso_balthazar_aid_value")
    local current = (r.ok and r.value and r.value.exists and r.value.value ~= nil) and r.value.value or 0
    return math.min(40, current + (delta or 0))
end

ccb.runtime.handler("iso_eldritch_sorcery_formula_get_level", function(ctx)
    return M.iso_eldritch_sorcery_formula_get_level(ctx and (ctx.experience or ctx.input) or 0.0)
end)

ccb.runtime.handler("iso_eldritch_sorcery_formula_exp_for_level", function(ctx)
    return M.iso_eldritch_sorcery_formula_exp_for_level(ctx and (ctx.level or ctx.input) or 0.0)
end)

ccb.runtime.handler("iso_eldritch_sorcery_formula_exp_per_cast", function(ctx)
    return M.iso_eldritch_sorcery_formula_exp_per_cast(ctx)
end)

ccb.runtime.handler("iso_eldritch_sorcery_failure_chance", function(ctx)
    return M.iso_eldritch_sorcery_failure_chance(ctx and ctx.caster or nil)
end)

return M
