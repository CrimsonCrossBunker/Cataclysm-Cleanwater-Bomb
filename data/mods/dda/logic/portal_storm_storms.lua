--- Portal storm weather variants, Scarlet Storm, snowstorm, and Makayla / Cat Ears mutators.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.world_portal_helpers")
local services = ccb.services

local SCARLET_WEATHER_IDS = {
    scarlet_storm_1 = true,
    scarlet_storm_2 = true,
    scarlet_storm_3 = true,
    scarlet_storm_4 = true,
    scarlet_storm_5 = true,
}

local function is_outside(actor)
    local s = helpers.char_snap(actor)
    return s ~= nil and s.creature ~= nil and s.creature.outside == true
end

local function abandon_mission(actor, mission_id)
    if not actor then
        return
    end
    local pg = services.missions.active(actor, { limit = 64 })
    for _, entry in ipairs((pg and pg.items) or {}) do
        if entry.id and entry.id.value == mission_id and entry.token then
            services.missions.abandon(actor, entry.token)
            break
        end
    end
end

hooks.define {
    id = "dda:portal_storm.start_scarlet_storm",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.set_global("scarlet_storm_active", 1)
        local base = helpers.find_location(actor, { adj = { dz = 0 }, z_ovr = true })
        local days = services.time.calendar().now.turns_since_cataclysm / 86400
        local offset = (days * 432) + helpers.rand_float(-20200, 20200)
        helpers.set_global("scarlet_storm_offset", offset)
        local ax = math.floor(50400 - offset)
        local bx = math.floor(50400 - offset + 900)
        local z = base and base.z or 0
        helpers.set_global("scarlet_storm_focus_a1", services.coords.tripoint_abs_ms(ax, 1, z))
        helpers.set_global("scarlet_storm_focus_a2", services.coords.tripoint_abs_ms(ax, 1501, z))
        helpers.set_global("scarlet_storm_focus_b1", services.coords.tripoint_abs_ms(bx, 1, z))
        helpers.set_global("scarlet_storm_focus_b2", services.coords.tripoint_abs_ms(bx, 1101, z))
        helpers.set_global("scarlet_storm_direction", 0)
        return true
    end,
}

local SCARLET_DRIFT = {
    [0] = { lo = -48, hi = 48, transitions = { { 1, 60, -1 }, { 1, 60, 1 } } },
    [-1] = { lo = -144, hi = 0, transitions = { { 1, 60, -2 }, { 1, 30, 0 }, { 1, 120, 1 } } },
    [1] = { lo = 0, hi = 144, transitions = { { 1, 60, 2 }, { 1, 30, 0 }, { 1, 120, -1 } } },
    [-2] = { lo = -144, hi = -48, transitions = { { 1, 30, -1 }, { 1, 60, 0 } } },
    [2] = { lo = 48, hi = 144, transitions = { { 1, 30, 1 }, { 1, 60, 0 } } },
}

local SCARLET_FOCUS_KEYS = {
    "scarlet_storm_focus_a1",
    "scarlet_storm_focus_a2",
    "scarlet_storm_focus_b1",
    "scarlet_storm_focus_b2",
}

local function can_scarlet_storm()
    return helpers.global_num("scarlet_storm_active") == 1 and helpers.global_num("scarlet_storm_died") ~= 1
end

hooks.define {
    id = "dda:portal_storm.scarlet_storm",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_scarlet_storm,
    run = function()
        if not can_scarlet_storm() then
            return false
        end
        local dir = helpers.global_num("scarlet_storm_direction")
        local rule = SCARLET_DRIFT[dir]
        for _, key in ipairs(SCARLET_FOCUS_KEYS) do
            local dy = rule and helpers.rand_int(rule.lo, rule.hi) or 0
            local tp = helpers.get_global_tripoint(key)
            if tp then
                helpers.set_global(key, services.coords.tripoint_abs_ms((tp.x or 0) - 144, (tp.y or 0) + dy, tp.z or 0))
            end
        end
        if rule then
            for _, tr in ipairs(rule.transitions) do
                if helpers.prob(tr[1], tr[2]) then
                    helpers.set_global("scarlet_storm_direction", tr[3])
                end
            end
        end
        for _, pair in ipairs({ { "scarlet_storm_focus_a1", "scarlet_storm_focus_a2" }, { "scarlet_storm_focus_b1", "scarlet_storm_focus_b2" } }) do
            local y1 = helpers.coord_get_global(pair[1], "y")
            local y2 = helpers.coord_get_global(pair[2], "y")
            local diff = y1 - y2
            if diff < 1200 or diff > 1900 then
                helpers.coord_set_global(pair[2], "y", y1 + 1500, "=")
            end
        end
        if (services.time.calendar().now.turns_since_cataclysm / 86400) >= 730 then
            helpers.set_global("scarlet_storm_died", 1)
        end
        return true
    end,
}

