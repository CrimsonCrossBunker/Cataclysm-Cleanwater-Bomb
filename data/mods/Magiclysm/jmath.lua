local ccb = require("ccb")
local services = ccb.services

local M = {}

local PROFICIENCY_TIERS = {
    { suffix = "_beginner",   fail_adj = -0.1,  dmg_adj = 0.1 },
    { suffix = "_apprentice", fail_adj = -0.15, dmg_adj = 0.15 },
    { suffix = "_master",     fail_adj = -0.2,  dmg_adj = 0.2 },
}

local FAILURE_SCHOOLS = {
    { key = "evocation",      formula = "magiclysm_spell_failure_evocation_formula",      adj = "evocation_proficiency_adjustments",      prof = "prof_magic_evocation" },
    { key = "channeling",     formula = "magiclysm_spell_failure_channeling_formula",     adj = "channeling_proficiency_adjustments",     prof = "prof_magic_channel" },
    { key = "summoning",      formula = "magiclysm_spell_failure_summoning_formula",      adj = "summoning_proficiency_adjustments",      prof = "prof_magic_summon" },
    { key = "enhancement",    formula = "magiclysm_spell_failure_enhancement_formula",    adj = "enhancement_proficiency_adjustments",    prof = "prof_magic_enhancement" },
    { key = "enervation",     formula = "magiclysm_spell_failure_enervation_formula",     adj = "enervation_proficiency_adjustments",     prof = "prof_magic_enervation" },
    { key = "conveyance",     formula = "magiclysm_spell_failure_conveyance_formula",     adj = "conveyance_proficiency_adjustments",     prof = "prof_magic_conveyance" },
    { key = "restoration",    formula = "magiclysm_spell_failure_restoration_formula",    adj = "restoration_proficiency_adjustments",    prof = "prof_magic_restoration" },
    { key = "transformation", formula = "magiclysm_spell_failure_transformation_formula", adj = "transformation_proficiency_adjustments", prof = "prof_magic_transformation" },
}

local SCHOOL_MODIFIERS = {
    { name = "evocation_proficiency_modifier",      prof = "prof_magic_evocation" },
    { name = "channeling_proficiency_modifier",     prof = "prof_magic_channel" },
    { name = "summoning_proficiency_modifier",      prof = "prof_magic_summon" },
    { name = "enhancement_proficiency_modifier",    prof = "prof_magic_enhancement" },
    { name = "restoration_proficiency_modifier",    prof = "prof_magic_restoration" },
    { name = "conveyance_proficiency_modifier",     prof = "prof_magic_conveyance" },
    { name = "transformation_proficiency_modifier", prof = "prof_magic_transformation" },
}

local function clamp(value, lo, hi)
    if value < lo then
        return lo
    end
    if value > hi then
        return hi
    end
    return value
end

local function is_character(actor)
    return actor ~= nil
        and (actor.subtype == "avatar" or actor.subtype == "npc" or actor.subtype == "character")
end

local function safe_id(kind, name)
    if type(name) ~= "string" or name == "" then
        return nil
    end
    local ok, gid = pcall(services.types.id, kind, name)
    if not ok or not gid or not gid:is_valid() then
        return nil
    end
    return gid
end

local function creature_perceived_pain(actor)
    if not actor then
        return 0
    end
    local r = services.creatures.snapshot(actor)
    if not r.ok or not r.value then
        return 0
    end
    return r.value.perceived_pain or 0
end

local function effect_intensity(actor, effect_id)
    if not actor then
        return -1
    end
    local gid = safe_id("effect", effect_id)
    if not gid then
        return -1
    end
    local r = services.effects.exact_intensity(actor, gid)
    if not r.ok or r.value == nil then
        return -1
    end
    return r.value
end

local function char_stat(actor, field)
    if not is_character(actor) then
        return 0
    end
    local r = services.characters.snapshot(actor)
    if not r.ok or not r.value or not r.value.stats then
        return 0
    end
    return r.value.stats[field] or 0
end

local function char_mana_max(actor)
    if not is_character(actor) then
        return 0
    end
    local r = services.spells.mana(actor)
    if not r.ok or not r.value then
        return 0
    end
    return r.value.maximum or 0
end

local function char_skill(actor, skill_id)
    if not is_character(actor) then
        return 0
    end
    local r = services.skills.level(actor, skill_id)
    if not r.ok then
        return 0
    end
    return r.value or 0
end

local function spell_difficulty(actor, spell_id)
    if not is_character(actor) then
        return 0
    end
    local gid = safe_id("spell", spell_id)
    if not gid then
        return 0
    end
    local r = services.spells.difficulty(actor, gid, false)
    if not r.ok or r.value == nil then
        return 0
    end
    return r.value
end

