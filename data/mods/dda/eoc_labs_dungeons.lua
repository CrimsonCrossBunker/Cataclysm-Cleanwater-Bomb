-- Domain EOC handlers: dda / eoc_labs_dungeons
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    EOC["BLACK_SECURITY_ALARM"] = function(ctx)
    if H.char_has_item(H.u(ctx), "id_science_security_black") then
        services.messages.add(ctx:expand_text(services.translate("Hello, valued employee.")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("Remain in place, unauthorized person.  Security has been activated.")), "neutral")
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "underground_lab_central_-6W"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "toxic_gas_corridor" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "underground_lab_central_-6W"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "lab_security_corridor_c" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "underground_lab_central_-6E"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "lab_security_corridor_d" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    end
    return true
    end

    EOC["BLUE_MAINTENANCE_ALARM"] = function(ctx)
    if H.char_has_item(H.u(ctx), "id_science_maintenance_blue") then
        services.messages.add(ctx:expand_text(services.translate("Hello, valued employee.")), "neutral")
        services.messages.add((services.snippets.native_random("lab_safety_maintenance_snippets") or ''), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("Remain in place, unauthorized person.  Security has been activated.")), "neutral")
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_2x2_cargo_NW"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "concrete_wall_o_lab_res_8_NW" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_2x2_cargo_NE"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "concrete_wall_o_lab_res_8_NE" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    end
    return true
    end

    EOC["BLUE_MAINTENANCE_ALARM2"] = function(ctx)
    if H.char_has_item(H.u(ctx), "id_science_maintenance_blue") then
        services.messages.add(ctx:expand_text(services.translate("Hello, valued employee.")), "neutral")
        services.messages.add((services.snippets.native_random("lab_safety_maintenance_snippets") or ''), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("Remain in place, unauthorized person.  Security has been activated.")), "neutral")
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "underground_lab_central_-6W"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "lab_security_corridor_e" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "underground_lab_central_-6E"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "lab_security_corridor_f" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    end
    return true
    end

    EOC["EOC_BALTHAZAR_TURRET_DEATH"] = function(ctx)
    H.set_var("global", nil, ctx, "balthazar_power", (H.global_var_num("balthazar_power")) - (2))
    H.run_eoc("EOC_BALTHAZAR_CHECK_PROGRESS", ctx, nil, nil, nil)
    return true
    end

    EOC["EOC_BEM_ANCHOR_SELLER_GONE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_ancilla_bar_remove_BEM_anchor_seller" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    EOC["EOC_BEM_HUMAN_SAMPLE_BUY"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_subline_a1"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "EOC_BEM_HUMAN_SAMPLE_BUY_MAP" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    COND["EOC_HAVE_U_BEEN_TO_MIGOS"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_portal", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_camp1", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_camp2", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_camp2-1", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_camp2-2", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_scout_tower_1", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_scout_tower_2", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_scout_tower_3", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_scout_tower_4", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_1", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_2", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_3", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_4", 3) end)())) == true
    end

    EOC["EOC_HAVE_U_BEEN_TO_MIGOS"] = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_portal", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_camp1", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_camp2", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_camp2-1", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_camp2-2", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_scout_tower_1", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_scout_tower_2", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_scout_tower_3", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mi-go_scout_tower_4", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_1", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_2", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_3", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_4", 3) end)()) then
        H.set_var("actor", H.u(ctx), ctx, "u_been_to_migos", "yes")
        return true
    end
    return false
    end

    EOC["EOC_LAB_MUTANT_FRIENDS"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "SPELL_ALLY_WITH_MUTANTS", false, nil)
    return true
    end

    EOC["EOC_LAB_MUTANT_NO_MUTAGENS"] = function(ctx)
    H.eoc_map_run_item_eocs(H.u(ctx), ctx, "all", nil, 0, 50, nil, { { id = "box_small_plastic" } }, { "EOC_DELETE_STARTER_MUTAGENS" })
    return true
    end

    EOC["EOC_LIXA_experiment_computer"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_LIXA_presentation_computer"] = function(ctx)
    if H.u(ctx) then services.characters.open_topic(H.u(ctx), "LIXA_presentation_computer_main") end
    return true
    end

    EOC["EOC_MSU14_COMPUTER"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_PREPPER_1_COMPUTER"] = function(ctx)
    if H.u(ctx) then services.characters.open_topic(H.u(ctx), "COMP_PREPPER_1_MAIN") end
    return true
    end

    EOC["EOC_RET_COMM_HOME"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_RET_COMM_OFFICE"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    COND["EOC_RandEnc_RC_JohnBailey_add"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 30) end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 2) end)())) and (not services.gameplay.environment.is_night()) and services.random.native_probability(1, (15)) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_flag_FMShopkeep_Mission1", ""))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_JohnBailey_RandEnc"), 1) >= 259200)) == true
    end

    EOC["EOC_RandEnc_RC_JohnBailey_add"] = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 30) end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 2) end)())) and (not services.gameplay.environment.is_night()) and services.random.native_probability(1, (15)) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_flag_FMShopkeep_Mission1", ""))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_JohnBailey_RandEnc"), 1) >= 259200) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "evac_center_13"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_RandEnc_RC_JohnBailey_add" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("actor", H.u(ctx), ctx, "timer_JohnBailey_RandEnc", services.turn())
        H.eoc_loc_var(H.u(ctx), ctx, "global", "randenc_johnbailey_loc", { terrain = "evac_center_13" }, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("global", nil, ctx, "RC_JohnBailey_visiting", 1)
        return true
    end
    return false
    end

    COND["EOC_RandEnc_RC_JohnBailey_remove"] = function(ctx)
        return (((H.time_since(H.var_num_opt(H.u(ctx), "timer_JohnBailey_RandEnc"), 1) > 21600) or services.gameplay.environment.is_night()) and (H.global_var_num("RC_JohnBailey_visiting") == 1) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 2) end)()))) == true
    end

    EOC["EOC_RandEnc_RC_JohnBailey_remove"] = function(ctx)
    if ((H.time_since(H.var_num_opt(H.u(ctx), "timer_JohnBailey_RandEnc"), 1) > 21600) or services.gameplay.environment.is_night()) and (H.global_var_num("RC_JohnBailey_visiting") == 1) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 2) end)())) then
        do local _p = H.get_tripoint_var("global", nil, ctx, "randenc_johnbailey_loc"); if _p then local _omt = _p:project_to('omt'); local _om = "evac_center_13"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_RandEnc_RC_Shoppers_remove" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("global", nil, ctx, "RC_JohnBailey_visiting", 0)
        return true
    end
    return false
    end

    COND["EOC_RandEnc_RC_Shoppers_add"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 30) end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 2) end)())) and (not services.gameplay.environment.is_night()) and services.random.native_probability(1, (10)) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_flag_FMShopkeep_Mission1", ""))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_RC_Shoppers_RandEnc"), 1) >= 86400)) == true
    end

    EOC["EOC_RandEnc_RC_Shoppers_add"] = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 30) end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 2) end)())) and (not services.gameplay.environment.is_night()) and services.random.native_probability(1, (10)) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_flag_FMShopkeep_Mission1", ""))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_RC_Shoppers_RandEnc"), 1) >= 86400) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "evac_center_13"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_RandEnc_RC_Shoppers_add" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("actor", H.u(ctx), ctx, "timer_RC_Shoppers_RandEnc", services.turn())
        H.eoc_loc_var(H.u(ctx), ctx, "global", "randenc_shoppers_loc", { terrain = "evac_center_13" }, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("global", nil, ctx, "RC_Shoppers_visiting", 1)
        return true
    end
    return false
    end

    COND["EOC_RandEnc_RC_Shoppers_remove"] = function(ctx)
        return (((H.time_since(H.var_num_opt(H.u(ctx), "timer_RC_Shoppers_RandEnc"), 1) > 21600) or services.gameplay.environment.is_night()) and (H.global_var_num("RC_Shoppers_visiting") == 1) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 2) end)()))) == true
    end

    EOC["EOC_RandEnc_RC_Shoppers_remove"] = function(ctx)
    if ((H.time_since(H.var_num_opt(H.u(ctx), "timer_RC_Shoppers_RandEnc"), 1) > 21600) or services.gameplay.environment.is_night()) and (H.global_var_num("RC_Shoppers_visiting") == 1) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 2) end)())) then
        do local _p = H.get_tripoint_var("global", nil, ctx, "randenc_shoppers_loc"); if _p then local _omt = _p:project_to('omt'); local _om = "evac_center_13"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_RandEnc_RC_Shoppers_remove" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("global", nil, ctx, "RC_Shoppers_visiting", 0)
        return true
    end
    return false
    end

    COND["EOC_RandEnc_remove"] = function(ctx)
        return (H.time_since(H.var_num_opt(H.u(ctx), "timer_caravan_RandEnc"), 1) > 3600) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), H.var_str("global", nil, ctx, "random_encounter_omt", ""), 2) end)())) and (H.global_var_num("RandEnc") == 1)
    end

    EOC["EOC_RandEnc_remove"] = function(ctx)
    if (H.time_since(H.var_num_opt(H.u(ctx), "timer_caravan_RandEnc"), 1) > 3600) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), H.var_str("global", nil, ctx, "random_encounter_omt", ""), 2) end)())) and (H.global_var_num("RandEnc") == 1) then
        do local _p = H.get_tripoint_var("global", nil, ctx, "randenc_loc"); if _p then local _omt = _p:project_to('omt'); local _om = H.var_str("global", nil, ctx, "random_encounter_omt", ""); local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ H.var_str("global", nil, ctx, "random_encounter_map_remove", "") }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("global", nil, ctx, "RandEnc", 0)
        return true
    end
    return false
    end

    EOC["EOC_SD_Computer"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_TRAIN_DATA_COMPUTER"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    COND["EOC_barricaded_church_nearby"] = function(ctx)
        return ((((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "xedra_rural_church_parking", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "xedra_rural_church", 1) end)())) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "knows_xedra_field_station_1", ""))))) == true
    end

    EOC["EOC_barricaded_church_nearby"] = function(ctx)
    if (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "xedra_rural_church_parking", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "xedra_rural_church", 1) end)())) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "knows_xedra_field_station_1", "")))) then
        H.set_var("actor", H.u(ctx), ctx, "knows_xedra_field_station_1", "yes")
        return true
    end
    return false
    end

    COND["EOC_fishing_shack_nearby"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "xedra_fishing_shack_0", 1) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "knows_xedra_field_station_3", ""))))) == true
    end

    EOC["EOC_fishing_shack_nearby"] = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "xedra_fishing_shack_0", 1) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "knows_xedra_field_station_3", "")))) then
        H.set_var("actor", H.u(ctx), ctx, "knows_xedra_field_station_3", "yes")
        return true
    end
    return false
    end

    EOC["EOC_map_condition_test"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "context", "check_loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
    if (function() local p = H.get_tripoint_var("context", nil, ctx, "check_loc"); return p ~= nil and services.overmap.is_in_city(p) == true end)() then
        services.messages.add(ctx:expand_text(services.translate("Inside city")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("Outside city")), "neutral")
    end
    H.eoc_loc_var(H.u(ctx), ctx, "context", "loc", nil, nil, nil, nil, { dy = -1 }, false, true, {  }, {  })
    if (function() local p = H.get_tripoint_var("context", nil, ctx, "loc"); local fg = H.safe_id('json_flag', "TRANSPARENT"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "TRANSPARENT") end)() then
        services.messages.add(ctx:expand_text(services.translate("North terrain: TRANSPARENT")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("North terrain: Not TRANSPARENT")), "neutral")
    end
    if (function() local p = H.get_tripoint_var("context", nil, ctx, "loc"); local fg = H.safe_id('json_flag', "TRANSPARENT"); return p ~= nil and fg ~= nil and services.gameplay.environment.furniture_has_flag(p, "TRANSPARENT") end)() then
        services.messages.add(ctx:expand_text(services.translate("North furniture: TRANSPARENT")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("North furniture: Not TRANSPARENT")), "neutral")
    end
    H.eoc_loc_var(H.u(ctx), ctx, "context", "loc", nil, nil, nil, nil, { dx = 1 }, false, true, {  }, {  })
    if (function() local p = H.get_tripoint_var("context", nil, ctx, "loc"); local fg = H.safe_id('json_flag', "TRANSPARENT"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "TRANSPARENT") end)() then
        services.messages.add(ctx:expand_text(services.translate("East terrain: TRANSPARENT")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("East terrain: Not TRANSPARENT")), "neutral")
    end
    if (function() local p = H.get_tripoint_var("context", nil, ctx, "loc"); local fg = H.safe_id('json_flag', "TRANSPARENT"); return p ~= nil and fg ~= nil and services.gameplay.environment.furniture_has_flag(p, "TRANSPARENT") end)() then
        services.messages.add(ctx:expand_text(services.translate("East furniture: TRANSPARENT")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("East furniture: Not TRANSPARENT")), "neutral")
    end
    H.eoc_loc_var(H.u(ctx), ctx, "context", "loc", nil, nil, nil, nil, { dy = 1 }, false, true, {  }, {  })
    if (function() local p = H.get_tripoint_var("context", nil, ctx, "loc"); local fg = H.safe_id('json_flag', "TRANSPARENT"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "TRANSPARENT") end)() then
        services.messages.add(ctx:expand_text(services.translate("South terrain: TRANSPARENT")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("South terrain: Not TRANSPARENT")), "neutral")
    end
    if (function() local p = H.get_tripoint_var("context", nil, ctx, "loc"); local fg = H.safe_id('json_flag', "TRANSPARENT"); return p ~= nil and fg ~= nil and services.gameplay.environment.furniture_has_flag(p, "TRANSPARENT") end)() then
        services.messages.add(ctx:expand_text(services.translate("South furniture: TRANSPARENT")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("South furniture: Not TRANSPARENT")), "neutral")
    end
    H.eoc_loc_var(H.u(ctx), ctx, "context", "loc", nil, nil, nil, nil, { dx = -1 }, false, true, {  }, {  })
    if (function() local p = H.get_tripoint_var("context", nil, ctx, "loc"); local fg = H.safe_id('json_flag', "TRANSPARENT"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "TRANSPARENT") end)() then
        services.messages.add(ctx:expand_text(services.translate("West terrain: TRANSPARENT")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("West terrain: Not TRANSPARENT")), "neutral")
    end
    if (function() local p = H.get_tripoint_var("context", nil, ctx, "loc"); local fg = H.safe_id('json_flag', "TRANSPARENT"); return p ~= nil and fg ~= nil and services.gameplay.environment.furniture_has_flag(p, "TRANSPARENT") end)() then
        services.messages.add(ctx:expand_text(services.translate("West furniture: TRANSPARENT")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("West furniture: Not TRANSPARENT")), "neutral")
    end
    return true
    end

    COND["EOC_morgantown_nearby"] = function(ctx)
        return ((((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "morgantown_forest_fence_s", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "morgantown_forest_fence_corner", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "morgantown_forest_fence_entry", 1) end)())) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "knows_xedra_field_station_2", ""))))) == true
    end

    EOC["EOC_morgantown_nearby"] = function(ctx)
    if (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "morgantown_forest_fence_s", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "morgantown_forest_fence_corner", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "morgantown_forest_fence_entry", 1) end)())) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "knows_xedra_field_station_2", "")))) then
        H.set_var("actor", H.u(ctx), ctx, "knows_xedra_field_station_2", "yes")
        return true
    end
    return false
    end

    COND["EOC_reroll_bar_mercs"] = function(ctx)
        return (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "robofachq_subcc_a2", 1) end)())) and (H.global_var_num("ancilla_bar_exists") == 1)
    end

    EOC["EOC_reroll_bar_mercs"] = function(ctx)
    if (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "robofachq_subcc_a2", 1) end)())) and (H.global_var_num("ancilla_bar_exists") == 1) then
        do local _p = H.get_tripoint_var("global", nil, ctx, "ancilla_bar_loc"); if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_subcc_a2"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_ancilla_bar_remove_BEMs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "ancilla_bar_loc"); if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_subcc_a2"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_ancilla_bar_place_BEMs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    EOC["EOC_scenario_blood"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "SCENARIO_BLOOD" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    EOC["EOC_scenario_fire"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "SCENARIO_FIRE" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    EOC["EOC_scenario_smoke"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "SCENARIO_SMOKE" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    EOC["GREEN_MAINTENANCE_ALARM"] = function(ctx)
    if H.char_has_item(H.u(ctx), "id_science_maintenance_green") then
        services.messages.add(ctx:expand_text(services.translate("Hello, valued employee.")), "neutral")
        services.messages.add((services.snippets.native_random("lab_safety_maintenance_snippets") or ''), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("Remain in place, unauthorized person.  Security has been activated.")), "neutral")
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_CORE_2x1_EC_ground"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "bots_center_garage" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    end
    return true
    end

    EOC["GREEN_RESEARCHER_ALARM"] = function(ctx)
    if H.char_has_item(H.u(ctx), "id_science_mutagen_green") then
        services.messages.add(ctx:expand_text(services.translate("Hello, valued employee.")), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("Remain in place, unauthorized person.  Security has been activated.")), "neutral")
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_res_8_NW"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "bot_release_rearcher_green" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_res_8_NE"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "bot_release_rearcher_green_2" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_res_8_NWD"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "bot_release_rearcher_green" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    end
    return true
    end

    EOC["YELLOW_MAINTENANCE_ALARM"] = function(ctx)
    if H.char_has_item(H.u(ctx), "id_science_maintenance_yellow") then
        services.messages.add(ctx:expand_text(services.translate("Hello, valued employee.")), "neutral")
        services.messages.add((services.snippets.native_random("lab_safety_maintenance_snippets") or ''), "neutral")
    else
        services.messages.add(ctx:expand_text(services.translate("Remain in place, unauthorized person.  Security has been activated.")), "neutral")
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_res_8_NWD"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "concrete_wall_o_lab_res_8_NW" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_res_8_NED"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "concrete_wall_o_lab_res_8_NE" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    end
    return true
    end

    COND["ambient_lab_subway"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_subway")) == true
    end

    EOC["ambient_lab_subway"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_subway") then
        services.messages.add((services.snippets.native_random("<AMBIENT_LAB_SUBWAY>") or ''), "neutral")
        return true
    end
    return false
    end

    COND["ambient_sewer"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "sewer")) == true
    end

    EOC["ambient_sewer"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "sewer") then
        services.messages.add((services.snippets.native_random("<AMBIENT_SEWER>") or ''), "neutral")
        return true
    end
    return false
    end

    COND["ambient_subway"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "subway")) == true
    end

    EOC["ambient_subway"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "subway") then
        services.messages.add((services.snippets.native_random("<AMBIENT_SUBWAY>") or ''), "neutral")
        return true
    end
    return false
    end

    COND["lab_1x1x2_RES_8_check_MAINT"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_1x1_RES_8_commons_MAINT") and (not (H.char_has_item(H.u(ctx), "id_science_maintenance_yellow")))) == true
    end

    EOC["lab_1x1x2_RES_8_check_MAINT"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_1x1_RES_8_commons_MAINT") and (not (H.char_has_item(H.u(ctx), "id_science_maintenance_yellow"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_1x1_RES_8_commons_MAINT"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_3" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_1x1x2_RES_8_check_SEC"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_1x1_RES_8_commons_SEC") and (not (H.char_has_item(H.u(ctx), "id_science_security_yellow")))) == true
    end

    EOC["lab_1x1x2_RES_8_check_SEC"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_1x1_RES_8_commons_SEC") and (not (H.char_has_item(H.u(ctx), "id_science_security_yellow"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_1x1_RES_8_commons_SEC"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_3" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_check_magenta_security_drop"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_security_z-1") and H.char_has_item(H.u(ctx), "id_science_security_yellow") and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "check_trap_trigger_valid_security_employee", ""))))) == true
    end

    EOC["lab_check_magenta_security_drop"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_security_z-1") and H.char_has_item(H.u(ctx), "id_science_security_yellow") and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "check_trap_trigger_valid_security_employee", "")))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_security_z-1"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "magenta_security_card_spawn" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("actor", H.u(ctx), ctx, "check_trap_trigger_valid_security_employee", "yes")
        return true
    end
    return false
    end

    COND["lab_concourse_bot_release"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_CORE_2x1_1DN") and (not (H.char_has_item(H.u(ctx), "id_science_maintenance_yellow") or H.char_has_item(H.u(ctx), "id_science_transport_1") or H.char_has_item(H.u(ctx), "id_science_visitor_1") or H.char_has_item(H.u(ctx), "id_science_maintenance_green") or H.char_has_item(H.u(ctx), "id_science_maintenance_blue") or H.char_has_item(H.u(ctx), "id_science_security_yellow") or H.char_has_item(H.u(ctx), "id_science_security_magenta") or H.char_has_item(H.u(ctx), "id_science_security_black") or H.char_has_item(H.u(ctx), "id_science_mutagen_green") or H.char_has_item(H.u(ctx), "id_science_mutagen_pink") or H.char_has_item(H.u(ctx), "id_science_mutagen_cyan") or H.char_has_item(H.u(ctx), "id_science_medical_red")))) == true
    end

    EOC["lab_concourse_bot_release"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_CORE_2x1_1DN") and (not (H.char_has_item(H.u(ctx), "id_science_maintenance_yellow") or H.char_has_item(H.u(ctx), "id_science_transport_1") or H.char_has_item(H.u(ctx), "id_science_visitor_1") or H.char_has_item(H.u(ctx), "id_science_maintenance_green") or H.char_has_item(H.u(ctx), "id_science_maintenance_blue") or H.char_has_item(H.u(ctx), "id_science_security_yellow") or H.char_has_item(H.u(ctx), "id_science_security_magenta") or H.char_has_item(H.u(ctx), "id_science_security_black") or H.char_has_item(H.u(ctx), "id_science_mutagen_green") or H.char_has_item(H.u(ctx), "id_science_mutagen_pink") or H.char_has_item(H.u(ctx), "id_science_mutagen_cyan") or H.char_has_item(H.u(ctx), "id_science_medical_red"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_CORE_2x1_1DN"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_concourse" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_concourse_bot_release_2"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_CORE_2x1_2DN") and (not (H.char_has_item(H.u(ctx), "id_science_transport_1") or H.char_has_item(H.u(ctx), "id_science_visitor_1") or H.char_has_item(H.u(ctx), "id_science_maintenance_yellow") or H.char_has_item(H.u(ctx), "id_science_maintenance_green") or H.char_has_item(H.u(ctx), "id_science_maintenance_blue") or H.char_has_item(H.u(ctx), "id_science_security_yellow") or H.char_has_item(H.u(ctx), "id_science_security_magenta") or H.char_has_item(H.u(ctx), "id_science_security_black") or H.char_has_item(H.u(ctx), "id_science_mutagen_green") or H.char_has_item(H.u(ctx), "id_science_mutagen_pink") or H.char_has_item(H.u(ctx), "id_science_mutagen_cyan") or H.char_has_item(H.u(ctx), "id_science_medical_red")))) == true
    end

    EOC["lab_concourse_bot_release_2"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_CORE_2x1_2DN") and (not (H.char_has_item(H.u(ctx), "id_science_transport_1") or H.char_has_item(H.u(ctx), "id_science_visitor_1") or H.char_has_item(H.u(ctx), "id_science_maintenance_yellow") or H.char_has_item(H.u(ctx), "id_science_maintenance_green") or H.char_has_item(H.u(ctx), "id_science_maintenance_blue") or H.char_has_item(H.u(ctx), "id_science_security_yellow") or H.char_has_item(H.u(ctx), "id_science_security_magenta") or H.char_has_item(H.u(ctx), "id_science_security_black") or H.char_has_item(H.u(ctx), "id_science_mutagen_green") or H.char_has_item(H.u(ctx), "id_science_mutagen_pink") or H.char_has_item(H.u(ctx), "id_science_mutagen_cyan") or H.char_has_item(H.u(ctx), "id_science_medical_red"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_CORE_2x1_2DN"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_concourse_2" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_cyan_mutagen_check"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_2_NE") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_cyan")))) == true
    end

    EOC["lab_cyan_mutagen_check"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_2_NE") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_cyan"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_2x2_MUT_tier_2_NE"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_5" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_cyan_mutagen_check_2"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_2_NW_final_flr") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_cyan")))) == true
    end

    EOC["lab_cyan_mutagen_check_2"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_2_NW_final_flr") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_cyan"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_2x2_MUT_tier_2_NW_final_flr"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_6" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_cyan_mutagen_check_3"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_2_SW") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_cyan")))) == true
    end

    EOC["lab_cyan_mutagen_check_3"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_2_SW") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_cyan"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_2x2_MUT_tier_2_SW"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_7" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_cyan_mutagen_check_4"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_2_SE") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_cyan")))) == true
    end

    EOC["lab_cyan_mutagen_check_4"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_2_SE") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_cyan"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_2x2_MUT_tier_2_SE"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_8" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_magenta_security_check"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_security_z-5") and (not (H.char_has_item(H.u(ctx), "id_science_security_magenta")))) == true
    end

    EOC["lab_magenta_security_check"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_security_z-5") and (not (H.char_has_item(H.u(ctx), "id_science_security_magenta"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_security_z-5"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_4" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_pink_mutagen_check"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_1_NE") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_pink")))) == true
    end

    EOC["lab_pink_mutagen_check"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_1_NE") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_pink"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_2x2_MUT_tier_1_NE"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_5" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_pink_mutagen_check_2"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_1_NW") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_pink")))) == true
    end

    EOC["lab_pink_mutagen_check_2"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_1_NW") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_pink"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_2x2_MUT_tier_1_NW"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_6" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_pink_mutagen_check_3"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_1_SW") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_pink")))) == true
    end

    EOC["lab_pink_mutagen_check_3"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_1_SW") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_pink"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_2x2_MUT_tier_1_SW"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_7" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_pink_mutagen_check_4"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_1_SE") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_pink")))) == true
    end

    EOC["lab_pink_mutagen_check_4"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_2x2_MUT_tier_1_SE") and (not (H.char_has_item(H.u(ctx), "id_science_mutagen_pink"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_2x2_MUT_tier_1_SE"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_8" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_security_check"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_1x1x2_RES_8_apartments_lower") and (not (H.char_has_item(H.u(ctx), "id_science_medical_red")))) == true
    end

    EOC["lab_security_check"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_1x1x2_RES_8_apartments_lower") and (not (H.char_has_item(H.u(ctx), "id_science_medical_red"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_health_z-3_A"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_the_bots" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_security_check_surface_1"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_CORE_2x1_WC_ground") and (not (H.char_has_item(H.u(ctx), "id_science_maintenance_green")))) == true
    end

    EOC["lab_security_check_surface_1"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_CORE_2x1_WC_ground") and (not (H.char_has_item(H.u(ctx), "id_science_maintenance_green"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_security_z0"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_bots_garage" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_CORE_2x1_WC_ground"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "open_walls_garage" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_security_check_surface_2"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_res_8_SWD_ground") and (not (H.char_has_item(H.u(ctx), "id_science_maintenance_green")))) == true
    end

    EOC["lab_security_check_surface_2"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_res_8_SWD_ground") and (not (H.char_has_item(H.u(ctx), "id_science_maintenance_green"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_res_8_SED_ground"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_the_bots_2" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["lab_security_check_surface_3"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "lab_res_8_SWU_ground") and (not (H.char_has_item(H.u(ctx), "id_science_maintenance_green")))) == true
    end

    EOC["lab_security_check_surface_3"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "lab_res_8_SWU_ground") and (not (H.char_has_item(H.u(ctx), "id_science_maintenance_green"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "lab_res_8_SEU_ground"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "release_the_bots_2" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end

    COND["scenario_trapped_in_labyrinth_recurring"] = function(ctx)
        return ("yes" == (H.var_str("actor", H.u(ctx), ctx, "scenario_trapped_in_labyrinth", ""))) and (not (H.char_has_trait(H.u(ctx), "NL_MUTE") == 1)) and H.char_has_bionic(H.u(ctx), "bio_nl_collar") and (not (services.gameplay.environment.dimension() == "netherum_labyrinth")) and (not (services.gameplay.environment.dimension() == "netherum_labyrinth2")) and (not (services.gameplay.environment.dimension() == "netherum_labyrinth_safehouse")) and (not (services.gameplay.environment.dimension() == "scarlet"))
    end

    EOC["scenario_trapped_in_labyrinth_recurring"] = function(ctx)
    if ("yes" == (H.var_str("actor", H.u(ctx), ctx, "scenario_trapped_in_labyrinth", ""))) and (not (H.char_has_trait(H.u(ctx), "NL_MUTE") == 1)) and H.char_has_bionic(H.u(ctx), "bio_nl_collar") and (not (services.gameplay.environment.dimension() == "netherum_labyrinth")) and (not (services.gameplay.environment.dimension() == "netherum_labyrinth2")) and (not (services.gameplay.environment.dimension() == "netherum_labyrinth_safehouse")) and (not (services.gameplay.environment.dimension() == "scarlet")) then
        H.lose_bionic(H.u(ctx), "bio_nl_collar")
        H.add_bionic(H.u(ctx), "bio_nl_collar_deactivated")
        ccb.presentation.notice(ctx:expand_text(services.translate("You feel very far away from AltarOS and the labyrinthine structures it inhabits.  Freedom feels within reach.")))
        return true
    end
    return false
    end

    COND["sewer_morale_debuff"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "sewer") or H.char_at_om_location(H.u(ctx), "pump_station_3") or H.char_at_om_location(H.u(ctx), "pump_station_4") or H.char_at_om_location(H.u(ctx), "pump_station_5")) == true
    end

    EOC["sewer_morale_debuff"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "sewer") or H.char_at_om_location(H.u(ctx), "pump_station_3") or H.char_at_om_location(H.u(ctx), "pump_station_4") or H.char_at_om_location(H.u(ctx), "pump_station_5") then
        services.messages.add((services.snippets.native_random("<SEWER_MORALE_DEBUFF>") or ''), "neutral")
        if H.char_has_trait(H.u(ctx), "SQUEAMISH") == 1 then
            do local _g = H.safe_id('morale', "morale_hates_sewer"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -20, -40, { duration = services.time.duration_from_turns(3600), decay_start = services.time.duration_from_turns(3600) }) end end
        else
            do local _g = H.safe_id('morale', "morale_dislikes_sewer"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -10, -20, { duration = services.time.duration_from_turns(3600), decay_start = services.time.duration_from_turns(3600) }) end end
        end
        return true
    end
    return false
    end

    COND["theresa_remove"] = function(ctx)
        return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_completed_theresa_going_away", ""))) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_3", 12) end)())) == true
    end

    EOC["theresa_remove"] = function(ctx)
    if ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_completed_theresa_going_away", ""))) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_3", 12) end)()) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "godco_3"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "theresa_remove" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("actor", H.u(ctx), ctx, "general_completed_theresa_going_away", nil)
        H.set_var("actor", H.u(ctx), ctx, "general_completed_theresa_gone", "yes")
        return true
    end
    return false
    end

end
