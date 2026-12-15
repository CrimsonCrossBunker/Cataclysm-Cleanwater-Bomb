local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local effects = services.effects
local tasks = ccb.tasks
local id = services.types.id
local saved = ccb.state.character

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

local insight = id("effect", "perk_insight")
local blind_check = id("effect", "perk_blind_check")
local insight_flag = id("json_flag", "MELEE_PERK_INSIGHT")
local infinite = id("json_flag", "MELEE_PERK_INSIGHT_INFINITE")
local sixth_sense = id("json_flag", "MELEE_PERK_SIXTH_SENSE")
local insight_spell = id("spell", "perk_insight_spell")
local clear_timer = "perk_clear_insight_timer"
local clear_due = "martial_perks_clear_insight_due"

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function intensity(actor, effect)
    return checked(effects.exact_intensity(actor, effect)) or -1
end

local function gain_insight(actor)
    local current = intensity(actor, insight)
    if not checked(services.creatures.has_flag(actor, infinite)) and current >= 20 then return end
    local increment = intensity(actor, blind_check) > 14 and 5 or 1
    local applied = effects.add(actor, insight, services.time.duration(4, "day"), {
        intensity = current + increment,
    })
    if not applied.ok and applied.error.code ~= "rejected" then error(applied.error.message) end
end

ccb.runtime.handler("martial_perks_insight_hit", function(impact)
    gain_insight(impact.caster)
end)

ccb.content.add(ccb.content.Spell {
    id = "perk_insight_spell",
    name = ccb.content.text("Insight"),
    description = "",
    message = ccb.content.text("You cast %s!"),
    sound_description = ccb.content.text("an explosion."),
    shape = "blast",
    valid_targets = { "hostile" },
    flags = { "RANDOM_CRITTER", "RANDOM_TARGET", "NO_EXPLOSION_SFX", "SILENT" },
    min_range = 15,
    max_range = 15,
}:lua_impact("martial_perks_insight_hit"))

local function consider_gain(actor)
    local style = checked(services.martial_arts.current(actor)).id
    if style.value ~= "style_none" then
        checked(effects.remove(actor, insight))
        return
    end
    if not checked(services.characters.has_flag(actor, insight_flag)) then return end

    local character = checked(services.characters.snapshot(actor))
    if not services.random.native_probability(character.stats.perception, 20) then return end
    if checked(services.characters.has_flag(actor, sixth_sense)) and intensity(actor, insight) < 20 then
        local position = checked(services.creatures.snapshot(actor)).position
        if checked(services.monsters.count_nearby(position, nil, { radius = 15 })) > 0 then
            gain_insight(services.characters.avatar())
        end
    else
        checked(services.characters.cast_spell(actor, insight_spell, { targeted = true }))
    end
end

local due = "martial_perks_insight_due"

hooks.define {
    id = "perk_melee:insight.insight_due",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local actor = p.actor
        consider_gain(actor)
        hooks.schedule(1, "perk_melee:insight.insight_due", { actor = actor })
        return true
    end,
}

ccb.runtime.handler(due, function(payload)
    return hooks.call("perk_melee:insight.insight_due", { actor = payload.character })
end, 1)

hooks.define {
    id = "perk_melee:insight.insight_ready",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local actor = p.actor
        if not has_scheduled_hook(actor, "perk_melee:insight.insight_due") and not tasks.has_character_turn(actor, due) then
            hooks.schedule(1, "perk_melee:insight.insight_due", { actor = actor })
        end
        return true
    end,
}

ccb.runtime.handler("martial_perks_insight_ready", function(event)
    return hooks.call("perk_melee:insight.insight_ready", { actor = event.actors.character })
end)
ccb.runtime.on("character_ready", "martial_perks_insight_ready")

local function spend_insight(actor)
    if checked(services.characters.has_flag(actor, insight_flag)) then
        checked(services.variables.set(actor, "perk_last_insight", intensity(actor, insight), { include_before = false }))
        checked(effects.remove(actor, insight))
    end
end