local function spell_level(actor, spell_id)
    if not is_character(actor) or type(spell_id) ~= "string" or spell_id == "" then
        return -1
    end
    local r = services.spells.effective_level(actor, spell_id)
    if not r.ok or r.value == nil then
        return -1
    end
    return r.value
end

local function has_proficiency(actor, prof_id)
    if not is_character(actor) then
        return false
    end
    local r = services.proficiencies.has_id_text(actor, prof_id)
    return r.ok and r.value == true
end

local function proficiency_percent(actor, prof_id)
    if not is_character(actor) then
        return 0
    end
    local gid = safe_id("proficiency", prof_id)
    if not gid then
        return 0
    end
    local r = services.proficiencies.get(actor, gid)
    if not r.ok or not r.value then
        return 0
    end
    return (r.value.practice or 0) * 100
end

local function school_failure_proficiency_adjustment(actor, prof_prefix)
    local total = 0
    for _, tier in ipairs(PROFICIENCY_TIERS) do
        if has_proficiency(actor, prof_prefix .. tier.suffix) then
            total = total + tier.fail_adj
        end
    end
    return total
end

local function school_proficiency_modifier(actor, prof_prefix)
    local total = 1
    for _, tier in ipairs(PROFICIENCY_TIERS) do
        total = total + (proficiency_percent(actor, prof_prefix .. tier.suffix) / 1000)
    end
    return total
end

function M.magiclysm_spell_failure_spellcraft_adjustments(caster, spell_id)
    local difficulty = spell_difficulty(caster, spell_id)
    local spellcraft = char_skill(caster, "spellcraft")
    local under_skill_penalty = difficulty > spellcraft and ((difficulty - spellcraft) * 0.12) or 0
    return (difficulty * 0.04) + (spellcraft * -0.08) + under_skill_penalty
end

function M.magiclysm_standard_spell_failure_equation(caster, spell_id)
    local aid_adj = effect_intensity(caster, "effect_magiclysm_spellcasting_aid_item_wielded") > 0 and -0.3 or 0
    local intel_adj = char_stat(caster, "intelligence") * -0.03
    local level = spell_level(caster, spell_id)
    local level_adj = level * -0.02
    local pain = creature_perceived_pain(caster)
    local pain_adj = clamp((pain / 100) + (pain > 4 and (level * -0.04) or 0), 0, 1)
    return 0.6
        + aid_adj
        + intel_adj
        + level_adj
        + pain_adj
        + M.magiclysm_spell_failure_spellcraft_adjustments(caster, spell_id)
end

for _, school in ipairs(FAILURE_SCHOOLS) do
    local prof_prefix = school.prof
    M["magiclysm_spell_failure_" .. school.adj] = function(caster)
        return school_failure_proficiency_adjustment(caster, prof_prefix)
    end
    M[school.formula] = function(caster, spell_id)
        local raw = M.magiclysm_standard_spell_failure_equation(caster, spell_id)
            + school_failure_proficiency_adjustment(caster, prof_prefix)
        return clamp(raw, 0.0, 1.0)
    end
    ccb.runtime.handler(school.formula, function(ctx)
        local caster = ctx and ctx.caster or nil
        local spell_id = ctx and ctx.spell_id or nil
        return M[school.formula](caster, spell_id)
    end)
end

function M.magiclysm_spell_failure_transformation_proficiency_adjustments_damage(actor)
    local total = 1
    for _, tier in ipairs(PROFICIENCY_TIERS) do
        if has_proficiency(actor, "prof_magic_transformation" .. tier.suffix) then
            total = total + tier.dmg_adj
        end
    end
    return total
end

function M.magiclysm_spell_failure_transformation_proficiency_adjustments_damage_npc(npc)
    return M.magiclysm_spell_failure_transformation_proficiency_adjustments_damage(npc)
end

for _, entry in ipairs(SCHOOL_MODIFIERS) do
    local prof_prefix = entry.prof
    M[entry.name] = function(actor)
        return school_proficiency_modifier(actor, prof_prefix)
    end
end

function M.limit_caster_level_boost(arg0, arg1)
    return math.floor(math.min(arg0, 1 + (arg1 / 5)))
end

function M.mc_spell_train_focus_factor(arg0, arg1)
    if arg1 > 15 then
        return (math.max(20, arg0) - 50) / 100 + 0.5
    end
    return 1
end

function M.mc_spell_cost_train_factor(actor, arg0, arg1, arg2)
    local mana_max = char_mana_max(actor)
    if mana_max <= 0 or arg1 == 0 then
        return math.max(arg1, arg2)
    end
    return math.max(arg1, math.min(arg2, arg2 - (arg1 * math.max(0, arg0) / mana_max * arg2 / arg1)))
end

return M
