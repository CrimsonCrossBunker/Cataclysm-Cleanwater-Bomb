local ccb = require("ccb")
local hooks = require("ccb_hooks")
local content = ccb.content
local services = ccb.services
local tasks = ccb.tasks
local variables = services.variables
local id = services.types.id

local function has_scheduled_hook(character, hook_id)
    local page = tasks.list("__ccb_hook_task", "character", 1024)
    local items = type(page) == "table" and page.items or nil
    if type(items) ~= "table" then
        return false
    end
    local loc = character and character.locator
    if type(loc) == "function" then
        loc = character:locator()
    end
    local want_id = type(loc) == "table" and loc.stable_id or nil
    for i = 1, #items do
        local entry = items[i]
        local payload = entry and entry.payload
        if type(payload) == "table" and payload.hook_id == hook_id
            and (want_id == nil or entry.actor_character_id == want_id) then
            return true
        end
    end
    return false
end

local poise_flag = id("json_flag", "MELEE_PERK_POISE")
local poise_mountain = id("json_flag", "MELEE_PERK_POISE_MOUNTAIN")
local poise_spell = id("spell", "perk_poise_spell")
local poise_effect = id("effect", "effect_poise")
local regen_due = "martial_perks_poise_regen_due"

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function poise(actor)
    return checked(variables.get_number(actor, "poise")).value or 0
end

local function set_poise(actor, value)
    checked(variables.set(actor, "poise", value, { include_before = false }))
end

ccb.runtime.handler("martial_perks_gain_poise", function(impact)
    local caster = impact.caster
    local value = poise(caster)
    if value < 4 then set_poise(caster, value + 1) end
end)

ccb.runtime.handler("martial_perks_lose_poise", function(impact)
    local caster = impact.caster
    local value = poise(caster)
    if value > 0 then set_poise(caster, value - 1) end
end)

hooks.define {
    id = "perk_melee:poise_spells.start_poise",
    kind = "action",
    params = { actor = "character?", trait = "string?" },
    run = function(p)
        if not p or p.trait ~= "MELEE_PERK_POISE" then return false end
        local actor = p.actor or ccb.services.characters.avatar()
        if actor and actor:is_valid() then
            set_poise(actor, 4)
            return true
        end
        return false
    end,
}

ccb.runtime.handler("martial_perks_start_poise", function(event)
    return hooks.call("perk_melee:poise_spells.start_poise", {
        actor = event.actors.character or ccb.services.characters.avatar(),
        trait = event.data and event.data.trait or nil,
    })
end)
ccb.runtime.on("game:gains_mutation", "martial_perks_start_poise")

hooks.define {
    id = "perk_melee:poise_spells.poise_regen_due",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local actor = p.actor
        if checked(services.characters.has_flag(actor, poise_flag))
            and not checked(services.characters.has_flag(actor, poise_mountain)) then
            if poise(actor) < 4 then
                checked(services.characters.cast_spell(actor, poise_spell, { targeted = true }))
            end
        elseif checked(services.martial_arts.current(actor)).id.value ~= "style_none"
            and poise_effect:is_valid() then
            checked(services.effects.remove(actor, poise_effect))
        end
        hooks.schedule(10, "perk_melee:poise_spells.poise_regen_due", { actor = actor })
        return true
    end,
}

ccb.runtime.handler(regen_due, function(payload)
    return hooks.call("perk_melee:poise_spells.poise_regen_due", { actor = payload.character })
end, 1)

hooks.define {
    id = "perk_melee:poise_spells.poise_regen_ready",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local actor = p.actor
        if not has_scheduled_hook(actor, "perk_melee:poise_spells.poise_regen_due") and not tasks.has_character_turn(actor, regen_due) then
            hooks.schedule(10, "perk_melee:poise_spells.poise_regen_due", { actor = actor })
        end
        return true
    end,
}

ccb.runtime.handler("martial_perks_poise_regen_ready", function(event)
    return hooks.call("perk_melee:poise_spells.poise_regen_ready", { actor = event.actors.character })
end)
ccb.runtime.on("character_ready", "martial_perks_poise_regen_ready")

content.add(content.Spell {
    id = "perk_poise_spell",
    name = ccb.content.text("Insight"),
    description = "",
    message = content.text("You cast %s!"),
    sound_description = content.text("an explosion."),
    shape = "blast",
    valid_targets = { "hostile" },
    flags = { "RANDOM_CRITTER", "RANDOM_TARGET", "NO_EXPLOSION_SFX", "SILENT" },
    min_range = 15,
    max_range = 15,
}:lua_impact("martial_perks_gain_poise"))

content.add(content.Spell {
    id = "perk_lose_poise_spell",
    name = ccb.content.text("Insight"),
    description = "",
    message = content.text("You cast %s!"),
    sound_description = content.text("an explosion."),
    shape = "blast",
    valid_targets = { "self" },
    flags = { "NO_EXPLOSION_SFX", "SILENT" },
    min_range = 15,
    max_range = 15,
}:lua_impact("martial_perks_lose_poise"))
