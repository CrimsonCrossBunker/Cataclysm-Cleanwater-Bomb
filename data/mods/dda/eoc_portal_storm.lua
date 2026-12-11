-- Domain EOC handlers: dda / eoc_portal_storm
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_ls_roll_for_string_dimension_encounter
    local eoc_portal_dependent_acceptance_timer
    local eoc_portal_dependent_dungeon_reward
    local eoc_portal_dependent_dungeon_reward_5
    local eoc_portal_dependent_messages_bad_awake
    local eoc_portal_dungeon_punishment
    local eoc_worsen_portal_storm
    local eoc_cat_ears_portal_storm
    local eoc_portal_dependent_dungeon
    local eoc_portal_dungeon_reward
    local eoc_portal_storm_dungeon_exit
    local eoc_portal_teleport_stuck

    COND["EOC_AO_SPATIAL_ANCHOR_TP"] = function(ctx)
        return not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)
    end

    EOC["EOC_AO_SPATIAL_ANCHOR_TP"] = function(ctx)
    if not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true) then
        H.teleport_to_var(ctx, "actor", H.u(ctx), "AO_ANCHOR")
        return true
    end
    return false
    end

    EOC["EOC_AO_SURFACE"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "context", "surface", nil, nil, nil, nil, { dz = 0 }, true, true, {  }, {  })
    H.teleport_to_var(ctx, "context", nil, "surface")
    return true
    end

    EOC["EOC_BOOK_FAR_TP"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "context", "tp_loc", nil, nil, nil, nil, { dz = 0 }, true, true, {  }, {  })
    do local tp = H.get_tripoint_var("context", nil, ctx, "tp_loc"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + math.floor(services.random.native_int(-40, 40)) * 24, (tp.y or 0) + math.floor(services.random.native_int(-40, 40)) * 24, (tp.z or 0) + 0); H.set_var("context", nil, ctx, "tp_loc", nt) end end
    H.teleport_to_var(ctx, "context", nil, "tp_loc")
    return true
    end

    COND["EOC_INNER_CABINS_INTERSTICE_COUNTER"] = function(ctx)
        return services.gameplay.environment.dimension() == "inner_cabins"
    end

    EOC["EOC_INNER_CABINS_INTERSTICE_COUNTER"] = function(ctx)
    if services.gameplay.environment.dimension() == "inner_cabins" then
        do local _t = math.max(1, H.rand_int(60, 120)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_INTERSTICE_COUNTER", nil) end end
        H.set_var("global", nil, ctx, "previous_interstice_counter", H.global_var_num("interstice_counter"))
        if ((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-8) then
            if services.random.native_probability(1, (500)) then
                H.set_var("global", nil, ctx, "interstice_counter", (H.global_var_num("interstice_counter")) - (10))
            end
        else
            if services.random.native_probability(1, (500)) then
                H.set_var("global", nil, ctx, "interstice_counter", (H.global_var_num("interstice_counter")) + (1))
            end
        end
        if H.global_var_num("interstice_counter") < 100 then
            H.set_var("global", nil, ctx, "interstice_counter", 100)
        end
        if ((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-8) then
            H.lose_trait(H.u(ctx), "INTERSTICE_SHRINKING")
            do local _g = H.safe_id('mutation', "INTERSTICE_GROWING"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            if services.random.native_probability(1, (H.global_var_num("interstice_counter"))) then
                services.messages.add((services.snippets.native_random("<inner_cabins_interstice_snippet>") or ''), "info")
                do local _g = H.safe_id('mutation_category', "INTERSTICE"); if H.u(ctx) and _g then services.mutations.mutate_category(H.u(ctx), _g, false, false) end end
            end
        else
            H.lose_trait(H.u(ctx), "INTERSTICE_GROWING")
            do local _g = H.safe_id('mutation', "INTERSTICE_SHRINKING"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("A thought passes through your mind:  after all that, are you still you?")), "neutral")
        H.lose_trait(H.u(ctx), "INTERSTICE_GROWING")
        H.lose_trait(H.u(ctx), "INTERSTICE_SHRINKING")
        return false
    end
    end

    COND["EOC_INNER_CABINS_UPDATE_EXIT_11"] = function(ctx)
        return services.gameplay.environment.dimension() == "inner_cabins"
    end

    EOC["EOC_INNER_CABINS_UPDATE_EXIT_11"] = function(ctx)
    if services.gameplay.environment.dimension() == "inner_cabins" then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "inner_cabins_void_exit"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "inner_cabins_void_exit_11" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        ccb.presentation.notice(ctx:expand_text(services.translate("Something causes you to stop and reflect.  This place seems exactly the same, today.  You almost wish it didn't.")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Something causes you to stop and reflect.  This place seems exactly the same, today.  You almost wish it didn't.")))
        return true
    end
    return false
    end

    EOC["EOC_LIXA_personal_computer"] = function(ctx)
    if H.u(ctx) then services.characters.open_topic(H.u(ctx), "LIXA_personal_computer_main") end
    return true
    end

    EOC["EOC_LS_Bridge_control_deadend_1_Passcode0"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_Bridge_control_deadend_1_extend" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do
        local switch_val = services.random.native_float(1, 1)
        if switch_val == 1 then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_LS_deadend_1_room0" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
    end
    return true
    end

    EOC["EOC_LS_Bridge_control_deadend_1_Passcode1"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_Bridge_control_deadend_1_extend" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do
        local switch_val = services.random.native_float(1, 1)
        if switch_val == 1 then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_LS_deadend_1_room1" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
    end
    return true
    end

    EOC["EOC_LS_Bridge_control_deadend_1_Passcode2"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_Bridge_control_deadend_1_extend" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do
        local switch_val = services.random.native_float(1, 1)
        if switch_val == 1 then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_LS_deadend_1_room2" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
    end
    return true
    end

    EOC["EOC_LS_Bridge_control_deadend_1_Passcode3"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_Bridge_control_deadend_1_extend" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do
        local switch_val = services.random.native_float(1, 1)
        if switch_val == 1 then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_LS_deadend_1_room3" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
    end
    return true
    end

    EOC["EOC_LS_Computer"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_LS_Lock"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_LS_Lock" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    EOC["EOC_LS_Passcode_Generator"] = function(ctx)
    do
        local switch_val = H.global_var_num("LS_Passcode_Selector")
        if switch_val == 0 then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_LS_Passcode_Generator_0" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        elseif switch_val == 1 then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_LS_Passcode_Generator_1" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        elseif switch_val == 2 then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_LS_Passcode_Generator_2" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        elseif switch_val == 3 then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_LS_Passcode_Generator_3" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
    end
    return true
    end

    EOC["EOC_LS_Passcode_Randomize"] = function(ctx)
    H.set_var("global", nil, ctx, "LS_Passcode_Selector", services.random.native_float(1, 3))
    return true
    end

    EOC["EOC_LS_Passcode_Selector"] = function(ctx)
    if (H.global_var_num("LS_Passcode_Selector") == 3) and (H.char_has_trait(H.u(ctx), "LS_Passcode_3") == 1) then
        H.set_var("global", nil, ctx, "LS_Passcode_Selector", (H.global_var_num("LS_Passcode_Selector")) - (1))
    end
    if (H.global_var_num("LS_Passcode_Selector") == 2) and (H.char_has_trait(H.u(ctx), "LS_Passcode_2") == 1) then
        H.set_var("global", nil, ctx, "LS_Passcode_Selector", (H.global_var_num("LS_Passcode_Selector")) - (1))
    end
    if (H.global_var_num("LS_Passcode_Selector") == 1) and (H.char_has_trait(H.u(ctx), "LS_Passcode_1") == 1) then
        H.set_var("global", nil, ctx, "LS_Passcode_Selector", (H.global_var_num("LS_Passcode_Selector")) - (1))
    end
    return true
    end

    COND["EOC_LS_ROLL_FOR_STRING_DIMENSION_ENCOUNTER"] = function(ctx)
        return (services.random.native_probability(1, (5)) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "ls_used_holographic_shard", ""))))) == true
    end

    eoc_ls_roll_for_string_dimension_encounter = function(ctx)
    if services.random.native_probability(1, (5)) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "ls_used_holographic_shard", "")))) then
        H.eoc_loc_var(H.u(ctx), ctx, "global", "LS_STRING_DIMENSION_ENCOUNTER_LOC", { terrain = "labyrinth_hall" }, { special = H.safe_id('overmap_special', "labyrinthine_structure"), search_range = 20, min_distance = 5, random = true }, nil, nil, nil, false, true, {  }, {  })
        do local _p = H.get_tripoint_var("global", nil, ctx, "LS_STRING_DIMENSION_ENCOUNTER_LOC"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "labyrinth_nl_string_dimension_encounter" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end
    EOC["EOC_LS_ROLL_FOR_STRING_DIMENSION_ENCOUNTER"] = eoc_ls_roll_for_string_dimension_encounter

    EOC["EOC_LS_SAFEHOUSE_UPDATE_AUTODOC_OBELISK"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "LS_SAFEHOUSE_1", { terrain = "labyrinth_safehouse" }, nil, nil, nil, nil, false, true, {  }, {  })
    do local _p = H.get_tripoint_var("global", nil, ctx, "LS_SAFEHOUSE_1"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "labyrinth_safehouse_autodoc_obelisk" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.set_var("global", nil, ctx, "nl_autodoc_obelisk_placed", 1)
    return true
    end

    EOC["EOC_LS_SAFEHOUSE_UPDATE_BOILER"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "LS_SAFEHOUSE_1", { terrain = "labyrinth_safehouse" }, nil, nil, nil, nil, false, true, {  }, {  })
    do local _p = H.get_tripoint_var("global", nil, ctx, "LS_SAFEHOUSE_1"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "labyrinth_safehouse_boiler" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.set_var("global", nil, ctx, "nl_boiler_placed", 1)
    return true
    end

    EOC["EOC_LS_SAFEHOUSE_UPDATE_LIVING_SPACE_1_OBELISK"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "LS_SAFEHOUSE_1", { terrain = "labyrinth_safehouse" }, nil, nil, nil, nil, false, true, {  }, {  })
    do local _p = H.get_tripoint_var("global", nil, ctx, "LS_SAFEHOUSE_1"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "labyrinth_safehouse_living_space_1_obelisk" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.set_var("global", nil, ctx, "nl_living_space_1_obelisk_placed", 1)
    return true
    end

    EOC["EOC_LS_SAFEHOUSE_UPDATE_UTILITY_SPACE_OBELISK"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "LS_SAFEHOUSE_1", { terrain = "labyrinth_safehouse" }, nil, nil, nil, nil, false, true, {  }, {  })
    do local _p = H.get_tripoint_var("global", nil, ctx, "LS_SAFEHOUSE_1"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "labyrinth_safehouse_utility_space_obelisk" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.set_var("global", nil, ctx, "nl_utility_space_obelisk_placed", 1)
    return true
    end

    COND["EOC_LS_SAFEHOUSE_WATER_COOLER_REFILL_CHECK"] = function(ctx)
        return (H.var_num(H.u(ctx), "nl_safehouse_water_stock") < 5) and ((services.gameplay.environment.dimension() == "netherum_labyrinth") or (services.gameplay.environment.dimension() == "netherum_labyrinth_safehouse"))
    end

    EOC["EOC_LS_SAFEHOUSE_WATER_COOLER_REFILL_CHECK"] = function(ctx)
    if (H.var_num(H.u(ctx), "nl_safehouse_water_stock") < 5) and ((services.gameplay.environment.dimension() == "netherum_labyrinth") or (services.gameplay.environment.dimension() == "netherum_labyrinth_safehouse")) then
        H.set_var("actor", H.u(ctx), ctx, "nl_safehouse_water_stock", (H.var_num(H.u(ctx), "nl_safehouse_water_stock")) + (1))
        if services.gameplay.environment.dimension() == "netherum_labyrinth_safehouse" then
            services.messages.add(ctx:expand_text(services.translate("You hear water bubbling.")), "neutral")
        end
        do local _t = math.max(1, 64800); if services.characters then ccb.tasks.after(_t, "eoc:EOC_LS_SAFEHOUSE_WATER_COOLER_REFILL_CHECK", nil) end end
        return true
    else
        do local _t = math.max(1, 64800); if services.characters then ccb.tasks.after(_t, "eoc:EOC_LS_SAFEHOUSE_WATER_COOLER_REFILL_CHECK", nil) end end
        return false
    end
    end

    EOC["EOC_LS_SD_enter_tunnel"] = function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You smell something acrid, then your mind reels - you suddenly find yourself standing upon a landscape, yourself and it completely flat.  You try to find your footing.")))
    do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth", { npc_travel_radius = 0, npc_travel_filter = "none" })
        if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Zwoink.")), 'good') end
        if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("Nope!")), 'bad') end
    end
    H.eoc_loc_var(H.u(ctx), ctx, "context", "string_dimension_tunnel", { terrain = "labyrinth_string_dimension_tunnel_start" }, { special = H.safe_id('overmap_special', "labyrinth_string_dimension_tunnel") }, { kind = "furniture", id = H.safe_id("furniture", "f_exodii_lamp_string_warped") }, { target_max_radius = 24 }, nil, false, true, {  }, {  })
    H.teleport_to_var(ctx, "context", nil, "string_dimension_tunnel")
    return true
    end

    EOC["EOC_LS_Unlock"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_LS_Unlock" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    EOC["EOC_PORTAL_DEPENDENT_ACCEPTANCE_1"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You suddenly feel a weight you didn't know you had on you, being lifted away.")), "good")
    local _a17 = H.u(ctx)
    if _a17 then services.characters.adjust(_a17, { pain = math.floor(-(5)) }) end
    return true
    end

    EOC["EOC_PORTAL_DEPENDENT_ACCEPTANCE_2"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You suddenly feel wakeful and energized, as if something that was slowing you down is now gone.")), "good")
    H.set_char_val_extra(H.u(ctx), "sleepiness", 20, "-=")
    H.set_char_val_extra(H.u(ctx), "stamina", 20, "+=")
    return true
    end

    EOC["EOC_PORTAL_DEPENDENT_ACCEPTANCE_3"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You suddenly feel as if invisible shackles are being lifted away…")), "good")
    do local _g = H.safe_id('morale', "morale_feeling_good"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 20, 40, { duration = services.time.duration_from_turns(3600), decay_start = services.time.duration_from_turns(3600) }) end end
    return true
    end

    COND["EOC_PORTAL_DEPENDENT_ACCEPTANCE_4"] = function(ctx)
        return ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "near_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm")
    end

    EOC["EOC_PORTAL_DEPENDENT_ACCEPTANCE_4"] = function(ctx)
    if ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "near_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") then
        if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
            services.messages.add(ctx:expand_text(services.translate("You suddenly feel a profound sense of belonging take root inside you, spreading throughout your body.  It fades quickly, but something warm remains…")), "good")
            do local _g = H.safe_id('mutation', "REALITY_GRASP"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        else
            services.messages.add(ctx:expand_text(services.translate("You suddenly feel a profound sense of belonging take root inside you, but then abruptly grow cold.  You reach out for it, but it's gone now, taken away by the indoors.  You long for the sky…")), "warning")
        end
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_ACCEPTANCE_TIMER"] = function(ctx)
        return (services.time.calendar().now.turns_since_cataclysm / 86400) >= 60
    end

    eoc_portal_dependent_acceptance_timer = function(ctx)
    if (services.time.calendar().now.turns_since_cataclysm / 86400) >= 60 then
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_ACCEPTANCE_1"); table.insert(_wts, math.max(0, 4))
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_ACCEPTANCE_2"); table.insert(_wts, math.max(0, 3))
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_ACCEPTANCE_3"); table.insert(_wts, math.max(0, 2))
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_ACCEPTANCE_4"); table.insert(_wts, math.max(0, 1))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return true
    else
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_ACCEPTANCE_1"); table.insert(_wts, math.max(0, 2))
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_ACCEPTANCE_2"); table.insert(_wts, math.max(0, 1))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return false
    end
    end
    EOC["EOC_PORTAL_DEPENDENT_ACCEPTANCE_TIMER"] = eoc_portal_dependent_acceptance_timer

    COND["EOC_PORTAL_DEPENDENT_DAMAGE_CONSTANT"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_DAMAGE_CONSTANT"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add(ctx:expand_text(services.translate("Your vision suddenly fills with cold sparks.  You feel so alone…")), "bad")
        H.eoc_add_effect(H.u(ctx), "pd_rejection", 900, nil, 2, nil)
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_DOWNED"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_DOWNED"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add(ctx:expand_text(services.translate("Gravity suddenly exerts immense pressure, forcing you to the ground!")), "bad")
        H.eoc_add_effect(H.u(ctx), "downed", 1, nil, nil, nil)
        return true
    end
    return false
    end

    eoc_portal_dependent_dungeon_reward = function(ctx)
    do
        local switch_val = H.global_var_num("portal_dungeon_level")
        if switch_val == 0 then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_0"); table.insert(_wts, math.max(0, 16))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_1"); table.insert(_wts, math.max(0, 3))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_2"); table.insert(_wts, math.max(0, 1))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        elseif switch_val == 1 then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_0"); table.insert(_wts, math.max(0, 6))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_1"); table.insert(_wts, math.max(0, 12))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_2"); table.insert(_wts, math.max(0, 2))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        elseif switch_val == 2 then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_0"); table.insert(_wts, math.max(0, 1))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_1"); table.insert(_wts, math.max(0, 5))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_2"); table.insert(_wts, math.max(0, 12))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_3"); table.insert(_wts, math.max(0, 2))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        elseif switch_val == 3 then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_1"); table.insert(_wts, math.max(0, 2))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_2"); table.insert(_wts, math.max(0, 5))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_3"); table.insert(_wts, math.max(0, 12))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_4"); table.insert(_wts, math.max(0, 1))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        elseif switch_val == 4 then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_2"); table.insert(_wts, math.max(0, 2))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_3"); table.insert(_wts, math.max(0, 6))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_4"); table.insert(_wts, math.max(0, 12))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        end
    end
    return true
    end
    EOC["EOC_PORTAL_DEPENDENT_DUNGEON_REWARD"] = eoc_portal_dependent_dungeon_reward

    EOC["EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_0"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You feel invigorated by what you just experienced, so…  What is this feeling of regret for leaving that place?")), "good")
    do local _g = H.safe_id('morale', "morale_feeling_good"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 20, 40, { duration = services.time.duration_from_turns(7200), decay_start = services.time.duration_from_turns(3600) }) end end
    return true
    end

    EOC["EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_1"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You feel like the shackles of your body are loosening a little.  The world seems to accept your distorted presence for now.  You wonder if what you currently feel would have been greater if only you had gone deeper…")), "good")
    do local _g = H.safe_id('morale', "morale_feeling_good"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 20, 40, { duration = services.time.duration_from_turns(10800), decay_start = services.time.duration_from_turns(4800) }) end end
    H.eoc_add_effect(H.u(ctx), "pd_strengthened_reality", 172800, nil, nil, nil)
    return true
    end

    EOC["EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_2"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You suddenly feel in calm, your body a little faster, and your surroundings less hostile than what you remember.  Before this new sensation passes away though, you hear a little voice in your head saying \"deeper…\"")), "good")
    do local _g = H.safe_id('morale', "morale_feeling_good"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 20, 40, { duration = services.time.duration_from_turns(14400), decay_start = services.time.duration_from_turns(6000) }) end end
    H.eoc_add_effect(H.u(ctx), "pd_strengthened_reality", 432000, nil, 2, nil)
    return true
    end

    EOC["EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_3"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You return to your reality with a sense of ecstasy, your body feels great, your shackles have come loose and you feel powerful because of it.  But you can feel it, this exhilarating feeling is only the beginning, you need to go deeper…")), "good")
    do local _g = H.safe_id('morale', "morale_feeling_good"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 25, 40, { duration = services.time.duration_from_turns(15600), decay_start = services.time.duration_from_turns(7200) }) end end
    H.eoc_add_effect(H.u(ctx), "pd_strengthened_reality", 691200, nil, 3, nil)
    return true
    end

    EOC["EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_4"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You feel in communion with the world around you, the world is no longer rejecting you, at least for now, YOU are rejecting IT.  Your whole body craves for what you could have gained if only you had gone a little deeper…")), "good")
    do local _g = H.safe_id('morale', "morale_feeling_good"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 25, 40, { duration = services.time.duration_from_turns(16800), decay_start = services.time.duration_from_turns(8400) }) end end
    H.eoc_add_effect(H.u(ctx), "pd_strengthened_reality", 950400, nil, 4, nil)
    return true
    end

    eoc_portal_dependent_dungeon_reward_5 = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "REALITY_GRASP") == 1) then
        services.messages.add(ctx:expand_text(services.translate("You suddenly feel a profound sense of belonging take root inside you, spreading throughout your body.  It fades quickly, but something warm remains…")), "good")
        do local _g = H.safe_id('mutation', "REALITY_GRASP"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    else
        services.messages.add(ctx:expand_text(services.translate("You suddenly feel a profound sense of belonging take root inside you, temporally amplifying your grasp of reality.  For some time you will be the master of your surroundings.")), "good")
        H.eoc_add_effect(H.u(ctx), "pd_strengthened_reality", 1209600, nil, 4, nil)
    end
    do local _g = H.safe_id('morale', "morale_feeling_good"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 30, 60, { duration = services.time.duration_from_turns(18000), decay_start = services.time.duration_from_turns(9000) }) end end
    return true
    end
    EOC["EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_5"] = eoc_portal_dependent_dungeon_reward_5

    COND["EOC_PORTAL_DEPENDENT_EFFECTS_ACCEPTANCE"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "PORTAL_DEPENDENT") == 1) and (((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or (((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm") and services.random.native_probability((5), (10))) or (((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") and services.random.native_probability((6), (10))) or (((services.weather.current().weather and services.weather.current().weather.value) == "near_portal_storm") and services.random.native_probability((8), (10))) or ((H.has_effect(H.u(ctx), "pd_strengthened_reality")) and services.random.native_probability((1), (10)))) and (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true))) == true
    end

    EOC["EOC_PORTAL_DEPENDENT_EFFECTS_ACCEPTANCE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PORTAL_DEPENDENT") == 1) and (((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or (((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm") and services.random.native_probability((5), (10))) or (((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") and services.random.native_probability((6), (10))) or (((services.weather.current().weather and services.weather.current().weather.value) == "near_portal_storm") and services.random.native_probability((8), (10))) or ((H.has_effect(H.u(ctx), "pd_strengthened_reality")) and services.random.native_probability((1), (10)))) and (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) then
        if H.global_var_num("ps_str") > 4 then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_MESSAGES_GOOD"); table.insert(_wts, math.max(0, 10))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_MORALE_GOOD"); table.insert(_wts, math.max(0, 6))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_FOCUS_GOOD"); table.insert(_wts, math.max(0, 3))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_ACCEPTANCE"); table.insert(_wts, math.max(0, 1))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        else
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_MESSAGES_GOOD"); table.insert(_wts, math.max(0, 10))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_MORALE_GOOD"); table.insert(_wts, math.max(0, 5))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_FOCUS_GOOD"); table.insert(_wts, math.max(0, 2))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_EFFECTS_REJECTION"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "PORTAL_DEPENDENT") == 1) and (not ((H.has_effect(H.u(ctx), "pd_strengthened_reality")) or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "near_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm"))) and (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true))
    end

    EOC["EOC_PORTAL_DEPENDENT_EFFECTS_REJECTION"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PORTAL_DEPENDENT") == 1) and (not ((H.has_effect(H.u(ctx), "pd_strengthened_reality")) or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "near_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm"))) and (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)) then
        if not (H.char_has_trait(H.u(ctx), "REALITY_GRASP") == 1) then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_MESSAGES_BAD"); table.insert(_wts, math.max(0, 18))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_MORALE_BAD"); table.insert(_wts, math.max(0, 6))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_FOCUS_BAD"); table.insert(_wts, math.max(0, 5))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_SHAKES"); table.insert(_wts, math.max(0, 4))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_NAUSEA"); table.insert(_wts, math.max(0, 4))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_STUN"); table.insert(_wts, math.max(0, 3))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DOWNED"); table.insert(_wts, math.max(0, 3))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_STATS_BAD"); table.insert(_wts, math.max(0, 3))
                table.insert(_ids, "EOC_PORTAL_TELEPORT_STUCK_START"); table.insert(_wts, math.max(0, 3))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_PAIN"); table.insert(_wts, math.max(0, 2))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_PAIN_CONSTANT"); table.insert(_wts, math.max(0, 1))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DAMAGE_CONSTANT"); table.insert(_wts, math.max(0, 1))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        else
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_MESSAGES_BAD"); table.insert(_wts, math.max(0, 10))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_MORALE_BAD"); table.insert(_wts, math.max(0, 3))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_FOCUS_BAD"); table.insert(_wts, math.max(0, 2))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_SHAKES"); table.insert(_wts, math.max(0, 1))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_NAUSEA"); table.insert(_wts, math.max(0, 1))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_FOCUS_BAD"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_FOCUS_BAD"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add(ctx:expand_text(services.translate("You try to recall what you were about to do, but you can't focus…")), "bad")
        H.set_char_val_extra(H.u(ctx), "focus", 10, "-=")
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_FOCUS_GOOD"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_FOCUS_GOOD"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add(ctx:expand_text(services.translate("Everything suddenly feels more clear.")), "good")
        H.set_char_val_extra(H.u(ctx), "focus", 10, "+=")
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_MESSAGES_BAD_AWAKE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    eoc_portal_dependent_messages_bad_awake = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_MESSAGES_VARIED_BAD"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_MESSAGES_STR_BAD"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_MESSAGES_DEX_BAD"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_MESSAGES_PER_BAD"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_MESSAGES_INT_BAD"); table.insert(_wts, math.max(0, 1))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return true
    else
        services.messages.add((services.snippets.native_random("PORTAL_DEPENDENT_MESSAGES_DREAMS") or ''), "mixed")
        return false
    end
    end
    EOC["EOC_PORTAL_DEPENDENT_MESSAGES_BAD_AWAKE"] = eoc_portal_dependent_messages_bad_awake

    COND["EOC_PORTAL_DEPENDENT_MESSAGES_DEX_BAD"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "sleep"))) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false)
    end

    EOC["EOC_PORTAL_DEPENDENT_MESSAGES_DEX_BAD"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "sleep"))) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) then
        services.messages.add((services.snippets.native_random("PORTAL_DEPENDENT_MESSAGES_DEX_BAD") or ''), "mixed")
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_MESSAGES_GOOD"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "sleep"))) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false)
    end

    EOC["EOC_PORTAL_DEPENDENT_MESSAGES_GOOD"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "sleep"))) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) then
        services.messages.add((services.snippets.native_random("PORTAL_DEPENDENT_MESSAGES_VARIED_GOOD") or ''), "good")
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_MESSAGES_INT_BAD"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "sleep"))) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false)
    end

    EOC["EOC_PORTAL_DEPENDENT_MESSAGES_INT_BAD"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "sleep"))) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) then
        services.messages.add((services.snippets.native_random("PORTAL_DEPENDENT_MESSAGES_INT_BAD") or ''), "mixed")
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_MESSAGES_PER_BAD"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "sleep"))) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false)
    end

    EOC["EOC_PORTAL_DEPENDENT_MESSAGES_PER_BAD"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "sleep"))) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) then
        services.messages.add((services.snippets.native_random("PORTAL_DEPENDENT_MESSAGES_PER_BAD") or ''), "mixed")
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_MESSAGES_STR_BAD"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "sleep"))) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false)
    end

    EOC["EOC_PORTAL_DEPENDENT_MESSAGES_STR_BAD"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "sleep"))) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) then
        services.messages.add((services.snippets.native_random("PORTAL_DEPENDENT_MESSAGES_STR_BAD") or ''), "mixed")
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_MESSAGES_VARIED_BAD"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "sleep"))) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false)
    end

    EOC["EOC_PORTAL_DEPENDENT_MESSAGES_VARIED_BAD"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "sleep"))) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) then
        services.messages.add((services.snippets.native_random("PORTAL_DEPENDENT_MESSAGES_VARIED_BAD") or ''), "mixed")
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_MORALE_BAD"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_MORALE_BAD"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add(ctx:expand_text(services.translate("You suddenly feel like you shouldn't be here.")), "bad")
        do local _g = H.safe_id('morale', "morale_feeling_bad"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -10, -30, { duration = services.time.duration_from_turns(2400), decay_start = services.time.duration_from_turns(600) }) end end
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_MORALE_GOOD"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_MORALE_GOOD"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add(ctx:expand_text(services.translate("You feel a warm sense of being at home.")), "good")
        do local _g = H.safe_id('morale', "morale_feeling_good"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 10, 20, { duration = services.time.duration_from_turns(3600), decay_start = services.time.duration_from_turns(3600) }) end end
        return true
    end
    return false
    end

    EOC["EOC_PORTAL_DEPENDENT_NAUSEA"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You suddenly feel as if your stomach and its contents are fighting.")), "bad")
    H.eoc_add_effect(H.u(ctx), "nausea", 300, nil, 2, nil)
    return true
    end

    EOC["EOC_PORTAL_DEPENDENT_PAIN"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Faint sparks suddenly appear and disappear around you, as if rejecting your very existence.  Pain flares across your body.")), "bad")
    local _a18 = H.u(ctx)
    if _a18 then services.characters.adjust(_a18, { pain = 10 }) end
    return true
    end

    COND["EOC_PORTAL_DEPENDENT_PAIN_CONSTANT"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_PAIN_CONSTANT"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add(ctx:expand_text(services.translate("Faint sparks surround your body as you suffer with every action you take, as if you weren't intended to do them.")), "bad")
        H.eoc_add_effect(H.u(ctx), "pd_rejection", 420, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_SHAKES"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_SHAKES"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add(ctx:expand_text(services.translate("You feel anxious for no reason.")), "bad")
        H.eoc_add_effect(H.u(ctx), "shakes", 300, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_STATS_BAD"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_STATS_BAD"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_STR_BAD"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_DEX_BAD"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_PER_BAD"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "EOC_PORTAL_DEPENDENT_INT_BAD"); table.insert(_wts, math.max(0, 1))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return true
    end
    return false
    end

    EOC["EOC_PORTAL_DEPENDENT_STUN"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("For a brief moment, you feel rejected by the world.")), "bad")
    H.eoc_add_effect(H.u(ctx), "stunned", 1, nil, nil, nil)
    return true
    end

    eoc_portal_dungeon_punishment = function(ctx)
    H.set_var("global", nil, ctx, "ps_effect_length", 10800)
    do
        local _ids, _wts = {}, {}
        table.insert(_ids, "EOC_PORTAL_DUNGEON_PUNISHMENT_STRENGTHENED_INERTIA"); table.insert(_wts, math.max(0, 10))
        table.insert(_ids, "EOC_PORTAL_DUNGEON_PUNISHMENT_NARROW_VIEWPOINT"); table.insert(_wts, math.max(0, 10))
        local _wi = services.random.weighted_index(_wts)
        if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
    end
    return true
    end
    EOC["EOC_PORTAL_DUNGEON_PUNISHMENT"] = eoc_portal_dungeon_punishment

    EOC["EOC_PORTAL_DUNGEON_PUNISHMENT_NARROW_VIEWPOINT"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "narrow_viewpoint", H.global_var_num("ps_effect_length"), nil, nil, nil)
    return true
    end

    EOC["EOC_PORTAL_DUNGEON_PUNISHMENT_STRENGTHENED_INERTIA"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "strengthened_inertia", H.global_var_num("ps_effect_length"), nil, nil, nil)
    return true
    end

    EOC["EOC_PORTAL_DUNGEON_REWARD_WARPED_VIEWPOINT"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "warped_viewpoint", ((H.global_var_num("portal_dungeon_level") + services.random.native_float((-1), 1)) * 86400), nil, nil, nil)
    return true
    end

    EOC["EOC_PORTAL_DUNGEON_REWARD_WEAKENED_GRAVITY"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "weakened_gravity", ((H.global_var_num("portal_dungeon_level") + services.random.native_float((-1), 1)) * 86400), nil, nil, nil)
    return true
    end

    EOC["EOC_PORTAL_DUNGEON_REWARD_WEAKENED_INERTIA"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "weakened_inertia", ((H.global_var_num("portal_dungeon_level") + services.random.native_float((-1), 1)) * 86400), nil, nil, nil)
    return true
    end

    COND["EOC_PORTAL_EXPAND"] = function(ctx)
        return H.global_var_num("portal_storm_distance") ~= 0
    end

    EOC["EOC_PORTAL_EXPAND"] = function(ctx)
    if H.global_var_num("portal_storm_distance") ~= 0 then
        H.set_var("global", nil, ctx, "portal_storm_distant_distance", (H.global_var_num("portal_storm_distant_distance")) + (1))
        H.set_var("global", nil, ctx, "portal_storm_close_distance", (H.global_var_num("portal_storm_close_distance")) + (1))
        H.set_var("global", nil, ctx, "portal_storm_distance", (H.global_var_num("portal_storm_distance")) + (1))
        return true
    else
        H.set_var("global", nil, ctx, "portal_storm_distant_distance", 201)
        H.set_var("global", nil, ctx, "portal_storm_close_distance", 101)
        H.set_var("global", nil, ctx, "portal_storm_distance", 51)
        return false
    end
    end

    EOC["EOC_PORTAL_LENGTHEN"] = function(ctx)
    H.set_var("global", nil, ctx, "ps_min_length", math.min(14400, ((H.var_exists("global", nil, ctx, "ps_min_length") and H.global_var_num("ps_min_length") or (7200)) + 900)))
    H.set_var("global", nil, ctx, "ps_max_length", math.min(21600, ((H.var_exists("global", nil, ctx, "ps_max_length") and H.global_var_num("ps_max_length") or (14400)) + 900)))
    return true
    end

    EOC["EOC_PORTAL_STORM_CELL_TELEPORT"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "in_portal_cell", 0)
    H.teleport_to_var(ctx, "global", nil, "original_loc")
    services.messages.add(ctx:expand_text(services.translate("You came back.  This time.")), "neutral")
    return true
    end

    COND["EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR"] = function(ctx)
        return not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true)
    end

    EOC["EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR"] = function(ctx)
    if not (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true) then
        return true
    end
    return false
    end

    COND["EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF"] = function(ctx)
        return not (H.u(ctx) ~= nil and H.safe_id('json_flag', "PORTAL_PROOF") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PORTAL_PROOF")).value == true)
    end

    EOC["EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF"] = function(ctx)
    if not (H.u(ctx) ~= nil and H.safe_id('json_flag', "PORTAL_PROOF") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PORTAL_PROOF")).value == true) then
        return true
    end
    return false
    end

    COND["EOC_PORTAL_STORM_DUNGEON_REFLECTION_SPAWN"] = function(ctx)
        return true
    end

    EOC["EOC_PORTAL_STORM_DUNGEON_REFLECTION_SPAWN"] = function(ctx)
    if true then
        do
            local switch_val = H.global_var_num("portal_dungeon_reflect_strength")
            if switch_val == 0 then
                do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_pale_reflection") or H.safe_id('monster_group', "mon_pale_reflection"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 8, max_radius = 12 }); 
                    if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("Something your mind can't fully parse appears, despite the distance and obstacles you know where it is.  You can feel its presence as if it was a part of you.")), 'warning') end
                end end
            elseif switch_val == 5 then
                do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_twisted_reflection") or H.safe_id('monster_group', "mon_twisted_reflection"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 8, max_radius = 12 }); 
                    if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("Something your mind can't fully parse appears, despite the distance and obstacles you know where it is.  You can feel its presence as if it was a part of you.")), 'warning') end
                end end
            elseif switch_val == 10 then
                do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_dark_reflection") or H.safe_id('monster_group', "mon_dark_reflection"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 8, max_radius = 12 }); 
                    if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("Something your mind can't fully parse appears, despite the distance and obstacles you know where it is.  You can feel its presence as if it was a part of you.")), 'warning') end
                end end
            elseif switch_val == 15 then
                do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_better_half") or H.safe_id('monster_group', "mon_better_half"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 8, max_radius = 12 }); 
                    if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("Something your mind can't fully parse appears, despite the distance and obstacles you know where it is.  You can feel its presence as if it was a part of you.")), 'warning') end
                end end
            end
        end
        return true
    end
    return false
    end

    EOC["EOC_PORTAL_STORM_MAPGEN"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "portal_dungeon", { terrain = "field" }, { z = 0, min_distance = 3 }, nil, nil, nil, false, true, {  }, {  })
    services.messages.add(ctx:expand_text(services.translate("You can feel the presence of something nearby, cracked in a way you can't put into words (check mission log for details).")), "neutral")
    do local _g = H.safe_id('mission', "MISSION_INVESTIGATE_PORTAL_DUNGEON"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
    do local _p = H.get_tripoint_var("global", nil, ctx, "portal_dungeon"); if _p then services.world.schedule_location_revert(_p, services.time.duration_from_turns(-1), "portal_dungeon_entrance") end end
    do local _p = H.get_tripoint_var("global", nil, ctx, "portal_dungeon"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "portal_dungeon_entrance" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    COND["EOC_PORTAL_STORM_SHADOW_SPAWN"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "TAINTED_SHADOW") == 1) and (H.mons_nearby(H.u(ctx), { "mon_tainted_shadow" }, 1000, nil) < 1)
    end

    EOC["EOC_PORTAL_STORM_SHADOW_SPAWN"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TAINTED_SHADOW") == 1) and (H.mons_nearby(H.u(ctx), { "mon_tainted_shadow" }, 1000, nil) < 1) then
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_tainted_shadow") or H.safe_id('monster_group', "mon_tainted_shadow"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 2, max_radius = 3, friendly = true }); 
            if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("Your shadow is no longer attached to you.")), 'warning') end
        end end
        return true
    end
    return false
    end

    EOC["EOC_PORTAL_STRENGTHEN"] = function(ctx)
    H.set_var("global", nil, ctx, "ps_base_str", math.min((H.global_var_num("ps_base_str") + 1), 8))
    return true
    end

    COND["EOC_SCARLET_STORM"] = function(ctx)
        return (H.global_var_num("scarlet_storm_active") == 1) and (H.global_var_num("scarlet_storm_died") ~= 1)
    end

    EOC["EOC_SCARLET_STORM"] = function(ctx)
    if (H.global_var_num("scarlet_storm_active") == 1) and (H.global_var_num("scarlet_storm_died") ~= 1) then
        do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_a1"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + -144 * 1, (tp.y or 0) + 0 * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_a1", nt) end end
        do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_a2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + -144 * 1, (tp.y or 0) + 0 * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_a2", nt) end end
        do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_b1"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + -144 * 1, (tp.y or 0) + 0 * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_b1", nt) end end
        do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_b2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + -144 * 1, (tp.y or 0) + 0 * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_b2", nt) end end
        if H.global_var_num("scarlet_storm_direction") == 0 then
            do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_a1"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(-48, 48)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_a1", nt) end end
            do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_a2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(-48, 48)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_a2", nt) end end
            do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_b1"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(-48, 48)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_b1", nt) end end
            do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_b2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(-48, 48)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_b2", nt) end end
            if services.random.native_probability(1, (60)) then
                H.set_var("global", nil, ctx, "scarlet_storm_direction", (-1))
            end
            if services.random.native_probability(1, (60)) then
                H.set_var("global", nil, ctx, "scarlet_storm_direction", 1)
            end
        else
            if H.global_var_num("scarlet_storm_direction") == (-1) then
                do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_a1"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(-144, 0)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_a1", nt) end end
                do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_a2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(-144, 0)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_a2", nt) end end
                do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_b1"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(-144, 0)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_b1", nt) end end
                do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_b2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(-144, 0)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_b2", nt) end end
                if services.random.native_probability(1, (60)) then
                    H.set_var("global", nil, ctx, "scarlet_storm_direction", (-2))
                end
                if services.random.native_probability(1, (30)) then
                    H.set_var("global", nil, ctx, "scarlet_storm_direction", 0)
                end
                if services.random.native_probability(1, (120)) then
                    H.set_var("global", nil, ctx, "scarlet_storm_direction", 1)
                end
            else
                if H.global_var_num("scarlet_storm_direction") == 1 then
                    do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_a1"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(0, 144)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_a1", nt) end end
                    do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_a2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(0, 144)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_a2", nt) end end
                    do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_b1"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(0, 144)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_b1", nt) end end
                    do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_b2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(0, 144)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_b2", nt) end end
                    if services.random.native_probability(1, (60)) then
                        H.set_var("global", nil, ctx, "scarlet_storm_direction", 2)
                    end
                    if services.random.native_probability(1, (30)) then
                        H.set_var("global", nil, ctx, "scarlet_storm_direction", 0)
                    end
                    if services.random.native_probability(1, (120)) then
                        H.set_var("global", nil, ctx, "scarlet_storm_direction", (-1))
                    end
                else
                    if H.global_var_num("scarlet_storm_direction") == (-2) then
                        do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_a1"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(-144, -48)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_a1", nt) end end
                        do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_a2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(-144, -48)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_a2", nt) end end
                        do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_b1"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(-144, -48)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_b1", nt) end end
                        do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_b2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(-144, -48)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_b2", nt) end end
                        if services.random.native_probability(1, (30)) then
                            H.set_var("global", nil, ctx, "scarlet_storm_direction", (-1))
                        end
                        if services.random.native_probability(1, (60)) then
                            H.set_var("global", nil, ctx, "scarlet_storm_direction", 0)
                        end
                    else
                        if H.global_var_num("scarlet_storm_direction") == 2 then
                            do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_a1"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(48, 144)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_a1", nt) end end
                            do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_a2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(48, 144)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_a2", nt) end end
                            do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_b1"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(48, 144)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_b1", nt) end end
                            do local tp = H.get_tripoint_var("global", nil, ctx, "scarlet_storm_focus_b2"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + math.floor(services.random.native_int(48, 144)) * 1, (tp.z or 0) + 0); H.set_var("global", nil, ctx, "scarlet_storm_focus_b2", nt) end end
                            if services.random.native_probability(1, (30)) then
                                H.set_var("global", nil, ctx, "scarlet_storm_direction", 1)
                            end
                            if services.random.native_probability(1, (60)) then
                                H.set_var("global", nil, ctx, "scarlet_storm_direction", 0)
                            end
                        end
                    end
                end
            end
        end
        if ((H.coord_get("global", nil, ctx, "scarlet_storm_focus_a1", "y") - H.coord_get("global", nil, ctx, "scarlet_storm_focus_a2", "y")) < 1200) or ((H.coord_get("global", nil, ctx, "scarlet_storm_focus_a1", "y") - H.coord_get("global", nil, ctx, "scarlet_storm_focus_a2", "y")) > 1900) then
            H.coord_set("global", nil, ctx, "scarlet_storm_focus_a2", "y", (H.coord_get("global", nil, ctx, "scarlet_storm_focus_a1", "y") + 1500), "=")
        end
        if ((H.coord_get("global", nil, ctx, "scarlet_storm_focus_b1", "y") - H.coord_get("global", nil, ctx, "scarlet_storm_focus_b2", "y")) < 1200) or ((H.coord_get("global", nil, ctx, "scarlet_storm_focus_b1", "y") - H.coord_get("global", nil, ctx, "scarlet_storm_focus_b2", "y")) > 1900) then
            H.coord_set("global", nil, ctx, "scarlet_storm_focus_b2", "y", (H.coord_get("global", nil, ctx, "scarlet_storm_focus_b1", "y") + 1500), "=")
        end
        if (services.time.calendar().now.turns_since_cataclysm / 86400) >= 730 then
            H.set_var("global", nil, ctx, "scarlet_storm_died", 1)
        end
        return true
    end
    return false
    end

    COND["EOC_SCARLET_STORM_WARNING"] = function(ctx)
        return (H.global_var_num("player_saw_scarlet_storm") ~= 1) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_1") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_2") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_5"))
    end

    EOC["EOC_SCARLET_STORM_WARNING"] = function(ctx)
    if (H.global_var_num("player_saw_scarlet_storm") ~= 1) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_1") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_2") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_5")) then
        ccb.presentation.notice((services.snippets.native_random("<scarlet_storm_warning>") or ''))
        services.activities.offer_interruption((services.snippets.native_random("<scarlet_storm_warning>") or ''))
        H.set_var("global", nil, ctx, "player_saw_scarlet_storm", 1)
        do local _mid = "MISSION_ROBOFAC_PAT_RECON_13"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.abandon(H.u(ctx), _m.token); break end end end end
        return true
    end
    return false
    end

    EOC["EOC_START_SCARLET_STORM"] = function(ctx)
    H.set_var("global", nil, ctx, "scarlet_storm_active", 1)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "scarlet_storm_focus_a1", nil, nil, nil, nil, { dz = 0 }, true, true, {  }, {  })
    H.eoc_loc_var(H.u(ctx), ctx, "global", "scarlet_storm_focus_a2", nil, nil, nil, nil, { dz = 0 }, true, true, {  }, {  })
    H.eoc_loc_var(H.u(ctx), ctx, "global", "scarlet_storm_focus_b1", nil, nil, nil, nil, { dz = 0 }, true, true, {  }, {  })
    H.eoc_loc_var(H.u(ctx), ctx, "global", "scarlet_storm_focus_b2", nil, nil, nil, nil, { dz = 0 }, true, true, {  }, {  })
    H.set_var("global", nil, ctx, "scarlet_storm_offset", (((services.time.calendar().now.turns_since_cataclysm / 86400) * 432) + services.random.native_float((-20200), 20200)))
    H.coord_set("global", nil, ctx, "scarlet_storm_focus_a1", "x", (50400 - H.global_var_num("scarlet_storm_offset")), "=")
    H.coord_set("global", nil, ctx, "scarlet_storm_focus_a1", "y", 1, "=")
    H.coord_set("global", nil, ctx, "scarlet_storm_focus_a2", "x", (50400 - H.global_var_num("scarlet_storm_offset")), "=")
    H.coord_set("global", nil, ctx, "scarlet_storm_focus_a2", "y", 1501, "=")
    H.coord_set("global", nil, ctx, "scarlet_storm_focus_b1", "x", ((50400 - H.global_var_num("scarlet_storm_offset")) + 900), "=")
    H.coord_set("global", nil, ctx, "scarlet_storm_focus_b1", "y", 1, "=")
    H.coord_set("global", nil, ctx, "scarlet_storm_focus_b2", "x", ((50400 - H.global_var_num("scarlet_storm_offset")) + 900), "=")
    H.coord_set("global", nil, ctx, "scarlet_storm_focus_b2", "y", 1101, "=")
    H.set_var("global", nil, ctx, "scarlet_storm_direction", 0)
    return true
    end

    COND["EOC_STRING_DIMENSION_ENTERED_EXODII_DOME"] = function(ctx)
        return ((services.gameplay.environment.dimension() == "string_dimension") and (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y1z-2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y0z-2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y0z-1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y0z0", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y1z0", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y2z0", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x0y0z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y0z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y0z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x0y1z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y1z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y1z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x0y2z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y2z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y2z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x0y0z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y0z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y0z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x0y1z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y1z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y1z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x0y2z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y2z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y2z1", 1) end)())) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_found_string_dimension_exodii", ""))))) == true
    end

    EOC["EOC_STRING_DIMENSION_ENTERED_EXODII_DOME"] = function(ctx)
    if (services.gameplay.environment.dimension() == "string_dimension") and (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y1z-2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y0z-2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y0z-1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y0z0", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y1z0", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y2z0", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x0y0z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y0z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y0z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x0y1z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y1z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y1z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x0y2z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y2z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y2z2", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x0y0z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y0z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y0z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x0y1z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y1z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y1z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x0y2z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x1y2z1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_dome_x2y2z1", 1) end)())) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_found_string_dimension_exodii", "")))) then
        H.set_var("actor", H.u(ctx), ctx, "u_found_string_dimension_exodii", "yes")
        if "yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_u_met_Rubik", "")) then
            services.messages.add(ctx:expand_text(services.translate("This scrap-metal dome reminds you of Rubik and the Exodii castle.  Maybe you should ask them about it?")), "neutral")
        end
        return true
    end
    return false
    end

    eoc_worsen_portal_storm = function(ctx)
    do
        local _ids, _wts = {}, {}
        table.insert(_ids, "EOC_PORTAL_STRENGTHEN"); table.insert(_wts, math.max(0, 1))
        table.insert(_ids, "EOC_PORTAL_LENGTHEN"); table.insert(_wts, math.max(0, 1))
        table.insert(_ids, "EOC_PORTAL_EXPAND"); table.insert(_wts, math.max(0, 3))
        local _wi = services.random.weighted_index(_wts)
        if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
    end
    return true
    end
    EOC["EOC_WORSEN_PORTAL_STORM"] = eoc_worsen_portal_storm

    EOC["EOC_dimension_clear_test"] = function(ctx)
    do local _ir = services.interaction.input_text(services.text.expand_for("clear the dimension named:", ctx), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "target_dimension", _ir.value) end end
    services.gameplay.environment.clear_saved_dimension(H.var_str("actor", H.u(ctx), ctx, "target_dimension", ""))
    services.messages.add(ctx:expand_text(services.translate("if dimension with ID <u_val:target_dimension> existed, it doesn't anymore.")), "neutral")
    return true
    end

    COND["EOC_nether_glass_lost_tp"] = function(ctx)
        return (services.random.native_probability((1), (5)) and H.char_at_om_location(H.u(ctx), "nether_glass_deep")) == true
    end

    EOC["EOC_nether_glass_lost_tp"] = function(ctx)
    if services.random.native_probability((1), (5)) and H.char_at_om_location(H.u(ctx), "nether_glass_deep") then
        H.eoc_loc_var(H.u(ctx), ctx, "global", "glass_place", { terrain = "nether_glass_deep" }, { z = -10, min_distance = 3 }, nil, nil, nil, false, true, {  }, {  })
        H.teleport_to_var(ctx, "global", nil, "glass_place", { force = true })
        return true
    end
    return false
    end

    EOC["EOC_nether_glass_no_map"] = function(ctx)
    services.world.override_place_name(H.var_str("global", nil, ctx, "place_name", "lost level"), services.time.duration_from_turns(10))
    return true
    end

    COND["capture_generic_nre_anomaly"] = function(ctx)
        return H.char_has_items(H.u(ctx), "nre_recorder", 0, 1) or H.char_has_items(H.u(ctx), "robofac_mobile_weather_station", 0, 1)
    end

    EOC["capture_generic_nre_anomaly"] = function(ctx)
    if H.char_has_items(H.u(ctx), "nre_recorder", 0, 1) or H.char_has_items(H.u(ctx), "robofac_mobile_weather_station", 0, 1) then
        H.set_var("actor", H.u(ctx), ctx, "generic_nre_anomaly", (H.var_num(H.u(ctx), "generic_nre_anomaly")) + (1))
        services.messages.add(ctx:expand_text(services.translate("The NRE recorder emits a sharp beep!")), "info")
        return true
    end
    return false
    end

    COND["cat_ears_portal_storm"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "FELINE_EARS") == 1)
    end

    eoc_cat_ears_portal_storm = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "FELINE_EARS") == 1) then
        services.messages.add(ctx:expand_text(services.translate("It didn't take very long for the ears to be back.")), "info")
        do local _g = H.safe_id('mutation', "FELINE_EARS"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end
    EOC["cat_ears_portal_storm"] = eoc_cat_ears_portal_storm

    COND["snowstorm"] = function(ctx)
        return ((services.weather.current().weather and services.weather.current().weather.value) == "snowstorm") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)
    end

    EOC["snowstorm"] = function(ctx)
    if ((services.weather.current().weather and services.weather.current().weather.value) == "snowstorm") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        if H.u(ctx) then services.characters.add_wet(H.u(ctx), 40) end
        return true
    end
    return false
    end

    EOC["EOC_AO_SPATIAL_ANCHOR"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "AO_ANCHOR", nil, nil, nil, nil, nil, false, true, {  }, {  })
    do local _t = math.max(1, H.rand_int(20, 15)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AO_SPATIAL_ANCHOR_TP", nil) end end
    return true
    end

    EOC["EOC_AO_SPATIAL_ANCHOR_SLOW"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "AO_ANCHOR", nil, nil, nil, nil, nil, false, true, {  }, {  })
    do local _t = math.max(1, H.rand_int(28800, 129600)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_AO_SPATIAL_ANCHOR_TP", nil) end end
    return true
    end

    COND["EOC_INNER_CABINS_UPDATE_EXIT_10"] = function(ctx)
        return services.gameplay.environment.dimension() == "inner_cabins"
    end

    EOC["EOC_INNER_CABINS_UPDATE_EXIT_10"] = function(ctx)
    if services.gameplay.environment.dimension() == "inner_cabins" then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "inner_cabins_void_exit"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "inner_cabins_void_exit_10" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _t = math.max(1, H.rand_int(172800, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_UPDATE_EXIT_11", nil) end end
        ccb.presentation.notice(ctx:expand_text(services.translate("Something causes you to stop and reflect.  You feel like you've been here longer than you have.  Have you?  Something has changed in this world.")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Something causes you to stop and reflect.  You feel like you've been here longer than you have.  Have you?  Something has changed in this world.")))
        return true
    end
    return false
    end

    EOC["EOC_LS_SAFEHOUSE_UPDATE_WATER_COOLER"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "LS_SAFEHOUSE_1", { terrain = "labyrinth_safehouse" }, nil, nil, nil, nil, false, true, {  }, {  })
    do local _p = H.get_tripoint_var("global", nil, ctx, "LS_SAFEHOUSE_1"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "labyrinth_safehouse_water_cooler" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.set_var("actor", H.u(ctx), ctx, "nl_safehouse_water_stock", 1)
    H.set_var("global", nil, ctx, "nl_water_cooler_placed", 1)
    do local _t = math.max(1, 64800); if services.characters then ccb.tasks.after(_t, "eoc:EOC_LS_SAFEHOUSE_WATER_COOLER_REFILL_CHECK", nil) end end
    return true
    end

    COND["EOC_PORTAL_DEPENDENT_ACCEPTANCE"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "REALITY_GRASP") == 1)
    end

    EOC["EOC_PORTAL_DEPENDENT_ACCEPTANCE"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "REALITY_GRASP") == 1) then
        eoc_portal_dependent_acceptance_timer(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_DUNGEON"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "PORTAL_DEPENDENT") == 1
    end

    eoc_portal_dependent_dungeon = function(ctx)
    if H.char_has_trait(H.u(ctx), "PORTAL_DEPENDENT") == 1 then
        eoc_portal_dependent_dungeon_reward(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_PORTAL_DEPENDENT_DUNGEON"] = eoc_portal_dependent_dungeon

    EOC["EOC_PORTAL_DEPENDENT_DUNGEON_FINAL_REWARD"] = function(ctx)
    do
        local switch_val = H.global_var_num("portal_dungeon_level")
        if switch_val == 5 then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_3"); table.insert(_wts, math.max(0, 6))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_4"); table.insert(_wts, math.max(0, 10))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_5"); table.insert(_wts, math.max(0, 4))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        elseif switch_val == 6 then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_3"); table.insert(_wts, math.max(0, 4))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_4"); table.insert(_wts, math.max(0, 8))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_5"); table.insert(_wts, math.max(0, 8))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        elseif switch_val == 7 then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_3"); table.insert(_wts, math.max(0, 1))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_4"); table.insert(_wts, math.max(0, 6))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_5"); table.insert(_wts, math.max(0, 13))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        elseif switch_val == 8 then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_4"); table.insert(_wts, math.max(0, 2))
                table.insert(_ids, "EOC_PORTAL_DEPENDENT_DUNGEON_REWARD_5"); table.insert(_wts, math.max(0, 18))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
        elseif switch_val == 9 then
            eoc_portal_dependent_dungeon_reward_5(H.sub_ctx(ctx))
        end
    end
    return true
    end

    EOC["EOC_PORTAL_DEPENDENT_MESSAGES_BAD"] = function(ctx)
    eoc_portal_dependent_messages_bad_awake(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_PORTAL_DEPENDENT_DEX_BAD"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_DEX_BAD"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add(ctx:expand_text(services.translate("You suddenly feel a sharp pain in your hand.  You reach out to grab it, and miss.")), "bad")
        H.eoc_add_effect(H.u(ctx), "pd_dex_bad", 3000, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(600, 2400)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PORTAL_DEPENDENT_MESSAGES_DEX_BAD", nil) end end
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_INT_BAD"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_INT_BAD"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add(ctx:expand_text(services.translate("You stop to think, but you can't seem to remember about what.")), "bad")
        H.eoc_add_effect(H.u(ctx), "pd_int_bad", 3000, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(600, 2400)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PORTAL_DEPENDENT_MESSAGES_INT_BAD", nil) end end
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_PER_BAD"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_PER_BAD"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add(ctx:expand_text(services.translate("You blink one time, and everything seems bigger.")), "bad")
        H.eoc_add_effect(H.u(ctx), "pd_per_bad", 3000, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(600, 2400)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PORTAL_DEPENDENT_MESSAGES_PER_BAD", nil) end end
        return true
    end
    return false
    end

    COND["EOC_PORTAL_DEPENDENT_STR_BAD"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    EOC["EOC_PORTAL_DEPENDENT_STR_BAD"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add(ctx:expand_text(services.translate("You suddenly feel feeble.  Your muscles wobble.")), "bad")
        H.eoc_add_effect(H.u(ctx), "pd_str_bad", 3000, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(600, 2400)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PORTAL_DEPENDENT_MESSAGES_STR_BAD", nil) end end
        return true
    end
    return false
    end

    COND["EOC_LS_SAFEHOUSE_Exit_labyrinth"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_LS_SAFEHOUSE_Exit_labyrinth"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        if "yes" == (H.var_str("actor", H.u(ctx), ctx, "traveled_safehouse_to_labyrinth", "")) then
            ccb.presentation.notice(ctx:expand_text(services.translate("Zworunk.")))
            do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
                if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Your surroundings warp and fold into a familiar place.")), 'good') end
                if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), 'bad') end
            end
            H.teleport_to_var(ctx, "actor", H.u(ctx), "player_location_safehouse_before_labyrinth", { force = true })
            services.gameplay.environment.clear_saved_dimension("netherum_labyrinth")
            services.gameplay.environment.clear_saved_dimension("netherum_labyrinth2")
        else
            do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
            end
            if not (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "safehouse_floor_portal_enclosure") and 1 or 0))) then
                H.eoc_loc_var(H.u(ctx), ctx, "actor", "safehouse_floor_portal_enclosure", { terrain = "labyrinth_safehouse" }, { special = H.safe_id('overmap_special', "labyrinth_safehouse") }, { kind = "furniture", id = H.safe_id("furniture", "f_exodii_floor_portal_enclosure") }, { target_max_radius = 250 }, nil, false, true, {  }, {  })
            end
            H.teleport_to_var(ctx, "actor", H.u(ctx), "safehouse_floor_portal_enclosure")
            ccb.presentation.notice(ctx:expand_text(services.translate("The world around you folds in on itself - zwoink.  Then, you hear three soft chimes, and find yourself standing in a metal ring.  A tall, bulbous computer screen looms before you, slightly too tall to comfortably look at without craning your neck.  Text starts to populate the screen.")))
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "COMP_labyrinthine_safehouse_computer_meeting") end
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), "neutral")
        return false
    end
    end

    COND["EOC_LS_SAFEHOUSE_Exit_labyrinth_temp"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_LS_SAFEHOUSE_Exit_labyrinth_temp"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Zworunk.")))
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "player_location_temp_labyrinth_return_loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
        do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
            if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Your surroundings warp and fold into a familiar place.")), 'good') end
            if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), 'bad') end
        end
        H.teleport_to_var(ctx, "actor", H.u(ctx), "player_location_safehouse_before_labyrinth", { force = true })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), "neutral")
        return false
    end
    end

    COND["EOC_LS_SAFEHOUSE_Teleport_to_labyrinth"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_LS_SAFEHOUSE_Teleport_to_labyrinth"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Zwoink.")))
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "player_location_safehouse_before_labyrinth", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "traveled_safehouse_to_labyrinth", "yes")
        do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth", { npc_travel_radius = 0, npc_travel_filter = "none" })
            if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Zwoink.")), 'good') end
            if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("Nope!")), 'bad') end
        end
        H.eoc_loc_var(H.u(ctx), ctx, "global", "original_labyrinth_portal_loc", { terrain = "labyrinth_entrance" }, { special = H.safe_id('overmap_special', "labyrinthine_structure") }, { kind = "furniture", id = H.safe_id("furniture", "f_scrap_antenna") }, { target_max_radius = 24 }, { dx = 1 }, false, true, {  }, {  })
        H.teleport_to_var(ctx, "global", nil, "original_labyrinth_portal_loc", { force = true })
        eoc_ls_roll_for_string_dimension_encounter(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), "neutral")
        return false
    end
    end

    COND["EOC_LS_SAFEHOUSE_Teleport_to_labyrinth_reenter"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_LS_SAFEHOUSE_Teleport_to_labyrinth_reenter"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Zwoink.")))
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "player_location_safehouse_before_labyrinth", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "traveled_safehouse_to_labyrinth", "yes")
        if "netherum_labyrinth" == (H.var_str("actor", H.u(ctx), ctx, "player_location_temp_labyrinth_return_dimension", "")) then
            do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth", { npc_travel_radius = 0, npc_travel_filter = "none" })
                if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Zwoink.")), 'good') end
                if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("Nope!")), 'bad') end
            end
        end
        if "netherum_labyrinth2" == (H.var_str("actor", H.u(ctx), ctx, "player_location_temp_labyrinth_return_dimension", "")) then
            do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth2", { npc_travel_radius = 0, npc_travel_filter = "none" })
                if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Zwoink.")), 'good') end
                if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("Nope!")), 'bad') end
            end
        end
        H.teleport_to_var(ctx, "actor", H.u(ctx), "player_location_temp_labyrinth_return_loc", { force = true })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), "neutral")
        return false
    end
    end

    COND["EOC_LS_SD_Teleport_to_labyrinth"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_LS_SD_Teleport_to_labyrinth"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        if "yes" == (H.var_str("actor", H.u(ctx), ctx, "traveled_to_labyrinth_safehouse", "")) then
            ccb.presentation.notice(ctx:expand_text(services.translate("Zwoink.")))
            H.eoc_loc_var(H.u(ctx), ctx, "actor", "player_location_string_dimension_before_labyrinth", nil, nil, nil, nil, nil, false, true, {  }, {  })
            H.set_var("actor", H.u(ctx), ctx, "traveled_string_dimension_to_labyrinth", "yes")
            do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
            end
            if not (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "safehouse_floor_portal_enclosure") and 1 or 0))) then
                H.eoc_loc_var(H.u(ctx), ctx, "actor", "safehouse_floor_portal_enclosure", { terrain = "labyrinth_safehouse" }, { special = H.safe_id('overmap_special', "labyrinth_safehouse") }, { kind = "furniture", id = H.safe_id("furniture", "f_exodii_floor_portal_enclosure") }, { target_max_radius = 250 }, nil, false, true, {  }, {  })
            end
            H.teleport_to_var(ctx, "actor", H.u(ctx), "safehouse_floor_portal_enclosure")
            services.time.reschedule("string_dimension_lights_on", services.time.duration_from_turns(0))
            if not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "traveled_to_labyrinth_safehouse", ""))) then
                if H.u(ctx) then services.characters.open_topic(H.u(ctx), "COMP_labyrinthine_safehouse_computer_meeting") end
            end
        else
            ccb.presentation.notice(ctx:expand_text(services.translate("Zwoink.")))
            H.eoc_loc_var(H.u(ctx), ctx, "actor", "player_location_string_dimension_before_labyrinth", nil, nil, nil, nil, nil, false, true, {  }, {  })
            H.set_var("actor", H.u(ctx), ctx, "traveled_string_dimension_to_labyrinth", "yes")
            do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth", { npc_travel_radius = 0, npc_travel_filter = "none" })
                if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Zwoink.")), 'good') end
                if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("Nope!")), 'bad') end
            end
            H.eoc_loc_var(H.u(ctx), ctx, "global", "original_labyrinth_portal_loc", { terrain = "labyrinth_entrance" }, { special = H.safe_id('overmap_special', "labyrinthine_structure") }, { kind = "furniture", id = H.safe_id("furniture", "f_scrap_antenna") }, { target_max_radius = 24 }, { dx = 1 }, false, true, {  }, {  })
            H.teleport_to_var(ctx, "global", nil, "original_labyrinth_portal_loc", { force = true })
            services.time.reschedule("string_dimension_lights_on", services.time.duration_from_turns(0))
            eoc_ls_roll_for_string_dimension_encounter(H.sub_ctx(ctx))
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), "neutral")
        return false
    end
    end

    COND["EOC_LS_Teleport_to_labyrinth"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_LS_Teleport_to_labyrinth"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        if "yes" == (H.var_str("actor", H.u(ctx), ctx, "traveled_to_labyrinth_safehouse", "")) then
            ccb.presentation.notice(ctx:expand_text(services.translate("Zwoink.")))
            H.eoc_loc_var(H.u(ctx), ctx, "actor", "player_location_home_before_labyrinth", nil, nil, nil, nil, nil, false, true, {  }, {  })
            H.set_var("actor", H.u(ctx), ctx, "traveled_home_to_labyrinth", "yes")
            do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
            end
            if not (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "safehouse_floor_portal_enclosure") and 1 or 0))) then
                H.eoc_loc_var(H.u(ctx), ctx, "actor", "safehouse_floor_portal_enclosure", { terrain = "labyrinth_safehouse" }, { special = H.safe_id('overmap_special', "labyrinth_safehouse") }, { kind = "furniture", id = H.safe_id("furniture", "f_exodii_floor_portal_enclosure") }, { target_max_radius = 250 }, nil, false, true, {  }, {  })
            end
            H.teleport_to_var(ctx, "actor", H.u(ctx), "safehouse_floor_portal_enclosure")
            if not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "traveled_to_labyrinth_safehouse", ""))) then
                if H.u(ctx) then services.characters.open_topic(H.u(ctx), "COMP_labyrinthine_safehouse_computer_meeting") end
            end
        else
            ccb.presentation.notice(ctx:expand_text(services.translate("Zwoink.")))
            H.eoc_loc_var(H.u(ctx), ctx, "actor", "player_location_home_before_labyrinth", nil, nil, nil, nil, nil, false, true, {  }, {  })
            H.set_var("actor", H.u(ctx), ctx, "traveled_home_to_labyrinth", "yes")
            do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth", { npc_travel_radius = 0, npc_travel_filter = "none" })
                if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Zwoink.")), 'good') end
                if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("Nope!")), 'bad') end
            end
            H.eoc_loc_var(H.u(ctx), ctx, "global", "original_labyrinth_portal_loc", { terrain = "labyrinth_entrance" }, { special = H.safe_id('overmap_special', "labyrinthine_structure") }, { kind = "furniture", id = H.safe_id("furniture", "f_scrap_antenna") }, { target_max_radius = 24 }, { dx = 1 }, false, true, {  }, {  })
            H.teleport_to_var(ctx, "global", nil, "original_labyrinth_portal_loc", { force = true })
            eoc_ls_roll_for_string_dimension_encounter(H.sub_ctx(ctx))
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), "neutral")
        return false
    end
    end

    COND["EOC_LS_earth_jaunt_extraction"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx)
    end

    EOC["EOC_LS_earth_jaunt_extraction"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) then
        if (services.gameplay.environment.dimension() == "default") and (not (H.has_effect(H.u(ctx), "VITRIFYING"))) and (not (H.has_effect(H.u(ctx), "LIXA_unfolded_eff"))) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_floor_warped" end)())) and (not (H.char_at_om_location(H.u(ctx), "nether_glass"))) and (not (H.char_at_om_location(H.u(ctx), "nether_glass_deep"))) and (not (H.char_at_om_location(H.u(ctx), "microlab_portal_elevator_nether_glass"))) then
            ccb.presentation.notice(ctx:expand_text(services.translate("There is a tightening in your throat as the world folds in around you.")))
            do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
            end
            H.teleport_to_var(ctx, "actor", H.u(ctx), "safehouse_floor_portal_enclosure")
            H.lose_trait(H.u(ctx), "NL_MUTE")
            H.set_var("global", nil, ctx, "scenario_trapped_in_labyrinth_anchor_counter", 0)
        else
            H.lose_trait(H.u(ctx), "NL_MUTE")
            H.lose_bionic(H.u(ctx), "bio_nl_collar")
            H.add_bionic(H.u(ctx), "bio_nl_collar_deactivated")
            ccb.presentation.notice(ctx:expand_text(services.translate("Your body tenses in expectation of the tightening in your throat, but it doesn't come.  Your voice has returned, and you feel a bit lighter.")))
        end
        return true
    else
        if not (H.global_var_num("scenario_trapped_in_labyrinth_anchor_counter") >= 1440) then
            H.set_var("global", nil, ctx, "scenario_trapped_in_labyrinth_anchor_counter", (H.global_var_num("scenario_trapped_in_labyrinth_anchor_counter")) + (1))
            if services.random.native_probability(1, (2000)) then
                services.messages.add(ctx:expand_text(services.translate("You feel mentally and physically liberated under the effects of the anchor.")), "neutral")
            end
            if services.random.native_probability(1, (2000)) then
                services.messages.add(ctx:expand_text(services.translate("Your neck feels less stiff.")), "neutral")
            end
            if services.random.native_probability(1, (2000)) then
                services.messages.add(ctx:expand_text(services.translate("You feel a tickle at the edge of your senses.")), "neutral")
            end
            do local _t = math.max(1, 60); if services.characters then ccb.tasks.after(_t, "eoc:EOC_LS_earth_jaunt_extraction", nil) end end
        else
            H.lose_trait(H.u(ctx), "NL_MUTE")
            H.lose_bionic(H.u(ctx), "bio_nl_collar")
            H.add_bionic(H.u(ctx), "bio_nl_collar_deactivated")
            ccb.presentation.notice(ctx:expand_text(services.translate("You suddenly feel a sharp pinch in the nape of your neck.  Your voice has returned and you once again feel at home.")))
        end
        return false
    end
    end

    COND["EOC_NL_PHASE_GOO"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (H.u(ctx) ~= nil)
    end

    EOC["EOC_NL_PHASE_GOO"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (H.u(ctx) ~= nil) then
        H.eoc_add_effect(H.u(ctx), "nl_phase_goo", 30, nil, nil, nil)
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true } }, { "EOC_NL_PHASE_GOO_PHASED_FAULT" }, {  })
        return true
    end
    return false
    end

    COND["EOC_TEST_PORTAL_TO_LABYRINTH_SAFEHOUSE"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_TEST_PORTAL_TO_LABYRINTH_SAFEHOUSE"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Kuhhh-wunk.")))
        do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
        end
        H.eoc_loc_var(H.u(ctx), ctx, "context", "safehouse_floor_portal_enclosure", { terrain = "labyrinth_safehouse" }, { special = H.safe_id('overmap_special', "labyrinth_safehouse") }, { kind = "furniture", id = H.safe_id("furniture", "f_exodii_floor_portal_enclosure") }, { target_max_radius = 100 }, nil, false, true, {  }, {  })
        H.teleport_to_var(ctx, "context", nil, "safehouse_floor_portal_enclosure")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Something tickles at the edge of your senses.")), "neutral")
        return false
    end
    end

    COND["EOC_PORTAL_INCORPOREAL"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_PORTAL_INCORPOREAL"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        ccb.presentation.notice(ctx:expand_text(services.translate("You feel stretched, as if part of you was elsewhere.  You are not solid enough to affect matter, and your equipment falls through you.")))
        H.eoc_add_effect(H.u(ctx), "incorporeal", (H.global_var_num("ps_str") * 1), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_PORTAL_STORM_CELL"] = function(ctx)
        return (H.var_num(H.u(ctx), "in_portal_cell") == 0) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_PORTAL_STORM_CELL"] = function(ctx)
    if (H.var_num(H.u(ctx), "in_portal_cell") == 0) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        H.eoc_loc_var(H.u(ctx), ctx, "global", "original_loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "cell_loc", nil, nil, nil, nil, { dz = 6 }, true, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "cell_roof_loc", nil, nil, nil, nil, { dz = 7 }, true, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "cell_time", (300 + services.random.native_int(0, H.round_half_away(60))))
        H.set_var("actor", H.u(ctx), ctx, "in_portal_cell", 1)
        do local _p = H.get_tripoint_var("global", nil, ctx, "cell_loc"); if _p then services.world.schedule_location_revert(_p, services.time.duration_from_turns(math.floor((((H.var_num(H.u(ctx), "cell_time")) ~= 0) and (H.var_num(H.u(ctx), "cell_time")) or 60))), "") end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "cell_loc"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = (((H.var_num(H.u(ctx), "cell_time")) ~= 0) and (H.var_num(H.u(ctx), "cell_time")) or 60); if _tr.ok and _tr.value then for _, _uid in ipairs({ "portal_cell_cleanup" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("global", nil, ctx, "place_name", ((function() local _t = { services.translate("Somewhere"), services.translate("Nowhere"), services.translate("Everywhere"), services.translate("Yesterday"), services.translate("Tomorrow") }; return _t[services.random.native_int(1, #_t)] end)()))
        services.world.override_place_name(H.var_str("global", nil, ctx, "place_name", "1 minutes"), services.time.duration_from_turns(math.floor((((H.var_num(H.u(ctx), "cell_time")) ~= 0) and (H.var_num(H.u(ctx), "cell_time")) or 60))))
        do local _p = H.get_tripoint_var("global", nil, ctx, "cell_roof_loc"); if _p then services.world.schedule_location_revert(_p, services.time.duration_from_turns(math.floor((((H.var_num(H.u(ctx), "cell_time")) ~= 0) and (H.var_num(H.u(ctx), "cell_time")) or 60))), "") end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "cell_roof_loc"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "portal_cell_roof" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "cell_loc"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "portal_cell" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.teleport_to_var(ctx, "global", nil, "cell_start")
        do local _t = math.max(1, math.floor((((H.var_num(H.u(ctx), "cell_time")) ~= 0) and (H.var_num(H.u(ctx), "cell_time")) or 60))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PORTAL_STORM_CELL_TELEPORT", nil) end end
        services.messages.add(ctx:expand_text(services.translate("You are trapped in <global_val:place_name>!")), "neutral")
        return true
    end
    return false
    end

    COND["EOC_PORTAL_STORM_POPUP"] = function(ctx)
        return (H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) and (not (H.has_effect(H.u(ctx), "sleep"))) and services.random.native_probability((1), (250))) == true
    end

    EOC["EOC_PORTAL_STORM_POPUP"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) and (not (H.has_effect(H.u(ctx), "sleep"))) and services.random.native_probability((1), (250)) then
        services.messages.add((services.snippets.native_random("PORTAL_STORM_POPUP") or ''), "neutral")
        services.activities.offer_interruption((services.snippets.native_random("PORTAL_STORM_POPUP") or ''))
        return true
    end
    return false
    end

    COND["EOC_PORTAL_TELEPORT_UNSTABLE_RIFT"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_PORTAL_TELEPORT_UNSTABLE_RIFT"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "unstable_teleport", nil, nil, nil, { min_radius = 30, max_radius = 70 }, nil, false, true, {  }, {  })
        H.teleport_to_var(ctx, "actor", H.u(ctx), "unstable_teleport")
        eoc_portal_dungeon_punishment(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_PORTAL_STORM_DUNGEON_REFLECTION_RESPAWN"] = function(ctx)
    do local _t = math.max(1, H.rand_int(30, 60)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PORTAL_STORM_DUNGEON_REFLECTION_SPAWN", nil) end end
    return true
    end

    COND["EOC_PORTAL_STORM_SHADOW_RESPAWN"] = function(ctx)
        return (services.random.native_probability((8), (10))) == true
    end

    EOC["EOC_PORTAL_STORM_SHADOW_RESPAWN"] = function(ctx)
    if services.random.native_probability((8), (10)) then
        do local _t = math.max(1, H.rand_int(30, 60)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PORTAL_STORM_SHADOW_SPAWN", nil) end end
        return true
    else
        H.lose_trait(H.u(ctx), "TAINTED_SHADOW")
        return false
    end
    end

    COND["MAKAYLA_MUTATOR_portal_storm"] = function(ctx)
        return ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") and (H.char_has_trait(H.u(ctx), "MAKAYLA_MUTATOR") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)
    end

    EOC["MAKAYLA_MUTATOR_portal_storm"] = function(ctx)
    if ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") and (H.char_has_trait(H.u(ctx), "MAKAYLA_MUTATOR") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        services.messages.add(ctx:expand_text(services.translate("Everything feels fuzzy.")), "info")
        do local _a, _v = H.u(ctx), "mutagen_feline"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 450; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 750; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        eoc_cat_ears_portal_storm(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_INNER_CABINS_UPDATE_EXIT_9"] = function(ctx)
        return services.gameplay.environment.dimension() == "inner_cabins"
    end

    EOC["EOC_INNER_CABINS_UPDATE_EXIT_9"] = function(ctx)
    if services.gameplay.environment.dimension() == "inner_cabins" then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "inner_cabins_void_exit"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "inner_cabins_void_exit_9" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _t = math.max(1, H.rand_int(172800, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_UPDATE_EXIT_10", nil) end end
        ccb.presentation.notice(ctx:expand_text(services.translate("Something causes you to stop and reflect.  You think about leaving, but the world doesn't suggest a direction.  Yet, something is different, today.")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Something causes you to stop and reflect.  You think about leaving, but the world doesn't suggest a direction.  Yet, something is different, today.")))
        return true
    end
    return false
    end

    eoc_portal_dungeon_reward = function(ctx)
    do
        local switch_val = H.global_var_num("portal_dungeon_level")
        if switch_val == 15 then
            do
                local _ids, _wts = {}, {}
                table.insert(_ids, "EOC_PORTAL_DUNGEON_REWARD_WEAKENED_INERTIA"); table.insert(_wts, math.max(0, 1))
                table.insert(_ids, "EOC_PORTAL_DUNGEON_REWARD_WARPED_VIEWPOINT"); table.insert(_wts, math.max(0, 1))
                table.insert(_ids, "EOC_PORTAL_DUNGEON_REWARD_WEAKENED_GRAVITY"); table.insert(_wts, math.max(0, 1))
                local _wi = services.random.weighted_index(_wts)
                if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
            end
            eoc_portal_dependent_dungeon(H.sub_ctx(ctx))
        end
    end
    return true
    end
    EOC["EOC_PORTAL_DUNGEON_REWARD"] = eoc_portal_dungeon_reward

    COND["EOC_LS_earth_jaunt_4hours"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_LS_earth_jaunt_4hours"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Zworunk.")))
        do local _dr = services.relocation.travel_to_dimension("default", { npc_travel_radius = 0, npc_travel_filter = "none" })
            if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Your surroundings warp and fold into the recesses of the world you know.  For now.")), 'good') end
            if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), 'bad') end
        end
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "earth_jaunt_loc", { terrain = "field" }, { search_range = 1000, min_distance = 0, random = true }, nil, nil, nil, false, true, {  }, {  })
        H.teleport_to_var(ctx, "actor", H.u(ctx), "earth_jaunt_loc", { force = true })
        do local _g = H.safe_id('mutation', "NL_MUTE"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _t = math.max(1, 14400); if services.characters then ccb.tasks.after(_t, "eoc:EOC_LS_earth_jaunt_extraction", nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), "neutral")
        return false
    end
    end

    COND["EOC_INNER_CABINS_UPDATE_EXIT_8"] = function(ctx)
        return services.gameplay.environment.dimension() == "inner_cabins"
    end

    EOC["EOC_INNER_CABINS_UPDATE_EXIT_8"] = function(ctx)
    if services.gameplay.environment.dimension() == "inner_cabins" then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "inner_cabins_void_exit"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "inner_cabins_void_exit_8" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _t = math.max(1, H.rand_int(172800, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_UPDATE_EXIT_9", nil) end end
        ccb.presentation.notice(ctx:expand_text(services.translate("Something causes you to stop and reflect.  Lights soften a moment and stays there.  This place spites the dark, as if it has just transformed itself.")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Something causes you to stop and reflect.  Lights soften a moment and stays there.  This place spites the dark, as if it has just transformed itself.")))
        return true
    end
    return false
    end

    COND["EOC_PORTAL_STORM_DUNGEON_EXIT"] = function(ctx)
        return H.global_var_num("portal_dungeon_level") ~= 0
    end

    eoc_portal_storm_dungeon_exit = function(ctx)
    if H.global_var_num("portal_dungeon_level") ~= 0 then
        do local _p = H.get_tripoint_var("global", nil, ctx, "dungeon_loc"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "portal_dungeon_cleanup" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.teleport_to_var(ctx, "global", nil, "original_loc", { force = true })
        eoc_portal_dungeon_reward(H.sub_ctx(ctx))
        H.set_var("global", nil, ctx, "portal_dungeon_level", 0)
        services.time.reschedule("portal_dungeon", services.time.duration_from_turns(0))
        return true
    end
    return false
    end
    EOC["EOC_PORTAL_STORM_DUNGEON_EXIT"] = eoc_portal_storm_dungeon_exit

    COND["EOC_INNER_CABINS_UPDATE_EXIT_7"] = function(ctx)
        return services.gameplay.environment.dimension() == "inner_cabins"
    end

    EOC["EOC_INNER_CABINS_UPDATE_EXIT_7"] = function(ctx)
    if services.gameplay.environment.dimension() == "inner_cabins" then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "inner_cabins_void_exit"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "inner_cabins_void_exit_7" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _t = math.max(1, H.rand_int(172800, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_UPDATE_EXIT_8", nil) end end
        ccb.presentation.notice(ctx:expand_text(services.translate("Something causes you to stop and reflect.  There's a faint sense of waiting.  Not yours.  Something in this place has changed.")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Something causes you to stop and reflect.  There's a faint sense of waiting.  Not yours.  Something in this place has changed.")))
        return true
    end
    return false
    end

    COND["EOC_CANCEL_PORTAL_STORM"] = function(ctx)
        return ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm") or (H.global_var_num("cause_portal_storm") == 1) or (H.global_var_num("cause_early_portal_storm") == 1)
    end

    EOC["EOC_CANCEL_PORTAL_STORM"] = function(ctx)
    if ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm") or (H.global_var_num("cause_portal_storm") == 1) or (H.global_var_num("cause_early_portal_storm") == 1) then
        H.set_var("global", nil, ctx, "cause_portal_storm", 0)
        H.set_var("global", nil, ctx, "cause_early_portal_storm", 0)
        H.set_var("global", nil, ctx, "portal_dungeon_slow_strength", 0)
        H.set_var("global", nil, ctx, "portal_dungeon_carry_strength", 0)
        H.set_var("global", nil, ctx, "portal_dungeon_reflect_strength", 0)
        services.weather.request_update()
        services.messages.add(ctx:expand_text(services.translate("As suddenly as it began, the portal storm fades.  Reality returns to normal.  Hopefully the scarring is minimal…")), "good")
        H.set_var("actor", H.u(ctx), ctx, "global_portal_storms_u_witnessed_portal_storm", "yes")
        eoc_worsen_portal_storm(H.sub_ctx(ctx))
        eoc_portal_storm_dungeon_exit(H.sub_ctx(ctx))
        do local _mid = "MISSION_INVESTIGATE_PORTAL_DUNGEON"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.abandon(H.u(ctx), _m.token); break end end end end
        do local _mid = "MISSION_INVESTIGATE_PORTAL_STORM_CENTER"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.abandon(H.u(ctx), _m.token); break end end end end
        services.time.reschedule("portal_dungeon_entrance", services.time.duration_from_turns(0))
        H.set_var("actor", H.u(ctx), ctx, "counter_portal_storm_counter", (H.var_num(H.u(ctx), "counter_portal_storm_counter")) + (1))
        H.set_var("global", nil, ctx, "talked_to_storm", 0)
        services.native_events.emit("u_var_changed", { "portal_storm_counter", H.var_str("actor", H.u(ctx), ctx, "counter_portal_storm_counter", "") })
        return true
    end
    return false
    end

    COND["EOC_INNER_CABINS_UPDATE_EXIT_6"] = function(ctx)
        return services.gameplay.environment.dimension() == "inner_cabins"
    end

    EOC["EOC_INNER_CABINS_UPDATE_EXIT_6"] = function(ctx)
    if services.gameplay.environment.dimension() == "inner_cabins" then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "inner_cabins_void_exit"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "inner_cabins_void_exit_6" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _t = math.max(1, H.rand_int(172800, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_UPDATE_EXIT_7", nil) end end
        ccb.presentation.notice(ctx:expand_text(services.translate("Something causes you to stop and reflect.  It's warmer today.  Emotionally.")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Something causes you to stop and reflect.  It's warmer today.  Emotionally.")))
        return true
    end
    return false
    end

    COND["EOC_INNER_CABINS_UPDATE_EXIT_5"] = function(ctx)
        return services.gameplay.environment.dimension() == "inner_cabins"
    end

    EOC["EOC_INNER_CABINS_UPDATE_EXIT_5"] = function(ctx)
    if services.gameplay.environment.dimension() == "inner_cabins" then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "inner_cabins_void_exit"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "inner_cabins_void_exit_5" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _t = math.max(1, H.rand_int(172800, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_UPDATE_EXIT_6", nil) end end
        ccb.presentation.notice(ctx:expand_text(services.translate("Something causes you to stop and reflect.  For a moment, you feel like you're supposed to think about something.  It passes.  Something is different.")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Something causes you to stop and reflect.  For a moment, you feel like you're supposed to think about something.  It passes.  Something is different.")))
        return true
    end
    return false
    end

    COND["EOC_INNER_CABINS_UPDATE_EXIT_4"] = function(ctx)
        return services.gameplay.environment.dimension() == "inner_cabins"
    end

    EOC["EOC_INNER_CABINS_UPDATE_EXIT_4"] = function(ctx)
    if services.gameplay.environment.dimension() == "inner_cabins" then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "inner_cabins_void_exit"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "inner_cabins_void_exit_4" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _t = math.max(1, H.rand_int(172800, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_UPDATE_EXIT_5", nil) end end
        ccb.presentation.notice(ctx:expand_text(services.translate("Something causes you to stop and reflect.  The air here smells clean.  Just… clean.  Something has changed.")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Something causes you to stop and reflect.  The air here smells clean.  Just… clean.  Something has changed.")))
        return true
    end
    return false
    end

    COND["EOC_INNER_CABINS_UPDATE_EXIT_3"] = function(ctx)
        return services.gameplay.environment.dimension() == "inner_cabins"
    end

    EOC["EOC_INNER_CABINS_UPDATE_EXIT_3"] = function(ctx)
    if services.gameplay.environment.dimension() == "inner_cabins" then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "inner_cabins_void_exit"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "inner_cabins_void_exit_3" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _t = math.max(1, H.rand_int(172800, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_UPDATE_EXIT_4", nil) end end
        ccb.presentation.notice(ctx:expand_text(services.translate("Something causes you to stop and reflect.  Something creaks in your mind's ear.  It sounds more like settling than aging.")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Something causes you to stop and reflect.  Something creaks in your mind's ear.  It sounds more like settling than aging.")))
        return true
    end
    return false
    end

    COND["EOC_INNER_CABINS_UPDATE_EXIT_2"] = function(ctx)
        return services.gameplay.environment.dimension() == "inner_cabins"
    end

    EOC["EOC_INNER_CABINS_UPDATE_EXIT_2"] = function(ctx)
    if services.gameplay.environment.dimension() == "inner_cabins" then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "inner_cabins_void_exit"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "inner_cabins_void_exit_2" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _t = math.max(1, H.rand_int(172800, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_UPDATE_EXIT_3", nil) end end
        ccb.presentation.notice(ctx:expand_text(services.translate("Something causes you to stop and reflect.  The sky here is a perfect grey gradient.  It doesn't change, only deepens.  The world has transformed in some way.")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Something causes you to stop and reflect.  The sky here is a perfect grey gradient.  It doesn't change, only deepens.  The world has transformed in some way.")))
        return true
    end
    return false
    end

    COND["EOC_INNER_CABINS_UPDATE_EXIT_1"] = function(ctx)
        return services.gameplay.environment.dimension() == "inner_cabins"
    end

    EOC["EOC_INNER_CABINS_UPDATE_EXIT_1"] = function(ctx)
    if services.gameplay.environment.dimension() == "inner_cabins" then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "inner_cabins_void_exit"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "inner_cabins_void_exit_1" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _t = math.max(1, H.rand_int(172800, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_UPDATE_EXIT_2", nil) end end
        ccb.presentation.notice(ctx:expand_text(services.translate("Something causes you to stop and reflect.  This place look exactly like you remember.  Yet, you don't recall ever being here.  Something has changed from how it was just a moment ago.  You feel it.")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Something causes you to stop and reflect.  This place look exactly like you remember.  Yet, you don't recall ever being here.  Something has changed from how it was just a moment ago.  You feel it.")))
        return true
    end
    return false
    end

    COND["EOC_PORTAL_INNER_CABINS"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_PORTAL_INNER_CABINS"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        do local _dr = services.relocation.travel_to_dimension("inner_cabins", { npc_travel_radius = 0, npc_travel_filter = "none" })
            if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Your surroundings warp and fold.")), 'good') end
            if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("You experience brief vertigo, but nothing dangerous seems to happen.")), 'bad') end
        end
        H.eoc_loc_var(H.u(ctx), ctx, "global", "inner_cabins_home_loc", { terrain = "inner_cabins_cabin" }, { special = H.safe_id('overmap_special', "inner_cabins_cabin") }, { kind = "furniture", id = H.safe_id("furniture", "f_bed") }, { target_max_radius = 20 }, nil, false, true, {  }, {  })
        H.teleport_to_var(ctx, "global", nil, "inner_cabins_home_loc", { force = true })
        ccb.presentation.notice(ctx:expand_text(services.translate("You dream you can fly over a vast plain of grass, mist in the air, clouds obscuring the sun.  You see \"home,\" whatever that means.  But there are other places.  Sad places.  And a dark place.\n\nAre you a traveler?  An explorer?  Do you find them?  Or do you enjoy your time here?  Do you just sleep it away?\n\nYou awake in bed.")))
        do local _t = math.max(1, H.rand_int(300, 7200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_UPDATE_EXIT_1", nil) end end
        H.set_var("global", nil, ctx, "interstice_counter", 600)
        H.set_var("global", nil, ctx, "previous_interstice_counter", 600)
        do local _g = H.safe_id('mutation', "INTERSTICE_SHRINKING"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _t = math.max(1, H.rand_int(60, 120)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_INNER_CABINS_INTERSTICE_COUNTER", nil) end end
        return true
    end
    return false
    end

    COND["EOC_PORTAL_TELEPORT_STUCK"] = function(ctx)
        return (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (H.global_var_num("portal_dungeon_level") == 0)
    end

    eoc_portal_teleport_stuck = function(ctx)
    if (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (H.global_var_num("portal_dungeon_level") == 0) then
        H.teleport_to_var(ctx, "actor", H.u(ctx), "stuck_teleport")
        do local _t = math.max(1, H.rand_int(3, 5)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PORTAL_TELEPORT_STUCK_LOOP", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_PORTAL_TELEPORT_STUCK"] = eoc_portal_teleport_stuck

    COND["EOC_PORTAL_TELEPORT_STUCK_LOOP"] = function(ctx)
        return (services.random.native_probability((3), (4)) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))) == true
    end

    EOC["EOC_PORTAL_TELEPORT_STUCK_LOOP"] = function(ctx)
    if services.random.native_probability((3), (4)) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        eoc_portal_teleport_stuck(H.sub_ctx(ctx))
        return true
    else
        do local _p = H.get_tripoint_var("actor", H.u(ctx), ctx, "stuck_teleport"); if _p then services.sound.emit(_p, 80, "alert", ctx:expand_text(services.translate("a loud tearing sound.")), false) end end
        return false
    end
    end

    COND["EOC_PORTAL_TELEPORT_STUCK_START"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_PORTAL_TELEPORT_STUCK_START"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "stuck_teleport", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        eoc_portal_teleport_stuck(H.sub_ctx(ctx))
        services.messages.add(ctx:expand_text(services.translate("The moment feels thick, as if it's not quite over.")), "bad")
        H.set_var("actor", H.u(ctx), ctx, "ire", (H.var_num(H.u(ctx), "ire")) - (2))
        return true
    end
    return false
    end

end
