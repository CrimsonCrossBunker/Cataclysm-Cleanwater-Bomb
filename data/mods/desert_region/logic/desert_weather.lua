local ccb = require("ccb")
local hooks = require("ccb_hooks")

local services = ccb.services

local function avatar_or_nil()
    if services.characters and services.characters.avatar then
        local ok, av = pcall(services.characters.avatar)
        if ok then
            return av
        end
    end
    return nil
end

local function resolve_actor(p)
    return (p and p.actor) or avatar_or_nil()
end

local function current_weather_id()
    local cur = services.weather.current()
    return cur and cur.weather and cur.weather.value or nil
end

local function is_weather(weather_id)
    return current_weather_id() == weather_id
end

local function wind_speed()
    local w = services.weather.current()
    if not w then
        return 0
    end
    return (w.precise and w.precise.wind_speed_mph) or w.wind_speed_mph or 0
end

local function global_num(key)
    local r = services.variables.get_global_number(key)
    if not r.ok or not r.value or not r.value.exists or r.value.value == nil then
        return 0
    end
    return r.value.value
end

local function rand_int_range(lo, hi)
    local a = math.floor(lo or 0)
    local b = math.floor(hi or 0)
    if a > b then
        a, b = b, a
    end
    return services.random.native_int(a, b)
end

local function valid_id(kind, name)
    local ok, gid = pcall(services.types.id, kind, name)
    if not ok or not gid or not gid:is_valid() then
        return nil
    end
    return gid
end

local function actor_pos(actor)
    if not actor then
        return nil
    end
    local r = services.creatures.snapshot(actor)
    return (r.ok and r.value and r.value.position) or nil
end

local function has_effect(actor, eff_name)
    if not actor then
        return false
    end
    local eg = valid_id("effect", eff_name)
    if not eg then
        return false
    end
    local r = services.effects.has(actor, eg)
    return r.ok and r.value == true
end

local function can_see_outdoors_awake(actor)
    if not actor then
        return false
    end
    local r = services.characters.snapshot(actor)
    if not r.ok or not r.value then
        return false
    end
    local snap = r.value
    local can_see = (not snap.senses) or (snap.senses.can_see ~= false)
    local outside = snap.creature and snap.creature.outside == true
    return can_see and outside and not has_effect(actor, "sleep")
end

local function can_cancel_dust_storm()
    return is_weather("dust_storm")
        or is_weather("early_dust_storm")
        or global_num("cause_dust_storm") == 1
        or global_num("cause_early_dust_storm") == 1
end

local function can_start_early_dust_storm()
    return not (
        is_weather("dust_storm")
        or is_weather("early_dust_storm")
        or global_num("cause_dust_storm") == 1
        or global_num("cause_early_dust_storm") == 1
        or is_weather("portal_storm")
        or is_weather("early_portal_storm")
        or global_num("cause_portal_storm") == 1
        or global_num("cause_early_portal_storm") == 1
    )
end

hooks.define {
    id = "desert_region:desert_weather.dust_smoke",
    kind = "action",
    params = { actor = "creature?" },
    when = function()
        return is_weather("dust_storm")
    end,
    run = function(p)
        if not is_weather("dust_storm") then
            return false
        end
        services.messages.add(services.translate("Dust"), "bad")
        local pos = actor_pos(resolve_actor(p))
        if pos and valid_id("field", "fd_dust_storm") then
            services.gameplay.environment.add_field_area(
                pos,
                "fd_dust_storm",
                { radius = 150, intensity = 3, outdoor_only = true }
            )
        end
        return true
    end,
}

hooks.define {
    id = "desert_region:desert_weather.dust_storm_message",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_see_outdoors_awake(resolve_actor(p))
    end,
    run = function(p)
        if not can_see_outdoors_awake(resolve_actor(p)) then
            return false
        end
        services.messages.add(services.translate("The dust storm has arrived!"), "bad")
        return true
    end,
}

hooks.define {
    id = "desert_region:desert_weather.dust_storm_popup_day_night",
    kind = "action",
    params = { actor = "creature?" },
    when = function()
        return not services.gameplay.environment.is_night()
    end,
    run = function()
        if not services.gameplay.environment.is_night() then
            ccb.presentation.notice(services.translate(
                "You suddenly notice a wall of dust and debris coming your way.  A dust storm is approaching."
            ))
            return true
        end
        ccb.presentation.notice(services.translate(
            "NIGHT You suddenly notice a wall of dust and debris coming your way.  A dust storm is approaching."
        ))
        return false
    end,
}

