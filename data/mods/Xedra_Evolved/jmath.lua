local ccb = require("ccb")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local services = ccb.services

local M = {}

local INT_MAX = 2147483647

local SEASONAL_SCHOOLS = {
    {
        school = "CHANGELING_SEASONAL_MAGIC_SPRING",
        formula = "xe_fey_seasonal_magick_spring_failure_chance",
        actual = "xe_fey_seasonal_magick_spring_failure_chance_actual",
        off_season = 3,
        penalties = { [2] = 0.15, [3] = 0.35, [4] = 0.15 },
    },
    {
        school = "CHANGELING_SEASONAL_MAGIC_SUMMER",
        formula = "xe_fey_seasonal_magick_summer_failure_chance",
        actual = "xe_fey_seasonal_magick_summer_failure_chance_actual",
        off_season = 4,
        penalties = { [1] = 0.15, [3] = 0.15, [4] = 0.35 },
    },
    {
        school = "CHANGELING_SEASONAL_MAGIC_AUTUMN",
        formula = "xe_fey_seasonal_magick_autumn_failure_chance",
        actual = "xe_fey_seasonal_magick_autumn_failure_chance_actual",
        off_season = 1,
        penalties = { [1] = 0.35, [2] = 0.15, [4] = 0.15 },
    },
    {
        school = "CHANGELING_SEASONAL_MAGIC_WINTER",
        formula = "xe_fey_seasonal_magick_winter_failure_chance",
        actual = "xe_fey_seasonal_magick_winter_failure_chance_actual",
        off_season = 2,
        penalties = { [1] = 0.15, [2] = 0.35, [3] = 0.15 },
    },
}

local CHANGELING_COMMON_CATEGORIES = {
    { trait = "UNKNOWING_CHANGELING_NOBLE",            category = "FAIR_FOLK_NOBLE" },
    { trait = "UNKNOWING_CHANGELING_COMMONER_BROWNIE", category = "FAIR_FOLK_COMMONER_BROWNIE" },
    { trait = "UNKNOWING_CHANGELING_COMMONER_POOKA",   category = "FAIR_FOLK_COMMONER_POOKA" },
    { trait = "UNKNOWING_CHANGELING_COMMONER_SELKIE",  category = "FAIR_FOLK_COMMONER_SELKIE" },
    { trait = "UNKNOWING_CHANGELING_COMMONER_TROW",    category = "FAIR_FOLK_COMMONER_TROW" },
}

local WEARINESS_PENALTIES = {
    { id = "weary_1", penalty = 0.1 },
    { id = "weary_2", penalty = 0.25 },
    { id = "weary_3", penalty = 0.35 },
    { id = "weary_4", penalty = 0.5 },
    { id = "weary_5", penalty = 0.65 },
    { id = "weary_6", penalty = 0.9 },
}

local OUTSIDE_CURE_SIMPLE_EFFECTS = {
    { id = "tpollen",                                    cost = 350 },
    { id = "spores",                                     cost = 100 },
    { id = "fungus",                                     cost = 500 },
    { id = "hallucinogenic_acid_light",                  cost = 150 },
    { id = "hallucinogenic_acid_heavy",                  cost = 300 },
    { id = "migo_atmosphere",                            cost = 100 },
    { id = "glowing_gas",                                cost = 250 },
    { id = "glowing_gas_cover",                          cost = 150 },
    { id = "effect_hound_of_tindalos_slobber",           cost = 300 },
    { id = "effect_hunting_horror_poison_light_sensitive", cost = 500 },
    { id = "blood_spiders",                              cost = 200 },
}

