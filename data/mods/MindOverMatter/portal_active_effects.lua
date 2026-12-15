local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local id = services.types.id
local variables = services.variables
local environment = services.gameplay.environment

local function checked(result)
    if not result.ok then error(result.error.message) end
    return result.value
end

local function strength()
    return checked(variables.get_global_number("ps_str")).value or 0
end

local function spend_ire(character, amount)
    local current = checked(variables.get_number(character, "ire")).value or 0
    checked(variables.set(character, "ire", current - amount, { include_before = false }))
end

local function message(character, text)
    if character.subtype == "avatar" then services.messages.add(text, "bad") end
end

ccb.content.add(ccb.content.ActivityType {
    id = "ACT_PSI_PORTAL_STUN",
    verb = "preparing",
    based_on = "time",
    activity_level = 1,
    interruptable = false,
    interruptable_with_keyboard = false,
    can_resume = false,
    auto_needs = false,
})

hooks.define {
    id = "mom:portal_active.consciousness",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if services.random.native_int(0, 14) ~= 0 then return end
        local duration = services.time.duration(math.floor(math.min(strength() * 0.1, 5) + 1), "turn")
        checked(services.effects.add(character, id("effect", "psi_stunned"), duration, { intensity = 0 }))
        checked(services.activities.assign_timed(character, id("activity", "ACT_PSI_PORTAL_STUN"), duration))
        spend_ire(character, 3)
        message(character, services.translate("Your head tingles and the world suddenly lurches!"))
    end,
}

hooks.define {
    id = "mom:portal_active.blink",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not checked(services.creatures.snapshot(character)).outside
            or services.random.native_int(0, 19) ~= 0
            or checked(services.creatures.has_flag_text(character, "TELEPORT_LOCK"))
            or checked(services.creatures.has_flag_text(character, "TELESTOP"))
            or checked(services.inventory.has_worn_flag(character, id("json_flag", "PORTAL_PROOF"))) then return end
        checked(services.characters.cast_spell(character, id("spell", "teleport_blink_monster"),
            { min_level = math.tointeger(math.modf(strength() / 2)) }))
        spend_ire(character, 2)
        message(character, services.translate("The world shifts around you!"))
    end,
}

hooks.define {
    id = "mom:portal_active.tears",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if services.random.native_int(0, 9) ~= 0 then return end
        local origin = checked(services.creatures.snapshot(character)).position
        local result = services.world.find_location(origin, nil,
            { min_radius = 2, max_radius = 12, outdoor_only = true })
        if result.found then services.messages.add(services.translate("The nearby air cracks."), "bad") end
        environment.add_field_area(result.position or services.coords.tripoint_abs_ms(0, 0, 0),
            "fd_tear_in_reality_temporary", { radius = 0, intensity = 3, outdoor_only = true })
        spend_ire(character, 5)
    end,
}

local active_effect_hooks = {
    "dda:portal_storm.active_stuck_start",
    "dda:portal_storm.active_pain",
    "dda:portal_storm.active_dimension",
    "dda:portal_storm.active_hallucinator",
    "dda:portal_storm.active_smoke",
    "dda:portal_storm.active_yrax",
    "dda:portal_storm.active_swarm",
    "dda:portal_storm.active_taunt",
    "dda:portal_storm.active_shifting_mass",
    "dda:portal_storm.active_artifact",
    "mom:portal_active.consciousness",
    "mom:portal_active.blink",
    "mom:portal_active.tears",
}

local active_effect_weights = { 2, 2, 1, 2, 2, 1, 2, 1, 1, 1, 1, 2, 1 }

hooks.define {
    id = "mom:portal_active.choose",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local choice = services.random.weighted_index(active_effect_weights)
        hooks.call(active_effect_hooks[choice], { actor = p.actor }, { optional = true })
    end,
}

hooks.wrap("dda:portal_storm.active_choose", function(_next, p)
    return hooks.call("mom:portal_active.choose", { actor = p.actor })
end)