hooks.define {
    id = "desert_region:desert_weather.dust_storm_warn_day_night",
    kind = "action",
    params = { actor = "creature?" },
    when = function()
        return not services.gameplay.environment.is_night()
    end,
    run = function()
        if not services.gameplay.environment.is_night() then
            services.messages.add(services.snippets.native_random("DUST_STORM_DAY_MESSAGES_1") or "", "neutral")
            return true
        end
        services.messages.add(services.snippets.native_random("DUST_STORM_NIGHT_MESSAGES_1") or "", "neutral")
        return false
    end,
}

hooks.define {
    id = "desert_region:desert_weather.dust_wind",
    kind = "action",
    params = { actor = "creature?" },
    when = function()
        return wind_speed() <= 60 and is_weather("early_dust_storm")
    end,
    run = function()
        local cur_wind = wind_speed()
        if cur_wind > 60 or not is_weather("early_dust_storm") then
            return false
        end
        services.weather.set_windpower(cur_wind + 3)
        services.messages.add(services.translate("WIND"), "bad")
        return true
    end,
}

hooks.define {
    id = "desert_region:desert_weather.dust_wind_strong",
    kind = "action",
    params = { actor = "creature?" },
    when = function()
        return wind_speed() <= 120 and is_weather("dust_storm")
    end,
    run = function()
        local cur_wind = wind_speed()
        if cur_wind > 120 or not is_weather("dust_storm") then
            return false
        end
        services.weather.set_windpower(cur_wind + 4)
        services.messages.add(services.translate("WIND"), "bad")
        return true
    end,
}

hooks.define {
    id = "desert_region:desert_weather.end_dust_storm_message",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_see_outdoors_awake(resolve_actor(p))
    end,
    run = function(p)
        if not can_see_outdoors_awake(resolve_actor(p)) then
            return false
        end
        services.messages.add(services.translate("As suddenly as it began, the dust storm fades."), "good")
        return true
    end,
}

hooks.define {
    id = "desert_region:desert_weather.early_dust_storm_popup",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_see_outdoors_awake(resolve_actor(p))
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not can_see_outdoors_awake(actor) then
            return false
        end
        hooks.call("desert_region:desert_weather.dust_storm_popup_day_night", { actor = actor })
        return true
    end,
}

hooks.define {
    id = "desert_region:desert_weather.dust_storm_warn_can_see_outdoors",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_see_outdoors_awake(resolve_actor(p))
    end,
    run = function(p)
        local actor = resolve_actor(p)
        if not can_see_outdoors_awake(actor) then
            return false
        end
        hooks.call("desert_region:desert_weather.dust_storm_warn_day_night", { actor = actor })
        return true
    end,
}

hooks.define {
    id = "desert_region:desert_weather.cancel_dust_storm",
    kind = "action",
    params = { actor = "creature?" },
    when = can_cancel_dust_storm,
    run = function(p)
        if not can_cancel_dust_storm() then
            return false
        end
        services.variables.set_global("cause_dust_storm", 0)
        services.variables.set_global("cause_early_dust_storm", 0)
        services.weather.request_update()
        hooks.call("desert_region:desert_weather.end_dust_storm_message", { actor = resolve_actor(p) })
        return true
    end,
}

hooks.define {
    id = "desert_region:desert_weather.dust_early_messages",
    kind = "action",
    params = { actor = "creature?" },
    when = function()
        return is_weather("early_dust_storm")
    end,
    run = function(p)
        if not is_weather("early_dust_storm") then
            return false
        end
        hooks.call("desert_region:desert_weather.dust_storm_warn_can_see_outdoors", {
            actor = resolve_actor(p),
        })
        return true
    end,
}

