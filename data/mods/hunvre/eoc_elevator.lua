-- Domain EOC handlers: hunvre / eoc_elevator
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    EOC["EOC_INTERACT_AIRLOCK"] = function(ctx)
    do local _sel = services.targeting.choose_map_square(ctx:expand_text(services.translate("Select point")), nil, false); if _sel then H.set_var("context", nil, ctx, "piratable_tile", _sel) end end
    if (H.pos_terrain_id(H.get_tripoint_var("context", nil, ctx, "piratable_tile")) == "t_airlock_control") then
        H.run_mapgen_update(H.get_tripoint_var("context", nil, ctx, "piratable_tile"), { "open_airlock" })
    else
        services.messages.add(ctx:expand_text(services.translate("ERROR")), "neutral")
    end
    return true
    end

    EOC["EOC_elevator_call_down_start"] = function(ctx)
    H.transform_pos_radius(H.get_tripoint_var("context", nil, ctx, "elevator_platform_check"), 0, "closed_elevator_to_open")
    services.messages.add(ctx:expand_text(services.translate("Works <context_val:elevator_platform_check>")), "neutral")
    services.messages.add(ctx:expand_text(services.translate("The elevator fails to arrive")), "bad")
    return true
    end

    EOC["EOC_elevator_controls"] = function(ctx)
    H.set_var("global", nil, ctx, "elevator_present", 0)
    do local _o = (H.char_snap(H.u(ctx)) or {}).creature.position; if _o then local _pg = services.world.points_nearby(_o, { max_radius = 10 }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "elevator_controls_start", _p); if (H.pos_terrain_id(H.get_tripoint_var("context", nil, ctx, "elevator_controls_start")) == "t_central_elevator") then for _, _eid in ipairs({ "EOC_elevator_state_check" }) do H.run_eoc(_eid, ctx) end; if true then break end end end end end
    if H.u(ctx) then services.characters.open_topic(H.u(ctx), "elevator_controls_start") end
    return true
    end

    EOC["EOC_elevator_controls_call"] = function(ctx)
    do local _o = (H.char_snap(H.u(ctx)) or {}).creature.position; if _o then local _pg = services.world.points_nearby(_o, { max_radius = 15 }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "elevator_platform_check", _p); if (H.pos_terrain_id(H.get_tripoint_var("context", nil, ctx, "elevator_platform_check")) == "t_central_elevator_closed") then for _, _eid in ipairs({ "EOC_elevator_call_down_start" }) do H.run_eoc(_eid, ctx) end; if false then break end end end end end
    return true
    end

    EOC["EOC_elevator_decontamination"] = function(ctx)
    do local _sel = services.targeting.choose_map_square(ctx:expand_text(services.translate("Select point")), nil, false); if _sel then H.set_var("context", nil, ctx, "piratable_tile", _sel) end end
    if (H.pos_terrain_id(H.get_tripoint_var("context", nil, ctx, "piratable_tile")) == "t_airlock_control") then
        H.run_mapgen_update(H.get_tripoint_var("context", nil, ctx, "piratable_tile"), { "open_airlock" })
    else
        services.messages.add(ctx:expand_text(services.translate("ERROR")), "neutral")
    end
    return true
    end

    EOC["EOC_elevator_state_check"] = function(ctx)
    H.set_var("global", nil, ctx, "elevator_present", 1)
    services.messages.add(ctx:expand_text(services.translate("Works <context_val:elevator_controls_start>")), "neutral")
    return true
    end

end
