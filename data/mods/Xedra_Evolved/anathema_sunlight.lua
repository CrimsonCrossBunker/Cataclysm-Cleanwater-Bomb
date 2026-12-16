local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local id = services.types.id
local time = services.time

local weakness = "ANATHEMA_WEAKNESS_SUN_BURN"
local shroud = "vampire_blind_the_sun"
local burning = "effect_slain_by_the_sun"
local limiter = "effect_slain_by_the_sun_limiter"
local burn_task = "anathema_sun_burn_due"
local sunrise_task = "anathema_sunrise_due"
local parts = { "arm_l", "arm_r", "leg_l", "leg_r", "torso", "head" }

local function value(result)
    if not result.ok then
        error(result.error.message)
    end
    return result.value
end

local function has_effect(character, effect)
    return value(services.effects.has(character, id("effect", effect)))
end

local function add_effect(character, effect, duration, options)
    local result = services.effects.add(character, effect, duration, options)
    if not result.ok and result.error.code ~= "rejected" then
        error(result.error.message)
    end
end

local function add_permanent(character, effect)
    add_effect(character, id("effect", effect), time.duration(1, "turn"), { permanent = true })
end

local function has_weakness(character)
    return value(services.mutations.has_id_text(character, weakness))
end

local function exposed_to_sunlight(character)
    return not time.now():is_night() and value(services.creatures.snapshot(character)).outside
        and not has_effect(character, shroud)
end

hooks.define {
    id = "xedra:anathema_sunlight.sun_burn",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not has_effect(character, burning) then
            return
        end

        add_permanent(character, limiter)
        local resilience = services.effects.get(character, id("effect", "effect_vampiric_resilience"),
            id("body_part", "bp_null"))
        local resilient = resilience.ok and resilience.value.intensity > -1
        if not resilience.ok and resilience.error.code ~= "not_found" then
            error(resilience.error.message)
        end
        local chance = resilient and 120 or 30
        local on_fire = id("effect", "onfire")
        local fire_duration = time.duration(30, "turn")
        local ignited_parts = {}
        for _, part in ipairs(parts) do
            if services.random.native_float(0, 1) <= 1 / chance then
                ignited_parts[#ignited_parts + 1] = part
            end
        end
        for _, part in ipairs(ignited_parts) do
            add_effect(character, on_fire, fire_duration, { body_part = id("body_part", part) })
        end

        local text = ccb.services.translate("You are burning in the sunlight!  Your burn chance is 1 in <context_val:vampire_burning_chance>.")
        services.messages.add(value(services.text.expand_for(
            text, character, nil, nil, { vampire_burning_chance = chance }, true)), "debug")
        hooks.schedule(1, "xedra:anathema_sunlight.sun_burn", { actor = character })
    end,
}

hooks.define {
    id = "xedra:anathema_sunlight.sunrise_tick",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        if has_weakness(p.actor) and exposed_to_sunlight(p.actor) then
            hooks.call("xedra:anathema_sunlight.sun_burn", { actor = p.actor })
        end
    end,
}

hooks.every {
    id = "xedra:anathema_sunlight.sunrise_tick",
    scope = "character",
    avatar_only = true,
    interval = function()
        local now = time.now()
        local turns = (now:sunrise() - now).turns
        if turns <= 0 then
            turns = turns + time.duration(1, "day").turns
        end
        return math.max(1, turns)
    end,
}

ccb.runtime.handler(burn_task, function(task)
    hooks.call("xedra:anathema_sunlight.sun_burn", { actor = task.character })
end)

ccb.runtime.handler(sunrise_task, function(task)
    hooks.call("xedra:anathema_sunlight.sunrise_tick", { actor = task.character })
end)

hooks.define {
    id = "xedra:anathema_sunlight.move_in_sunlight",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local character = (p and p.actor) or services.creatures.avatar()
        if not has_weakness(character) then
            return
        end
        if exposed_to_sunlight(character) then
            add_permanent(character, burning)
            if not has_effect(character, limiter) then
                hooks.call("xedra:anathema_sunlight.sun_burn", { actor = character })
            end
        else
            value(services.effects.remove(character, id("effect", burning)))
            value(services.effects.remove(character, id("effect", limiter)))
        end
    end,
}

ccb.runtime.handler("anathema_move_in_sunlight", function()
    hooks.call("xedra:anathema_sunlight.move_in_sunlight", { actor = services.creatures.avatar() })
end)
ccb.runtime.on("game:avatar_moves", "anathema_move_in_sunlight")
