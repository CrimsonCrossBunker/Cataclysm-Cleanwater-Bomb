local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local id = services.types.id
local variables = services.variables

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function avatar_or_nil()
    local ok, av = pcall(services.characters.avatar)
    return ok and av or nil
end

hooks.define {
    id = "mom:portal_storm_warning.finish",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local character = p.actor or avatar_or_nil()
        if not character then return end
        local position = checked(services.creatures.snapshot(character)).position
        local location = services.world.find_location(position, nil, { min_radius = 30, max_radius = 75 })
        if location.found then checked(variables.set_global("portal_storm_center", location.position, { include_before = false })) end
        hooks.call("dda:portal_storm.finish_early", { actor = character }, { optional = true })
    end,
}

hooks.define {
    id = "mom:portal_storm_warning.due",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        -- The native delayed action does not repeat its original storm/premonition gate.
        hooks.call("mom:portal_storm_warning.finish", { actor = p.actor })
    end,
}

ccb.runtime.handler("mom_portal_warning_due", function(payload)
    hooks.call("mom:portal_storm_warning.due", { actor = payload.character })
end)

hooks.define {
    id = "mom:portal_storm_warning.warn",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if character.subtype == "avatar" then
            local text = services.translate("The air hums like a wire stretched taut and on the verge of breaking.  Any moment, something is going to snap.")
            ccb.presentation.notice(text)
            services.activities.offer_interruption("")
            services.messages.add(text, "bad")
        end
        local level = checked(services.spells.effective_level(character, "clair_danger_sense"))
            + checked(services.spells.effective_level(character, "clair_danger_sense_knack"))
        local delay = math.tointeger(math.modf(level * 15 + 15))
        hooks.schedule(delay, "mom:portal_storm_warning.due", {}, { scope = "character", actor = character })
    end,
}

hooks.wrap("dda:portal_storm.begin_early", function(next_fn, p)
    local character = (p and p.actor) or avatar_or_nil()
    if not character then
        return next_fn(p)
    end
    local weather = services.weather.current().weather.value
    if weather == "portal_storm" or weather == "early_portal_storm"
        or (checked(variables.get_global_number("cause_portal_storm")).value or 0) == 1
        or (checked(variables.get_global_number("cause_early_portal_storm")).value or 0) == 1 then
        return
    end
    if not checked(services.effects.has(character, id("effect", "effect_clair_premonition"))) then
        return next_fn(p)
    end
    hooks.call("mom:portal_storm_warning.warn", { actor = character })
end)