local OUTSIDE_CURE_THRESHOLD_EFFECTS = {
    { id = "vampire_virus",    thresholds = { -1, 1, 2 },       step_cost = 250 },
    { id = "taint",            thresholds = { -1, 1, 2, 3 },    step_cost = 200 },
    { id = "effect_evil_eye",  thresholds = { -1, 1, 2, 3, 4 }, step_cost = 100 },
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

local function creature_pain(actor, perceived)
    if not actor then
        return 0
    end
    local snap = core.creature_snap(actor)
    if not snap then
        return 0
    end
    return (perceived and snap.perceived_pain or snap.pain) or 0
end

local function climate_control_heat(actor)
    if not actor then
        return 0
    end
    local snap = core.creature_snap(actor)
    return (snap and snap.environment and snap.environment.climate_control_heat) or 0
end

local function weather_fahrenheit()
    return (core.weather_val("temperature") * 1.8) - 459.67
end

local function spell_difficulty(actor, spell_id)
    local char = as_char(actor)
    if not char or type(spell_id) ~= "string" or spell_id == "" then
        return 0
    end
    return core.spell_difficulty(char, spell_id, false)
end

local function spell_level(actor, spell_id)
    local char = as_char(actor)
    if not char or type(spell_id) ~= "string" or spell_id == "" then
        return -1
    end
    return core.spell_level(char, spell_id)
end

local function trait_category_count(actor, category_id)
    local char = as_char(actor)
    if not char then
        return 0
    end
    local gid = core.safe_id("mutation_category", category_id)
    if not gid then
        return 0
    end
    local r = services.mutations.category_count(char, gid, "ALL", true)
    return (r.ok and r.value) or 0
end

function M.dreamer_level(actor, mult)
    local char = as_char(actor)
    if not char then
        return 0
    end
    return formulas.dreamer_level(char, mult or 1)
end

function M.eater_level(actor, mult)
    local char = as_char(actor)
    if not char then
        return 0
    end
    return (core.stat(char, "strength") + core.stat(char, "dexterity")) * (mult or 1)
end

function M.xedra_chronomancer_level(actor, mult)
    local char = as_char(actor)
    if not char then
        return 0
    end
    return formulas.xedra_chronomancer_level(char, mult or 1)
end

function M.xedra_chron_spell_calc(actor, arg0, arg1, arg2)
    return (((arg0 or 0) * (arg1 or 0)) + (arg2 or 0))
        * M.scaling_factor(core.stat(as_char(actor), "intelligence"))
end

function M.spell_time(arg0)
    return formulas.spell_time(arg0 or 0)
end

function M.xedra_chronomancer_formula_get_level(experience)
    return clamp((experience or 0) / 1, 0, INT_MAX)
end

function M.xedra_chronomancer_formula_exp_for_level(level)
    return clamp(1 * (level or 0), 0, INT_MAX)
end

function M.xedra_chronomancer_formula_exp_per_cast(_input)
    return 0
end

function M.xedra_dream_formula_get_level(experience)
    return clamp((experience or 0) / 300, 0, INT_MAX)
end

function M.xedra_dream_formula_exp_for_level(level)
    return clamp((level or 0) * 300, 0, INT_MAX)
end

function M.xedra_dream_casting_xp_formula(caster)
    local char = as_char(caster)
    if char and core.has_trait(char, "VAMPIRE") == 1 then
        return 0
    end
    return 100
end

function M.xe_fey_magick_mana_penalty_secondary(caster)
    local char = as_char(caster)
    if not char or core.mana(char, "maximum") <= 0 then
        return 0
    end
    return formulas.xe_fey_magick_mana_penalty_secondary(char)
end

function M.xe_fey_magick_mana_penalty(caster)
    local char = as_char(caster)
    if not char or core.mana(char, "maximum") <= 0 then
        return 0
    end
    return formulas.xe_fey_magick_mana_penalty(char)
end

for _, spec in ipairs(SEASONAL_SCHOOLS) do
    M[spec.actual] = function(caster, spell_id)
        local char = as_char(caster)
        local season = core.global_num("global_what_is_the_season")
        local season_pen = spec.penalties[season] or 0
        local diff = spell_difficulty(char, spell_id)
        local gramarye = char and core.skill(char, "gramarye") or 0
        local count = char and core.spell_count(char, spec.school) or 0
        local mana_pen = M.xe_fey_magick_mana_penalty(char)
        return (0.15 + season_pen + (diff * 0.09) + mana_pen)
            - ((gramarye * 0.06) + (count * 0.04))
    end

    M[spec.formula] = function(caster, spell_id)
        local season = core.global_num("global_what_is_the_season")
        local raw = M[spec.actual](caster, spell_id)
        if season == spec.off_season then
            raw = math.max(raw, 0.05)
        end
        return clamp(raw, 0.0, 1.0)
    end
end

function M.xe_fey_elemental_magick_base_xp_rate(caster)
    local char = as_char(caster)
    local intel = core.stat(char, "intelligence")
    local deduction = char and core.skill(char, "deduction") or 0
    return 125 * (((((intel - 8) / 8) + (deduction / 10)) / 5) + 1)
end

function M.xe_fey_elemental_magick_arvore_exp_per_cast()
    return 0
end

function M.xe_fey_elemental_magick_arvore_failure_chance(caster, spell_id)
    local char = as_char(caster)
    local season_pen = core.global_num("global_what_is_the_season") == 4 and 0.15 or 0
    local diff = spell_difficulty(char, spell_id)
    local mana_pen = M.xe_fey_magick_mana_penalty(char)
    local gramarye = char and core.skill(char, "gramarye") or 0
    local count = char and core.spell_count(char, "ARVORE") or 0
    local sun_mult = core.effect_intensity(caster, "effect_arvore_is_day_in_the_sun_not_winter") > -1 and 0.5 or 1
    local raw = ((season_pen + (diff * 0.09) + mana_pen) + (gramarye * -0.03) + (count * -0.04)) * sun_mult
    return clamp(raw, 0.0, 1.0)
end

function M.xe_fey_elemental_magick_salamander_failure_chance(caster, spell_id)
    local char = as_char(caster)
    local temp_f = weather_fahrenheit()
    local temp_pen = (temp_f <= 50 and 0.15 or 0)
        + (temp_f <= 32 and 0.15 or 0)
        + (temp_f >= 90 and -0.15 or 0)
    local diff = spell_difficulty(char, spell_id)
    local mana_pen = M.xe_fey_magick_mana_penalty(char)
    local gramarye = char and core.skill(char, "gramarye") or 0
    local count = char and core.spell_count(char, "SALAMANDER") or 0
    local near_fire_mult = (char and core.var_num(char, "salamander_near_fire") == 1) and 0.5 or 1
    local raw = ((temp_pen + (diff * 0.09) + mana_pen) + (gramarye * -0.03) + (count * -0.04)) * near_fire_mult
    return clamp(raw, 0.0, 1.0)
end

function M.spell_train_factor(actor, arg0)
    local cost = arg0 or 0
    if cost <= 0 then
        return 0
    end
    local char = as_char(actor)
    return (((char and core.has_trait(char, "EATER") or 0) * 500) + 1000) / (cost + 40)
end

function M.dex_to_level(actor, mult)
    return formulas.stat_to_level(as_char(actor), "dexterity", mult or 1)
end

function M.per_to_level(actor, mult)
    return formulas.stat_to_level(as_char(actor), "perception", mult or 1)
end

function M.str_to_level(actor, mult)
    return formulas.stat_to_level(as_char(actor), "strength", mult or 1)
end

function M.scaling_factor(stat_val)
    return formulas.scaling_factor(stat_val or 0)
end

function M.xedra_chron_toggled_spell_count(actor)
    return formulas.xedra_chron_toggled_spell_count(actor)
end

function M.paraclesian_post_threshold_doubler(actor, base)
    return formulas.paraclesian_post_threshold_doubler(as_char(actor), base or 0)
end

function M.temperature_speed_mod_salamander(actor, threshold, scale)
    return (weather_fahrenheit() - (threshold or 0) + climate_control_heat(actor)) * (scale or 1)
end

function M.vampire_total_tier_one_traits(actor)
    return formulas.vampire_total_tier_one_traits(as_char(actor))
end

function M.vampire_total_tier_one_traits_plus_potency(actor)
    local char = as_char(actor)
    return formulas.vampire_total_tier_one_traits(char)
        + core.effect_intensity(actor, "effect_player_anathema_potency_boost")
end

function M.vampire_total_tier_two_traits(actor)
    return formulas.vampire_total_tier_two_traits(as_char(actor))
end

function M.vampire_total_tier_three_traits(actor)
    return formulas.vampire_total_tier_three_traits(as_char(actor))
end

function M.vampire_total_tier_four_traits(actor)
    return formulas.vampire_total_tier_four_traits(as_char(actor))
end

function M.vampire_total_tier_four_traits_plus_potence(actor)
    return formulas.vampire_total_tier_four_traits_plus_potence(as_char(actor))
end

function M.vampire_total_tier_five_traits(actor)
    return formulas.vampire_total_tier_five_traits(as_char(actor))
end

function M.vampire_total_tier_five_traits_plus_cauldron(actor)
    return formulas.vampire_total_tier_five_traits_plus_cauldron(as_char(actor))
end

function M.vampire_bloodthorne_maximal_cure_damage(actor)
    return formulas.vampire_bloodthorne_maximal_cure_damage(as_char(actor))
end

function M.temperature_vw_cold_mod(threshold, _unused)
    return math.min((weather_fahrenheit() - (threshold or 0)) * 2, 0)
end

function M.changeling_common_traits(actor)
    local char = as_char(actor)
    if not char then
        return 0
    end
    local total = 0
    for _, entry in ipairs(CHANGELING_COMMON_CATEGORIES) do
        if core.has_trait(char, entry.trait) == 1 then
            total = total + trait_category_count(char, entry.category)
        end
    end
    return total
end

function M.selkie_has_weather_mastery(actor)
    return formulas.selkie_has_weather_mastery(as_char(actor))
end

function M.lilin_has_ruach_efficiency(actor)
    return formulas.lilin_has_ruach_efficiency(as_char(actor))
end

function M.bloodthorn_druid_traits_sum(actor)
    return formulas.bloodthorn_druid_traits_sum(as_char(actor))
end

function M.bloodthorn_druid_traits_sum_as_npc(npc)
    return formulas.bloodthorn_druid_traits_sum(as_char(npc))
end

function M.xe_bloodthorne_sorcery_failure_chance(caster, _spell_id)
    local char = as_char(caster)
    local season_pen = core.global_num("global_what_is_the_season") == 4 and 0.2 or 0
    local wilderness_pen = (not char or core.var_num(char, "arvore_is_in_wilderness") == 0) and 0.25 or 0
    local forest_pen = (not char or core.var_num(char, "arvore_is_in_forest") == 0) and 0.1 or 0
    local deduction = char and core.skill(char, "deduction") or 0
    local pain_mult = (char and core.has_trait(char, "BLOODTHORNE_DRUID_REDUCED_PAIN_PENALTIES") == 1) and 0.66666 or 1
    local raw = season_pen + wilderness_pen + forest_pen + (deduction * -0.03) + ((creature_pain(caster, false) / 200) * pain_mult)
    return clamp(raw, 0.0, 1.0)
end

function M.werewolf_power_failure_chance()
    return 0
end

function M.werewolf_tier_one_traits(actor)
    return formulas.werewolf_tier_one_traits(as_char(actor))
end

function M.werewolf_tier_two_traits(actor)
    return formulas.werewolf_tier_two_traits(as_char(actor))
end

function M.werewolf_tier_three_traits(actor)
    return formulas.werewolf_tier_three_traits(as_char(actor))
end

function M.werewolf_tier_four_traits(actor)
    return formulas.werewolf_tier_four_traits(as_char(actor))
end

function M.werewolf_tier_five_traits(actor)
    return formulas.werewolf_tier_five_traits(as_char(actor))
end

function M.werewolf_cure_outside_effects_mana_cost(actor)
    local char = as_char(actor)
    local cost = 0
    for _, spec in ipairs(OUTSIDE_CURE_THRESHOLD_EFFECTS) do
        local intensity = core.effect_intensity(actor, spec.id)
        for _, threshold in ipairs(spec.thresholds) do
            if intensity > threshold then
                cost = cost + spec.step_cost
            end
        end
    end
    for _, spec in ipairs(OUTSIDE_CURE_SIMPLE_EFFECTS) do
        if core.effect_intensity(actor, spec.id) > -1 then
            cost = cost + spec.cost
        end
    end
    if char then
        cost = cost
            + (core.has_trait(char, "VAMPIRE") * 250)
            + (core.has_trait(char, "VAMPIRE2") * 500)
            + (core.has_trait(char, "VAMPIRE3") * 700)
            + (core.var_num(char, "vampire_total_tier_one_traits") * 100)
            + (core.var_num(char, "vampire_total_tier_two_traits") * 150)
            + (core.var_num(char, "vampire_total_tier_three_traits") * 200)
    end
    return cost
end

function M.lucid_dreaming_proficiency_modifier(actor)
    local char = as_char(actor)
    local pct = char and core.proficiency(char, "prof_lucid_dreaming", "percent") or 0
    return 1 + ((pct / 1000) * 3)
end

function M.xe_weariness_calcs(caster)
    local total = -0.25
    for _, tier in ipairs(WEARINESS_PENALTIES) do
        if core.effect_intensity(caster, tier.id) > -1 then
            total = total + tier.penalty
        end
    end
    return total
end

function M.xe_nether_sorcery_failure_chance(caster, spell_id)
    local char = as_char(caster)
    local raw = (creature_pain(caster, true) / 200)
        + (spell_difficulty(char, spell_id) / 82)
        + ((spell_level(char, spell_id) / 30) * -1)
        + (((char and core.skill(char, "deduction") or 0) / 25) * -1)
        + M.xe_weariness_calcs(caster)
    return clamp(clamp(raw, 0.005, 1.0), 0.0, 1.0)
end

function M.int_to_level(actor, mult)
    return formulas.stat_to_level(as_char(actor), "intelligence", mult or 1)
end

local MAGIC_TYPE_LEVEL_XP_HANDLERS = {
    { id = "xedra_chronomancer_formula_get_level",       arg = "experience", fn = M.xedra_chronomancer_formula_get_level },
    { id = "xedra_chronomancer_formula_exp_for_level",   arg = "level",      fn = M.xedra_chronomancer_formula_exp_for_level },
    { id = "xedra_chronomancer_formula_exp_per_cast",    arg = "input",      fn = M.xedra_chronomancer_formula_exp_per_cast },
    { id = "xedra_dream_formula_get_level",              arg = "experience", fn = M.xedra_dream_formula_get_level },
    { id = "xedra_dream_formula_exp_for_level",          arg = "level",      fn = M.xedra_dream_formula_exp_for_level },
}

for _, entry in ipairs(MAGIC_TYPE_LEVEL_XP_HANDLERS) do
    local key = entry.arg
    local fn = entry.fn
    ccb.runtime.handler(entry.id, function(ctx)
        local val = ctx and (ctx[key] or ctx.input) or 0
        return fn(val)
    end)
end

local MAGIC_TYPE_CASTER_HANDLERS = {
    { id = "xedra_dream_casting_xp_formula",                     fn = M.xedra_dream_casting_xp_formula },
    { id = "xe_fey_seasonal_magick_spring_failure_chance",       fn = M.xe_fey_seasonal_magick_spring_failure_chance },
    { id = "xe_fey_seasonal_magick_summer_failure_chance",       fn = M.xe_fey_seasonal_magick_summer_failure_chance },
    { id = "xe_fey_seasonal_magick_autumn_failure_chance",       fn = M.xe_fey_seasonal_magick_autumn_failure_chance },
    { id = "xe_fey_seasonal_magick_winter_failure_chance",       fn = M.xe_fey_seasonal_magick_winter_failure_chance },
    { id = "xe_fey_elemental_magick_arvore_exp_per_cast",        fn = M.xe_fey_elemental_magick_arvore_exp_per_cast },
    { id = "xe_fey_elemental_magick_arvore_failure_chance",      fn = M.xe_fey_elemental_magick_arvore_failure_chance },
    { id = "xe_fey_elemental_magick_salamander_failure_chance",  fn = M.xe_fey_elemental_magick_salamander_failure_chance },
    { id = "xe_bloodthorne_sorcery_failure_chance",              fn = M.xe_bloodthorne_sorcery_failure_chance },
    { id = "werewolf_power_failure_chance",                      fn = M.werewolf_power_failure_chance },
    { id = "xe_nether_sorcery_failure_chance",                   fn = M.xe_nether_sorcery_failure_chance },
}

for _, entry in ipairs(MAGIC_TYPE_CASTER_HANDLERS) do
    local fn = entry.fn
    ccb.runtime.handler(entry.id, function(ctx)
        local caster = ctx and ctx.caster or nil
        local spell_id = ctx and ctx.spell_id or nil
        return fn(caster, spell_id)
    end)
end

return M
