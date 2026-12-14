local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")

local M = {}

local INT_MAX = 2147483647

local MAX_POWER_CRYSTALS = {
    biokinesis     = "MATRIX_CRYSTAL_BIOKINESIS",
    clairsentience = "MATRIX_CRYSTAL_CLAIRSENTIENCE",
    electrokinesis = "MATRIX_CRYSTAL_ELECTROKINESIS",
    photokinesis   = "MATRIX_CRYSTAL_PHOTOKINESIS",
    pyrokinesis    = "MATRIX_CRYSTAL_PYROKINESIS",
    telekinesis    = "MATRIX_CRYSTAL_TELEKINESIS",
    telepathy      = "MATRIX_CRYSTAL_TELEPATHY",
    teleportation  = "MATRIX_CRYSTAL_TELEPORTATION",
    vitakinesis    = "MATRIX_CRYSTAL_VITAKINESIS",
}

local WEARINESS_SUCCESS_TIERS = {
    { id = "weary_1", delta = -3 },
    { id = "weary_2", delta = -7 },
    { id = "weary_3", delta = -11 },
    { id = "weary_4", delta = -16 },
    { id = "weary_5", delta = -22 },
    { id = "weary_6", delta = -30 },
}

local LEARNING_SCHOOLS = {
    { name = "jmath_biokinesis_learning_eocs_modifiers",     prof = "prof_contemplation_biokinesis" },
    { name = "jmath_clairsentience_learning_eocs_modifiers", prof = "prof_contemplation_clairsentience" },
    { name = "jmath_electrokinesis_learning_eocs_modifiers", prof = "prof_contemplation_electrokinesis" },
    { name = "jmath_photokinesis_learning_eocs_modifiers",   prof = "prof_contemplation_photokinesis" },
    { name = "jmath_pyrokinesis_learning_eocs_modifiers",    prof = "prof_contemplation_pyrokinesis" },
    { name = "jmath_telekinesis_learning_eocs_modifiers",    prof = "prof_contemplation_telekinesis" },
    { name = "jmath_telepathy_learning_eocs_modifiers",      prof = "prof_contemplation_telepathy" },
    { name = "jmath_teleportation_learning_eocs_modifiers",  prof = "prof_contemplation_teleportation" },
    { name = "jmath_vitakinesis_learning_eocs_modifiers",    prof = "prof_contemplation_vitakinesis" },
}

local function clamp(value, lo, hi)
    if type(value) ~= "number" or value ~= value then
        return lo
    end
    if value < lo then
        return lo
    end
    if value > hi then
        return hi
    end
    return value
end

local function as_char(actor)
    if actor ~= nil and (actor.subtype == "avatar" or actor.subtype == "npc" or actor.subtype == "character") then
        return actor
    end
    return nil
end

local function char_intel(actor)
    local char = as_char(actor)
    if not char then
        return 0
    end
    local s = helpers.char_snap(char)
    return (s and s.stats and s.stats.intelligence) or 0
end

local function psi_learning_counter_time(actor, base)
    local char = as_char(actor)
    local intel = char_intel(char)
    local meta = char and helpers.skill_level(char, "metaphysics") or 0
    local intel_mult = math.max(1 - ((intel + 23.33) / 33.33) + 1, 0.4)
    local meta_mult = clamp(1 - (((meta - 4) + 20) / 21) + 1, 0.75, 1)
    return (base or 0) * intel_mult * meta_mult
end

hooks.define({
    id = "mom:math.scaling_factor",
    kind = "query",
    params = { value = "number" },
    run = function(p)
        return (p.value + 10) / 20
    end,
})

hooks.define({
    id = "mom:math.int_to_level",
    kind = "query",
    params = { actor = "creature?", intelligence = "number?", mult = "number?" },
    run = function(p)
        local intel = p.intelligence
        if intel == nil then
            intel = char_intel(p.actor)
        end
        return (intel * 1.5) * (p.mult or 1)
    end,
})

hooks.define({
    id = "mom:math.psionic_power_success_formula_perks",
    kind = "query",
    params = { caster = "creature?" },
    run = function(_p)
        return 0
    end,
})

hooks.define({
    id = "mom:math.psionic_power_experience_formula",
    kind = "query",
    params = { caster = "creature?" },
    run = function(p)
        local char = as_char(p.caster)
        if not char then
            return 0
        end
        return clamp(psionics.psionic_power_experience_formula(char), 0.0, INT_MAX)
    end,
})

