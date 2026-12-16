local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local variables = services.variables
local random = services.random
local coords = services.coords
local state = require("portal_storm_state")
local dungeon = require("portal_storm_dungeon_exit")
local M = {}

local moods = {
    "PORTAL_STORM_DUNGEON_ANGRY", "PORTAL_STORM_DUNGEON_SCARED",
    "PORTAL_STORM_DUNGEON_CURIOUS", "PORTAL_STORM_DUNGEON_ALIEN",
    "PORTAL_STORM_DUNGEON_FUTURE", "PORTAL_STORM_DUNGEON_ENTICING",
}

local function avatar_or_nil()
    local ok, av = pcall(services.characters.avatar)
    return ok and av or nil
end

local function is_character_handle(actor)
    return actor ~= nil and actor.kind == "creature"
        and (actor.subtype == "avatar" or actor.subtype == "npc" or actor.subtype == "character")
end

local function avatar_schedule_opts(character)
    local target = is_character_handle(character) and character or avatar_or_nil()
    if target then
        return { scope = "character", actor = target }
    end
    return { scope = "world" }
end

local function current_weather()
    return services.weather.current().weather.value
end

local function storm_present()
    local weather = current_weather()
    return weather == "portal_storm" or weather == "early_portal_storm"
        or state.number("cause_portal_storm") == 1
        or state.number("cause_early_portal_storm") == 1
end

function M.worsen_default()
    local choice = random.weighted_index({ 1, 1, 3 })
    if choice == 1 then
        state.set("ps_base_str", math.min(state.number("ps_base_str") + 1, 8))
    elseif choice == 2 then
        state.set("ps_min_length", math.min(4 * 3600, state.number("ps_min_length", 2 * 3600) + 15 * 60))
        state.set("ps_max_length", math.min(6 * 3600, state.number("ps_max_length", 4 * 3600) + 15 * 60))
    elseif state.number("portal_storm_distance") ~= 0 then
        state.set("portal_storm_distant_distance", state.number("portal_storm_distant_distance") + 1)
        state.set("portal_storm_close_distance", state.number("portal_storm_close_distance") + 1)
        state.set("portal_storm_distance", state.number("portal_storm_distance") + 1)
    else
        state.set("portal_storm_distant_distance", 201)
        state.set("portal_storm_close_distance", 101)
        state.set("portal_storm_distance", 51)
    end
end

local function start_default(character)
    if current_weather() == "portal_storm" or state.number("cause_portal_storm") == 1 then return end
    state.set("cause_early_portal_storm", 0)
    state.set("cause_portal_storm", 1)
    state.checked(services.weather.refresh())
    state.set("ps_str", state.number("ps_base_str") + 1)
    state.set("portal_storm_voice_mood", moods[random.native_int(0, #moods - 1) + 1])
    local minimum = math.modf(state.number("ps_min_length", 15 * 60))
    local maximum = math.modf(state.number("ps_max_length", 30 * 60))
    local delay = random.native_int(minimum, maximum)
    hooks.schedule(delay, "dda:portal_storm.end_due", {}, avatar_schedule_opts(character))
    if character then state.message(character, services.translate("Reality is breaking!"), "bad") end
end

local function finish_early_default(character)
    character = character or avatar_or_nil()
    if not character then return end
    state.set("cause_early_portal_storm", 1)
    state.checked(services.weather.refresh())
    hooks.schedule(random.native_int(30, 60), "dda:portal_storm.start_due", {}, avatar_schedule_opts(character))
    state.assign_mission(character, "MISSION_INVESTIGATE_PORTAL_STORM_CENTER")
    state.message(character, services.translate("You suddenly register a buzzing in your senses.  It's getting louder, and your head starts to throb.  Somewhere nearby, a tiny cataclysm has begun (check mission log for details)."), "bad", true)
end

function M.start_early_default(character)
    character = character or avatar_or_nil()
    if not character or storm_present() then return end
    local location = services.world.find_location(state.position(character), nil,
        { min_radius = 30, max_radius = 75 })
    if location.found then
        state.set("portal_storm_center", coords.tripoint_abs_ms(location.position.x, location.position.y, 0))
    end
    hooks.call("dda:portal_storm.finish_early", { actor = character })
end

local function stop_default(character)
    character = character or avatar_or_nil()
    if not character or not storm_present() then return end
    state.set("cause_portal_storm", 0)
    state.set("cause_early_portal_storm", 0)
    state.set("portal_dungeon_slow_strength", 0)
    state.set("portal_dungeon_carry_strength", 0)
    state.set("portal_dungeon_reflect_strength", 0)
    state.checked(services.weather.refresh())
    state.message(character, services.translate("As suddenly as it began, the portal storm fades.  Reality returns to normal.  Hopefully the scarring is minimal…"), "good")
    random.native_int(0, 0)
    local witnessed = "global_portal_storms_u_witnessed_portal_storm"
    state.checked(variables.set(character, witnessed, "yes", { include_before = false }))
    services.native_events.emit("u_var_changed", { witnessed, "yes" })
    hooks.call("dda:portal_storm.worsen", { actor = character })
    character = dungeon.exit(character)
    state.remove_mission(character, "MISSION_INVESTIGATE_PORTAL_DUNGEON")
    state.remove_mission(character, "MISSION_INVESTIGATE_PORTAL_STORM_CENTER")
    state.checked(services.world.reschedule_events("portal_dungeon_entrance", services.time.duration(0, "turn")))
    local counter_key = "counter_portal_storm_counter"
    local count = (state.checked(variables.get_number(character, counter_key)).value or 0) + 1
    state.checked(variables.set(character, counter_key, count, { include_before = false }))
    state.set("talked_to_storm", 0)
    services.native_events.emit("u_var_changed", { "portal_storm_counter", count })
end

hooks.define {
    id = "dda:portal_storm.worsen",
    kind = "action",
    params = { actor = "character?" },
    run = function()
        M.worsen_default()
    end,
}

hooks.define {
    id = "dda:portal_storm.start",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        start_default(p.actor)
    end,
}

hooks.define {
    id = "dda:portal_storm.finish_early",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        finish_early_default(p.actor)
    end,
}

hooks.define {
    id = "dda:portal_storm.begin_early",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        M.start_early_default(p.actor)
    end,
}

hooks.define {
    id = "dda:portal_storm.stop",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        stop_default(p.actor)
    end,
}

hooks.define {
    id = "dda:portal_storm.start_due",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        hooks.call("dda:portal_storm.start", { actor = p.actor or avatar_or_nil() })
    end,
}

hooks.define {
    id = "dda:portal_storm.end_due",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        hooks.call("dda:portal_storm.stop", { actor = p.actor or avatar_or_nil() })
    end,
}

function M.worsen(character)
    hooks.call("dda:portal_storm.worsen", { actor = character })
end

function M.start(character)
    hooks.call("dda:portal_storm.start", { actor = character })
end

function M.finish_early(character)
    hooks.call("dda:portal_storm.finish_early", { actor = character })
end

function M.start_early(character)
    hooks.call("dda:portal_storm.begin_early", { actor = character })
end

function M.stop(character)
    hooks.call("dda:portal_storm.stop", { actor = character })
end

ccb.runtime.handler("portal_storm_debug_early", function(context)
    hooks.call("dda:portal_storm.begin_early", { actor = context.character })
end)
ccb.runtime.handler("portal_storm_debug_start", function(context)
    hooks.call("dda:portal_storm.start", { actor = context.character })
end)
ccb.runtime.handler("portal_storm_debug_stop", function(context)
    hooks.call("dda:portal_storm.stop", { actor = context.character })
end)

return M
