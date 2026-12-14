--- Core portal storm flag queries, weather lifecycle controls, anomalies, and spatial anchors.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.world_portal_helpers")
local services = ccb.services

local function is_driving(actor)
    local s = helpers.char_snap(actor)
    return s ~= nil and s.movement ~= nil and s.movement.driving == true
end

local function is_outside(actor)
    local s = helpers.char_snap(actor)
    return s ~= nil and s.creature ~= nil and s.creature.outside == true
end

local function abandon_active_mission(actor, mission_id)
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

-- Pure protection flag queries (returns true when actor is NOT protected)
local function check_not_worn_flag(p, flag_id)
    local actor = helpers.opt_actor(p) or services.characters.avatar()
    if not actor then
        return true
    end
    return not helpers.has_worn_flag(actor, flag_id)
end

hooks.define {
    id = "dda:portal_storm.condition_flag_dimensional_anchor",
    kind = "query",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        return check_not_worn_flag(p, "DIMENSIONAL_ANCHOR")
    end,
}

hooks.define {
    id = "dda:portal_storm.condition_flag_portal_proof",
    kind = "query",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        return check_not_worn_flag(p, "PORTAL_PROOF")
    end,
}

-- Portal storm severity & duration adjustments
hooks.define {
    id = "dda:portal_storm.portal_expand",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function()
        if helpers.global_num("portal_storm_distance") ~= 0 then
            helpers.set_global("portal_storm_distant_distance", helpers.global_num("portal_storm_distant_distance") + 1)
            helpers.set_global("portal_storm_close_distance", helpers.global_num("portal_storm_close_distance") + 1)
            helpers.set_global("portal_storm_distance", helpers.global_num("portal_storm_distance") + 1)
            return true
        end
        helpers.set_global("portal_storm_distant_distance", 201)
        helpers.set_global("portal_storm_close_distance", 101)
        helpers.set_global("portal_storm_distance", 51)
        return false
    end,
}

hooks.define {
    id = "dda:portal_storm.portal_lengthen",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function()
        local min_len = helpers.global_exists("ps_min_length") and helpers.global_num("ps_min_length") or 7200
        local max_len = helpers.global_exists("ps_max_length") and helpers.global_num("ps_max_length") or 14400
        helpers.set_global("ps_min_length", math.min(14400, min_len + 900))
        helpers.set_global("ps_max_length", math.min(21600, max_len + 900))
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.portal_strengthen",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function()
        helpers.set_global("ps_base_str", math.min(helpers.global_num("ps_base_str") + 1, 8))
        return true
    end,
}

local WORSEN_WEIGHTS = {
    { weight = 1, hook = "dda:portal_storm.portal_strengthen" },
    { weight = 1, hook = "dda:portal_storm.portal_lengthen" },
    { weight = 3, hook = "dda:portal_storm.portal_expand" },
}

hooks.define {
    id = "dda:portal_storm.worsen_portal_storm",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local picked = helpers.weighted_pick(WORSEN_WEIGHTS)
        if picked then
            hooks.call(picked.hook, { actor = helpers.opt_actor(p) })
        end
        return true
    end,
}

local function can_cancel_storm()
    local w = helpers.weather_id()
    return w == "portal_storm"
        or w == "early_portal_storm"
        or helpers.global_num("cause_portal_storm") == 1
        or helpers.global_num("cause_early_portal_storm") == 1
end

