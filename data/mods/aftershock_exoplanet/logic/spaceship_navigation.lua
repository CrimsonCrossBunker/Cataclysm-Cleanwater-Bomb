--- Spaceship navigation, Port Augustmoon, shuttle, and leadership switch hooks.
local ccb = require("ccb")
local services = ccb.services
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")

local function locate_to_global(actor, key, om_sel, om_opts, wsel, wopts)
    local pos = H.locate_position(actor, om_sel, om_opts, wsel, wopts, nil, false)
    if pos then
        H.set_global(key, pos)
    end
    return pos
end

local function populate_landing_pad(actor, search_range)
    local opts = { z = 0, search_range = search_range, random = true }
    locate_to_global(actor, "landing_pad", { terrain = "land_pad_outpost_a1" }, opts,
        { kind = "zone", id = H.safe_id("zone", "ZONE_START_POINT") }, { target_max_radius = 26 })
    locate_to_global(actor, "landing_pad_cargo", { terrain = "land_pad_outpost_a1" }, opts,
        { kind = "terrain", id = H.safe_id("terrain", "t_intermodal_crate_scripted_destination") }, { target_max_radius = 26 })
end

local function populate_port_augustmoon(actor)
    locate_to_global(actor, "Port_augustmoon", { terrain = "augustmoon_docking_arm" }, { z = -9 },
        { kind = "zone", id = H.safe_id("zone", "ZONE_START_POINT") }, { target_max_radius = 30 })
    locate_to_global(actor, "Port_augustmoon_cargo", { terrain = "augustmoon_docking_arm" }, { z = -9 },
        { kind = "terrain", id = H.safe_id("terrain", "t_intermodal_crate_scripted_destination") }, { target_max_radius = 26 })
    locate_to_global(actor, "augustmoon_main_concourse1", { terrain = "augustmoon_main_concourse1" }, { z = -9 }, nil, nil)
    locate_to_global(actor, "augustmoon_main_concourse2", { terrain = "augustmoon_main_concourse2" }, { z = -9 }, nil, nil)
end

local function is_following(actor)
    local snap = H.char_snap(actor)
    return snap ~= nil and snap.npc_state ~= nil and snap.npc_state.following == true
end

local function teleport_actor_to_global(actor, key, opts)
    local pt = H.global_point(key)
    if actor and pt then
        services.relocation.teleport_creature(actor, pt, opts)
    end
end

local function schedule_ship_jump(actor)
    H.abandon_mission(actor, "MISSION_thi_location")
    H.assign_mission(actor, "MISSION_thi_location")
    local s, d = H.global_point("ship"), H.global_point("ship_new")
    if s and d then
        services.world.schedule_location_copy(s, d, services.time.infinite_duration(), "tp_key")
    end
    services.time.reschedule("tp_key", services.time.duration_from_turns(0))
    hooks.schedule(1, "aftershock_exoplanet:spaceship_navigation.ship_teleports", {}, {
        scope = "character",
        actor = actor,
    })
end

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.afs_augustmoon_shuttle_recall",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if not H.near_om_location(p.actor, "afs_landed_shuttle", 4) then
            H.set_global("augustmoon_shuttle_inprogress", 0)
            H.abandon_mission(p.actor, "MISSION_REACH_AUGUSTMOON_SHUTTLE")
            H.run_mapgen_update(H.global_point("landing_site"), { "augustmoon_shuttle_ground_left" })
            return true
        else
            hooks.schedule(10, "aftershock_exoplanet:spaceship_navigation.afs_augustmoon_shuttle_recall", {}, {
                scope = "character",
                actor = p.actor,
            })
            return false
        end
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.afs_augustmoon_to_landing_pad_cargo_tp",
    kind = "action",
    params = { actor = "creature", target_item = "item?" },
    run = function(p)
        local dest = H.global_point("landing_pad_cargo")
        if p.target_item and dest then
            services.relocation.teleport_item(p.target_item, dest)
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.afs_augustmoon_cargo_tp",
    kind = "action",
    params = { actor = "creature", target_item = "item?" },
    run = function(p)
        local dest = H.global_point("Port_augustmoon_cargo")
        if p.target_item and dest then
            services.relocation.teleport_item(p.target_item, dest)
        end
        return true
    end,
}

