--- Native Lua formula helpers and magic-type handlers for Aftershock: Exoplanet.
local ccb = require("ccb")
local services = ccb.services
local H = require("logic.shared.helpers")
local M_esper = require("logic.shared.esper_maintenance")

local M = {}

local WEARY_PENALTIES = {
    { "weary_1", -3 },
    { "weary_2", -7 },
    { "weary_3", -11 },
    { "weary_4", -16 },
    { "weary_5", -22 },
    { "weary_6", -30 },
}

function M.int_to_level(actor, mult)
    return (H.char_stat(actor, "intelligence") * 1.5) * (mult or 1)
end

function M.scaling_factor(val)
    return M_esper.scaling_factor(val or 0)
end

function M.esper_potential_trait_handling(actor)
    return M_esper.esper_potential_factor(actor)
end

function M.psionic_power_experience_formula_channeling(actor)
    if not actor then
        return 0.0
    end
    return math.max(0.0, M_esper.maintenance_exp_gain(actor))
end

function M.psionic_power_experience_formula_maintenance(actor)
    return M.psionic_power_experience_formula_channeling(actor)
end

function M.psionics_weariness_calculations(difficulty)
    return M_esper.weariness_cost(difficulty)
end

function M.concentration_trait_bonuses(actor)
    return M_esper.concentration_trait_bonuses(actor)
end

function M.concentration_calculations(actor)
    return M_esper.concentration_limit(actor)
end

function M.psionic_power_success_formula_channeling_concentration_modifiers(actor)
    local maintained = H.char_vitamin(actor, "vitamin_afs_maintained_powers")
    if maintained <= 0 then
        return 0
    end
    local limit = M_esper.concentration_limit(actor)
    if maintained > limit then
        return (maintained - limit) * -3
    end
    return 0
end

function M.psionic_power_success_formula_weariness_modifiers(actor)
    local mod = 3
    for _, entry in ipairs(WEARY_PENALTIES) do
        if H.effect_intensity(actor, entry[1]) > -1 then
            mod = mod + entry[2]
        end
    end
    return mod
end

function M.psionic_power_success_formula_repeated_channeling_modifiers(actor)
    return H.var_num(actor, "afs_psi_repeated_channeling_value", 0) / -2
end

function M.psionic_power_success_formula_base_calc(actor, spell_id)
    local meta = H.skill_level(actor, "metaphysics")
    local has_spell = type(spell_id) == "string" and spell_id ~= ""
    local diff = has_spell and H.spell_difficulty(actor, spell_id, false) or 0
    local intel = H.char_stat(actor, "intelligence")
    local lvl = has_spell and H.spell_level(actor, spell_id) or 0
    return (2 * ((meta * 2) - diff) + (intel * 1.5) + (lvl * 0.6666666666))
        + M.psionic_power_success_formula_channeling_concentration_modifiers(actor)
        + M.psionic_power_success_formula_weariness_modifiers(actor)
        + M.psionic_power_success_formula_repeated_channeling_modifiers(actor)
end

function M.psionic_power_success_formula_proficiency_handling(actor, spell_id)
    local base = M.psionic_power_success_formula_base_calc(actor, spell_id)
    local extended = H.has_trait(actor, "PSI_EXTENDED_CHANNELING_active") and 1 or 0
    local cap
    if H.has_proficiency(actor, "prof_concentration_basic") then
        if H.has_proficiency(actor, "prof_concentration_intermediate") then
            if H.has_proficiency(actor, "prof_concentration_master") then
                cap = 40
            else
                cap = 37 + (extended * 3)
            end
        else
            cap = 31 + (extended * 3)
        end
    else
        cap = 24 + (extended * 7)
    end
    return math.min(base, cap)
end

function M.psionic_power_success_formula_prevent_out_of_bounds(actor, spell_id)
    return H.clamp_num(M.psionic_power_success_formula_proficiency_handling(actor, spell_id), 0, 40)
end

function M.psionic_power_success_formula_convert_to_decimal(actor, spell_id)
    local bounded = M.psionic_power_success_formula_prevent_out_of_bounds(actor, spell_id)
    return ((bounded - 40) / 40) ^ 2
end

function M.psionic_power_success_formula(actor, spell_id)
    if not actor then
        return 1.0
    end
    return H.clamp_num(M.psionic_power_success_formula_convert_to_decimal(actor, spell_id), 0.0, 1.0)
end

function M.afs_hack_skill(actor, mult)
    local comp = H.skill_level(actor, "computer")
    local intel = H.char_stat(actor, "intelligence")
    local bonus = H.var_num(actor, "hack_bonus", 0)
    return (comp + (intel / 3) + bonus) * (mult or 1)
end

function M.afs_hack_time_adjust(actor, base_delay, rate, min_delay)
    local adjusted = base_delay - (rate * M.afs_hack_skill(actor, 1))
    return adjusted < min_delay and min_delay or adjusted
end

function M.afs_hack_bonus(qual, focus)
    local v = 4 * ((focus - 100) / 100)
    return qual + (v >= 0 and math.floor(v) or math.ceil(v))
end

ccb.runtime.handler("psionic_power_experience_formula_channeling", function(ctx)
    return M.psionic_power_experience_formula_channeling(ctx and ctx.caster or nil)
end)

ccb.runtime.handler("psionic_power_success_formula", function(ctx)
    return M.psionic_power_success_formula(ctx and ctx.caster or nil, ctx and ctx.spell_id or nil)
end)

return M