hooks.define {
    id = "dda:portal_storm.cancel_portal_storm",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    when = can_cancel_storm,
    run = function(p)
        if not can_cancel_storm() then
            return false
        end
        local actor = helpers.resolve_actor(p)
        helpers.set_global("cause_portal_storm", 0)
        helpers.set_global("cause_early_portal_storm", 0)
        helpers.set_global("portal_dungeon_slow_strength", 0)
        helpers.set_global("portal_dungeon_carry_strength", 0)
        helpers.set_global("portal_dungeon_reflect_strength", 0)
        services.weather.request_update()
        helpers.msg("As suddenly as it began, the portal storm fades.  Reality returns to normal.  Hopefully the scarring is minimal…", "good", actor)
        helpers.set_var(actor, "global_portal_storms_u_witnessed_portal_storm", "yes")
        hooks.call("dda:portal_storm.worsen_portal_storm", { actor = actor })
        hooks.call("dda:portal_storm.dungeon_exit", { actor = actor })
        abandon_active_mission(actor, "MISSION_INVESTIGATE_PORTAL_DUNGEON")
        abandon_active_mission(actor, "MISSION_INVESTIGATE_PORTAL_STORM_CENTER")
        services.time.reschedule("portal_dungeon_entrance", services.time.duration_from_turns(0))
        local count = helpers.var_num(actor, "counter_portal_storm_counter") + 1
        helpers.set_var(actor, "counter_portal_storm_counter", count)
        helpers.set_global("talked_to_storm", 0)
        services.native_events.emit("u_var_changed", { "portal_storm_counter", helpers.var_str(actor, "counter_portal_storm_counter") })
        return true
    end,
}

-- Portal cell imprisonment & return
local CELL_PLACE_NAMES = { "Somewhere", "Nowhere", "Everywhere", "Yesterday", "Tomorrow" }

local function can_portal_cell(p)
    local actor = helpers.resolve_actor(p)
    return helpers.var_num(actor, "in_portal_cell") == 0
        and hooks.query("dda:portal_storm.condition_flag_portal_proof", { actor = actor })
        and not is_driving(actor)
end