local function needs_landing_pad_search()
    return H.global_num("searched_landing_pad", 0) ~= 1
end

local function needs_port_augustmoon_search()
    return H.global_num("searched_port_augustmoon", 0) ~= 1
end

local function can_follow_teleport(p)
    return is_following(p.actor)
end

local function can_leadership_switch()
    return services.npcs.count_allies(true) >= 1 and H.global_num("afs_leadership_act", 0) == 1
end

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.afs_find_landing_pad",
    kind = "action",
    params = { actor = "creature?" },
    when = needs_landing_pad_search,
    run = function(p)
        if not needs_landing_pad_search() then
            return false
        end
        populate_landing_pad(p.actor, 380)
        H.set_global("searched_landing_pad", 1)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.afs_find_port_augustmoon",
    kind = "action",
    params = { actor = "creature?" },
    when = needs_port_augustmoon_search,
    run = function(p)
        if not needs_port_augustmoon_search() then
            return false
        end
        populate_port_augustmoon(p.actor)
        H.set_global("searched_port_augustmoon", 1)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.afs_landing_pad_tp",
    kind = "action",
    params = { actor = "creature?" },
    when = can_follow_teleport,
    run = function(p)
        if not can_follow_teleport(p) then
            return false
        end
        teleport_actor_to_global(p.actor, "landing_pad")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.afs_test_augustmoon_tp",
    kind = "action",
    params = { actor = "creature?" },
    when = can_follow_teleport,
    run = function(p)
        if not can_follow_teleport(p) then
            return false
        end
        teleport_actor_to_global(p.actor, "Port_augustmoon")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.afs_leadership_switch",
    kind = "action",
    params = {
        actor = "creature?",
        avatar_death = "table?",
    },
    when = can_leadership_switch,
    run = function(_)
        if not can_leadership_switch() then
            return false
        end
        if services.interaction.confirm(H.tr("You have died.  Continue as one of your followers?")) == true then
            services.npcs.open_control_menu()
            return true
        end
        return false
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.espod_control",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        if p.target then
            services.npcs.open_dialogue(p.target, p.actor)
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.get_augustmoon_kit",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.spawn_item(p.actor, "augustmoon_kit", 1, true, false, nil)
        H.set_var(p.actor, "augustmoon_kit", "yes")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_cleanup",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.transform_pos_radius(H.global_point("ship_new"), 20, "your_ship_stairs_up")
        H.set_global("your_ship_stairs_up", 1)
        H.coord_set_global("ship_new", "z", 1, "-=")
        H.run_mapgen_update(H.global_point("ship_new"), { "your_ship_gear" })
        H.coord_set_global("ship_new", "z", 2, "+=")
        H.run_mapgen_update(H.global_point("ship_new"), { "your_ship_roof" })
        H.run_mapgen_update(H.global_point("ship"), { "your_ship_left" })
        H.coord_set_global("ship", "z", 1, "-=")
        H.run_mapgen_update(H.global_point("ship"), { "your_ship_landing_left" })
        H.run_mapgen_update(H.global_point("ship"), { "your_ship_stairs_retract" })
        H.coord_set_global("ship", "z", 2, "+=")
        H.run_mapgen_update(H.global_point("ship"), { "your_ship_left" })
        H.set_var(p.actor, "ship_new", nil)
        H.set_var(p.actor, "ship", nil)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_ramp",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        if H.at_om_location(p.actor, "high_orbit_salus_4tp") then
            H.msg(H.tr("You cant deploy the ramp while in space."), "neutral")
            return true
        end
        local ramp = H.creature_pos(p.actor)
        if not ramp then
            return true
        end
        if H.global_num("your_ship_ramp_up", 0) == 1 then
            H.transform_pos_radius(ramp, 20, "your_ship_ramp_down")
            local below = services.coords.tripoint_abs_ms(ramp.x or 0, ramp.y or 0, (ramp.z or 0) - 1)
            H.run_mapgen_update(below, { "your_ship_ramp_deployed" })
            H.msg(H.tr("The bay ramp hydraulics whine as the ramp extends downwards."), "neutral")
            H.set_global("your_ship_ramp_up", 0)
        else
            H.run_mapgen_update(ramp, { "your_ship_ramp_closed" })
            local open_bay = H.locate_position(p.actor, nil, nil,
                { kind = "terrain", id = H.safe_id("terrain", "t_open_air_bay") },
                { target_max_radius = 24 })
            if open_bay ~= nil then
                H.msg(H.tr("You must clear all vehicles near the ramp before raising it"), "neutral")
            else
                local below = services.coords.tripoint_abs_ms(ramp.x or 0, ramp.y or 0, (ramp.z or 0) - 1)
                H.run_mapgen_update(below, { "your_ship_ramp_retract" })
                H.msg(H.tr("The ramp rises into position, sealing the bay."), "neutral")
                H.set_global("your_ship_ramp_up", 1)
            end
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_thi_manual_query",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        H.msg(H.tr("Select Destination:"), "neutral")
        local pos = H.creature_pos(p.actor)
        if pos then
            H.set_global("ship", pos)
        end
        H.coord_set_global("ship_new", "z", 0, "=")
        local ship_new = H.global_point("ship_new")
        local dist = (pos and ship_new)
            and math.max(math.abs((pos.x or 0) - (ship_new.x or 0)), math.abs((pos.y or 0) - (ship_new.y or 0)))
            or 0
        local omt = ship_new and ship_new:project_to("omt") or nil
        local terrain_ok = omt ~= nil
            and (services.overmap.matches(omt, "glacial_field") or services.overmap.matches(omt, "field"))
        if ship_new ~= nil and dist >= 190 and terrain_ok then
            H.set_global("ship_can_travel", 1)
        else
            H.set_global("ship_can_travel", 0)
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_tp",
    kind = "action",
    params = {
        actor = "creature?",
        target_pos = "tripoint?",
        target_vehicle = "vehicle?",
        target_zone = "table?",
    },
    run = function(p)
        local origin = p.target_pos or H.creature_pos(p.actor)
        local ship_new = H.global_point("ship_new")
        if not origin or not ship_new then
            return true
        end
        local ox, oy = origin.x or 0, origin.y or 0
        local new_x = ((12 * H.round_half_away((ship_new.x or 0) / 12)) - ox) + (((ox % 24) + 24) % 24 - 12)
        local new_y = ((12 * H.round_half_away((ship_new.y or 0) / 12)) - oy) + (((oy % 24) + 24) % 24 - 12)
        local dest = services.coords.tripoint_abs_ms(ox + new_x, oy + new_y, ship_new.z or 0)
        if p.target_vehicle ~= nil then
            services.vehicles.teleport(p.target_vehicle, dest)
        elseif p.target_zone ~= nil and p.target_zone.token ~= nil then
            local z = p.target_zone
            local dx = (dest.x or 0) - (origin.x or 0)
            local dy = (dest.y or 0) - (origin.y or 0)
            local dz = (dest.z or 0) - (origin.z or 0)
            local s = services.coords.tripoint_abs_ms((z.start.x or 0) + dx, (z.start.y or 0) + dy, (z.start.z or 0) + dz)
            local e = services.coords.tripoint_abs_ms((z["end"].x or 0) + dx, (z["end"].y or 0) + dy, (z["end"].z or 0) + dz)
            services.zones.set_position(z.token, s, e)
        elseif p.actor ~= nil then
            services.relocation.teleport_creature(p.actor, dest, { force = true })
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_ver",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local my_pos = H.creature_pos(p.actor)
        if not my_pos or not p.actor then
            return true
        end
        local my_pos2 = services.coords.tripoint_abs_ms((my_pos.x or 0) + 12, (my_pos.y or 0) + 3, my_pos.z or 0)
        services.relocation.teleport_creature(p.actor, my_pos2)
        services.relocation.teleport_creature(p.actor, my_pos)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_mon",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local pos = H.creature_pos(p.actor)
        if not pos then
            return true
        end
        local mr = services.monsters.nearby(pos, 24, nil)
        for _, m in ipairs((mr.ok and mr.value) or {}) do
            hooks.call("aftershock_exoplanet:spaceship_navigation.ship_tp", { actor = m })
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_npc",
    kind = "action",
    params = { actor = "creature?" },
    run = function(_)
        local nr = services.npcs.loaded()
        for _, entry in ipairs((nr and nr.items) or {}) do
            hooks.call("aftershock_exoplanet:spaceship_navigation.ship_tp", {
                actor = entry.handle or entry,
            })
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_veh",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local pos = H.creature_pos(p.actor)
        if not pos then
            return true
        end
        local ship_z = math.floor(H.coord_get_global("ship", "z"))
        local r = services.vehicles.loaded({ center = pos, radius = 24, z_min = ship_z, z_max = ship_z })
        for _, item in ipairs((r and r.ok and r.value and r.value.items) or {}) do
            hooks.call("aftershock_exoplanet:spaceship_navigation.ship_tp", {
                actor = p.actor,
                target_vehicle = item.handle,
                target_pos = item.position,
            })
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_zone",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local apos = H.creature_pos(p.actor)
        if not apos then
            return true
        end
        local ship_z = math.floor(H.coord_get_global("ship", "z"))
        local r = services.zones.list({ kind = "global", limit = 256 })
        for _, z in ipairs((r and r.ok and r.value and r.value.items) or {}) do
            local zpos = z.start
            if zpos and (zpos.z or 0) == ship_z then
                local dist = math.max(
                    math.abs((apos.x or 0) - (zpos.x or 0)),
                    math.abs((apos.y or 0) - (zpos.y or 0)),
                    math.abs((apos.z or 0) - (zpos.z or 0))
                )
                if dist <= 24 then
                    hooks.call("aftershock_exoplanet:spaceship_navigation.ship_tp", {
                        actor = p.actor,
                        target_zone = { token = z.token, start = z.start, ["end"] = z["end"] },
                        target_pos = zpos,
                    })
                end
            end
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.validate_landing_pad",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if H.global_exists("landing_pad") and H.global_exists("landing_pad_cargo") then
            return true
        else
            H.notice(H.tr("MANUALLY FINDING THE LANDING PAD AS A FALLBACK.  (PRESS SPACE)."))
            populate_landing_pad(p.actor, 1380)
            return false
        end
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.validate_port_augustmoon",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if H.global_exists("Port_augustmoon")
            and H.global_exists("Port_augustmoon_cargo")
            and H.global_exists("augustmoon_main_concourse1")
            and H.global_exists("augustmoon_main_concourse2")
        then
            return true
        else
            H.notice(H.tr("MANUALLY FINDING PORT AUGUSTMOON AS A FALLBACK.  (PRESS SPACE)."))
            populate_port_augustmoon(p.actor)
            return false
        end
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.augustmoon_reroll_vending_machine",
    kind = "action",
    params = { actor = "creature?" },
    run = function(_)
        H.run_mapgen_update(H.global_point("augustmoon_main_concourse1"), { "augustmoon_concourse_vending1" }, "augustmoon_main_concourse1")
        H.run_mapgen_update(H.global_point("augustmoon_main_concourse2"), { "augustmoon_concourse_vending2" }, "augustmoon_main_concourse2")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.afs_spot_spaceport",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if not H.rand_prob(1, 2) then
            return false
        end
        if H.global_exists("know_spaceport") or H.has_mission(p.actor, "MISSION_REACH_SPACEPORT") then
            return false
        end
        if not services.gameplay.environment.is_night() then
            return false
        end
        local snap = H.char_snap(p.actor)
        local cur_w = services.weather.current()
        local w_val = cur_w and cur_w.weather and cur_w.weather.value
        if (snap and snap.senses and snap.senses.can_see ~= false)
            and w_val == "clear"
            and (snap and snap.creature and snap.creature.outside == true)
        then
            H.assign_mission(p.actor, "MISSION_REACH_SPACEPORT")
            H.msg(H.tr("You notice the rocket plumes of three ascending ships in the distance.  There must be a large space port in that direction."), "neutral")
            return true
        end
        return false
    end,
}