local function can_scarlet_warning(p)
    local actor = helpers.resolve_actor(p)
    return helpers.global_num("player_saw_scarlet_storm") ~= 1
        and is_outside(actor)
        and SCARLET_WEATHER_IDS[helpers.weather_id()] == true
end

hooks.define {
    id = "dda:portal_storm.scarlet_storm_warning",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_scarlet_warning,
    run = function(p)
        if not can_scarlet_warning(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        local msg = services.snippets.native_random("<scarlet_storm_warning>") or ""
        ccb.presentation.notice(msg)
        services.activities.offer_interruption(msg)
        helpers.set_global("player_saw_scarlet_storm", 1)
        abandon_mission(actor, "MISSION_ROBOFAC_PAT_RECON_13")
        return true
    end,
}

local function can_snowstorm(p)
    return helpers.weather_id() == "snowstorm" and is_outside(helpers.resolve_actor(p))
end

hooks.define {
    id = "dda:portal_storm.snowstorm",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_snowstorm,
    run = function(p)
        if not can_snowstorm(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        if actor then
            services.characters.add_wet(actor, 40)
        end
        return true
    end,
}

local function can_cat_ears(p)
    return not helpers.has_trait(helpers.resolve_actor(p), "FELINE_EARS")
end

hooks.define {
    id = "dda:portal_storm.cat_ears_portal_storm",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_cat_ears,
    run = function(p)
        if not can_cat_ears(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        helpers.msg("It didn't take very long for the ears to be back.", "info", actor)
        helpers.grant_trait(actor, "FELINE_EARS")
        return true
    end,
}

local function set_vitamin_exact(actor, vit_id, amount)
    local gid = helpers.safe_id("vitamin", vit_id)
    if actor and gid then
        services.needs.set_vitamin(actor, gid, math.floor(amount + 0.5))
    end
end

local function can_makayla_mutator(p)
    local actor = helpers.resolve_actor(p)
    return helpers.weather_id() == "portal_storm"
        and helpers.has_trait(actor, "MAKAYLA_MUTATOR")
        and hooks.query("dda:portal_storm.condition_flag_portal_proof", { actor = actor })
        and is_outside(actor)
end

hooks.define {
    id = "dda:portal_storm.makayla_mutator_portal_storm",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_makayla_mutator,
    run = function(p)
        if not can_makayla_mutator(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        helpers.msg("Everything feels fuzzy.", "info", actor)
        set_vitamin_exact(actor, "mutagen_feline", 450)
        set_vitamin_exact(actor, "mutagen", 750)
        hooks.call("dda:portal_storm.cat_ears_portal_storm", { actor = actor })
        return true
    end,
}

ccb.runtime.on("game:game_start", function()
    hooks.call("dda:portal_storm.start_scarlet_storm", {})
end)

helpers.register_world_recurring({
    {
        hook = "dda:portal_storm.makayla_mutator_portal_storm",
        interval = 900,
        start_key = "eoc_glob_started:MAKAYLA_MUTATOR_portal_storm",
        deact_key = "eoc_deact:MAKAYLA_MUTATOR_portal_storm",
        stop_when = function() return helpers.weather_id() ~= "portal_storm" end,
    },
    {
        hook = "dda:portal_storm.scarlet_storm",
        interval = 28800,
        start_key = "eoc_glob_started:EOC_SCARLET_STORM",
        deact_key = "eoc_deact:EOC_SCARLET_STORM",
        stop_when = function() return helpers.global_num("scarlet_storm_died") == 1 end,
    },
    {
        hook = "dda:portal_storm.scarlet_storm_warning",
        interval = 60,
        start_key = "eoc_glob_started:EOC_SCARLET_STORM_WARNING",
        deact_key = "eoc_deact:EOC_SCARLET_STORM_WARNING",
        stop_when = function()
            return helpers.global_num("scarlet_storm_died") == 1 or helpers.global_num("player_saw_scarlet_storm") == 1
        end,
    },
    {
        hook = "dda:portal_storm.snowstorm",
        interval = 6,
        start_key = "eoc_glob_started:snowstorm",
        deact_key = "eoc_deact:snowstorm",
        stop_when = function() return helpers.weather_id() ~= "snowstorm" end,
    },
})
