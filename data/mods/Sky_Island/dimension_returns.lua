local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local returning = require("raid_return")
local state = require("raid_state")
local environment = services.gameplay.environment
local id = services.types.id

hooks.wrap("dda:labyrinth.home_transport", function(_, p)
    returning.home(p.actor)
    return true
end)

hooks.wrap("dda:void_spider.lair_exit_transport", function(_, p)
    returning.home(p.actor)
    return true
end)

hooks.define {
    id = "skyisland:dimension_returns.portal_dungeon_return_transport",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        local away = state.has_trait(character, "awayfromhome")
        local target = away and state.string("sky_island_target_region_settings") or "default"
        local options
        if not away then options = { npc_travel_radius = 0, npc_travel_filter = "none", item_travel_radius = -1 } end
        local result = state.checked(services.relocation.travel_to_dimension(target, options))
        local success = away
            and ccb.services.translate("The shifting halls warp and fold on themselves and turn inside out, revealing the world below.")
            or ccb.services.translate("The shifting halls warp and fold on themselves and turn inside out, revealing your island in the sky.")
        state.message(character, result.accepted and success or ccb.services.translate("You feel a prickle at the edge of your senses."))
        return true
    end,
}

hooks.wrap("dda:portal_storm.dungeon_return_transport", function(_, p)
    return hooks.call("skyisland:dimension_returns.portal_dungeon_return_transport", { actor = p.actor })
end)

local function unanchored(character)
    return not state.checked(services.inventory.has_worn_flag(character, id("json_flag", "DIMENSIONAL_ANCHOR")))
end

local function can_leave(character)
    return unanchored(character) and not state.checked(services.characters.snapshot(character, 0)).movement.driving
end

local function schedule(character, dimension, minimum, maximum)
    local delay = maximum and services.random.native_int(minimum, maximum) or minimum
    hooks.schedule(delay, "skyisland:dimension_returns." .. dimension .. "_return_due", { actor = character })
end

local function push(character)
    state.message(character, ccb.services.translate("You feel a slight push in a direction you can't name, but soon it ceases.  You have a feeling it'll happen again later."))
end

hooks.define {
    id = "skyisland:dimension_returns.highlands_return",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if unanchored(character) then
            returning.home(character)
            state.checked(services.achievements.complete(id("achievement", "achievement_reach_highlands")))
            return true
        elseif environment.dimension() == "highlands" then
            state.message(character, ccb.services.translate("You feel a prickle at the edge of your senses."))
            schedule(character, "highlands", 36 * 3600, 60 * 3600)
        end
        return false
    end,
}

hooks.wrap("dda:dimension_travel.highlands_return", function(_, p)
    return hooks.call("skyisland:dimension_returns.highlands_return", { actor = p.actor })
end)

hooks.define {
    id = "skyisland:dimension_returns.radiosphere_return",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if unanchored(character) and environment.dimension() == "radiosphere" then
            returning.home(character)
            return true
        elseif environment.dimension() == "radiosphere" then
            push(character)
            schedule(character, "radiosphere", 20 * 60, 2 * 3600)
        end
        return false
    end,
}

hooks.wrap("dda:dimension_travel.radiosphere_return", function(_, p)
    return hooks.call("skyisland:dimension_returns.radiosphere_return", { actor = p.actor })
end)

hooks.define {
    id = "skyisland:dimension_returns.cabins_return",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if can_leave(character) and environment.dimension() == "cabins" then
            returning.home(character)
            state.checked(services.world.reschedule_events("cabin_daylight_cycle", services.time.duration(0, "turn")))
            environment.clear_saved_dimension("cabins")
            return true
        elseif environment.dimension() == "cabins" then
            push(character)
            schedule(character, "cabins", 6 * 3600, 12 * 3600)
        end
        return false
    end,
}

hooks.wrap("dda:dimension_travel.cabins_return", function(_, p)
    return hooks.call("skyisland:dimension_returns.cabins_return", { actor = p.actor })
end)

hooks.define {
    id = "skyisland:dimension_returns.string_dimension_return",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if can_leave(character) and environment.dimension() == "string_dimension" then
            returning.home(character)
            state.checked(services.world.reschedule_events("string_dimension_lights_on", services.time.duration(0, "turn")))
            state.checked(services.achievements.complete(id("achievement", "achievement_reach_string_dimension")))
            return true
        elseif environment.dimension() == "string_dimension" then
            state.message(character, ccb.services.translate("You feel a prickle at the edge of your senses."))
            schedule(character, "string_dimension", 2 * 60)
        end
        return false
    end,
}

hooks.wrap("dda:dimension_travel.string_dimension_return", function(_, p)
    return hooks.call("skyisland:dimension_returns.string_dimension_return", { actor = p.actor })
end)

for _, dimension in ipairs { "highlands", "radiosphere", "cabins", "string_dimension" } do
    local due_hook = "skyisland:dimension_returns." .. dimension .. "_return_due"
    local target_hook = "dda:dimension_travel." .. dimension .. "_return"
    hooks.define {
        id = due_hook,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            return hooks.call(target_hook, { actor = p.actor })
        end,
    }
    ccb.runtime.handler("sky_portal_" .. dimension .. "_return_due", function(payload)
        return hooks.call(due_hook, { actor = payload.character })
    end)
end
