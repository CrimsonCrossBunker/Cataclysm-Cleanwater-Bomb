-- Domain EOC handlers: aftershock_exoplanet / eoc_spaceship_navigation
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_ship_tp
    local eoc_ship_mon
    local eoc_ship_npc
    local eoc_ship_veh
    local eoc_ship_zone
    local eoc_validate_landing_pad
    local eoc_validate_port_augustmoon
    local eoc_ship_auto_control

    COND["EOC_AFS_AUGUSTMOON_SHUTTLE_RECALL"] = function(ctx)
        return not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "afs_landed_shuttle", 4) end)())
    end

    EOC["EOC_AFS_AUGUSTMOON_SHUTTLE_RECALL"] = function(ctx)
    if not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "afs_landed_shuttle", 4) end)()) then
        H.set_var("global", nil, ctx, "augustmoon_shuttle_inprogress", 0)
        do local _mid = "MISSION_REACH_AUGUSTMOON_SHUTTLE"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.abandon(H.u(ctx), _m.token); break end end end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "landing_site"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "augustmoon_shuttle_ground_left" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    else
        do local _t = math.max(1, 10); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_AUGUSTMOON_SHUTTLE_RECALL", nil) end end
        return false
    end
    end

    EOC["EOC_AFS_AUGUSTMOON_TO_LANDING_PAD_CARGO_TP"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "global", nil, "landing_pad_cargo", nil, H.npc(ctx)) end
    return true
    end

    COND["EOC_AFS_FIND_LANDING_PAD"] = function(ctx)
        return H.global_var_num("searched_landing_pad") ~= 1
    end

    EOC["EOC_AFS_FIND_LANDING_PAD"] = function(ctx)
    if H.global_var_num("searched_landing_pad") ~= 1 then
        H.eoc_loc_var(H.u(ctx), ctx, "global", "landing_pad", { terrain = "land_pad_outpost_a1" }, { z = 0, search_range = 380, random = true }, { kind = "zone", id = H.safe_id("zone", "ZONE_START_POINT") }, { target_max_radius = 26 }, nil, false, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "landing_pad_cargo", { terrain = "land_pad_outpost_a1" }, { z = 0, search_range = 380, random = true }, { kind = "terrain", id = H.safe_id("terrain", "t_intermodal_crate_scripted_destination") }, { target_max_radius = 26 }, nil, false, true, {  }, {  })
        H.set_var("global", nil, ctx, "searched_landing_pad", 1)
        return true
    end
    return false
    end

    COND["EOC_AFS_FIND_PORT_AUGUSTMOON"] = function(ctx)
        return H.global_var_num("searched_port_augustmoon") ~= 1
    end

    EOC["EOC_AFS_FIND_PORT_AUGUSTMOON"] = function(ctx)
    if H.global_var_num("searched_port_augustmoon") ~= 1 then
        H.eoc_loc_var(H.u(ctx), ctx, "global", "Port_augustmoon", { terrain = "augustmoon_docking_arm" }, { z = -9 }, { kind = "zone", id = H.safe_id("zone", "ZONE_START_POINT") }, { target_max_radius = 30 }, nil, false, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "Port_augustmoon_cargo", { terrain = "augustmoon_docking_arm" }, { z = -9 }, { kind = "terrain", id = H.safe_id("terrain", "t_intermodal_crate_scripted_destination") }, { target_max_radius = 26 }, nil, false, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "augustmoon_main_concourse1", { terrain = "augustmoon_main_concourse1" }, { z = -9 }, nil, nil, nil, false, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "augustmoon_main_concourse2", { terrain = "augustmoon_main_concourse2" }, { z = -9 }, nil, nil, nil, false, true, {  }, {  })
        H.set_var("global", nil, ctx, "searched_port_augustmoon", 1)
        return true
    end
    return false
    end

    COND["EOC_AFS_LANDING_PAD_TP"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).npc_state or {}).following == true
    end

    EOC["EOC_AFS_LANDING_PAD_TP"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).npc_state or {}).following == true then
        H.teleport_to_var(ctx, "global", nil, "landing_pad")
        return true
    end
    return false
    end

    COND["EOC_AFS_LEADERSHIP_SWITCH"] = function(ctx)
        return H.npc_allies_global(1) and (H.global_var_num("afs_leadership_act") == 1) and (services.interaction.confirm(ctx:expand_text(services.translate("You have died.  Continue as one of your followers?"))) == true)
    end

    EOC["EOC_AFS_LEADERSHIP_SWITCH"] = function(ctx)
    if H.npc_allies_global(1) and (H.global_var_num("afs_leadership_act") == 1) and (services.interaction.confirm(ctx:expand_text(services.translate("You have died.  Continue as one of your followers?"))) == true) then
        services.npcs.open_control_menu()
        return true
    end
    return false
    end

    COND["EOC_AFS_TEST_AUGUSTMOON_TP"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).npc_state or {}).following == true
    end

    EOC["EOC_AFS_TEST_AUGUSTMOON_TP"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).npc_state or {}).following == true then
        H.teleport_to_var(ctx, "global", nil, "Port_augustmoon")
        return true
    end
    return false
    end

    EOC["EOC_ESPOD_CONTROL"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_GET_AUGUSTMOON_KIT"] = function(ctx)
    H.eoc_spawn_item(H.u(ctx), "augustmoon_kit", 1, true, false, nil)
    H.set_var("actor", H.u(ctx), ctx, "augustmoon_kit", "yes")
    return true
    end

    EOC["EOC_SHIP_CLEANUP"] = function(ctx)
    do local _p, _g = H.get_tripoint_var("global", nil, ctx, "ship_new"), H.safe_id('terrain_furniture_transform', "your_ship_stairs_up"); if _p and _g then services.world.transform_radius(_p, 20, _g, nil) end end
    H.set_var("global", nil, ctx, "your_ship_stairs_up", 1)
    H.coord_set("global", nil, ctx, "ship_new", "z", 1, "-=")
    do local _p = H.get_tripoint_var("global", nil, ctx, "ship_new"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "your_ship_gear" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.coord_set("global", nil, ctx, "ship_new", "z", 2, "+=")
    do local _p = H.get_tripoint_var("global", nil, ctx, "ship_new"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "your_ship_roof" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = H.get_tripoint_var("global", nil, ctx, "ship"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "your_ship_left" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.coord_set("global", nil, ctx, "ship", "z", 1, "-=")
    do local _p = H.get_tripoint_var("global", nil, ctx, "ship"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "your_ship_landing_left" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = H.get_tripoint_var("global", nil, ctx, "ship"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "your_ship_stairs_retract" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.coord_set("global", nil, ctx, "ship", "z", 2, "+=")
    do local _p = H.get_tripoint_var("global", nil, ctx, "ship"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "your_ship_left" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.set_var("actor", H.u(ctx), ctx, "ship_new", nil)
    H.set_var("actor", H.u(ctx), ctx, "ship", nil)
    return true
    end

    EOC["EOC_SHIP_RAMP"] = function(ctx)
    if not (H.char_at_om_location(H.u(ctx), "high_orbit_salus_4tp")) then
        if H.global_var_num("your_ship_ramp_up") == 1 then
            H.eoc_loc_var(H.u(ctx), ctx, "context", "ramp", nil, nil, nil, nil, nil, false, true, {  }, {  })
            do local _p, _g = H.get_tripoint_var("context", nil, ctx, "ramp"), H.safe_id('terrain_furniture_transform', "your_ship_ramp_down"); if _p and _g then services.world.transform_radius(_p, 20, _g, nil) end end
            do local tp = H.get_tripoint_var("context", nil, ctx, "ramp"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + 0 * 1, (tp.z or 0) + -1); H.set_var("context", nil, ctx, "ramp", nt) end end
            do local _p = H.get_tripoint_var("context", nil, ctx, "ramp"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "your_ship_ramp_deployed" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
            services.messages.add(ctx:expand_text(services.translate("The bay ramp hydraulics whine as the ramp extends downwards.")), "neutral")
            H.set_var("global", nil, ctx, "your_ship_ramp_up", 0)
        else
            H.eoc_loc_var(H.u(ctx), ctx, "context", "ramp", nil, nil, nil, nil, nil, false, true, {  }, {  })
            do local _p = H.get_tripoint_var("context", nil, ctx, "ramp"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "your_ship_ramp_closed" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
            H.eoc_loc_var(H.u(ctx), ctx, "context", "find_open", nil, nil, { kind = "terrain", id = H.safe_id("terrain", "t_open_air_bay") }, { target_max_radius = 24 }, nil, false, true, {  }, {  })
            if H.truthy((H.var_exists("context", nil, ctx, "find_open") and 1 or 0)) then
                services.messages.add(ctx:expand_text(services.translate("You must clear all vehicles near the ramp before raising it")), "neutral")
            else
                do local tp = H.get_tripoint_var("context", nil, ctx, "ramp"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + 0 * 1, (tp.z or 0) + -1); H.set_var("context", nil, ctx, "ramp", nt) end end
                do local _p = H.get_tripoint_var("context", nil, ctx, "ramp"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "your_ship_ramp_retract" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
                services.messages.add(ctx:expand_text(services.translate("The ramp rises into position, sealing the bay.")), "neutral")
                H.set_var("global", nil, ctx, "your_ship_ramp_up", 1)
            end
        end
    else
        services.messages.add(ctx:expand_text(services.translate("You cant deploy the ramp while in space.")), "neutral")
    end
    return true
    end

    EOC["EOC_SHIP_THI_MANUAL_QUERY"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Select Destination:")), "neutral")
    H.eoc_loc_var(H.u(ctx), ctx, "global", "ship", nil, nil, nil, nil, nil, false, true, {  }, {  })
    H.coord_set("global", nil, ctx, "ship_new", "z", 0, "=")
    if H.truthy((H.var_exists("global", nil, ctx, "ship_new") and 1 or 0)) and (((function() local p1, p2 = (H.char_snap(H.u(ctx)) or {}).creature.position, H.get_tripoint_var("global", nil, ctx, "ship_new"); if not p1 or not p2 then return 0 end; return math.max(math.abs((p1.x or 0)-(p2.x or 0)), math.abs((p1.y or 0)-(p2.y or 0))) end)()) >= 190) and (((function() local p = H.get_tripoint_var("global", nil, ctx, "ship_new"); return p ~= nil and (services.overmap.matches(p:project_to('omt'), "glacial_field")) end)()) or ((function() local p = H.get_tripoint_var("global", nil, ctx, "ship_new"); return p ~= nil and (services.overmap.matches(p:project_to('omt'), "field")) end)())) then
        H.set_var("global", nil, ctx, "ship_can_travel", 1)
    else
        H.set_var("global", nil, ctx, "ship_can_travel", 0)
    end
    return true
    end

    eoc_ship_tp = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "context", "my_pos", nil, nil, nil, nil, nil, false, true, {  }, {  })
    H.set_var("context", nil, ctx, "new_ship_x", (((12 * H.round_half_away((H.coord_get("global", nil, ctx, "ship_new", "x") / 12))) - H.coord_get("context", nil, ctx, "my_pos", "x")) + ((((H.coord_get("context", nil, ctx, "my_pos", "x") % 24) + 24) % 24) - 12)))
    H.set_var("context", nil, ctx, "new_ship_y", (((12 * H.round_half_away((H.coord_get("global", nil, ctx, "ship_new", "y") / 12))) - H.coord_get("context", nil, ctx, "my_pos", "y")) + ((((H.coord_get("context", nil, ctx, "my_pos", "y") % 24) + 24) % 24) - 12)))
    H.coord_set("context", nil, ctx, "my_pos", "z", H.coord_get("global", nil, ctx, "ship_new", "z"), "=")
    H.coord_set("context", nil, ctx, "my_pos", "x", (ctx:get_number("new_ship_x") or 0), "+=")
    H.coord_set("context", nil, ctx, "my_pos", "y", (ctx:get_number("new_ship_y") or 0), "+=")
    H.teleport_to_var(ctx, "context", nil, "my_pos", { force = true })
    return true
    end
    EOC["EOC_SHIP_TP"] = eoc_ship_tp

    EOC["EOC_SHIP_VER"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "context", "my_pos", nil, nil, nil, nil, nil, false, true, {  }, {  })
    H.eoc_loc_var(H.u(ctx), ctx, "context", "my_pos2", nil, nil, nil, nil, nil, false, true, {  }, {  })
    do local tp = H.get_tripoint_var("context", nil, ctx, "my_pos2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 12 * 1, (tp.y or 0) + 3 * 1, (tp.z or 0) + 0); H.set_var("context", nil, ctx, "my_pos2", nt) end end
    H.teleport_to_var(ctx, "context", nil, "my_pos2")
    H.teleport_to_var(ctx, "context", nil, "my_pos")
    return true
    end

    eoc_ship_mon = function(ctx)
    do local _cs = H.creature_snap(H.u(ctx)); if _cs then local _mr = services.monsters.nearby(_cs.position, 24, nil); for _, _m in ipairs((_mr.ok and _mr.value) or {}) do for _, _eid in ipairs({ "EOC_SHIP_TP" }) do H.run_eoc(_eid, ctx, nil, _m, ctx.u) end end end end
    return true
    end
    EOC["EOC_SHIP_mon"] = eoc_ship_mon

    eoc_ship_npc = function(ctx)
    do local _r = services.npcs.loaded(); for _, _n in ipairs((_r and _r.items) or {}) do for _, _eid in ipairs({ "EOC_SHIP_TP" }) do H.run_eoc(_eid, ctx, nil, _n.handle or _n, ctx.u) end end end
    return true
    end
    EOC["EOC_SHIP_npc"] = eoc_ship_npc

    eoc_ship_veh = function(ctx)
    H.eoc_run_vehicle_eocs(H.u(ctx), ctx, { "EOC_SHIP_TP" }, 24, H.coord_get("global", nil, ctx, "ship", "z"), H.coord_get("global", nil, ctx, "ship", "z"))
    return true
    end
    EOC["EOC_SHIP_veh"] = eoc_ship_veh

    eoc_ship_zone = function(ctx)
    H.eoc_run_fixed_zone_eocs(H.u(ctx), ctx, { "EOC_SHIP_TP" }, 24, H.coord_get("global", nil, ctx, "ship", "z"), H.coord_get("global", nil, ctx, "ship", "z"))
    return true
    end
    EOC["EOC_SHIP_zone"] = eoc_ship_zone

    COND["EOC_VALIDATE_LANDING_PAD"] = function(ctx)
        return H.truthy((H.var_exists("global", nil, ctx, "landing_pad") and 1 or 0)) and H.truthy((H.var_exists("global", nil, ctx, "landing_pad_cargo") and 1 or 0))
    end

    eoc_validate_landing_pad = function(ctx)
    if H.truthy((H.var_exists("global", nil, ctx, "landing_pad") and 1 or 0)) and H.truthy((H.var_exists("global", nil, ctx, "landing_pad_cargo") and 1 or 0)) then
        return true
    else
        ccb.presentation.notice(ctx:expand_text(services.translate("MANUALLY FINDING THE LANDING PAD AS A FALLBACK.  (PRESS SPACE).")))
        H.eoc_loc_var(H.u(ctx), ctx, "global", "landing_pad", { terrain = "land_pad_outpost_a1" }, { z = 0, search_range = 1380, random = true }, { kind = "zone", id = H.safe_id("zone", "ZONE_START_POINT") }, { target_max_radius = 26 }, nil, false, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "landing_pad_cargo", { terrain = "land_pad_outpost_a1" }, { z = 0, search_range = 1380, random = true }, { kind = "terrain", id = H.safe_id("terrain", "t_intermodal_crate_scripted_destination") }, { target_max_radius = 26 }, nil, false, true, {  }, {  })
        return false
    end
    end
    EOC["EOC_VALIDATE_LANDING_PAD"] = eoc_validate_landing_pad

    COND["EOC_VALIDATE_PORT_AUGUSTMOON"] = function(ctx)
        return H.truthy((H.var_exists("global", nil, ctx, "Port_augustmoon") and 1 or 0)) and H.truthy((H.var_exists("global", nil, ctx, "Port_augustmoon_cargo") and 1 or 0)) and H.truthy((H.var_exists("global", nil, ctx, "augustmoon_main_concourse1") and 1 or 0)) and H.truthy((H.var_exists("global", nil, ctx, "augustmoon_main_concourse2") and 1 or 0))
    end

    eoc_validate_port_augustmoon = function(ctx)
    if H.truthy((H.var_exists("global", nil, ctx, "Port_augustmoon") and 1 or 0)) and H.truthy((H.var_exists("global", nil, ctx, "Port_augustmoon_cargo") and 1 or 0)) and H.truthy((H.var_exists("global", nil, ctx, "augustmoon_main_concourse1") and 1 or 0)) and H.truthy((H.var_exists("global", nil, ctx, "augustmoon_main_concourse2") and 1 or 0)) then
        return true
    else
        ccb.presentation.notice(ctx:expand_text(services.translate("MANUALLY FINDING PORT AUGUSTMOON AS A FALLBACK.  (PRESS SPACE).")))
        H.eoc_loc_var(H.u(ctx), ctx, "global", "Port_augustmoon", { terrain = "augustmoon_docking_arm" }, { z = -9 }, { kind = "zone", id = H.safe_id("zone", "ZONE_START_POINT") }, { target_max_radius = 30 }, nil, false, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "Port_augustmoon_cargo", { terrain = "augustmoon_docking_arm" }, { z = -9 }, { kind = "terrain", id = H.safe_id("terrain", "t_intermodal_crate_scripted_destination") }, { target_max_radius = 26 }, nil, false, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "augustmoon_main_concourse1", { terrain = "augustmoon_main_concourse1" }, { z = -9 }, nil, nil, nil, false, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "augustmoon_main_concourse2", { terrain = "augustmoon_main_concourse2" }, { z = -9 }, nil, nil, nil, false, true, {  }, {  })
        return false
    end
    end
    EOC["EOC_VALIDATE_PORT_AUGUSTMOON"] = eoc_validate_port_augustmoon

    EOC["EOC_augustmoon_reroll_vending_machine"] = function(ctx)
    do local _p = H.get_tripoint_var("global", nil, ctx, "augustmoon_main_concourse1"); if _p then local _omt = _p:project_to('omt'); local _om = "augustmoon_main_concourse1"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "augustmoon_concourse_vending1" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = H.get_tripoint_var("global", nil, ctx, "augustmoon_main_concourse2"); if _p then local _omt = _p:project_to('omt'); local _om = "augustmoon_main_concourse2"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "augustmoon_concourse_vending2" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    EOC["_EOC_AFS_AUGUSTMOON_CARGO_TP"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "global", nil, "Port_augustmoon_cargo", nil, H.npc(ctx)) end
    return true
    end

    COND["afs_spot_spaceport"] = function(ctx)
        return (services.random.native_probability(1, (2)) and (not (H.truthy((H.var_exists("global", nil, ctx, "know_spaceport") and 1 or 0)))) and (not (H.char_has_mission(H.u(ctx), "MISSION_REACH_SPACEPORT"))) and (not (not services.gameplay.environment.is_night())) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and ((services.weather.current().weather and services.weather.current().weather.value) == "clear") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) == true
    end

    EOC["afs_spot_spaceport"] = function(ctx)
    if services.random.native_probability(1, (2)) and (not (H.truthy((H.var_exists("global", nil, ctx, "know_spaceport") and 1 or 0)))) and (not (H.char_has_mission(H.u(ctx), "MISSION_REACH_SPACEPORT"))) and (not (not services.gameplay.environment.is_night())) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and ((services.weather.current().weather and services.weather.current().weather.value) == "clear") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        do local _g = H.safe_id('mission', "MISSION_REACH_SPACEPORT"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
        services.messages.add(ctx:expand_text(services.translate("You notice the rocket plumes of three ascending ships in the distance.  There must be a large space port in that direction.")), "neutral")
        return true
    end
    return false
    end

    COND["EOC_AFS_LAND_AUGUSTMOON_SHUTTLE"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true
    end

    EOC["EOC_AFS_LAND_AUGUSTMOON_SHUTTLE"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
        H.eoc_loc_var(H.u(ctx), ctx, "global", "landing_site", { terrain = "afs_landed_shuttle" }, { z = 0, search_range = 10, min_distance = 4, random = true }, nil, nil, nil, false, true, {  }, {  })
        ccb.presentation.notice(ctx:expand_text(services.translate("You see the engine plume of your landing drone shuttle in the distance.  You'll have about four hours to reach it before it leaves.")))
        do local _g = H.safe_id('mission', "MISSION_REACH_AUGUSTMOON_SHUTTLE"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "landing_site"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "augustmoon_shuttle_ground" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _t = math.max(1, 14400); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_AUGUSTMOON_SHUTTLE_RECALL", nil) end end
        return true
    else
        do local _t = math.max(1, 10); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_LAND_AUGUSTMOON_SHUTTLE", nil) end end
        return false
    end
    end

    EOC["EOC_SHIP_TELEPORTS"] = function(ctx)
    eoc_ship_veh(H.sub_ctx(ctx))
    eoc_ship_npc(H.sub_ctx(ctx))
    eoc_ship_mon(H.sub_ctx(ctx))
    eoc_ship_zone(H.sub_ctx(ctx))
    eoc_ship_tp(H.sub_ctx(ctx))
    do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_SHIP_CLEANUP", nil) end end
    do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_SHIP_VER", nil) end end
    return true
    end

    EOC["EOC_PORT_TO_LANDING_PAD_TP"] = function(ctx)
    eoc_validate_landing_pad(H.sub_ctx(ctx))
    H.eoc_loc_var(H.u(ctx), ctx, "context", "crate_loc", nil, nil, { kind = "terrain", id = H.safe_id("terrain", "t_intermodal_crate_scripted_source") }, { target_max_radius = 24 }, nil, false, true, {  }, {  })
    H.eoc_map_run_item_eocs(H.u(ctx), ctx, "all", H.get_tripoint_var("context", nil, ctx, "crate_loc"), 0, 0, nil, nil, { "EOC_AFS_AUGUSTMOON_TO_LANDING_PAD_CARGO_TP" })
    do local _r = services.npcs.loaded(); for _, _n in ipairs((_r and _r.items) or {}) do for _, _eid in ipairs({ "EOC_AFS_LANDING_PAD_TP" }) do H.run_eoc(_eid, ctx, nil, _n.handle or _n, ctx.u) end end end
    H.teleport_to_var(ctx, "global", nil, "landing_pad")
    ccb.presentation.notice(ctx:expand_text(services.translate("An orbital drop in a rackety cargo shuttle preceded by an almost interminable wait within Port Augustmoon customs level leads you to the planetary wastes below.\n\n What passes by the spaceport is nothing but a small radio outpost surrounded by chainlink fencing.  Beyond it, any guarantees of civilization are left behind.")))
    return true
    end

    EOC["EOC_AFS_AUGUSTMOON_SPACEPORT_TP"] = function(ctx)
    H.set_var("global", nil, ctx, "augustmoon_shuttle_inprogress", 0)
    eoc_validate_port_augustmoon(H.sub_ctx(ctx))
    do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_augustmoon_reroll_vending_machine", nil) end end
    H.eoc_loc_var(H.u(ctx), ctx, "context", "crate_loc", nil, nil, { kind = "terrain", id = H.safe_id("terrain", "t_intermodal_crate_scripted_source") }, { target_max_radius = 24 }, nil, false, true, {  }, {  })
    H.eoc_map_run_item_eocs(H.u(ctx), ctx, "all", H.get_tripoint_var("context", nil, ctx, "crate_loc"), 0, 0, nil, nil, { "_EOC_AFS_AUGUSTMOON_CARGO_TP" })
    do local _r = services.npcs.loaded(); for _, _n in ipairs((_r and _r.items) or {}) do for _, _eid in ipairs({ "EOC_AFS_TEST_AUGUSTMOON_TP" }) do H.run_eoc(_eid, ctx, nil, _n.handle or _n, ctx.u) end end end
    ccb.presentation.notice(ctx:expand_text(services.translate("The shuttle's ascent is a little rough, but you're soon on your way to Port Augustmoon.")))
    H.teleport_to_var(ctx, "global", nil, "Port_augustmoon")
    return true
    end

    COND["EOC_AFS_CALL_AUGUSTMOON_SHUTTLE"] = function(ctx)
        return H.global_var_num("augustmoon_shuttle_inprogress") ~= 1
    end

    EOC["EOC_AFS_CALL_AUGUSTMOON_SHUTTLE"] = function(ctx)
    if H.global_var_num("augustmoon_shuttle_inprogress") ~= 1 then
        H.consume_item(H.u(ctx), "afs_shuttle_radiobeacon", 1, 0)
        ccb.presentation.notice(ctx:expand_text(services.translate("Order Received: Shuttle inbound to your location.")))
        do local _t = math.max(1, 1800); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AFS_LAND_AUGUSTMOON_SHUTTLE", nil) end end
        H.set_var("global", nil, ctx, "augustmoon_shuttle_inprogress", 1)
        return true
    else
        ccb.presentation.notice(ctx:expand_text(services.translate("WARNING: Cannot schedule landing, shuttle already inbound.")))
        return false
    end
    end

    eoc_ship_auto_control = function(ctx)
    local _u6 = H.u(ctx)
    if _u6 then services.characters.adjust(_u6, { moves = -math.floor((4) * 100) }) end
    H.eoc_add_effect(H.u(ctx), "blind_no_msg", 3, nil, nil, nil)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "ship", nil, nil, nil, nil, nil, false, true, {  }, {  })
    if H.truthy((H.var_exists("global", nil, ctx, "ship_new") and 1 or 0)) then
        do local _mid = "MISSION_thi_location"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.abandon(H.u(ctx), _m.token); break end end end end
        do local _g = H.safe_id('mission', "MISSION_thi_location"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
        do local _s, _d = H.get_tripoint_var("global", nil, ctx, "ship"), H.get_tripoint_var("global", nil, ctx, "ship_new"); if _s and _d then services.world.schedule_location_copy(_s, _d, services.time.infinite_duration(), "tp_key") end end
        services.time.reschedule("tp_key", services.time.duration_from_turns(0))
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_SHIP_TELEPORTS", nil) end end
    else
        services.messages.add(ctx:expand_text(services.translate("You can only plot a course to an empty field at least 5 map tiles away.")), "warning")
    end
    return true
    end
    EOC["EOC_SHIP_AUTO_CONTROL"] = eoc_ship_auto_control

    EOC["EOC_SHIP_THI_MANUAL_CONTROL"] = function(ctx)
    local _u7 = H.u(ctx)
    if _u7 then services.characters.adjust(_u7, { moves = -math.floor((4) * 100) }) end
    H.eoc_add_effect(H.u(ctx), "blind_no_msg", 3, nil, nil, nil)
    do local _mid = "MISSION_thi_location"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.abandon(H.u(ctx), _m.token); break end end end end
    do local _g = H.safe_id('mission', "MISSION_thi_location"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
    H.coord_set("global", nil, ctx, "ship_new", "z", 1, "=")
    do local _s, _d = H.get_tripoint_var("global", nil, ctx, "ship"), H.get_tripoint_var("global", nil, ctx, "ship_new"); if _s and _d then services.world.schedule_location_copy(_s, _d, services.time.infinite_duration(), "tp_key") end end
    services.time.reschedule("tp_key", services.time.duration_from_turns(0))
    do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_SHIP_TELEPORTS", nil) end end
    return true
    end

    EOC["EOC_SHIP_THI_TO_SALUS_ORBIT"] = function(ctx)
    if H.truthy((H.var_exists("global", nil, ctx, "salus_4_orbit_pos") and 1 or 0)) then
        H.coord_set("global", nil, ctx, "ship_new", "x", H.coord_get("global", nil, ctx, "salus_4_orbit_pos", "x"), "=")
        H.coord_set("global", nil, ctx, "ship_new", "y", H.coord_get("global", nil, ctx, "salus_4_orbit_pos", "y"), "=")
        H.coord_set("global", nil, ctx, "ship_new", "z", H.coord_get("global", nil, ctx, "salus_4_orbit_pos", "z"), "=")
        eoc_ship_auto_control(H.sub_ctx(ctx))
    else
        H.eoc_loc_var(H.u(ctx), ctx, "global", "salus_4_orbit_pos", { terrain = "high_orbit_salus_4tp" }, { z = -9 }, nil, nil, { dx = 12, dy = 12 }, false, true, {  }, {  })
        H.coord_set("global", nil, ctx, "ship_new", "x", H.coord_get("global", nil, ctx, "salus_4_orbit_pos", "x"), "=")
        H.coord_set("global", nil, ctx, "ship_new", "y", H.coord_get("global", nil, ctx, "salus_4_orbit_pos", "y"), "=")
        H.coord_set("global", nil, ctx, "ship_new", "z", H.coord_get("global", nil, ctx, "salus_4_orbit_pos", "z"), "=")
        eoc_ship_auto_control(H.sub_ctx(ctx))
    end
    return true
    end

    EOC["EOC_SHIP_THI_TO_SPACEPORT"] = function(ctx)
    if H.truthy((H.var_exists("global", nil, ctx, "salus_old_pad_pos") and 1 or 0)) then
        H.coord_set("global", nil, ctx, "ship_new", "x", H.coord_get("global", nil, ctx, "salus_old_pad_pos", "x"), "=")
        H.coord_set("global", nil, ctx, "ship_new", "y", H.coord_get("global", nil, ctx, "salus_old_pad_pos", "y"), "=")
        H.coord_set("global", nil, ctx, "ship_new", "z", (H.coord_get("global", nil, ctx, "salus_old_pad_pos", "z") + 1), "=")
        eoc_ship_auto_control(H.sub_ctx(ctx))
    else
        H.eoc_loc_var(H.u(ctx), ctx, "global", "salus_old_pad_pos", { terrain = "afs_shuttlepad_salvors_old_pad" }, { z = 0 }, nil, nil, { dx = 12, dy = 12 }, false, true, {  }, {  })
        H.coord_set("global", nil, ctx, "ship_new", "x", H.coord_get("global", nil, ctx, "salus_old_pad_pos", "x"), "=")
        H.coord_set("global", nil, ctx, "ship_new", "y", H.coord_get("global", nil, ctx, "salus_old_pad_pos", "y"), "=")
        H.coord_set("global", nil, ctx, "ship_new", "z", (H.coord_get("global", nil, ctx, "salus_old_pad_pos", "z") + 1), "=")
        eoc_ship_auto_control(H.sub_ctx(ctx))
    end
    return true
    end

end
