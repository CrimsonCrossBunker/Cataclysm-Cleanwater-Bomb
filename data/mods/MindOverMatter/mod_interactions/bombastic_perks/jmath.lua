local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local function is_character(actor)
    return actor ~= nil
        and (actor.subtype == "avatar" or actor.subtype == "npc" or actor.subtype == "character")
end

local function has_trait(actor, trait_id)
    if not is_character(actor) then
        return false
    end
    local r = services.mutations.has_id_text(actor, trait_id)
    return r.ok and r.value == true
end

local function get_vitamin(actor, vit_id)
    if not is_character(actor) then
        return 0
    end
    local ok, gid = pcall(services.types.id, "vitamin", vit_id)
    if not ok or not gid or not gid:is_valid() then
        return 0
    end
    local r = services.needs.get_vitamin(actor, gid)
    if not r.ok or r.value == nil then
        return 0
    end
    return r.value
end

local function creature_pain(actor)
    if not actor then
        return 0
    end
    local r = services.creatures.snapshot(actor)
    if not r.ok or not r.value then
        return 0
    end
    return r.value.pain or 0
end

hooks.wrap("mom:math.psionic_power_success_formula_perks", function(next_fn, p)
    local base = next_fn(p) or 0
    local caster = p and p.caster or nil
    if not has_trait(caster, "perk_clear_minded_channeling") then
        return base
    end
    local maintained_bonus = get_vitamin(caster, "vitamin_maintained_powers") <= 0 and 6 or 0
    local pain_bonus = creature_pain(caster) <= 0 and 6 or 0
    return base + math.min(maintained_bonus + pain_bonus, 6)
end)