hooks.define {
    id = "perk_melee:insight.ranged_attack",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = (p and p.actor) or services.characters.avatar()
        if not actor or not actor:is_valid() or not checked(services.creatures.has_flag_text(actor, "MELEE_PERK_MYSTIC_SHOT")) then
            return false
        end
        spend_insight(actor)
        return true
    end,
}

ccb.runtime.handler("perk_insight_ranged_attack", function(event)
    return hooks.call("perk_melee:insight.ranged_attack", {
        actor = event.actors.speaker or event.actors.attacker or services.characters.avatar(),
    })
end)
ccb.runtime.on("game:character_ranged_attacks_character", "perk_insight_ranged_attack")
ccb.runtime.on("game:character_ranged_attacks_monster", "perk_insight_ranged_attack")

local function restore_after_kill(actor)
    if not checked(services.creatures.has_flag_text(actor, "MELEE_PERK_TWILIGHT_FORM")) then return end

    local spent = checked(services.variables.get_number(actor, "perk_last_insight")).value or 0
    local restored = math.modf(spent * 0.5)
    local applied = effects.add(actor, insight, services.time.duration(4, "day"), { intensity = restored })
    if not applied.ok and applied.error.code ~= "rejected" then error(applied.error.message) end
end

local function schedule_clear_insight(actor)
    hooks.schedule(20, "perk_melee:insight.clear_insight_due", { actor = actor })
    if saved.get(clear_timer) ~= "scheduled" then
        saved.set(clear_timer, "scheduled")
    end
end

local function wake_clear_insight(actor)
    if saved.get(clear_timer) == "dormant" and checked(services.characters.has_flag(actor, insight_flag)) then
        schedule_clear_insight(actor)
    end
end

hooks.define {
    id = "perk_melee:insight.clear_insight_due",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local actor = p.actor
        local position = checked(services.creatures.snapshot(actor)).position
        if checked(services.monsters.count_nearby(position, nil, { radius = 20 })) == 0 then
            checked(effects.remove(actor, insight))
            schedule_clear_insight(actor)
            return true
        elseif checked(services.characters.has_flag(actor, insight_flag)) then
            schedule_clear_insight(actor)
            return true
        else
            saved.set(clear_timer, "dormant")
            return false
        end
    end,
}

ccb.runtime.handler(clear_due, function(payload)
    return hooks.call("perk_melee:insight.clear_insight_due", { actor = payload.character })
end, 1)

hooks.define {
    id = "perk_melee:insight.clear_insight_ready",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local actor = p.actor
        if has_scheduled_hook(actor, "perk_melee:insight.clear_insight_due") or tasks.has_character_turn(actor, clear_due) then
            if saved.get(clear_timer) ~= "scheduled" then
                saved.set(clear_timer, "scheduled")
            end
        elseif saved.get(clear_timer) == "dormant" then
            wake_clear_insight(actor)
        else
            schedule_clear_insight(actor)
        end
        return true
    end,
}

ccb.runtime.handler("martial_perks_clear_insight_ready", function(event)
    return hooks.call("perk_melee:insight.clear_insight_ready", { actor = event.actors.character })
end, 1)
ccb.runtime.on("character_ready", "martial_perks_clear_insight_ready")

hooks.define {
    id = "perk_melee:insight.clear_insight_wake",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        wake_clear_insight(p.actor)
        return true
    end,
}

ccb.runtime.handler("martial_perks_clear_insight_conditions", function(event)
    return hooks.call("perk_melee:insight.clear_insight_wake", { actor = event.actors.character })
end, 1)
ccb.runtime.on("character_conditions_changed", "martial_perks_clear_insight_conditions")

ccb.runtime.handler("perk_style_static", function(style)
    local actor = style.character
    if checked(services.creatures.has_flag_text(actor, "MELEE_PERK_BLIND_CALCULUS"))
        and not checked(services.characters.snapshot(actor)).senses.can_see then
        local applied = effects.add(actor, blind_check, services.time.duration(4, "day"))
        if not applied.ok and applied.error.code ~= "rejected" then error(applied.error.message) end
    else
        checked(effects.remove(actor, blind_check))
    end
end)

return { restore_after_kill = restore_after_kill, spend = spend_insight }
