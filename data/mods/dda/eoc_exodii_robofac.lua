-- Domain EOC handlers: dda / eoc_exodii_robofac
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_balthazar_gone
    local eoc_balthazar_set_up_solar
    local eoc_exodii_fm_updates_recurrance_event_exodii
    local eoc_exodii_fm_updates_recurrance_event_fm
    local eoc_exodii_fm_update_build_base_at_exodii
    local eoc_exodii_fm_update_place_autodoc
    local eoc_robofac_hq_place_ancilla_autodoc
    local eoc_robofac_hq_place_ancilla_bar
    local eoc_robofac_hq_place_ancilla_bionic_garage
    local eoc_robofac_hq_place_ancilla_fortress
    local eoc_robofac_hq_surface_sandbags
    local eoc_robofac_lock_intercom
    local eoc_pat_ar_scan
    local eoc_robofac_hq_update_event
    local eoc_pat_ar_activate
    local eoc_daily_balthazar_power

    eoc_balthazar_gone = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "balthazar_bunker_01"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_balthazar_intercom" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.set_var("global", nil, ctx, "balthazar_power", 0)
    H.set_var("global", nil, ctx, "balthazar_destroyed", 1)
    H.set_var("global", nil, ctx, "balthazar_daily_power_gain", 0)
    return true
    end
    EOC["EOC_BALTHAZAR_GONE"] = eoc_balthazar_gone

    eoc_balthazar_set_up_solar = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "balthazar_bunker_02"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "balthazar_bunker_solar_panel_row_l" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "balthazar_bunker_03"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "balthazar_bunker_solar_panel_row_r" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.set_var("global", nil, ctx, "balthazar_power", (H.global_var_num("balthazar_power")) + (20))
    H.set_var("global", nil, ctx, "balthazar_daily_power_gain", (H.global_var_num("balthazar_daily_power_gain")) + (1))
    H.set_var("global", nil, ctx, "balthazar_solar_power", 1)
    return true
    end
    EOC["EOC_BALTHAZAR_SET_UP_SOLAR"] = eoc_balthazar_set_up_solar

    COND["EOC_BARRY_CHECK_IF_HOME"] = function(ctx)
        return H.global_var_num("barry_travelling_home") == 1
    end

    EOC["EOC_BARRY_CHECK_IF_HOME"] = function(ctx)
    if H.global_var_num("barry_travelling_home") == 1 then
        do for _, _uid in ipairs({ "BARRY_MISSION" }) do local r = services.npcs.find_unique(_uid); if r.ok and r.value then for _, _eid in ipairs({ "EOC_BARRY_CHECK_IF_HOME_TRUE_EFFECT" }) do H.run_eoc(_eid, ctx, nil, r.value, ctx.u) end end end end
        return true
    end
    return false
    end

    EOC["EOC_BARRY_CHECK_IF_HOME_DEACTIVATE"] = function(ctx)
    H.set_var("global", nil, ctx, "barry_travelling_home", 2)
    return true
    end

    EOC["EOC_BARRY_LEAVE"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "invasion_map", { terrain = "horse_farm_isherwood_13" }, { z = 0 }, nil, nil, nil, false, true, {  }, {  })
    H.teleport_to_var(ctx, "global", nil, "invasion_map", { force = true })
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "horse_farm_isherwood_13"; local _sp = "Isherwood Farm Mutable"; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_barry_and_company" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    EOC["EOC_BARRY_TELEPORT_HOME"] = function(ctx)
        H.eoc_loc_var(H.u(ctx), ctx, "global", "barry_return_home_map", { terrain = "horse_farm_isherwood_14" }, { special = H.safe_id('overmap_special', "Isherwood Farm Mutable"), z = 0 }, { kind = "terrain", id = H.safe_id("terrain", "t_dirt") }, { min_radius = 0, max_radius = 0, target_max_radius = 30 }, nil, false, true, {  }, {  })
        H.teleport_to_var(ctx, "global", nil, "barry_return_home_map")
        return true
    end

    EOC["EOC_BARRY_TRAVEL_HOME"] = function(ctx)
    do local _a = H.u(ctx); local _cs = H.creature_snap(_a); if _a and _cs then local _omt = services.overmap.find_target(_cs.position:project_to('omt'), "horse_farm_isherwood_14", { special = H.safe_id('overmap_special', "Isherwood Farm Mutable") }); if _omt then services.npcs.set_goal(_a, _omt) end end end
    return true
    end

    COND["EOC_CONDITION_EXODII_MERCHANT_HATES_HUB_CYBORGS"] = function(ctx)
        return H.char_has_bionic(H.u(ctx), "bio_robofac_xmarm") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmleg") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmback") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens")
    end

    EOC["EOC_CONDITION_EXODII_MERCHANT_HATES_HUB_CYBORGS"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_robofac_xmarm") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmleg") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmback") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens") then
        return true
    end
    return false
    end

    COND["EOC_EXODII_FM_UPDATES_RECURRANCE_EVENT_EXODII"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.closest(s.creature.position:project_to('omt'), { types = { "exodii_base_x0y3z0" }, radius = 180, radius_z = 0 }).ok == true end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "exodii_base_x0y3z0", 2) end)()))) == true
    end

    eoc_exodii_fm_updates_recurrance_event_exodii = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.closest(s.creature.position:project_to('omt'), { types = { "exodii_base_x0y3z0" }, radius = 180, radius_z = 0 }).ok == true end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "exodii_base_x0y3z0", 2) end)())) then
        if ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 60) and (H.global_var_num("FM_exodii_caravan_placed") ~= 1) then
            H.set_var("global", nil, ctx, "FM_exodii_caravan_placed", 1)
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "exodii_base_x0y3z0"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "EXODII_FM_UPDATE_PLACE_TENTS" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
        if ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 120) and (H.global_var_num("FM_exodii_butte_building_placed") ~= 1) then
            H.set_var("global", nil, ctx, "FM_exodii_butte_building_placed", 1)
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "exo_base_safehouse_stone_0"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "EXODII_FM_UPDATE_PLACE_WAREHOUSE" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
        return true
    end
    return false
    end
    EOC["EOC_EXODII_FM_UPDATES_RECURRANCE_EVENT_EXODII"] = eoc_exodii_fm_updates_recurrance_event_exodii

    COND["EOC_EXODII_FM_UPDATES_RECURRANCE_EVENT_FM"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.closest(s.creature.position:project_to('omt'), { types = { "evac_center_17" }, radius = 180, radius_z = 0 }).ok == true end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_17", 2) end)()))) == true
    end

    eoc_exodii_fm_updates_recurrance_event_fm = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.closest(s.creature.position:project_to('omt'), { types = { "evac_center_17" }, radius = 180, radius_z = 0 }).ok == true end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_17", 2) end)())) then
        if ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 360) and (H.global_var_num("FM_exodii_autodoc_placed") ~= 1) then
            H.set_var("global", nil, ctx, "FM_exodii_autodoc_placed", 1)
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "evac_center_17"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "EXODII_FM_UPDATE_PLACE_AUTODOC" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
        return true
    end
    return false
    end
    EOC["EOC_EXODII_FM_UPDATES_RECURRANCE_EVENT_FM"] = eoc_exodii_fm_updates_recurrance_event_fm

    COND["EOC_EXODII_FM_UPDATE_BUILD_BASE_AT_EXODII"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.closest(s.creature.position:project_to('omt'), { types = { "exodii_base_x0y3z0" }, radius = 180, radius_z = 0 }).ok == true end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "exodii_base_x0y3z0", 2) end)()))) == true
    end

    eoc_exodii_fm_update_build_base_at_exodii = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.closest(s.creature.position:project_to('omt'), { types = { "exodii_base_x0y3z0" }, radius = 180, radius_z = 0 }).ok == true end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "exodii_base_x0y3z0", 2) end)())) then
        H.set_var("global", nil, ctx, "FM_exodii_caravan_placed", 1)
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "exodii_base_x0y3z0"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "EXODII_FM_UPDATE_PLACE_TENTS" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        if H.global_var_num("exodii_FM_butte_building") == 1 then
            H.set_var("global", nil, ctx, "FM_exodii_butte_building_placed", 1)
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "exo_base_safehouse_stone_0"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "EXODII_FM_UPDATE_PLACE_WAREHOUSE" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
        return true
    else
        do local _t = math.max(1, 43200); if services.characters then ccb.tasks.after(_t, "eoc:EOC_EXODII_FM_UPDATE_BUILD_BASE_AT_EXODII", nil) end end
        return false
    end
    end
    EOC["EOC_EXODII_FM_UPDATE_BUILD_BASE_AT_EXODII"] = eoc_exodii_fm_update_build_base_at_exodii

    COND["EOC_EXODII_FM_UPDATE_PLACE_AUTODOC"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.closest(s.creature.position:project_to('omt'), { types = { "evac_center_17" }, radius = 180, radius_z = 0 }).ok == true end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_17", 2) end)()))) == true
    end

    eoc_exodii_fm_update_place_autodoc = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.closest(s.creature.position:project_to('omt'), { types = { "evac_center_17" }, radius = 180, radius_z = 0 }).ok == true end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_17", 2) end)())) then
        if H.global_var_num("exodii_FM_autodoc") == 1 then
            H.set_var("global", nil, ctx, "FM_exodii_autodoc_placed", 1)
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "evac_center_17"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "EXODII_FM_UPDATE_PLACE_AUTODOC" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
        return true
    else
        do local _t = math.max(1, 43200); if services.characters then ccb.tasks.after(_t, "eoc:EOC_EXODII_FM_UPDATE_PLACE_AUTODOC", nil) end end
        return false
    end
    end
    EOC["EOC_EXODII_FM_UPDATE_PLACE_AUTODOC"] = eoc_exodii_fm_update_place_autodoc

    EOC["EOC_EXODII_HATES_YOU"] = function(ctx)
    do local g = H.safe_id("faction", "exodii"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
    do local g = H.safe_id("faction", "exodii"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
    do local g = H.safe_id("faction", "exodii"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
    do local _g = H.safe_id('mutation', "EXODII_WRATH"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    EOC["EOC_EXODII_MERCHANT_Exodize_Cyberframe_done"] = function(ctx)
    if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_EXODII_MERCHANT_Exodize_Cyberframe_done") end
    return true
    end

    COND["EOC_INTERCOM_MAYBE_ADD_FREE_MERCHANT_CAMP"] = function(ctx)
        return H.global_var_num("free_merchants_hub_trade_route") == 1
    end

    EOC["EOC_INTERCOM_MAYBE_ADD_FREE_MERCHANT_CAMP"] = function(ctx)
        if H.global_var_num("free_merchants_hub_trade_route") == 1 then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_surface_parking"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_robofac_add_free_merchant_camp" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
            H.set_var("global", nil, ctx, "free_merchants_hub_trade_route", 2)
            H.eoc_add_effect(H.u(ctx), "robofac_surveillance", 1209600, nil, nil, nil)
            return true
        else
            H.eoc_add_effect(H.u(ctx), "robofac_surveillance", 1209600, nil, nil, nil)
            return false
        end
    end

    COND["EOC_INTERCOM_SPAWN_ARMOR_SET"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "armor_type")) == true
    end

    EOC["EOC_INTERCOM_SPAWN_ARMOR_SET"] = function(ctx)
    if H.var_exists('context', nil, ctx, "armor_type") then
        if "robofac_armor_pieces_rig" == (H.var_str("context", nil, ctx, "armor_type", "")) then
            H.eoc_spawn_item(H.u(ctx), "robofac_armor_rig", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_head_rig", 1, false, false, nil)
        end
        if "robofac_armor_pieces_basic" == (H.var_str("context", nil, ctx, "armor_type", "")) then
            H.eoc_spawn_item(H.u(ctx), "robofac_basic_mantle", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_basic_skirt", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_basic_vambraces", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_basic_greaves", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_basic_helmet", 1, false, false, nil)
        end
        if "robofac_armor_pieces_nomex" == (H.var_str("context", nil, ctx, "armor_type", "")) then
            H.eoc_spawn_item(H.u(ctx), "robofac_nomex_mantle", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_nomex_skirt", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_nomex_vambraces", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_nomex_greaves", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_nomex_helmet", 1, false, false, nil)
        end
        if "robofac_armor_pieces_kevlar" == (H.var_str("context", nil, ctx, "armor_type", "")) then
            H.eoc_spawn_item(H.u(ctx), "robofac_kevlar_mantle", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_kevlar_skirt", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_kevlar_vambraces", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_kevlar_greaves", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_kevlar_helmet", 1, false, false, nil)
        end
        if "robofac_armor_pieces_rubber" == (H.var_str("context", nil, ctx, "armor_type", "")) then
            H.eoc_spawn_item(H.u(ctx), "robofac_rubber_skirt", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_rubber_vambraces", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_rubber_greaves", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_rubber_mantle", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_rubber_helmet", 1, false, false, nil)
        end
        if "robofac_armor_pieces_military" == (H.var_str("context", nil, ctx, "armor_type", "")) then
            H.eoc_spawn_item(H.u(ctx), "robofac_military_skirt", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_military_vambraces", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_military_greaves", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_military_mantle", 1, false, false, nil)
            H.eoc_spawn_item(H.u(ctx), "robofac_military_helmet", 1, false, false, nil)
        end
        return true
    end
    return false
    end

    COND["EOC_IS_ELECTRIC"] = function(ctx)
        return (H.npc(ctx) ~= nil and (H.safe_id('species', "ROBOT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ROBOT")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "CYBORG") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CYBORG")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "ROBOT_FLYING") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ROBOT_FLYING")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "LEECH_PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "LEECH_PLANT")).value == true)) or H.char_has_flag(H.npc(ctx), "ELECTRIC") or H.char_has_any_trait(H.npc(ctx), { "EXODII_BODY_1", "EXODII_BODY_2", "EXODII_BODY_9" }) or (H.has_effect(H.npc(ctx), "absorbed_electric"))
    end

    EOC["EOC_IS_ELECTRIC"] = function(ctx)
    if (H.npc(ctx) ~= nil and (H.safe_id('species', "ROBOT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ROBOT")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "CYBORG") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CYBORG")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "ROBOT_FLYING") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ROBOT_FLYING")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "LEECH_PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "LEECH_PLANT")).value == true)) or H.char_has_flag(H.npc(ctx), "ELECTRIC") or H.char_has_any_trait(H.npc(ctx), { "EXODII_BODY_1", "EXODII_BODY_2", "EXODII_BODY_9" }) or (H.has_effect(H.npc(ctx), "absorbed_electric")) then
        return true
    end
    return false
    end

    EOC["EOC_ROBOFAC_CHOP_SHOP_CLEAN_UP_MERCS"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofac_strip_mall_x0y0"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_mercs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofac_strip_mall_x1y0"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_mercs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofac_strip_mall_x2y0"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_mercs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofac_strip_mall_x3y0"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_mercs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofac_strip_mall_x4y0"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_mercs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofac_strip_mall_x0y1"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_mercs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofac_strip_mall_x1y1"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_mercs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofac_strip_mall_x2y1"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_mercs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofac_strip_mall_x3y1"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_mercs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofac_strip_mall_x4y1"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_mercs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    EOC["EOC_ROBOFAC_CHOP_SHOP_HATES_YOU"] = function(ctx)
    do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
    do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
    do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
    return true
    end

    EOC["EOC_ROBOFAC_HATES_EXODII_CYBORGS"] = function(ctx)
    if ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 87) or (H.global_var_num("ancilla_bionic_garage_placed") == 1) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_surface_entrance"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_intercom" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("global", nil, ctx, "hub01_intercom_locked", 1)
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac_auxiliaries"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac_auxiliaries"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac_auxiliaries"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
    else
        do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
    end
    return true
    end

    COND["EOC_ROBOFAC_HQ_PLACE_ANCILLA_AUTODOC"] = function(ctx)
        return (H.global_var_num("ancilla_bar_exists") == 1) and (H.global_var_num("ancilla_autodoc_placed") ~= 1) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 80)
    end

    eoc_robofac_hq_place_ancilla_autodoc = function(ctx)
    if (H.global_var_num("ancilla_bar_exists") == 1) and (H.global_var_num("ancilla_autodoc_placed") ~= 1) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 80) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_subcc_a1"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "robofachq_ancilla_bar_autodoc" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.eoc_loc_var(H.u(ctx), ctx, "global", "ancilla_autodoc_loc", { terrain = "robofachq_subcc_a1" }, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("global", nil, ctx, "ancilla_autodoc_placed", 1)
        H.set_var("global", nil, ctx, "ancilla_autodoc_placed_when", services.turn())
        return true
    end
    return false
    end
    EOC["EOC_ROBOFAC_HQ_PLACE_ANCILLA_AUTODOC"] = eoc_robofac_hq_place_ancilla_autodoc

    COND["EOC_ROBOFAC_HQ_PLACE_ANCILLA_BAR"] = function(ctx)
        return (H.global_var_num("ancilla_bar_placed") ~= 1) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 60)
    end

    eoc_robofac_hq_place_ancilla_bar = function(ctx)
    if (H.global_var_num("ancilla_bar_placed") ~= 1) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 60) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_subcc_a2"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "robofachq_ancilla_bar_basic" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.eoc_loc_var(H.u(ctx), ctx, "global", "ancilla_bar_loc", { terrain = "robofachq_subcc_a2" }, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("global", nil, ctx, "ancilla_bar_exists", 1)
        H.set_var("global", nil, ctx, "ancilla_bar_placed", 1)
        H.run_eoc("EOC_reroll_bar_mercs", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_ROBOFAC_HQ_PLACE_ANCILLA_BAR"] = eoc_robofac_hq_place_ancilla_bar

    COND["EOC_ROBOFAC_HQ_PLACE_ANCILLA_BIONIC_GARAGE"] = function(ctx)
        return (H.global_var_num("ancilla_autodoc_placed") == 1) and (H.global_var_num("ancilla_bionic_garage_placed") ~= 1) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 87)
    end

    eoc_robofac_hq_place_ancilla_bionic_garage = function(ctx)
    if (H.global_var_num("ancilla_autodoc_placed") == 1) and (H.global_var_num("ancilla_bionic_garage_placed") ~= 1) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 87) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_surface_car_entrance"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "robofachq_ancilla_bionic_garage" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.eoc_loc_var(H.u(ctx), ctx, "global", "ancilla_bionic_garage_loc", { terrain = "robofachq_surface_car_entrance" }, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("global", nil, ctx, "ancilla_bionic_garage_placed", 1)
        if (not (H.var_num(H.u(ctx), "hub01_completed_missions") >= 1)) and (H.char_has_trait(H.u(ctx), "EXODII_CYBERFRAME_GENERIC") == 1) then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_surface_entrance"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_intercom" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
            H.set_var("global", nil, ctx, "hub01_intercom_locked", 1)
            do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
            do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
            do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
            do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
            do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
            do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
            do local g = H.safe_id("faction", "robofac_auxiliaries"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
            do local g = H.safe_id("faction", "robofac_auxiliaries"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
            do local g = H.safe_id("faction", "robofac_auxiliaries"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
        end
        return true
    end
    return false
    end
    EOC["EOC_ROBOFAC_HQ_PLACE_ANCILLA_BIONIC_GARAGE"] = eoc_robofac_hq_place_ancilla_bionic_garage

    COND["EOC_ROBOFAC_HQ_PLACE_ANCILLA_FORTRESS"] = function(ctx)
        return (H.global_var_num("ancilla_fortress_placed") ~= 1) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 45)
    end

    eoc_robofac_hq_place_ancilla_fortress = function(ctx)
    if (H.global_var_num("ancilla_fortress_placed") ~= 1) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 45) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_meteorology2"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "robofachq_ancilla_fortress_basic" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("global", nil, ctx, "ancilla_fortress_placed", 1)
        return true
    end
    return false
    end
    EOC["EOC_ROBOFAC_HQ_PLACE_ANCILLA_FORTRESS"] = eoc_robofac_hq_place_ancilla_fortress

    COND["EOC_ROBOFAC_HQ_SURFACE_SANDBAGS"] = function(ctx)
        return (services.time.calendar().now.turns_since_cataclysm / 86400) >= 20
    end

    eoc_robofac_hq_surface_sandbags = function(ctx)
    if (services.time.calendar().now.turns_since_cataclysm / 86400) >= 20 then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_meteorology1"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "window_sandbags_meteorology1" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_meteorology2"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "window_sandbags_meteorology2" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_surface_road2"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "window_sandbags_surface_road2" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    end
    return false
    end
    EOC["EOC_ROBOFAC_HQ_SURFACE_SANDBAGS"] = eoc_robofac_hq_surface_sandbags

    eoc_robofac_lock_intercom = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "robofachq_surface_entrance"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_robofac_intercom" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.set_var("global", nil, ctx, "hub01_intercom_locked", 1)
    return true
    end
    EOC["EOC_ROBOFAC_LOCK_INTERCOM"] = eoc_robofac_lock_intercom

    COND["EOC_ROBOFAC_PAT_CHATTING_ON_RADIO"] = function(ctx)
        return (not (H.global_var_num("robofac_pat_is_dead") == 1)) and (services.gameplay.environment.dimension() == "default")
    end

    EOC["EOC_ROBOFAC_PAT_CHATTING_ON_RADIO"] = function(ctx)
    if (not (H.global_var_num("robofac_pat_is_dead") == 1)) and (services.gameplay.environment.dimension() == "default") then
        H.set_var("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", "yes")
        if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT") end
        H.set_var("actor", H.u(ctx), ctx, "robofac_pat_chatting_on_radio", nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You chirp Pat's frequency twice, but nobody responds.")), "neutral")
        return false
    end
    end

    COND["EOC_ROBOFAC_SCIENTIST_GARAGE_ADVANCE_EXODII_CBM_KNOWLEDGE"] = function(ctx)
        return (H.global_var_num("ancilla_autodoc_placed") == 1) and (H.global_var_num("robofac_exodii_cbm_knowledge") <= 99)
    end

    EOC["EOC_ROBOFAC_SCIENTIST_GARAGE_ADVANCE_EXODII_CBM_KNOWLEDGE"] = function(ctx)
    if (H.global_var_num("ancilla_autodoc_placed") == 1) and (H.global_var_num("robofac_exodii_cbm_knowledge") <= 99) then
        if H.global_var_num("robofac_chop_shop_scientist_1_is_dead") ~= 1 then
            H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
        end
        if H.global_var_num("ancilla_bionic_garage_placed") == 1 then
            H.set_var("global", nil, ctx, "robofac_exodii_cbm_knowledge", (H.global_var_num("robofac_exodii_cbm_knowledge")) + (1))
        end
        return true
    end
    return false
    end

    COND["EOC_exodii_wrist_computer_record_labyrinth_location"] = function(ctx)
        return (H.u(ctx) ~= nil) and ((H.char_snap(H.u(ctx)) or {}).avatar == true) and (services.gameplay.environment.dimension() == "default")
    end

    EOC["EOC_exodii_wrist_computer_record_labyrinth_location"] = function(ctx)
    if (H.u(ctx) ~= nil) and ((H.char_snap(H.u(ctx)) or {}).avatar == true) and (services.gameplay.environment.dimension() == "default") then
        if ((((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") and services.random.native_probability(1, (7200))) or (((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm") and services.random.native_probability(1, (1200))) or (((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") and services.random.native_probability(1, (1200))) or services.random.native_probability(1, (604800))) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
            H.set_var("global", nil, ctx, "labyrinth_access_points", (H.global_var_num("labyrinth_access_points")) + (1))
            services.messages.add(ctx:expand_text(services.translate("Your Exodii wrist computer beeps and displays an unintelligible word.  It has recorded the extradimensional location of a Labyrinth.")), "info")
        end
        return true
    end
    return false
    end

    COND["EOC_pat_AR_scan"] = function(ctx)
        return ((H.u(ctx) ~= nil) and ((H.char_snap(H.u(ctx)) or {}).avatar == true) and (((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_orchard", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_surface_1a", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "temple_stairs", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mine_amigara_finale_central", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "highlands", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "exodii_base_x0y0z0", 5) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_portal_security1", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "labyrinth_entrance", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_surface", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "xedra_rural_church", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "morgantown_2b", 10) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cabin_3_reverberation", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cabin_3_reverberation_hint", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "radiosphere_radio_tower_top", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "radio_tower_reverberation_mp3", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_crossroads", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mine_spiral_finale_s", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "void_spider_lair", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "default_portal_storm_dungeon_overmap", 3) end)()) or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_1") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_2") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_5"))) == true
    end

    eoc_pat_ar_scan = function(ctx)
    if (H.u(ctx) ~= nil) and ((H.char_snap(H.u(ctx)) or {}).avatar == true) and (((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_orchard", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_surface_1a", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "temple_stairs", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mine_amigara_finale_central", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "highlands", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "exodii_base_x0y0z0", 5) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_portal_security1", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "labyrinth_entrance", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_surface", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "xedra_rural_church", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "morgantown_2b", 10) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cabin_3_reverberation", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cabin_3_reverberation_hint", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "radiosphere_radio_tower_top", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "radio_tower_reverberation_mp3", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_crossroads", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mine_spiral_finale_s", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "void_spider_lair", 3) end)()) or ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "default_portal_storm_dungeon_overmap", 3) end)()) or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_1") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_2") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_5")) then
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_orchard", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_vitrified", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_unvitrified_orchard") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_vitrified", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_surface_1a", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_lixa", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_LIXA_surface_1a") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_lixa", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "temple_stairs", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_strange_temple", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_temple_stairs") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_strange_temple", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mine_amigara_finale_central", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_amigara", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_mine_amigara_finale_central") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_amigara", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "highlands", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_highlands", "")))) then
            ccb.presentation.notice(ctx:expand_text(services.translate("Your comm is filled with static and your HUD glitches.")))
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_highlands", "yes")
            H.set_var("global", nil, ctx, "robofac_pat_lost_signal_highlands", 1)
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "exodii_base_x0y0z0", 5) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_exodii", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_exodii_base_x0y0z0") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_exodii", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_portal_security1", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_physics_lab", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_microlab_portal_security1") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_physics_lab", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "labyrinth_entrance", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_labyrinth", "")))) then
            ccb.presentation.notice(ctx:expand_text(services.translate("Your comm is filled with static and your HUD glitches.")))
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_labyrinth", "yes")
            H.set_var("global", nil, ctx, "robofac_pat_lost_signal_labyrinth", 1)
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_surface", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_monster_corpse", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_corpse_surface") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_monster_corpse", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "xedra_rural_church", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_rural_church", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_xedra_rural_church") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_rural_church", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "morgantown_2b", 10) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_morgantown", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_morgantown_2b_far") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_morgantown", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "morgantown_2b", 2) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_morgantown_2", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_morgantown_2b_close") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_morgantown_2", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cabin_3_reverberation", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_cabin_reverb", "")))) then
            ccb.presentation.notice(ctx:expand_text(services.translate("Your comm is filled with static and your HUD glitches.")))
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_cabin_reverb", "yes")
            H.set_var("global", nil, ctx, "robofac_pat_lost_signal_cabin_reverb", 1)
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "radio_tower_reverberation_mp3", 10) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_radio_tower_reverberation_mp3", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_radio_tower_reverberation_mp3") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_radio_tower_reverberation_mp3", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "mine_spiral_finale_s", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_spiral_mine", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_mine_spiral_finale_s") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_spiral_mine", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cabin_3_reverberation_hint", 10) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_cabin_reverb_hint", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_cabin_3_reverberation_hint") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_cabin_reverb_hint", "yes")
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "radiosphere_radio_tower_top", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_radiosphere", "")))) then
            ccb.presentation.notice(ctx:expand_text(services.translate("Your comm is filled with static and your HUD glitches.")))
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_radiosphere", "yes")
            H.set_var("global", nil, ctx, "robofac_pat_lost_signal_radiosphere", 1)
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "string_dimension_crossroads", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_string_dimension", "")))) then
            ccb.presentation.notice(ctx:expand_text(services.translate("Your comm is filled with static and your HUD glitches.")))
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_string_dimension", "yes")
            H.set_var("global", nil, ctx, "robofac_pat_lost_signal_string_dimension", 1)
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "void_spider_lair", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_spider_dimension", "")))) then
            ccb.presentation.notice(ctx:expand_text(services.translate("Your comm is filled with static and your HUD glitches.")))
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_spider_dimension", "yes")
            H.set_var("global", nil, ctx, "robofac_pat_lost_signal_spider_dimension", 1)
        end
        if ((function() local s = H.char_snap(H.npc(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "default_portal_storm_dungeon_overmap", 3) end)()) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_portal_storm_dungeon", "")))) then
            ccb.presentation.notice(ctx:expand_text(services.translate("Your comm is filled with static and your HUD glitches.")))
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_portal_storm_dungeon", "yes")
            H.set_var("global", nil, ctx, "robofac_pat_lost_signal_portal_storm_dungeon", 1)
        end
        if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_1") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_2") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_5")) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "robofac_pat_saw_scarlet_storm", "")))) then
            if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_ROBOFAC_MERC_PAT_POI_scarlet_storm") end
            H.set_var("actor", H.u(ctx), ctx, "robofac_pat_saw_scarlet_storm", "yes")
        end
        return true
    end
    return false
    end
    EOC["EOC_pat_AR_scan"] = eoc_pat_ar_scan

    COND["robofac_surveillance"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "PROF_HUB01_ANCILLIARY") == 1) or (H.has_effect(H.u(ctx), "robofac_surveillance"))
    end

    EOC["robofac_surveillance"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PROF_HUB01_ANCILLIARY") == 1) or (H.has_effect(H.u(ctx), "robofac_surveillance")) then
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_robofac_camspy") or H.safe_id('monster_group', "mon_robofac_camspy"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, min_radius = 15, max_radius = 40, outdoor_only = true }); 
        end end
        return true
    end
    return false
    end

    COND["EOC_BALTHAZAR_CHECK_PROGRESS"] = function(ctx)
        return H.global_var_num("balthazar_destroyed") ~= 1
    end

    EOC["EOC_BALTHAZAR_CHECK_PROGRESS"] = function(ctx)
    if H.global_var_num("balthazar_destroyed") ~= 1 then
        if H.global_var_num("balthazar_power") <= 0 then
            eoc_balthazar_gone(H.sub_ctx(ctx))
        end
        if (H.global_var_num("balthazar_solar_power") ~= 1) and (H.global_var_num("balthazar_power") >= 50) then
            eoc_balthazar_set_up_solar(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

    COND["EOC_BARRY_CHECK_IF_HOME_TRUE_EFFECT"] = function(ctx)
        return ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "horse_farm_isherwood_14", 0) end)()) == true
    end

    EOC["EOC_BARRY_CHECK_IF_HOME_TRUE_EFFECT"] = function(ctx)
    if (function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "horse_farm_isherwood_14", 0) end)() then
        H.eoc_loc_var(H.u(ctx), ctx, "global", "barry_return_home_map", { terrain = "horse_farm_isherwood_13" }, { special = H.safe_id('overmap_special', "Isherwood Farm Mutable"), z = 0 }, { kind = "furniture", id = H.safe_id("furniture", "f_sofa") }, { min_radius = 0, max_radius = 0, target_max_radius = 30 }, nil, false, true, {  }, {  })
        H.teleport_to_var(ctx, "global", nil, "barry_return_home_map", { force = true })
        do local _t = math.max(1, 25); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BARRY_CHECK_IF_HOME_DEACTIVATE", nil) end end
        H.eoc_spawn_item(H.u(ctx), "NC_Isherwood_Barry_equip", 1, true, true, nil)
        H.eoc_spawn_item(H.u(ctx), "3006", services.random.native_int(8, 16), false, false, nil)
        return true
    end
    return false
    end

    COND["EOC_EXODII_FM_UPDATES_RECURRANCE"] = function(ctx)
        return (H.global_var_num("exodii_FM_negotiation_failed") ~= 1) and ((H.global_var_num("FM_exodii_caravan_placed") ~= 1) or (H.global_var_num("FM_exodii_butte_building_placed") ~= 1) or (H.global_var_num("FM_exodii_autodoc_placed") ~= 1))
    end

    EOC["EOC_EXODII_FM_UPDATES_RECURRANCE"] = function(ctx)
    if (H.global_var_num("exodii_FM_negotiation_failed") ~= 1) and ((H.global_var_num("FM_exodii_caravan_placed") ~= 1) or (H.global_var_num("FM_exodii_butte_building_placed") ~= 1) or (H.global_var_num("FM_exodii_autodoc_placed") ~= 1)) then
        eoc_exodii_fm_updates_recurrance_event_exodii(H.sub_ctx(ctx))
        eoc_exodii_fm_updates_recurrance_event_fm(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_EXODII_FM_UPDATES"] = function(ctx)
    eoc_exodii_fm_update_build_base_at_exodii(H.sub_ctx(ctx))
    eoc_exodii_fm_update_place_autodoc(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_ROBOFAC_HQ_UPDATE_EVENT"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.closest(s.creature.position:project_to('omt'), { types = { "robofachq_surface_road1" }, radius = 180, radius_z = 0 }).ok == true end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "robofachq_surface_road1", 4) end)())) and (H.global_var_num("robofac_destroyed") ~= 1)) == true
    end

    eoc_robofac_hq_update_event = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.closest(s.creature.position:project_to('omt'), { types = { "robofachq_surface_road1" }, radius = 180, radius_z = 0 }).ok == true end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "robofachq_surface_road1", 4) end)())) and (H.global_var_num("robofac_destroyed") ~= 1) then
        eoc_robofac_hq_surface_sandbags(H.sub_ctx(ctx))
        eoc_robofac_hq_place_ancilla_fortress(H.sub_ctx(ctx))
        eoc_robofac_hq_place_ancilla_bar(H.sub_ctx(ctx))
        eoc_robofac_hq_place_ancilla_autodoc(H.sub_ctx(ctx))
        eoc_robofac_hq_place_ancilla_bionic_garage(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_ROBOFAC_HQ_UPDATE_EVENT"] = eoc_robofac_hq_update_event

    COND["EOC_ROBOFAC_CHOP_SHOP_REPORTED_YOU_TO_HUB"] = function(ctx)
        return not (H.global_var_num("robofac_chop_shop_scientist_1_is_dead") == 1)
    end

    EOC["EOC_ROBOFAC_CHOP_SHOP_REPORTED_YOU_TO_HUB"] = function(ctx)
    if not (H.global_var_num("robofac_chop_shop_scientist_1_is_dead") == 1) then
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
        eoc_robofac_lock_intercom(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_ROBOFAC_CHOP_SHOP_SCIENTIST_1_REPORTED_YOU_TO_HUB"] = function(ctx)
        return (not (H.global_var_num("robofac_chop_shop_scientist_1_is_dead") == 1)) and (not (H.global_var_num("robofac_chop_shop_scientist_1_kill_orders") == 1))
    end

    EOC["EOC_ROBOFAC_CHOP_SHOP_SCIENTIST_1_REPORTED_YOU_TO_HUB"] = function(ctx)
    if (not (H.global_var_num("robofac_chop_shop_scientist_1_is_dead") == 1)) and (not (H.global_var_num("robofac_chop_shop_scientist_1_kill_orders") == 1)) then
        do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac_auxiliaries_chop_shop"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.respects) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { respects = math.floor(val + 0.5) }) end end
        do local g = H.safe_id("faction", "robofac"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.trusts) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { trusts = math.floor(val + 0.5) }) end end
        eoc_robofac_lock_intercom(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_pat_AR_activate"] = function(ctx)
        return H.global_var_num("robofac_pat_is_dead") == 1
    end

    eoc_pat_ar_activate = function(ctx)
    if H.global_var_num("robofac_pat_is_dead") == 1 then
        if services.random.native_probability(1, (1000)) then
            services.messages.add(ctx:expand_text(services.translate("Your comm is eerily silent.")), "neutral")
        end
        return true
    else
        eoc_pat_ar_scan(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_pat_AR_activate"] = eoc_pat_ar_activate

    EOC["EOC_BALTHAZAR_SECUBOT_DEATH"] = function(ctx)
    H.set_var("global", nil, ctx, "balthazar_power", (H.global_var_num("balthazar_power")) - (5))
    H.run_eoc("EOC_BALTHAZAR_CHECK_PROGRESS", ctx, nil, nil, nil)
    return true
    end

    eoc_daily_balthazar_power = function(ctx)
    H.set_var("global", nil, ctx, "balthazar_power", (H.global_var_num("balthazar_power")) + (H.global_var_num("balthazar_daily_power_gain")))
    H.run_eoc("EOC_BALTHAZAR_CHECK_PROGRESS", ctx, nil, nil, nil)
    return true
    end
    EOC["EOC_DAILY_BALTHAZAR_POWER"] = eoc_daily_balthazar_power

    EOC["EOC_ROBOFAC_HQ_UPDATE_RECURRENCE"] = function(ctx)
    eoc_robofac_hq_update_event(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_pat_advanced_AR_activate"] = function(ctx)
        return (H.u(ctx) ~= nil) and ((H.char_snap(H.u(ctx)) or {}).avatar == true)
    end

    EOC["EOC_pat_advanced_AR_activate"] = function(ctx)
    if (H.u(ctx) ~= nil) and ((H.char_snap(H.u(ctx)) or {}).avatar == true) then
        if H.char_has_item(H.u(ctx), "military_vis_aug_system_on") or H.char_has_item(H.u(ctx), "robofac_head_rig_ar_on") or (H.char_has_item(H.u(ctx), "integrated_ar") and (H.char_has_trait(H.u(ctx), "Hub01_CBM_Interface") == 1)) then
            eoc_pat_ar_activate(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

    EOC["EOC_START_BALTHAZAR_COUNTERS"] = function(ctx)
    H.set_var("global", nil, ctx, "balthazar_power", 10)
    H.set_var("global", nil, ctx, "balthazar_daily_power_gain", (services.random.native_int(0, H.round_half_away(2)) - 1))
    eoc_daily_balthazar_power(H.sub_ctx(ctx))
    return true
    end

end
