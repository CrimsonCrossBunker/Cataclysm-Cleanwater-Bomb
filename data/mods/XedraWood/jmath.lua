local ccb = require("ccb")
local services = ccb.services

local M = {}

local WEARINESS_PENALTIES = {
    { id = "weary_1", penalty = 0.1 },
    { id = "weary_2", penalty = 0.25 },
    { id = "weary_3", penalty = 0.35 },
    { id = "weary_4", penalty = 0.5 },
    { id = "weary_5", penalty = 0.65 },
    { id = "weary_6", penalty = 0.9 },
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

local function perceived_pain(actor)
    if not actor then
        return 0
    end
    local r = services.creatures.snapshot(actor)
    if not r.ok or not r.value then
        return 0
    end
    return r.value.perceived_pain or 0
end

local function skill_level(actor, skill_id)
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

function M.weariness_sorcery_effects(caster)
    local total = -0.25
    for _, tier in ipairs(WEARINESS_PENALTIES) do
        if effect_intensity(caster, tier.id) > -1 then
            total = total + tier.penalty
        end
    end
    return total
end

function M.forest_magic_modifiers()
    return 1
end

function M.spell_failure_chance_forest(caster, spell_id)
    local raw = (perceived_pain(caster) / 200)
        + (spell_difficulty(caster, spell_id) / 8.2)
        + ((spell_level(caster, spell_id) / 30) * -1)
        + ((skill_level(caster, "deduction") / 25) * -1)
        + M.weariness_sorcery_effects(caster)
    return clamp(clamp(raw, 0.005, 1.0), 0.0, 1.0)
end

ccb.runtime.handler("xedrawood_spell_failure_chance_forest", function(ctx)
    local caster = ctx and ctx.caster or nil
    local spell_id = ctx and ctx.spell_id or nil
    return M.spell_failure_chance_forest(caster, spell_id)
end)

return M
