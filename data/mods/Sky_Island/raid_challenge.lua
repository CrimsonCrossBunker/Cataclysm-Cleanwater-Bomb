local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local state = require("raid_state")
local M = {}

local function has_scheduled_hook(character, hook_id)
    local page = ccb.tasks.list("__ccb_hook_task", "character", 1024)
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

local warnings = {
    { "horde", function() return ccb.services.translate("Something is different about this dimension.  It feels like everything is following you.") end },
    { "city", function() return ccb.services.translate("Something is different about this dimension.  The city appears to never end.") end },
    { "hot", function() return ccb.services.translate("Something is different about this dimension.  Everything feels hotter than it should be.") end },
    { "cold", function() return ccb.services.translate("Something is different about this dimension.  Everything feels colder than it should be.") end },
    { "short", function() return ccb.services.translate("Something is different about this dimension.  You feel that you have less time than normal.") end },
    { "slow", function() return ccb.services.translate("Something is different about this dimension.  You're moving slower than normal.") end },
}

for _, warning in ipairs(warnings) do
    local key = warning[1]
    local text = warning[2]
    local hook_id = "skyisland:raid_challenge.warning_" .. key
    hooks.define {
        id = hook_id,
        kind = "action",
        params = { actor = "character" },
        run = function(p)
            state.message(p.actor, text(), "neutral", true)
            return true
        end,
    }
    ccb.runtime.handler("sky_raid_" .. key .. "_warning", function(payload)
        return hooks.call(hook_id, { actor = payload.character })
    end)
end

local function signal_hordes(character)
    state.checked(services.hordes.broadcast_signal(state.position(character), 5000))
    state.message(character, ccb.services.translate("Your skin itches, you can feel them closing in."), "bad")
end

hooks.define {
    id = "skyisland:raid_challenge.horde_signal",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        signal_hordes(p.actor)
        return true
    end,
}

ccb.runtime.handler("sky_raid_horde_signal", function(payload)
    return hooks.call("skyisland:raid_challenge.horde_signal", { actor = payload.character })
end)

local function schedule_horde(character)
    hooks.schedule(services.random.native_int(60, 300), "skyisland:raid_challenge.horde_due", { actor = character })
end

local function wake_horde(character)
    if not has_scheduled_hook(character, "skyisland:raid_challenge.horde_due")
        and not ccb.tasks.has_character_turn(character, "sky_raid_horde_due") then
        schedule_horde(character)
    end
end

hooks.define {
    id = "skyisland:raid_challenge.horde_due",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        if not state.has_trait(character, "CHALLENGE_MODE_HORDES") then return false end
        signal_hordes(character)
        schedule_horde(character)
        return true
    end,
}

ccb.runtime.handler("sky_raid_horde_due", function(payload)
    return hooks.call("skyisland:raid_challenge.horde_due", { actor = payload.character })
end)

hooks.define {
    id = "skyisland:raid_challenge.horde_ready",
    kind = "action",
    params = { actor = "character", new_character = "boolean?" },
    run = function(p)
        if p.new_character or state.has_trait(p.actor, "CHALLENGE_MODE_HORDES") then
            wake_horde(p.actor)
            return true
        end
        return false
    end,
}

ccb.runtime.handler("sky_raid_horde_ready", function(event)
    return hooks.call("skyisland:raid_challenge.horde_ready", {
        actor = event.actors.character,
        new_character = event.new_character == true,
    })
end)
ccb.runtime.on("character_ready", "sky_raid_horde_ready")

hooks.define {
    id = "skyisland:raid_challenge.horde_trait_gained",
    kind = "action",
    params = { actor = "character?", trait = "string?" },
    run = function(p)
        if p.actor and p.trait == "CHALLENGE_MODE_HORDES" then
            wake_horde(p.actor)
            return true
        end
        return false
    end,
}

ccb.runtime.handler("sky_raid_horde_trait_gained", function(event)
    local trait = event and event.data and event.data.trait or nil
    local actor = event and event.actors and event.actors.character or nil
    if trait ~= "CHALLENGE_MODE_HORDES" or not actor then
        return false
    end
    return hooks.call("skyisland:raid_challenge.horde_trait_gained", {
        actor = actor,
        trait = trait,
    })
end)
ccb.runtime.on("game:gains_mutation", "sky_raid_horde_trait_gained")

hooks.define {
    id = "skyisland:raid_challenge.prepare",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        state.set("sky_island_target_region_settings", "dimension_sky_island_region")
        state.set("challenge_mode_reward_multiplier", 1.5)
        if state.number("challenge_mode_active") ~= 1 then return false end
        local choice = services.random.weighted_index { 100, 100, 100, 100, 100, 100 }
        hooks.schedule(1, "skyisland:raid_challenge.warning_" .. warnings[choice][1], { actor = character })
        if choice == 1 then
            hooks.schedule(1, "skyisland:raid_challenge.horde_signal", { actor = character })
            state.add_trait(character, "CHALLENGE_MODE_HORDES")
            wake_horde(character)
            state.set("target_fields_weight", 0)
            state.set("target_forests_weight", 0)
            state.set("target_houses_weight", 100)
        elseif choice == 2 then
            state.set("sky_island_target_region_settings", "sky_island_raid_region_mega_city")
            state.set("target_forests_weight", 0)
        elseif choice == 3 then
            state.set("sky_island_target_region_settings", "sky_island_raid_region_hot")
        elseif choice == 4 then
            state.set("sky_island_target_region_settings", "sky_island_raid_region_cold")
        elseif choice == 5 then
            state.set("currentpulselength", state.number("currentpulselength") / 3)
        else
            state.add_effect(character, "challenge_mode_speed_reduction", 1, 0, true)
        end
        return true
    end,
}

function M.prepare(character)
    return hooks.call("skyisland:raid_challenge.prepare", { actor = character })
end

hooks.define {
    id = "skyisland:raid_challenge.finish",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local character = p.actor
        state.checked(services.effects.remove(character, services.types.id("effect", "challenge_mode_speed_reduction")))
        state.checked(services.mutations.erase(character, services.types.id("mutation", "CHALLENGE_MODE_HORDES")))
        state.set("target_fields_weight", 15)
        state.set("target_forests_weight", state.number("hardmissions"))
        state.set("target_houses_weight", state.number("hardermissions"))
        return true
    end,
}

function M.finish(character)
    return hooks.call("skyisland:raid_challenge.finish", { actor = character })
end

return M