hooks.define({
    id = "mom:math.psionic_power_success_formula",
    kind = "query",
    params = { caster = "creature?", spell_id = "string?" },
    run = function(p)
        local raw = M.psionic_power_success_formula_convert_to_decimal(p.caster, p.spell_id)
        return clamp(raw, 0.0, 1.0)
    end,
})

function M.mom_int_to_level(actor)
    return hooks.query("mom:math.int_to_level", { actor = actor, mult = 1 })
end

function M.scaling_factor(val)
    return hooks.query("mom:math.scaling_factor", { value = val or 0 })
end

for school, crystal_flag in pairs(MAX_POWER_CRYSTALS) do
    local flag = crystal_flag
    M["mom_" .. school .. "_max_power_formula"] = function(actor)
        return psionics.max_power_level(as_char(actor), flag)
    end
end

function M.weariness_power_scaling(actor)
    return psionics.weariness_power_scaling(actor)
end

function M.psionic_power_modifiers(actor)
    local char = as_char(actor)
    if not char then
        return 0
    end
    return psionics.psionic_power_modifiers(char)
end

function M.psionic_power_experience_formula_channeling(caster)
    return hooks.query("mom:math.psionic_power_experience_formula", { caster = caster })
end

function M.psionic_power_experience_formula(caster)
    return hooks.query("mom:math.psionic_power_experience_formula", { caster = caster })
end

function M.psionic_power_success_formula_perks(caster)
    return hooks.query("mom:math.psionic_power_success_formula_perks", { caster = caster })
end

function M.psionic_power_success_formula_nether_attunement_calculations(caster)
    local char = as_char(caster)
    local drain = char and helpers.vitamin(char, "vitamin_psionic_drain") or 0
    if not (char and helpers.has_proficiency(char, "prof_concentration_basic")) then
        return drain / 10
    end
    if not helpers.has_proficiency(char, "prof_concentration_intermediate") then
        return drain / 15
    end
    if not helpers.has_proficiency(char, "prof_concentration_master") then
        return drain / 25
    end
    return drain / 40
end

function M.psionic_power_success_formula_torrential_channeling(caster)
    local char = as_char(caster)
    local drain_calc = M.psionic_power_success_formula_nether_attunement_calculations(caster)
    if char and helpers.has_trait(char, "PSI_TORRENTIAL_CHANNELING_active") then
        return math.max(drain_calc * -2, -35)
    end
    return drain_calc * -1
end

function M.psionic_power_success_formula_modifiers(caster)
    local char = as_char(caster)
    local torrential = M.psionic_power_success_formula_torrential_channeling(caster)
    local ext_bonus = (char and helpers.has_trait(char, "PSI_EXTENDED_CHANNELING_active"))
        and (8 + helpers.skill_level(char, "metaphysics"))
        or 0
    return torrential + ext_bonus
end

function M.psionic_power_success_formula_repeated_channeling_modifiers(caster)
    local char = as_char(caster)
    local repeated = char and helpers.var_num(char, "nether_conduit_repeated_channeling_value") or 0
    local torrential = (char and helpers.has_trait(char, "PSI_TORRENTIAL_CHANNELING_active")) and 1 or 0
    return (repeated / -2) * (1 + (torrential + 0.6))
end

function M.psionic_power_success_formula_weariness_modifiers(caster)
    local total = 3
    for _, tier in ipairs(WEARINESS_SUCCESS_TIERS) do
        if helpers.effect_intensity(caster, tier.id) > -1 then
            total = total + tier.delta
        end
    end
    return total
end

function M.psionic_power_success_formula_channeling_concentration_modifiers(caster)
    local char = as_char(caster)
    local maintained = char and helpers.vitamin(char, "vitamin_maintained_powers") or 0
    if maintained <= 0 then
        return 0
    end
    local capacity = psionics.concentration_calculations(char)
    if maintained > capacity then
        return (maintained - capacity) * -3
    end
    return 0
end