hooks.every {
    id = "aftershock_exoplanet:spaceship_navigation.afs_spot_spaceport",
    scope = "character",
    avatar_only = true,
    interval = function(_)
        return math.max(1, math.min(31536000, H.rand_int(28800, 172800)))
    end,
    deact_key = "eoc_deact:afs_spot_spaceport",
    legacy_due_key = "__ccb_recurring_13197468489176971007",
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.afs_land_augustmoon_shuttle",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local snap = H.char_snap(p.actor)
        if snap and snap.creature and snap.creature.outside == true then
            locate_to_global(p.actor, "landing_site", { terrain = "afs_landed_shuttle" },
                { z = 0, search_range = 10, min_distance = 4, random = true }, nil, nil)
            H.notice(H.tr("You see the engine plume of your landing drone shuttle in the distance.  You'll have about four hours to reach it before it leaves."))
            H.assign_mission(p.actor, "MISSION_REACH_AUGUSTMOON_SHUTTLE")
            H.run_mapgen_update(H.global_point("landing_site"), { "augustmoon_shuttle_ground" })
            hooks.schedule(14400, "aftershock_exoplanet:spaceship_navigation.afs_augustmoon_shuttle_recall", {}, {
                scope = "character",
                actor = p.actor,
            })
            return true
        else
            hooks.schedule(10, "aftershock_exoplanet:spaceship_navigation.afs_land_augustmoon_shuttle", {}, {
                scope = "character",
                actor = p.actor,
            })
            return false
        end
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_teleports",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local args = { actor = p.actor }
        hooks.call("aftershock_exoplanet:spaceship_navigation.ship_veh", args)
        hooks.call("aftershock_exoplanet:spaceship_navigation.ship_npc", args)
        hooks.call("aftershock_exoplanet:spaceship_navigation.ship_mon", args)
        hooks.call("aftershock_exoplanet:spaceship_navigation.ship_zone", args)
        hooks.call("aftershock_exoplanet:spaceship_navigation.ship_tp", args)
        hooks.schedule(1, "aftershock_exoplanet:spaceship_navigation.ship_cleanup", {}, {
            scope = "character",
            actor = p.actor,
        })
        hooks.schedule(1, "aftershock_exoplanet:spaceship_navigation.ship_ver", {}, {
            scope = "character",
            actor = p.actor,
        })
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.port_to_landing_pad_tp",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        hooks.call("aftershock_exoplanet:spaceship_navigation.validate_landing_pad", { actor = p.actor })
        local crate_loc = H.locate_position(p.actor, nil, nil,
            { kind = "terrain", id = H.safe_id("terrain", "t_intermodal_crate_scripted_source") },
            { target_max_radius = 24 })
        if crate_loc then
            local mr = services.items.on_map(crate_loc, 0, 0)
            for _, item in ipairs((mr.ok and mr.value) or {}) do
                hooks.call("aftershock_exoplanet:spaceship_navigation.afs_augustmoon_to_landing_pad_cargo_tp", {
                    actor = p.actor,
                    target_item = item,
                })
            end
        end
        local nr = services.npcs.loaded()
        for _, entry in ipairs((nr and nr.items) or {}) do
            hooks.call("aftershock_exoplanet:spaceship_navigation.afs_landing_pad_tp", {
                actor = entry.handle or entry,
            })
        end
        teleport_actor_to_global(p.actor, "landing_pad")
        H.notice(H.tr("An orbital drop in a rackety cargo shuttle preceded by an almost interminable wait within Port Augustmoon customs level leads you to the planetary wastes below.\n\n What passes by the spaceport is nothing but a small radio outpost surrounded by chainlink fencing.  Beyond it, any guarantees of civilization are left behind."))
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.afs_augustmoon_spaceport_tp",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.set_global("augustmoon_shuttle_inprogress", 0)
        hooks.call("aftershock_exoplanet:spaceship_navigation.validate_port_augustmoon", { actor = p.actor })
        hooks.schedule(1, "aftershock_exoplanet:spaceship_navigation.augustmoon_reroll_vending_machine", {}, {
            scope = "character",
            actor = p.actor,
        })
        local crate_loc = H.locate_position(p.actor, nil, nil,
            { kind = "terrain", id = H.safe_id("terrain", "t_intermodal_crate_scripted_source") },
            { target_max_radius = 24 })
        if crate_loc then
            local mr = services.items.on_map(crate_loc, 0, 0)
            for _, item in ipairs((mr.ok and mr.value) or {}) do
                hooks.call("aftershock_exoplanet:spaceship_navigation.afs_augustmoon_cargo_tp", {
                    actor = p.actor,
                    target_item = item,
                })
            end
        end
        local nr = services.npcs.loaded()
        for _, entry in ipairs((nr and nr.items) or {}) do
            hooks.call("aftershock_exoplanet:spaceship_navigation.afs_test_augustmoon_tp", {
                actor = entry.handle or entry,
            })
        end
        H.notice(H.tr("The shuttle's ascent is a little rough, but you're soon on your way to Port Augustmoon."))
        teleport_actor_to_global(p.actor, "Port_augustmoon")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.afs_call_augustmoon_shuttle",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        if H.global_num("augustmoon_shuttle_inprogress", 0) ~= 1 then
            H.consume_item(p.actor, "afs_shuttle_radiobeacon", 1, 0)
            H.notice(H.tr("Order Received: Shuttle inbound to your location."))
            hooks.schedule(1800, "aftershock_exoplanet:spaceship_navigation.afs_land_augustmoon_shuttle", {}, {
                scope = "character",
                actor = p.actor,
            })
            H.set_global("augustmoon_shuttle_inprogress", 1)
            return true
        else
            H.notice(H.tr("WARNING: Cannot schedule landing, shuttle already inbound."))
            return false
        end
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_auto_control",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if p.actor then
            services.characters.adjust(p.actor, { moves = -400 })
        end
        H.add_effect(p.actor, "blind_no_msg", 3)
        local pos = H.creature_pos(p.actor)
        if pos then
            H.set_global("ship", pos)
        end
        if H.global_exists("ship_new") then
            schedule_ship_jump(p.actor)
        else
            H.msg(H.tr("You can only plot a course to an empty field at least 5 map tiles away."), "warning")
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_thi_manual_control",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        if p.actor then
            services.characters.adjust(p.actor, { moves = -400 })
        end
        H.add_effect(p.actor, "blind_no_msg", 3)
        H.coord_set_global("ship_new", "z", 1, "=")
        schedule_ship_jump(p.actor)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_thi_to_salus_orbit",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local pt = H.global_point("salus_4_orbit_pos")
        if not pt then
            local base = H.locate_position(p.actor, { terrain = "high_orbit_salus_4tp" }, { z = -9 }, nil, nil, { dx = 12, dy = 12 }, false)
            if base then
                H.set_global("salus_4_orbit_pos", base)
                pt = base
            end
        end
        if pt then
            H.set_global("ship_new", services.coords.tripoint_abs_ms(pt.x or 0, pt.y or 0, pt.z or 0))
        end
        return hooks.call("aftershock_exoplanet:spaceship_navigation.ship_auto_control", { actor = p.actor })
    end,
}

hooks.define {
    id = "aftershock_exoplanet:spaceship_navigation.ship_thi_to_spaceport",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local pt = H.global_point("salus_old_pad_pos")
        if not pt then
            local base = H.locate_position(p.actor, { terrain = "afs_shuttlepad_salvors_old_pad" }, { z = 0 }, nil, nil, { dx = 12, dy = 12 }, false)
            if base then
                H.set_global("salus_old_pad_pos", base)
                pt = base
            end
        end
        if pt then
            H.set_global("ship_new", services.coords.tripoint_abs_ms(pt.x or 0, pt.y or 0, (pt.z or 0) + 1))
        end
        return hooks.call("aftershock_exoplanet:spaceship_navigation.ship_auto_control", { actor = p.actor })
    end,
}
