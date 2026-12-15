local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local persistent = ccb.state.world
local state = require("portal_storm_state")

local function avatar_or_nil()
    local ok, av = pcall(services.characters.avatar)
    return ok and av or nil
end

local function has_scheduled_hook(hook_id)
    local page = ccb.tasks.list("__ccb_hook_task", nil, 1024)
    for _, task in ipairs(page.items) do
        if type(task.payload) == "table" and task.payload.hook_id == hook_id then
            return true
        end
    end
    return false
end

local function active()
    return state.number("cause_early_portal_storm") == 1
        or state.number("cause_portal_storm") == 1
end

local timers = {
    {
        hook_id = "dda:portal_storm.weather_check_due",
        key = "portal_weather_check_timer",
        minimum = 1,
        maximum = 5,
        effect = function()
            state.checked(services.weather.refresh())
        end,
    },
    {
        hook_id = "dda:portal_storm.weather_move_due",
        key = "portal_weather_move_timer",
        minimum = 45,
        maximum = 90,
        effect = function(character)
            local center = state.point("portal_storm_center")
            local stride = services.coords.tripoint_abs_omt(1, 1, 0):project_to("ms")
            local dx = services.random.native_int(-1, 1)
            local dy = services.random.native_int(-1, 1)
            state.set("portal_storm_center", services.coords.tripoint_abs_ms(
                center.x + dx * stride.x, center.y + dy * stride.y, center.z))
            state.remove_mission(character, "MISSION_INVESTIGATE_PORTAL_STORM_CENTER")
            state.assign_mission(character, "MISSION_INVESTIGATE_PORTAL_STORM_CENTER")
        end,
    },
}

local function schedule(timer, character)
    local target = character or avatar_or_nil()
    hooks.schedule(services.random.native_int(timer.minimum, timer.maximum), timer.hook_id, {},
        target and { scope = "character", actor = target } or { scope = "world" })
    persistent.set(timer.key, "scheduled")
end

for _, timer in ipairs(timers) do
    hooks.define {
        id = timer.hook_id,
        kind = "action",
        params = { actor = "character?" },
        run = function(p)
            if not active() then
                persistent.set(timer.key, "dormant")
                return
            end
            local character = p.actor or avatar_or_nil()
            if not character then return end
            timer.effect(character)
            schedule(timer, character)
        end,
    }
end

hooks.define {
    id = "dda:portal_storm.weather_timers_ready",
    kind = "action",
    params = { actor = "character", new_character = "boolean?" },
    run = function(p)
        if p.actor.subtype ~= "avatar" then return end
        for _, timer in ipairs(timers) do
            if has_scheduled_hook(timer.hook_id) then
                persistent.set(timer.key, "scheduled")
            else
                local status = persistent.get(timer.key)
                if p.new_character or ((status == nil or status == "dormant") and active()) then
                    schedule(timer, p.actor)
                elseif status == nil then
                    persistent.set(timer.key, "dormant")
                end
            end
        end
    end,
}

hooks.define {
    id = "dda:portal_storm.weather_timers_wake",
    kind = "action",
    params = {},
    run = function()
        if not active() then return end
        for _, timer in ipairs(timers) do
            if persistent.get(timer.key) == "dormant" then schedule(timer) end
        end
    end,
}

ccb.runtime.handler("portal_weather_timers_ready", function(event)
    hooks.call("dda:portal_storm.weather_timers_ready", {
        actor = event.actors.character,
        new_character = event.new_character,
    })
end)
ccb.runtime.on("character_ready", "portal_weather_timers_ready")

ccb.runtime.handler("portal_weather_timers_wake", function()
    hooks.call("dda:portal_storm.weather_timers_wake", {})
end)
ccb.runtime.hook("on_weather_changed", "portal_weather_timers_wake")