function M.psionic_power_success_formula_base_calc(caster, spell_id)
    local char = as_char(caster)
    local metaphysics = char and helpers.skill_level(char, "metaphysics") or 0
    local has_spell_id = type(spell_id) == "string" and spell_id ~= ""
    local difficulty = (char and has_spell_id) and helpers.spell_difficulty(char, spell_id, false) or 0
    local intel = char_intel(char)
    local level = (char and has_spell_id) and helpers.spell_level(char, spell_id) or -1
    return (2 * ((metaphysics * 2) - difficulty) + (intel * 1.5) + (level * 0.6666666666))
        + M.psionic_power_success_formula_channeling_concentration_modifiers(caster)
        + M.psionic_power_success_formula_weariness_modifiers(caster)
        + M.psionic_power_success_formula_repeated_channeling_modifiers(caster)
        + M.psionic_power_success_formula_modifiers(caster)
        + M.psionic_power_success_formula_perks(caster)
end

function M.psionic_power_success_formula_proficiency_handling(caster, spell_id)
    local char = as_char(caster)
    local base = M.psionic_power_success_formula_base_calc(caster, spell_id)
    local ext = (char and helpers.has_trait(char, "PSI_EXTENDED_CHANNELING_active")) and 1 or 0
    if not (char and helpers.has_proficiency(char, "prof_concentration_basic")) then
        return math.min(base, 24 + (ext * 7))
    end
    if not helpers.has_proficiency(char, "prof_concentration_intermediate") then
        return math.min(base, 31 + (ext * 3))
    end
    if not helpers.has_proficiency(char, "prof_concentration_master") then
        return math.min(base, 37 + (ext * 3))
    end
    return math.min(base, 40)
end

function M.psionic_power_success_formula_prevent_out_of_bounds(caster, spell_id)
    return clamp(M.psionic_power_success_formula_proficiency_handling(caster, spell_id), 0, 40)
end

function M.psionic_power_success_formula_convert_to_decimal(caster, spell_id)
    local bounded = M.psionic_power_success_formula_prevent_out_of_bounds(caster, spell_id)
    return ((bounded - 40) / 40) ^ 2
end

function M.psionic_power_success_formula(caster, spell_id)
    return hooks.query("mom:math.psionic_power_success_formula", {
        caster = caster,
        spell_id = spell_id or "",
    })
end

function M.nether_attune_difficulty_scaler(arg0)
    return psionics.nether_attune_difficulty_scaler(arg0 or 0)
end

function M.nether_attune_torrential_channeling_influence(actor)
    local char = as_char(actor)
    if not char then
        return 0
    end
    return psionics.nether_attune_torrential_channeling_influence(char)
end

function M.psionics_kcal_cost(actor, difficulty)
    local char = as_char(actor)
    if not char then
        return 0
    end
    return psionics.psionics_kcal_cost(char, difficulty or 0)
end

function M.concentration_trait_bonuses(actor)
    local char = as_char(actor)
    if not char then
        return 0
    end
    return psionics.concentration_trait_bonuses(char)
end

function M.concentration_calculations(actor)
    local char = as_char(actor)
    if not char then
        return 0
    end
    return psionics.concentration_calculations(char)
end

function M.concentration_nether_attunement_influences(actor)
    local char = as_char(actor)
    if not char then
        return 0
    end
    return psionics.concentration_nether_attunement_influences(char)
end

function M.jmath_psi_learning_counter_time_low(actor, base)
    return psi_learning_counter_time(actor, base)
end

function M.jmath_psi_learning_counter_time_high(actor, base)
    return psi_learning_counter_time(actor, base)
end

for _, entry in ipairs(LEARNING_SCHOOLS) do
    local prof_id = entry.prof
    M[entry.name] = function(actor, base)
        local char = as_char(actor)
        local intel = char_intel(char)
        local has_prof = (char and helpers.has_proficiency(char, prof_id)) and 1 or 0
        return (base or 0) * math.max(1 - ((intel + 23.33) / 33.33) + 1, 0.4) * (1 - (0.2 * has_prof))
    end
end

function M.jmath_telepathy_knacks_combined_level(actor)
    local char = as_char(actor)
    if not char then
        return 0
    end
    return psionics.telepathy_knacks_combined_level(char)
end

ccb.runtime.handler("psionic_power_experience_formula_channeling", function(ctx)
    local caster = ctx and ctx.caster or nil
    return clamp(M.psionic_power_experience_formula_channeling(caster), 0.0, INT_MAX)
end)

ccb.runtime.handler("psionic_power_success_formula", function(ctx)
    local caster = ctx and ctx.caster or nil
    local spell_id = ctx and ctx.spell_id or ""
    return clamp(M.psionic_power_success_formula(caster, spell_id), 0.0, 1.0)
end)

return M