hooks.define {
    id = "desert_region:desert_weather.cause_dust_storm",
    kind = "action",
    params = { actor = "creature?" },
    when = function()
        return not (is_weather("dust_storm") or global_num("cause_dust_storm") == 1)
    end,
    run = function(p)
        if is_weather("dust_storm") or global_num("cause_dust_storm") == 1 then
            return false
        end
        services.variables.set_global("cause_early_dust_storm", 0)
        services.variables.set_global("cause_dust_storm", 1)
        services.weather.request_update()
        local min_len = global_num("ds_min_length")
        local max_len = global_num("ds_max_length")
        hooks.schedule(
            math.max(1, rand_int_range(min_len ~= 0 and min_len or 3600, max_len ~= 0 and max_len or 18000)),
            "desert_region:desert_weather.cancel_dust_storm",
            nil,
            { scope = "world" }
        )
        hooks.call("desert_region:desert_weather.dust_storm_message", { actor = resolve_actor(p) })
        return true
    end,
}

hooks.define {
    id = "desert_region:desert_weather.cause_early_dust_storm",
    kind = "action",
    params = { actor = "creature?", target = "creature|item?" },
    when = can_start_early_dust_storm,
    run = function(p)
        if not can_start_early_dust_storm() then
            return false
        end
        services.variables.set_global("cause_early_dust_storm", 1)
        services.weather.request_update()
        hooks.schedule(
            math.max(1, rand_int_range(300, 1800)),
            "desert_region:desert_weather.cause_dust_storm",
            nil,
            { scope = "world" }
        )
        hooks.call("desert_region:desert_weather.early_dust_storm_popup", { actor = resolve_actor(p) })
        return true
    end,
}

hooks.define {
    id = "desert_region:desert_weather.dust_storm_warn_or_cause_recurring",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        hooks.call("desert_region:desert_weather.cause_early_dust_storm", { actor = resolve_actor(p) })
        return true
    end,
}

hooks.every {
    id = "desert_region:desert_weather.dust_storm_warn_or_cause_recurring",
    scope = "world",
    interval = function()
        local min_woc = global_num("ds_min_woc")
        local max_woc = global_num("ds_max_woc")
        return math.max(1, rand_int_range(min_woc ~= 0 and min_woc or 86400, max_woc ~= 0 and max_woc or 172800))
    end,
    start_key = "eoc_glob_started:EOC_DUST_STORM_WARN_OR_CAUSE_RECURRING",
    deact_key = "eoc_deact:EOC_DUST_STORM_WARN_OR_CAUSE_RECURRING",
}

local function deactivate_unless_weather(weather_id, deact_key)
    return function()
        if not is_weather(weather_id) then
            services.variables.set_global(deact_key, 1)
            return true
        end
        return false
    end
end

hooks.every {
    id = "desert_region:desert_weather.dust_early_messages",
    scope = "world",
    interval = function()
        return rand_int_range(120, 300)
    end,
    start_key = "eoc_glob_started:EOC_DUST_EARLY_MESSAGES",
    deact_key = "eoc_deact:EOC_DUST_EARLY_MESSAGES",
    stop_when = deactivate_unless_weather("early_dust_storm", "eoc_deact:EOC_DUST_EARLY_MESSAGES"),
}

hooks.every {
    id = "desert_region:desert_weather.dust_wind",
    scope = "world",
    interval = function()
        return rand_int_range(10, 30)
    end,
    start_key = "eoc_glob_started:EOC_DUST_WIND",
    deact_key = "eoc_deact:EOC_DUST_WIND",
    stop_when = deactivate_unless_weather("early_dust_storm", "eoc_deact:EOC_DUST_WIND"),
}

hooks.every {
    id = "desert_region:desert_weather.dust_smoke",
    scope = "world",
    interval = function()
        return rand_int_range(10, 30)
    end,
    start_key = "eoc_glob_started:EOC_DUST_SMOKE",
    deact_key = "eoc_deact:EOC_DUST_SMOKE",
    stop_when = deactivate_unless_weather("dust_storm", "eoc_deact:EOC_DUST_SMOKE"),
}

hooks.every {
    id = "desert_region:desert_weather.dust_wind_strong",
    scope = "world",
    interval = function()
        return rand_int_range(10, 30)
    end,
    start_key = "eoc_glob_started:EOC_DUST_WIND_STRONG",
    deact_key = "eoc_deact:EOC_DUST_WIND_STRONG",
    stop_when = deactivate_unless_weather("dust_storm", "eoc_deact:EOC_DUST_WIND_STRONG"),
}

ccb.runtime.handler("item_use_cause_early_dust_storm", function(payload)
    hooks.call("desert_region:desert_weather.cause_early_dust_storm", {
        actor = payload and payload.character or nil,
        target = payload and payload.item or nil,
    })
    return 0
end)