hooks.define {
    id = "dda:portal_storm.cell",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    when = can_portal_cell,
    run = function(p)
        if not can_portal_cell(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        local origin = helpers.creature_pos(actor)
        local cell_loc = helpers.find_location(actor, { adj = { dz = 6 }, z_ovr = true })
        local roof_loc = helpers.find_location(actor, { adj = { dz = 7 }, z_ovr = true })
        if origin then
            helpers.set_global("original_loc", origin)
        end
        if cell_loc then
            helpers.set_global("cell_loc", cell_loc)
        end
        if roof_loc then
            helpers.set_global("cell_roof_loc", roof_loc)
        end
        local raw_time = 300 + services.random.native_int(0, 60)
        helpers.set_var(actor, "cell_time", raw_time)
        helpers.set_var(actor, "in_portal_cell", 1)
        local cell_time = math.max(1, math.floor(raw_time ~= 0 and raw_time or 60))
        local revert_dur = services.time.duration_from_turns(cell_time)
        if cell_loc then
            services.world.schedule_location_revert(cell_loc, revert_dur, "")
            helpers.run_mapgen_update(cell_loc, { "portal_cell_cleanup" }, nil, nil, cell_time)
        end
        local pname = services.translate(CELL_PLACE_NAMES[helpers.rand_int(1, #CELL_PLACE_NAMES)])
        helpers.set_global("place_name", pname)
        services.world.override_place_name(pname, revert_dur)
        if roof_loc then
            services.world.schedule_location_revert(roof_loc, revert_dur, "")
            helpers.run_mapgen_update(roof_loc, { "portal_cell_roof" })
        end
        if cell_loc then
            helpers.run_mapgen_update(cell_loc, { "portal_cell" })
        end
        helpers.teleport(actor, helpers.get_global_tripoint("cell_start"))
        hooks.schedule(cell_time, "dda:portal_storm.cell_teleport", { actor = actor })
        helpers.notice("You are trapped in <global_val:place_name>!", actor)
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.cell_teleport",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.set_var(actor, "in_portal_cell", 0)
        helpers.teleport(actor, helpers.get_global_tripoint("original_loc"))
        helpers.notice("You came back.  This time.", actor)
        return true
    end,
}

-- Incorporeal, unstable rift teleport, and stuck teleport loop
local function can_incorporeal(p)
    local actor = helpers.resolve_actor(p)
    return hooks.query("dda:portal_storm.condition_flag_portal_proof", { actor = actor }) and not is_driving(actor)
end

hooks.define {
    id = "dda:portal_storm.portal_incorporeal",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_incorporeal,
    run = function(p)
        if not can_incorporeal(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        ccb.presentation.notice(helpers.expand_text(
            services.translate("You feel stretched, as if part of you was elsewhere.  You are not solid enough to affect matter, and your equipment falls through you."),
            actor
        ))
        helpers.add_effect(actor, "incorporeal", helpers.global_num("ps_str"))
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.portal_teleport_unstable_rift",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    when = can_incorporeal,
    run = function(p)
        if not can_incorporeal(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        local dst = helpers.find_location(actor, { wopts = { min_radius = 30, max_radius = 70 } })
        if dst then
            helpers.set_var(actor, "unstable_teleport", dst)
            helpers.teleport(actor, dst)
        end
        hooks.call("dda:portal_storm.portal_dungeon_punishment", { actor = actor })
        return true
    end,
}

local function can_teleport_stuck(p)
    local actor = helpers.resolve_actor(p)
    return not is_driving(actor)
        and hooks.query("dda:portal_storm.condition_flag_portal_proof", { actor = actor })
        and helpers.global_num("portal_dungeon_level") == 0
end

hooks.define {
    id = "dda:portal_storm.portal_teleport_stuck",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_teleport_stuck,
    run = function(p)
        if not can_teleport_stuck(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        helpers.teleport(actor, helpers.get_tripoint(actor, "stuck_teleport"))
        hooks.schedule(helpers.rand_int(3, 5), "dda:portal_storm.portal_teleport_stuck_loop", { actor = actor })
        return true
    end,
}

-- No `when` on portal_teleport_stuck_loop because trigger includes 3/4 RNG roll.
hooks.define {
    id = "dda:portal_storm.portal_teleport_stuck_loop",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.prob(3, 4) and not is_driving(actor) then
            hooks.call("dda:portal_storm.portal_teleport_stuck", { actor = actor })
            return true
        end
        helpers.sound_at(helpers.get_tripoint(actor, "stuck_teleport"), 80, "alert", "a loud tearing sound.", false)
        return false
    end,
}

hooks.define {
    id = "dda:portal_storm.portal_teleport_stuck_start",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = can_incorporeal,
    run = function(p)
        if not can_incorporeal(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        local pos = helpers.find_location(actor, { wopts = { min_radius = 0, max_radius = 0 } })
        if pos then
            helpers.set_var(actor, "stuck_teleport", pos)
        end
        hooks.call("dda:portal_storm.portal_teleport_stuck", { actor = actor })
        helpers.msg("The moment feels thick, as if it's not quite over.", "bad", actor)
        helpers.set_var(actor, "ire", helpers.var_num(actor, "ire") - 2)
        return true
    end,
}

-- Spatial anchor, AO surface, book far-tp, NL phase goo, NRE recorder, nether glass, mapgen & popup
hooks.define {
    id = "dda:portal_storm.ao_spatial_anchor_tp",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    when = function(p) return not is_driving(helpers.resolve_actor(p)) end,
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if is_driving(actor) then
            return false
        end
        helpers.teleport(actor, helpers.get_tripoint(actor, "AO_ANCHOR"))
        return true
    end,
}

local function schedule_spatial_anchor(actor, lo, hi)
    local pos = helpers.creature_pos(actor)
    if pos then
        helpers.set_var(actor, "AO_ANCHOR", pos)
    end
    hooks.schedule(helpers.rand_int(lo, hi), "dda:portal_storm.ao_spatial_anchor_tp", { actor = actor })
end

hooks.define {
    id = "dda:portal_storm.ao_spatial_anchor",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        schedule_spatial_anchor(helpers.resolve_actor(p), 15, 20)
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.ao_spatial_anchor_slow",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        schedule_spatial_anchor(helpers.resolve_actor(p), 28800, 129600)
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.ao_surface",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.teleport(actor, helpers.find_location(actor, { adj = { dz = 0 }, z_ovr = true }))
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.book_far_tp",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local base = helpers.find_location(actor, { adj = { dz = 0 }, z_ovr = true })
        if base then
            local dst = services.coords.tripoint_abs_ms(
                (base.x or 0) + helpers.rand_int(-40, 40) * 24,
                (base.y or 0) + helpers.rand_int(-40, 40) * 24,
                base.z or 0
            )
            helpers.teleport(actor, dst)
        end
        return true
    end,
}

local function can_nl_phase_goo(p)
    local actor = helpers.opt_actor(p) or services.characters.avatar()
    return actor ~= nil and hooks.query("dda:portal_storm.condition_flag_dimensional_anchor", { actor = actor })
end

hooks.define {
    id = "dda:portal_storm.nl_phase_goo",
    kind = "action",
    params = { actor = "creature?", target = "creature?", spell_level = "number?" },
    returns = "boolean",
    when = can_nl_phase_goo,
    run = function(p)
        if not can_nl_phase_goo(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        helpers.add_effect(actor, "nl_phase_goo", 30)
        helpers.run_inv_items(actor, {
            slot = "worn",
            mode = "all",
            on_item = function(item_handle)
                hooks.call("dda:random_encounters.nl_phase_goo_phased_fault", { actor = actor, target_item = item_handle })
            end,
        })
        return true
    end,
}

local function can_capture_nre(p)
    local actor = helpers.resolve_actor(p)
    return helpers.has_items(actor, "nre_recorder", 0, 1)
        or helpers.has_items(actor, "robofac_mobile_weather_station", 0, 1)
end

hooks.define {
    id = "dda:portal_storm.capture_generic_nre_anomaly",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    returns = "boolean",
    when = can_capture_nre,
    run = function(p)
        if not can_capture_nre(p) then
            return false
        end
        local actor = helpers.resolve_actor(p)
        helpers.set_var(actor, "generic_nre_anomaly", helpers.var_num(actor, "generic_nre_anomaly") + 1)
        helpers.msg("The NRE recorder emits a sharp beep!", "info", actor)
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.mapgen",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local pos = helpers.find_location(actor, { om_sel = "field", om_opts = { z = 0, min_distance = 3 } })
        if pos then
            helpers.set_global("portal_dungeon", pos)
        end
        helpers.notice("You can feel the presence of something nearby, cracked in a way you can't put into words (check mission log for details).", actor)
        local mg = helpers.safe_id("mission", "MISSION_INVESTIGATE_PORTAL_DUNGEON")
        if actor and mg then
            local res = services.missions.reserve(mg)
            if res.ok and res.value and res.value.token then
                services.missions.assign(actor, res.value.token)
            end
        end
        if pos then
            services.world.schedule_location_revert(pos, services.time.duration_from_turns(-1), "portal_dungeon_entrance")
            helpers.run_mapgen_update(pos, { "portal_dungeon_entrance" })
        end
        return true
    end,
}

-- No `when` on popup / nether_glass_lost_tp because eligibility includes RNG rolls.
hooks.define {
    id = "dda:portal_storm.popup",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("dda:portal_storm.condition_flag_portal_proof", { actor = actor })
            and not is_outside(actor)
            and not helpers.has_effect(actor, "sleep")
            and helpers.prob(1, 250) then
            local msg = services.snippets.native_random("PORTAL_STORM_POPUP") or ""
            services.messages.add(msg, "neutral")
            services.activities.offer_interruption(msg)
            return true
        end
        return false
    end,
}

hooks.define {
    id = "dda:portal_storm.nether_glass_lost_tp",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.prob(1, 5) and helpers.at_om_location(actor, "nether_glass_deep") then
            local dst = helpers.find_location(actor, { om_sel = "nether_glass_deep", om_opts = { z = -10, min_distance = 3 } })
            if dst then
                helpers.set_global("glass_place", dst)
                helpers.teleport(actor, dst, { force = true })
            end
            return true
        end
        return false
    end,
}

hooks.define {
    id = "dda:portal_storm.nether_glass_no_map",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function()
        services.world.override_place_name(helpers.global_str("place_name", "lost level"), services.time.duration_from_turns(10))
        return true
    end,
}

hooks.define {
    id = "dda:portal_storm.dimension_clear_test",
    kind = "action",
    params = { actor = "creature?" },
    returns = "boolean",
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local ir = services.interaction.input_text(helpers.expand_text("clear the dimension named:", actor), { default = "" })
        if ir and ir.accepted then
            helpers.set_var(actor, "target_dimension", ir.value)
        end
        services.gameplay.environment.clear_saved_dimension(helpers.var_str(actor, "target_dimension"))
        helpers.notice("if dimension with ID <u_val:target_dimension> existed, it doesn't anymore.", actor)
        return true
    end,
}
