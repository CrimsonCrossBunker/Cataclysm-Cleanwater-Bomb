-- Domain EOC handlers: dda / eoc_refugee_factions
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_faction_succession_cooldown
    local eoc_fear_paralyze3
    local eoc_refugee_center_guard_first_position
    local eoc_refugee_center_guard_second_position
    local eoc_randenc
    local eoc_stare_eff2
    local eoc_stare_eff3
    local eoc_stare_eff4
    local eoc_control_npc_do
    local eoc_return_to_player_do
    local eoc_isherwood_mission_chris_spawn_eoc
    local eoc_isherwood_mission_lisa_spawn_eoc
    local eoc_isherwood_mission_set_teleport_position
    local eoc_fear_paralyze2
    local eoc_stare_eff
    local eoc_queue_vitrified_int_drain
    local eoc_isherwood_mission_family_included_eoc
    local eoc_stare2
    local eoc_vitrified_farm_init

    COND["EOC_BANDIT_ASSASSIN"] = function(ctx)
        return (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-40)) and (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) > (-60)) and (H.var_num(H.u(ctx), "bandit_assassins_sent") <= 10) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 9) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)()))
    end

    EOC["EOC_BANDIT_ASSASSIN"] = function(ctx)
    if (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-40)) and (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) > (-60)) and (H.var_num(H.u(ctx), "bandit_assassins_sent") <= 10) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 9) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)())) then
        H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 15, max_radius = 25 }, nil)
        H.set_var("actor", H.u(ctx), ctx, "bandit_assassins_sent", (H.var_num(H.u(ctx), "bandit_assassins_sent")) + (1))
        return true
    end
    return false
    end

    COND["EOC_BANDIT_ASSASSIN_2"] = function(ctx)
        return (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-60)) and (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) > (-90)) and (H.var_num(H.u(ctx), "bandit_assassins_sent") <= 10) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 15) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)()))
    end

    EOC["EOC_BANDIT_ASSASSIN_2"] = function(ctx)
    if (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-60)) and (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) > (-90)) and (H.var_num(H.u(ctx), "bandit_assassins_sent") <= 10) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 15) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)())) then
        H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 15, max_radius = 25 }, nil)
        H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 15, max_radius = 25 }, nil)
        H.set_var("actor", H.u(ctx), ctx, "bandit_assassins_sent", (H.var_num(H.u(ctx), "bandit_assassins_sent")) + (2))
        return true
    end
    return false
    end

    COND["EOC_BANDIT_ASSASSIN_3"] = function(ctx)
        return (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-90)) and (H.var_num(H.u(ctx), "bandit_assassins_sent") <= 10) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 21) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)()))
    end

    EOC["EOC_BANDIT_ASSASSIN_3"] = function(ctx)
    if (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-90)) and (H.var_num(H.u(ctx), "bandit_assassins_sent") <= 10) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 21) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)())) then
        H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 15, max_radius = 25 }, nil)
        H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 15, max_radius = 25 }, nil)
        H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 15, max_radius = 25 }, nil)
        H.set_var("actor", H.u(ctx), ctx, "bandit_assassins_sent", (H.var_num(H.u(ctx), "bandit_assassins_sent")) + (3))
        return true
    end
    return false
    end

    EOC["EOC_BEM_BEM_CHATTING_VETERANS_DRUNK_MESSAGE"] = function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("<ANCILLA_BAR_HANGOVER>")))
    return true
    end

    EOC["EOC_BEM_BEM_CHATTING_VETERANS_DRUNK_TP"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "subway_floor", nil, nil, nil, nil, { dz = -1 }, false, true, {  }, {  })
    H.teleport_to_var(ctx, "actor", H.u(ctx), "subway_floor")
    return true
    end

    EOC["EOC_BRIBE_150_FALSE_EFFECT"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "general_trade_u_owe_150", "yes")
    do local _p = (H.creature_snap(H.npc(ctx)) or {}).position; if _p then services.sound.emit(_p, 2, "speech", ctx:expand_text(services.translate("Come back later when you have the money, then we'll talk.")), false) end end
    return true
    end

    EOC["EOC_BRIBE_20_FALSE_EFFECT"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "general_trade_u_owe_20", "yes")
    do local _p = (H.creature_snap(H.npc(ctx)) or {}).position; if _p then services.sound.emit(_p, 2, "speech", ctx:expand_text(services.translate("Come back later when you have the money, then we'll talk.")), false) end end
    return true
    end

    EOC["EOC_BRIBE_50_FALSE_EFFECT"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "general_trade_u_owe_50", "yes")
    do local _p = (H.creature_snap(H.npc(ctx)) or {}).position; if _p then services.sound.emit(_p, 2, "speech", ctx:expand_text(services.translate("Come back later when you have the money, then we'll talk.")), false) end end
    return true
    end

    EOC["EOC_BRIBE_LATER_TRUE_EFFECT"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "general_trade_u_owe_20", nil)
    H.set_var("actor", H.npc(ctx), ctx, "general_trade_u_owe_50", nil)
    H.set_var("actor", H.npc(ctx), ctx, "general_trade_u_owe_150", nil)
    do local _p = (H.creature_snap(H.npc(ctx)) or {}).position; if _p then services.sound.emit(_p, 1, "speech", ctx:expand_text(services.translate("A pleasure doin' business with you.")), false) end end
    return true
    end

    EOC["EOC_BUY_ANTIBIO_TRUE_EFFECT"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "chemist_waiting_for_antibiotics", 345600, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "currently_busy", 345600, nil, nil, nil)
    return true
    end

    EOC["EOC_BUY_ANTIFUNG_TRUE_EFFECT"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "chemist_waiting_for_antifungal", 345600, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "currently_busy", 345600, nil, nil, nil)
    return true
    end

    EOC["EOC_BUY_BLACKPOWDER_TRUE_EFFECT"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "chemist_waiting_for_chem_black_powder", 259200, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "currently_busy", 259200, nil, nil, nil)
    return true
    end

    EOC["EOC_BUY_DISINFECT_TRUE_EFFECT"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "chemist_waiting_for_disinfectant", 43200, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "currently_busy", 43200, nil, nil, nil)
    return true
    end

    EOC["EOC_BUY_NAPALM_TRUE_EFFECT"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "chemist_waiting_for_napalm", 259200, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "currently_busy", 259200, nil, nil, nil)
    return true
    end

    EOC["EOC_BUY_POWDERFUNG_TRUE_EFFECT"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "chemist_waiting_for_fungicide", 28800, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "currently_busy", 28800, nil, nil, nil)
    return true
    end

    EOC["EOC_BUY_SPRAYFUNG_TRUE_EFFECT"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "chemist_waiting_for_gas_fungicide", 28800, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "currently_busy", 28800, nil, nil, nil)
    return true
    end

    EOC["EOC_FACTION_SUCCESSION_CHANGE_REINIT"] = function(ctx)
    do local _mid = "MISSION_CAMP_LEADERSHIP_CHANGE"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.abandon(H.u(ctx), _m.token); break end end end end
    do local _g = H.safe_id('mission', "MISSION_CAMP_LEADERSHIP_CHANGE"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
    return true
    end

    eoc_faction_succession_cooldown = function(ctx)
    H.set_var("global", nil, ctx, "time_between_succession", 259200)
    return true
    end
    EOC["EOC_FACTION_SUCCESSION_COOLDOWN"] = eoc_faction_succession_cooldown

    COND["EOC_FACTION_SUCCESSION_IMMEDIATE"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).avatar == true) and H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_time_of_last_succession") and 1 or 0)) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_time_of_last_succession"), 1) < H.global_var_num("time_between_succession")) and (H.char_hp(H.u(ctx), "torso", false) ~= 0) and (H.char_hp(H.u(ctx), "head", false) ~= 0)
    end

    EOC["EOC_FACTION_SUCCESSION_IMMEDIATE"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).avatar == true) and H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_time_of_last_succession") and 1 or 0)) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_time_of_last_succession"), 1) < H.global_var_num("time_between_succession")) and (H.char_hp(H.u(ctx), "torso", false) ~= 0) and (H.char_hp(H.u(ctx), "head", false) ~= 0) then
        do local _mid = "MISSION_CAMP_LEADERSHIP_CHANGE"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.abandon(H.u(ctx), _m.token); break end end end end
        services.messages.add(ctx:expand_text(services.translate("You've been badly wounded.  It might be better to rest for a while and let someone else scavenge.  (Changing characters is now available at any camp board.)")), "mixed")
        H.set_var("actor", H.u(ctx), ctx, "timer_time_of_last_succession", (H.var_num(H.u(ctx), "timer_time_of_last_succession")) - (H.global_var_num("time_between_succession")))
        return true
    end
    return false
    end

    COND["EOC_FEAR_PARALYZE3"] = function(ctx)
        return services.random.native_int(0, H.round_half_away(20)) > (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)
    end

    eoc_fear_paralyze3 = function(ctx)
    if services.random.native_int(0, H.round_half_away(20)) > (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0) then
        services.messages.add(ctx:expand_text(services.translate("The terrifying visage of the <npc_name> paralyzes you.")), "bad")
        H.eoc_add_effect(H.u(ctx), "fearparalyze", 5, nil, nil, nil)
        local _u31 = H.u(ctx)
        if _u31 then services.characters.adjust(_u31, { moves = -math.floor(((4 * (((H.char_snap(H.u(ctx)) or {}).movement or {}).speed or 0)) / 100) * 100) }) end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You manage to avoid staring at the horrendous <npc_name>.")), "neutral")
        return false
    end
    end
    EOC["EOC_FEAR_PARALYZE3"] = eoc_fear_paralyze3

    EOC["EOC_GAVE_BEGGAR_CANNIBAL_PROOF"] = function(ctx)
    do local g = H.safe_id("faction", "free_merchants"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
    do local g = H.safe_id("faction", "lobby_beggars"); if g then local r = services.factions.get(g); local cur = (r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0; local nxt = (-100); local val = ("=" == "=") and nxt or (("=" == "+=") and (cur + nxt) or (cur - nxt)); services.factions.set_reputation(g, { likes = math.floor(val + 0.5) }) end end
    H.npc_mood_write(H.npc(ctx), "anger", 100, "=")
    H.npc_mood_write(H.npc(ctx), "trust", (-100), "=")
    ccb.presentation.notice(ctx:expand_text(services.translate("They know what you've done.")))
    return true
    end

    EOC["EOC_GAVE_BEGGAR_FOOD"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "beggar_has_eaten", 3600, nil, nil, nil)
    H.npc_mood_write(H.u(ctx), "trust", 1, "+=")
    H.npc_mood_write(H.u(ctx), "value", 1, "+=")
    H.npc_mood_write(H.u(ctx), "fear", (-1), "+=")
    H.npc_mood_write(H.u(ctx), "anger", (-1), "+=")
    return true
    end

    EOC["EOC_HOSPITAL_2_MAKE_MISSION"] = function(ctx)
    do local _g = H.safe_id('mission', "directions_hospital_2_CABIN"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
    return true
    end

    EOC["EOC_ISHERWOODS_PLAYER_LEAVE_FLEE"] = function(ctx)
    H.teleport_to_var(ctx, "global", nil, "_teleport_pos", { force = true })
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "isherwood_barry_rescue_field"; local _sp = "Barry's Mi-Go Scout Tower"; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "isherwood_rescue_remove_npcs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    EOC["EOC_ISHERWOODS_TELEPORT_ALL"] = function(ctx)
    H.teleport_to_var(ctx, "global", nil, "invasion_map", { force = true })
    return true
    end

    EOC["EOC_LS_ReallyUnlock"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "UM_LS_ReallyUnlock" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    COND["EOC_LS_mission_boiler_teleport_to_labyrinth"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_LS_mission_boiler_teleport_to_labyrinth"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Zwoink.")))
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "player_location_safehouse_before_labyrinth", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "traveled_safehouse_to_labyrinth", "yes")
        do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth", { npc_travel_radius = 0, npc_travel_filter = "none" })
            if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Zwoink.")), 'good') end
            if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("Nope!")), 'bad') end
        end
        H.eoc_loc_var(H.u(ctx), ctx, "global", "labyrinth_nl_boiler_loc", { terrain = "labyrinth_hall" }, { special = H.safe_id('overmap_special', "labyrinthine_structure_boiler") }, nil, nil, nil, false, true, {  }, {  })
        do local _p = H.get_tripoint_var("global", nil, ctx, "labyrinth_nl_boiler_loc"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "labyrinth_nl_entry_boiler" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.eoc_loc_var(H.u(ctx), ctx, "global", "labyrinth_nl_boiler_loc", { terrain = "labyrinth_hall" }, { special = H.safe_id('overmap_special', "labyrinthine_structure_boiler") }, { kind = "terrain", id = H.safe_id("terrain", "t_nl_obelisk_mission_boiler") }, { target_max_radius = 500 }, { dx = 1 }, false, true, {  }, {  })
        H.teleport_to_var(ctx, "global", nil, "labyrinth_nl_boiler_loc", { force = true })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), "neutral")
        return false
    end
    end

    COND["EOC_LS_mission_boiler_teleport_to_safehouse"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_LS_mission_boiler_teleport_to_safehouse"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Zworunk.  The ground shakes for a moment.")))
        do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
            if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Your surroundings warp and fold into a familiar place.")), 'good') end
            if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), 'bad') end
        end
        H.teleport_to_var(ctx, "actor", H.u(ctx), "player_location_safehouse_before_labyrinth", { force = true })
        services.gameplay.environment.clear_saved_dimension("netherum_labyrinth")
        H.run_eoc("EOC_LS_SAFEHOUSE_UPDATE_BOILER", ctx, nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), "neutral")
        return false
    end
    end

    COND["EOC_LS_mission_water_cooler_teleport_to_safehouse"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_LS_mission_water_cooler_teleport_to_safehouse"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        ccb.presentation.notice(ctx:expand_text(services.translate("You move to prick your palm upon the device, but everything goes black.  Did you ever prick it?\n\nZworunk.  The ground shakes for a moment.  Then you hear water bubbling.")))
        do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth_safehouse", { npc_travel_radius = 0, npc_travel_filter = "none" })
            if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Your surroundings warp and fold into a familiar place.")), 'good') end
            if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), 'bad') end
        end
        H.teleport_to_var(ctx, "actor", H.u(ctx), "player_location_safehouse_before_labyrinth", { force = true })
        services.gameplay.environment.clear_saved_dimension("netherum_labyrinth")
        do local _mid = "MISSION_nl_water_coolor"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.finish(H.u(ctx), _m.token); break end end end end
        H.run_eoc("EOC_LS_SAFEHOUSE_UPDATE_WATER_COOLER", ctx, nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), "neutral")
        return false
    end
    end

    COND["EOC_LS_mission_water_coolor_teleport_to_labyrinth"] = function(ctx)
        return H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true))
    end

    EOC["EOC_LS_mission_water_coolor_teleport_to_labyrinth"] = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_DIMENSIONAL_ANCHOR", ctx) and (not (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Zwoink.  You find yourself in a standard entry room, but instead of a terminal, this one houses an obelisk.")))
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "player_location_safehouse_before_labyrinth", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "traveled_safehouse_to_labyrinth", "yes")
        do local _dr = services.relocation.travel_to_dimension("netherum_labyrinth", { npc_travel_radius = 0, npc_travel_filter = "none" })
            if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("Zwoink.")), 'good') end
            if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("Nope!")), 'bad') end
        end
        H.eoc_loc_var(H.u(ctx), ctx, "global", "original_labyrinth_portal_loc", { terrain = "labyrinth_flooded_entrance" }, { special = H.safe_id('overmap_special', "labyrinthine_structure_flooded") }, { kind = "furniture", id = H.safe_id("furniture", "f_scrap_antenna") }, { target_max_radius = 24 }, { dx = 1 }, false, true, {  }, {  })
        H.teleport_to_var(ctx, "global", nil, "original_labyrinth_portal_loc", { force = true })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "LS_WATER_COOLER_LOC", { terrain = "labyrinth_flooded_hall" }, { special = H.safe_id('overmap_special', "labyrinthine_structure_flooded"), search_range = 20, min_distance = 5, random = true }, nil, nil, nil, false, true, {  }, {  })
        do local _p = H.get_tripoint_var("global", nil, ctx, "LS_WATER_COOLER_LOC"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "labyrinth_nl_flooded_water_cooler_location" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel a prickle at the edge of your senses.")), "neutral")
        return false
    end
    end

    COND["EOC_MISSION_OLD_GUARD_REP_3_CHECK"] = function(ctx)
        return ((H.global_var_num("old_guard_rep_scouting") == 1) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "exodii_base_x0y3z0", 0) end)())) == true
    end

    EOC["EOC_MISSION_OLD_GUARD_REP_3_CHECK"] = function(ctx)
    if (H.global_var_num("old_guard_rep_scouting") == 1) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "exodii_base_x0y3z0", 0) end)()) then
        H.set_var("global", nil, ctx, "old_guard_rep_scouting", 0)
        H.set_var("actor", H.u(ctx), ctx, "missions_old_guard_u_scouted_exodii", "yes")
        return true
    end
    return false
    end

    EOC["EOC_NURSING_HOME_COO"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_NURSING_HOME_RECEPTIONIST"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_NURSING_HOME_RECEP_MANAGER"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_NURSING_HOME_SCI"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    EOC["EOC_Nunez_Travel"] = function(ctx)
    return true
    end

    local function to_tripoint(v)
        if type(v) == "userdata" and v.project_to ~= nil then
            return v
        end
        if type(v) == "string" and services.coords and services.coords.tripoint_abs_ms then
            local x, y, z = v:match("(-?%d+)%s*,%s*(-?%d+)%s*,%s*(-?%d+)")
            if x ~= nil then
                return services.coords.tripoint_abs_ms(tonumber(x), tonumber(y), tonumber(z))
            end
        end
        return nil
    end

    local function run_nunez_travel_to_tacoma(p)
        local actor = (type(p) == "table" and (p.actor or p.u)) or H.u(p) or (services.characters and services.characters.avatar())
        if actor then
            local cur = H.var_num(actor, "counter_refugee_center_refugee_happiness")
            services.variables.set(actor, "counter_refugee_center_refugee_happiness", cur + 1)
        end
        local arr_p = to_tripoint(
            (type(p) == "table" and p.tacoma_nunez_trailer_arrive)
                or H.get_tripoint_var("context", nil, p, "tacoma_nunez_trailer_arrive")
        )
        if arr_p then
            local _omt = arr_p:project_to("omt")
            local _om = "ranch_camp_55"
            if _om ~= "" then
                _omt = services.overmap.find_target(_omt, _om, nil)
            end
            if _omt then
                local _tr = services.overmap.tile_token(_omt)
                if _tr.ok and _tr.value then
                    local _ug = H.safe_id("update_mapgen", "tacoma_nunez_trailer_arrive")
                    if _ug then
                        local _ur = services.mapgen.update_token(_ug)
                        if _ur.ok and _ur.value then
                            services.mapgen.run_update(_tr.value, _ur.value)
                        end
                    end
                end
            end
        end
        local dep_p = to_tripoint(
            (type(p) == "table" and p.refcenter_nunez_departure)
                or H.get_tripoint_var("context", nil, p, "refcenter_nunez_departure")
        )
        if dep_p then
            local _omt = dep_p:project_to("omt")
            local _om = "evac_center_7"
            if _om ~= "" then
                _omt = services.overmap.find_target(_omt, _om, nil)
            end
            if _omt then
                local _tr = services.overmap.tile_token(_omt)
                if _tr.ok and _tr.value then
                    local _ug = H.safe_id("update_mapgen", "refcenter_nunez_departure")
                    if _ug then
                        local _ur = services.mapgen.update_token(_ug)
                        if _ur.ok and _ur.value then
                            services.mapgen.run_update(_tr.value, _ur.value)
                        end
                    end
                end
            end
        end
        return true
    end

    hooks.define {
        id = "dda:refugee_factions.nunez_travel_to_tacoma",
        kind = "action",
        params = {
            actor = "character?",
            refcenter_nunez_departure = "tripoint|string?",
            tacoma_nunez_trailer_arrive = "tripoint|string?",
        },
        run = run_nunez_travel_to_tacoma,
    }

    EOC["EOC_Nunez_Travel_To_Tacoma"] = function(ctx)
        return run_nunez_travel_to_tacoma(ctx)
    end

    COND["EOC_OLD_GUARD_ASSASSIN"] = function(ctx)
        return (((function() local g = H.safe_id('faction', "old_guard"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-45)) and (H.var_num(H.u(ctx), "government_assassins_sent") <= 6) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 9) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)()))
    end

    EOC["EOC_OLD_GUARD_ASSASSIN"] = function(ctx)
    if (((function() local g = H.safe_id('faction', "old_guard"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-45)) and (H.var_num(H.u(ctx), "government_assassins_sent") <= 6) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 9) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)())) then
        H.spawn_npc(H.u(ctx), "old_guard_assassin", { min_radius = 15, max_radius = 25 }, nil)
        H.spawn_npc(H.u(ctx), "old_guard_assassin", { min_radius = 15, max_radius = 25 }, nil)
        H.set_var("actor", H.u(ctx), ctx, "government_assassins_sent", (H.var_num(H.u(ctx), "government_assassins_sent")) + (2))
        return true
    end
    return false
    end

    EOC["EOC_PREPPER_1_MAKE_MISSION"] = function(ctx)
    do local _g = H.safe_id('mission', "directions_prepper_1_SHELTER"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
    H.set_var("actor", H.u(ctx), ctx, "mission_BGSS_prepper_1_started_quest", "yes")
    return true
    end

    EOC["EOC_REFUGEE_CENTER_COMPUTER"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    eoc_refugee_center_guard_first_position = function(ctx)
    do for _, _uid in ipairs({ "GUARD1", "GUARD2", "GUARD3", "GUARD4", "GUARD5", "GUARD6", "GUARD7" }) do local r = services.npcs.find_unique(_uid); if r.ok and r.value then for _, _eid in ipairs({ "EOC_REFUGEE_CENTER_GUARD_FIRST_SHIFT" }) do H.run_eoc(_eid, ctx, nil, r.value, ctx.u) end end end end
    return true
    end
    EOC["EOC_REFUGEE_CENTER_GUARD_FIRST_POSITION"] = eoc_refugee_center_guard_first_position

    EOC["EOC_REFUGEE_CENTER_GUARD_FIRST_SHIFT"] = function(ctx)
    do local _a = H.u(ctx); local _ns = H.npc_snap(_a); if _a and _ns and _ns.unique_id then local _p = H.get_tripoint_var("global", _a, ctx, (_ns.unique_id .. "_First")); if _p then services.npcs.set_guard_position(_a, _p) end end end
    return true
    end

    eoc_refugee_center_guard_second_position = function(ctx)
    do for _, _uid in ipairs({ "GUARD1", "GUARD2", "GUARD3", "GUARD4", "GUARD5", "GUARD6", "GUARD7" }) do local r = services.npcs.find_unique(_uid); if r.ok and r.value then for _, _eid in ipairs({ "EOC_REFUGEE_CENTER_GUARD_SECOND_SHIFT" }) do H.run_eoc(_eid, ctx, nil, r.value, ctx.u) end end end end
    return true
    end
    EOC["EOC_REFUGEE_CENTER_GUARD_SECOND_POSITION"] = eoc_refugee_center_guard_second_position

    EOC["EOC_REFUGEE_CENTER_GUARD_SECOND_SHIFT"] = function(ctx)
    do local _a = H.u(ctx); local _ns = H.npc_snap(_a); if _a and _ns and _ns.unique_id then local _p = H.get_tripoint_var("global", _a, ctx, (_ns.unique_id .. "_Second")); if _p then services.npcs.set_guard_position(_a, _p) end end end
    return true
    end

    EOC["EOC_RURAL_1_MAKE_MISSION"] = function(ctx)
    do local _g = H.safe_id('mission', "directions_rural_1_FARM"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
    return true
    end

    COND["EOC_RandEnc"] = function(ctx)
        return ((H.var_exists('context', nil, ctx, "map_update") and H.var_exists('context', nil, ctx, "omt") and H.var_exists('context', nil, ctx, "map_removal") and H.var_exists('context', nil, ctx, "chance") and H.var_exists('context', nil, ctx, "days_till_spawn")) and services.random.native_probability(1, (ctx:get_number("chance") or 0)) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), H.var_str("context", nil, ctx, "omt", ""), 30) end)()) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= (ctx:get_number("days_till_spawn") or 0)) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_caravan_RandEnc"), 1) >= 86400) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), H.var_str("context", nil, ctx, "omt", ""), 2) end)())) and (ctx:evaluate_conditional("random_enc_condition") == true)) == true
    end

    eoc_randenc = function(ctx)
    if (H.var_exists('context', nil, ctx, "map_update") and H.var_exists('context', nil, ctx, "omt") and H.var_exists('context', nil, ctx, "map_removal") and H.var_exists('context', nil, ctx, "chance") and H.var_exists('context', nil, ctx, "days_till_spawn")) and services.random.native_probability(1, (ctx:get_number("chance") or 0)) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), H.var_str("context", nil, ctx, "omt", ""), 30) end)()) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= (ctx:get_number("days_till_spawn") or 0)) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_caravan_RandEnc"), 1) >= 86400) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), H.var_str("context", nil, ctx, "omt", ""), 2) end)())) and (ctx:evaluate_conditional("random_enc_condition") == true) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = H.var_str("context", nil, ctx, "omt", ""); local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ H.var_str("context", nil, ctx, "map_update", "") }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("actor", H.u(ctx), ctx, "timer_caravan_RandEnc", services.turn())
        H.eoc_loc_var(H.u(ctx), ctx, "global", "randenc_loc", { terrain = H.var_str("context", nil, ctx, "omt", "") }, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("global", nil, ctx, "RandEnc", 1)
        H.copy_var("context", nil, "omt", "global", nil, "random_encounter_omt", ctx)
        H.copy_var("context", nil, "map_removal", "global", nil, "random_encounter_map_remove", ctx)
        return true
    end
    return false
    end
    EOC["EOC_RandEnc"] = eoc_randenc

    EOC["EOC_SHILLS_BRANCH"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end

    COND["EOC_STARE_EFF2"] = function(ctx)
        return ((H.creature_effect_intensity(H.u(ctx), "taint") >= 2) and services.random.native_probability(1, (2))) == true
    end

    eoc_stare_eff2 = function(ctx)
    if (H.creature_effect_intensity(H.u(ctx), "taint") >= 2) and services.random.native_probability(1, (2)) then
        H.eoc_add_effect(H.u(ctx), "hallu", H.rand_int(1500, 2100), nil, nil, nil)
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "") or H.safe_id('monster_group', ""); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, hallucinations = 1, lifespan = services.time.duration_from_turns(60) }); 
        end end
        return true
    end
    return false
    end
    EOC["EOC_STARE_EFF2"] = eoc_stare_eff2

    COND["EOC_STARE_EFF3"] = function(ctx)
        return ((H.creature_effect_intensity(H.u(ctx), "taint") >= 3) and services.random.native_probability(1, (12))) == true
    end

    eoc_stare_eff3 = function(ctx)
    if (H.creature_effect_intensity(H.u(ctx), "taint") >= 3) and services.random.native_probability(1, (12)) then
        H.eoc_add_effect(H.u(ctx), "blind", H.rand_int(240, 300), nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("Your sight darkens as the visions overtake you!")), "bad")
        return true
    end
    return false
    end
    EOC["EOC_STARE_EFF3"] = eoc_stare_eff3

    COND["EOC_STARE_EFF4"] = function(ctx)
        return ((H.creature_effect_intensity(H.u(ctx), "taint") == 4) and services.random.native_probability(1, (12))) == true
    end

    eoc_stare_eff4 = function(ctx)
    if (H.creature_effect_intensity(H.u(ctx), "taint") == 4) and services.random.native_probability(1, (12)) then
        H.eoc_add_effect(H.u(ctx), "tindrift", 1, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("Your sight darkens as the visions overtake you!")), "bad")
        return true
    end
    return false
    end
    EOC["EOC_STARE_EFF4"] = eoc_stare_eff4

    EOC["EOC_camp_rumor_spread"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Rumors of your takeover of <context_val:camp_name> have begun to spread…")), "mixed")
    return true
    end

    EOC["EOC_dimension_swap_test"] = function(ctx)
    do local _ir = services.interaction.input_text(services.text.expand_for("teleport to dimension named:", ctx), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "destination_dimension", _ir.value) end end
    do local _dr = services.relocation.travel_to_dimension(H.var_str("actor", H.u(ctx), ctx, "destination_dimension", ""), { npc_travel_radius = 5, npc_travel_filter = "follower" })
        if _dr and _dr.ok and _dr.value and _dr.value.accepted then services.messages.add(ctx:expand_text(services.translate("This place feels different.")), 'good') end
        if not (_dr and _dr.ok and _dr.value and _dr.value.accepted) then services.messages.add(ctx:expand_text(services.translate("your body doesn't move")), 'bad') end
    end
    services.messages.add(H.var_str("actor", H.u(ctx), ctx, "destination_dimension", ""), "neutral")
    if services.gameplay.environment.dimension() == "default" then
        services.messages.add(ctx:expand_text(services.translate("home sweet home")), "neutral")
    end
    return true
    end

    COND["EOC_exodii_mission_wh_directions_chance"] = function(ctx)
        return (services.random.native_probability(1, (H.global_var_num("exodii_mission_wh_chance")))) == true
    end

    EOC["EOC_exodii_mission_wh_directions_chance"] = function(ctx)
    if services.random.native_probability(1, (H.global_var_num("exodii_mission_wh_chance"))) then
        H.set_var("actor", H.npc(ctx), ctx, "exodii_mission_wh_correct", "yes")
        return true
    else
        if services.random.native_probability(1, (4)) then
            H.set_var("actor", H.npc(ctx), ctx, "exodii_mission_wh_correct", "alternate")
        else
            H.set_var("actor", H.npc(ctx), ctx, "exodii_mission_wh_correct", "no")
        end
        return false
    end
    end

    COND["EOC_godco_hate_u_mutant"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "THRESH_LIZARD", "THRESH_GASTROPOD", "THRESH_BIRD", "THRESH_FISH", "THRESH_BEAST", "THRESH_FELINE", "THRESH_LUPINE", "THRESH_URSINE", "THRESH_CATTLE", "THRESH_INSECT", "THRESH_PLANT", "THRESH_SLIME", "THRESH_TROGLOBITE", "THRESH_CEPHALOPOD", "THRESH_SPIDER", "THRESH_RAT", "THRESH_ELFA", "THRESH_CHIMERA", "THRESH_RAPTOR", "THRESH_BATRACHIAN", "THRESH_MOUSE", "THRESH_MARLOSS", "THRESH_MYCUS", "THRESH_CRUSTACEAN", "THRESH_CHIROPTERAN", "THRESH_RABBIT" })
    end

    EOC["EOC_godco_hate_u_mutant"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "THRESH_LIZARD", "THRESH_GASTROPOD", "THRESH_BIRD", "THRESH_FISH", "THRESH_BEAST", "THRESH_FELINE", "THRESH_LUPINE", "THRESH_URSINE", "THRESH_CATTLE", "THRESH_INSECT", "THRESH_PLANT", "THRESH_SLIME", "THRESH_TROGLOBITE", "THRESH_CEPHALOPOD", "THRESH_SPIDER", "THRESH_RAT", "THRESH_ELFA", "THRESH_CHIMERA", "THRESH_RAPTOR", "THRESH_BATRACHIAN", "THRESH_MOUSE", "THRESH_MARLOSS", "THRESH_MYCUS", "THRESH_CRUSTACEAN", "THRESH_CHIROPTERAN", "THRESH_RABBIT" }) then
        H.set_var("actor", H.u(ctx), ctx, "dialogue_godco_godco_notalk_to_u", "yes")
        return true
    end
    return false
    end

    COND["EOC_quietfarm_nearby"] = function(ctx)
        return ((((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_0", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_orchard", 1) end)())) and (H.var_num(H.u(ctx), "vitri_glass_entered") < 1)) == true
    end

    EOC["EOC_quietfarm_nearby"] = function(ctx)
    if (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_0", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_orchard", 1) end)())) and (H.var_num(H.u(ctx), "vitri_glass_entered") < 1) then
        ccb.presentation.notice(ctx:expand_text(services.translate("<color_red>There is a soft, sonorous tone filling the air, like wind over brittle ice.  It sets your teeth on edge.</color>")))
        H.set_var("actor", H.u(ctx), ctx, "vitri_glass_entered", 1)
        H.set_var("actor", H.u(ctx), ctx, "back_from_vitri_glass", 0)
        return true
    end
    return false
    end

    EOC["EOC_quietfarm_nearby_popup_welcome_message"] = function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You arrive at the farmhouse, after what feels like an eternity.  It's not quite what you were expecting, but it's very peaceful.")))
    return true
    end

    EOC["EOC_spawn_npc_test"] = function(ctx)
    H.spawn_npc(H.u(ctx), "NPC_debug", { min_radius = 1, max_radius = 3 }, nil)
    return true
    end

    EOC["EOC_variable_weight_volume_test2"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "weight_test", H.creature_weight(H.npc(ctx)))
    H.set_var("actor", H.u(ctx), ctx, "volume_test", H.creature_volume(H.npc(ctx)))
    services.messages.add(ctx:expand_text(services.translate("<npc_name> weight: <u_val:weight_test> volume: <u_val:volume_test>")), "neutral")
    return true
    end

    EOC["EOC_vitrified_farm_entry"] = function(ctx)
    return true
    end

    COND["EOC_vitrified_int_drain"] = function(ctx)
        return (services.random.native_probability((1), (2)) and (H.var_num(H.u(ctx), "vitri_glassed") >= 5)) == true
    end

    EOC["EOC_vitrified_int_drain"] = function(ctx)
    if services.random.native_probability((1), (2)) and (H.var_num(H.u(ctx), "vitri_glassed") >= 5) then
        H.set_var("actor", H.u(ctx), ctx, "vitri_vitrified", (H.var_num(H.u(ctx), "vitri_vitrified")) + (1))
        H.eoc_add_effect(H.u(ctx), "VITRIFYING", -1, nil, H.var_num(H.u(ctx), "vitri_vitrified"), nil)
        H.set_var("actor", H.u(ctx), ctx, "vitri_glassed", 0)
        return true
    end
    return false
    end

    COND["GODCO_EDDIE_CANNING_MISSION_ADD"] = function(ctx)
        return (H.global_var_num("godco_has_canningpots") == 1) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "dialogue_missions_got_mission", ""))))
    end

    EOC["GODCO_EDDIE_CANNING_MISSION_ADD"] = function(ctx)
    if (H.global_var_num("godco_has_canningpots") == 1) and (not ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "dialogue_missions_got_mission", "")))) then
        do local _g = H.safe_id('mission', "MISSION_GODCO_FOOD_GUARD_CANNING_STARTUP"); if H.npc(ctx) and _g then services.npcs.missions.offer(H.npc(ctx), _g) end end
        H.set_var("actor", H.npc(ctx), ctx, "dialogue_missions_got_mission", "yes")
        return true
    end
    return false
    end

    eoc_control_npc_do = function(ctx)
    if (H.char_snap(H.npc(ctx)) or {}).npc == true then
        H.run_eoc("follow", ctx)
        H.run_eoc("take_control", ctx)
    else
        services.messages.add(ctx:expand_text(services.translate("Please select an NPC.")), "neutral")
    end
    return true
    end
    EOC["_EOC_control_npc_do"] = eoc_control_npc_do

    eoc_return_to_player_do = function(ctx)
    H.run_eoc("follow", ctx)
    H.run_eoc("take_control", ctx)
    return true
    end
    EOC["_EOC_return_to_player_do"] = eoc_return_to_player_do

    EOC["false_npc_talk"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("<full_name> says \"<lets_talk>\"")), "info")
    return true
    end

    COND["godco_change_trader"] = function(ctx)
        return ((H.global_var_num("freemerch_godco_trader_investigated") == 1) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 2) end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 1) end)()))) == true
    end

    EOC["godco_change_trader"] = function(ctx)
    if (H.global_var_num("freemerch_godco_trader_investigated") == 1) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 2) end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 1) end)())) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "godco_enter"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "godco_permanent_trader_change" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("global", nil, ctx, "freemerch_godco_trader_investigated", 2)
        return true
    end
    return false
    end

    COND["godco_place_trader"] = function(ctx)
        return ((H.global_var_num("godco_met_merchants") == 0) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 7) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 2) end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 1) end)()))) == true
    end

    EOC["godco_place_trader"] = function(ctx)
    if (H.global_var_num("godco_met_merchants") == 0) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 7) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 2) end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 1) end)())) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "godco_enter"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "godco_permanent_trader_predatory_add" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("global", nil, ctx, "godco_met_merchants", 1)
        return true
    end
    return false
    end

    COND["isherwood_mission_barry_return_home"] = function(ctx)
        return ((H.global_var_num("isherwood_barry_rescued") ~= 1) and (H.global_var_num("isherwood_family_coming") ~= 1) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_barry_following", ""))) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "horse_farm_isherwood_13", 30) end)())) == true
    end

    EOC["isherwood_mission_barry_return_home"] = function(ctx)
    if (H.global_var_num("isherwood_barry_rescued") ~= 1) and (H.global_var_num("isherwood_family_coming") ~= 1) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_barry_following", ""))) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "horse_farm_isherwood_13", 30) end)()) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Barry raises a hand to signal you to stop.  \"This is it.  Thank you so much.  I can't believe I'm here, alive.  It almost feels like I'm dreaming, like it can't be real.\"  He stares at you, his eyes glistening.  \"Whoever you are, thank you.  I'm going to head the rest of the way now and catch up to my family.  Come by and talk to me later when I've had a moment to rest.\"")))
        H.set_var("actor", H.u(ctx), ctx, "general_knowledge_u_dont_know_about_farm", nil)
        if H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") then
            do for _, _uid in ipairs({ "CHRIS_MISSION", "LISA_MISSION" }) do local r = services.npcs.find_unique(_uid); if r.ok and r.value then for _, _eid in ipairs({ "EOC_BARRY_LEAVE" }) do H.run_eoc(_eid, ctx, nil, r.value, ctx.u) end end end end
        end
        if (not (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1"))) and (not (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM"))) then
            do local _g = H.safe_id('mission', "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
            do local _mid = "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.finish(H.u(ctx), _m.token); break end end end end
        end
        if H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") then
            do local _mid = "MISSION_ISHERWOOD_CHRIS_1"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.finish(H.u(ctx), _m.token); break end end end end
        end
        if H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM") then
            do local _mid = "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.finish(H.u(ctx), _m.token); break end end end end
        end
        do for _, _uid in ipairs({ "BARRY_MISSION" }) do local r = services.npcs.find_unique(_uid); if r.ok and r.value then for _, _eid in ipairs({ "EOC_BARRY_TRAVEL_HOME" }) do H.run_eoc(_eid, ctx, nil, r.value, ctx.u) end end end end
        H.set_var("global", nil, ctx, "barry_travelling_home", 1)
        return true
    end
    return false
    end

    eoc_isherwood_mission_chris_spawn_eoc = function(ctx)
    if H.global_var_num("isherwood_gear_status") == 1 then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "isherwood_barry_rescue_field"; local _sp = "Barry's Mi-Go Scout Tower"; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_Isherwood_chris_swat_add" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    else
        if H.global_var_num("isherwood_gear_status") ~= 1 then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "isherwood_barry_rescue_field"; local _sp = "Barry's Mi-Go Scout Tower"; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_Isherwood_chris_add" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
    end
    return true
    end
    EOC["isherwood_mission_chris_spawn_eoc"] = eoc_isherwood_mission_chris_spawn_eoc

    EOC["isherwood_mission_damage_flee_message"] = function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You hear a horn honk, and one of the Isherwoods calling out from their truck.  \"We're swarmed out here!  We're going to have to head back and regroup!\"  The horn bleats again, and there's a sound of an engine revving, followed by the fleshy 'smack' of something large hitting a windshield.")))
    H.eoc_loc_var(H.u(ctx), ctx, "global", "isherwood_mission_success_return_map", { terrain = "horse_farm_isherwood_13" }, { z = 0 }, { kind = "furniture", id = H.safe_id("furniture", "f_chair") }, { min_radius = 0, max_radius = 0, target_max_radius = 30 }, nil, false, true, {  }, {  })
    H.teleport_to_var(ctx, "global", nil, "isherwood_mission_success_return_map", { force = true })
    return true
    end

    COND["isherwood_mission_large_damage_retreat"] = function(ctx)
        return H.global_var_num("currently_invading_map") == 1
    end

    EOC["isherwood_mission_large_damage_retreat"] = function(ctx)
    if H.global_var_num("currently_invading_map") == 1 then
        if H.global_var_num("isherwood_family_coming") == 1 then
            do for _, _uid in ipairs({ "CHRIS_MISSION", "LISA_MISSION", "CARLOS_MISSION", "EDDIE_MISSION", "LUKE_MISSION", "JESSE_MISSION" }) do local r = services.npcs.find_unique(_uid); if r.ok and r.value then for _, _eid in ipairs({ "EOC_ISHERWOODS_TOO_MUCH_DAMAGE_FLEE" }) do H.run_eoc(_eid, ctx, nil, r.value, ctx.u) end end end end
        end
        return true
    end
    return false
    end

    EOC["isherwood_mission_lisa_coming"] = function(ctx)
    H.set_var("global", nil, ctx, "isherwood_lisa_coming", 1)
    return true
    end

    eoc_isherwood_mission_lisa_spawn_eoc = function(ctx)
    if (H.global_var_num("isherwood_lisa_coming") == 1) and (H.global_var_num("isherwood_gear_status") == 1) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "isherwood_barry_rescue_field"; local _sp = "Barry's Mi-Go Scout Tower"; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_Isherwood_lisa_swat_add" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    else
        if (H.global_var_num("isherwood_lisa_coming") == 1) and (H.global_var_num("isherwood_gear_status") ~= 1) then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "isherwood_barry_rescue_field"; local _sp = "Barry's Mi-Go Scout Tower"; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_Isherwood_lisa_add" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
    end
    return true
    end
    EOC["isherwood_mission_lisa_spawn_eoc"] = eoc_isherwood_mission_lisa_spawn_eoc

    COND["isherwood_mission_player_leaves_map"] = function(ctx)
        return H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_barry_following", "")))) and ((not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_1", 2) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_2", 2) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_3", 2) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_4", 2) end)()))) and (H.global_var_num("currently_invading_map") == 1)
    end

    EOC["isherwood_mission_player_leaves_map"] = function(ctx)
    if H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_barry_following", "")))) and ((not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_1", 2) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_2", 2) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_3", 2) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_4", 2) end)()))) and (H.global_var_num("currently_invading_map") == 1) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Chris sees you leaving the tower, and gives you a harsh look.  \"Where are you going?  Dammit, we're backing out?  Fine.  I'll make sure everyone knows.\"")))
        do for _, _uid in ipairs({ "CHRIS_MISSION", "LISA_MISSION", "CARLOS_MISSION", "EDDIE_MISSION", "LUKE_MISSION", "JESSE_MISSION" }) do local r = services.npcs.find_unique(_uid); if r.ok and r.value then for _, _eid in ipairs({ "EOC_ISHERWOODS_PLAYER_LEAVE_FLEE" }) do H.run_eoc(_eid, ctx, nil, r.value, ctx.u) end end end end
        H.set_var("global", nil, ctx, "currently_invading_map", 0)
        H.set_var("global", nil, ctx, "is_isherwood_flee_eoc_activated", 0)
        H.eoc_loc_var(H.u(ctx), ctx, "global", "isherwood_mission_success_return_map", { terrain = "horse_farm_isherwood_13" }, { z = 0 }, { kind = "furniture", id = H.safe_id("furniture", "f_chair") }, { min_radius = 0, max_radius = 0, target_max_radius = 30 }, nil, false, true, {  }, {  })
        H.teleport_to_var(ctx, "global", nil, "isherwood_mission_success_return_map", { force = true })
        return true
    end
    return false
    end

    COND["isherwood_mission_player_leaves_map_setup"] = function(ctx)
        return (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and (H.global_var_num("isherwood_family_coming") == 0) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_1", 2) end)()) and (H.global_var_num("is_isherwood_flee_eoc_activated") == 0)) == true
    end

    EOC["isherwood_mission_player_leaves_map_setup"] = function(ctx)
    if H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and (H.global_var_num("isherwood_family_coming") == 0) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "barry_mi-go_scout_tower_1", 2) end)()) and (H.global_var_num("is_isherwood_flee_eoc_activated") == 0) then
        H.set_var("global", nil, ctx, "currently_invading_map", 1)
        H.set_var("global", nil, ctx, "is_isherwood_flee_eoc_activated", 1)
        return true
    end
    return false
    end

    EOC["isherwood_mission_remove_all_isherwoods"] = function(ctx)
    do for _, _uid in ipairs({ "CHRIS_MISSION", "LISA_MISSION", "CARLOS_MISSION", "EDDIE_MISSION", "LUKE_MISSION", "JESSE_MISSION" }) do local r = services.npcs.find_unique(_uid); if r.ok and r.value then for _, _eid in ipairs({ "EOC_ISHERWOODS_TELEPORT_ALL" }) do H.run_eoc(_eid, ctx, nil, r.value, ctx.u) end end end end
    if H.global_var_num("isherwood_family_coming") == 1 then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "isherwood_barry_rescue_field"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "isherwood_rescue_remove_npcs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    end
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "barry_mi-go_scout_tower_1"; local _sp = "Barry's Mi-Go Scout Tower"; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "isherwood_rescue_remove_npcs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    H.set_var("global", nil, ctx, "currently_invading_map", 0)
    H.set_var("global", nil, ctx, "is_isherwood_flee_eoc_activated", 0)
    return true
    end

    eoc_isherwood_mission_set_teleport_position = function(ctx)
    do for _, _uid in ipairs({ "CHRIS_MISSION", "LISA_MISSION", "CARLOS_MISSION", "EDDIE_MISSION", "LUKE_MISSION", "JESSE_MISSION" }) do local r = services.npcs.find_unique(_uid); if r.ok and r.value then for _, _eid in ipairs({ "isherwood_mission_set_teleport_position_effect" }) do H.run_eoc(_eid, ctx, nil, r.value, ctx.u) end end end end
    return true
    end
    EOC["isherwood_mission_set_teleport_position"] = eoc_isherwood_mission_set_teleport_position

    EOC["isherwood_mission_set_teleport_position_effect"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "_teleport_pos", nil, nil, nil, nil, nil, false, true, {  }, {  })
    return true
    end

    EOC["EOC_FACTION_SUCCESSION_COOLDOWN_GAMEBEGIN_CHECK"] = function(ctx)
    eoc_faction_succession_cooldown(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_FEAR_PARALYZE2"] = function(ctx)
        return ((H.u(ctx) ~= nil and H.safe_id('json_flag', "PSYSHIELD_PARTIAL") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PSYSHIELD_PARTIAL")).value == true) and services.random.native_probability(1, (4))) == true
    end

    eoc_fear_paralyze2 = function(ctx)
    if (H.u(ctx) ~= nil and H.safe_id('json_flag', "PSYSHIELD_PARTIAL") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PSYSHIELD_PARTIAL")).value == true) and services.random.native_probability(1, (4)) then
        services.messages.add(ctx:expand_text(services.translate("The <npc_name> probes your mind, but is rebuffed!")), "neutral")
        return true
    else
        eoc_fear_paralyze3(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_FEAR_PARALYZE2"] = eoc_fear_paralyze2

    EOC["EOC_BEGGAR_TEST_IF_FOOD_CANNIBAL"] = function(ctx)
    H.eoc_run_inv_eocs(H.npc(ctx), ctx, "random", nil, { { _cond_fn = function(ctx) return (H.char_vitamin(H.npc(ctx), "human_flesh_vitamin") >= 1) end } }, { "EOC_GAVE_BEGGAR_CANNIBAL_PROOF" }, { "EOC_GAVE_BEGGAR_FOOD" })
    return true
    end

    COND["EOC_REFUGEE_CENTER_NPC_MOVEMENT"] = function(ctx)
        return services.gameplay.environment.dimension() == "default"
    end

    EOC["EOC_REFUGEE_CENTER_NPC_MOVEMENT"] = function(ctx)
    if services.gameplay.environment.dimension() == "default" then
        do
            local switch_val = ((services.turn() % 86400) / 3600)
            if switch_val == 0 then
                eoc_refugee_center_guard_first_position(H.sub_ctx(ctx))
            elseif switch_val == 2 then
                eoc_refugee_center_guard_second_position(H.sub_ctx(ctx))
            elseif switch_val == 4 then
                eoc_refugee_center_guard_first_position(H.sub_ctx(ctx))
            elseif switch_val == 6 then
                eoc_refugee_center_guard_second_position(H.sub_ctx(ctx))
            elseif switch_val == 8 then
                eoc_refugee_center_guard_first_position(H.sub_ctx(ctx))
            elseif switch_val == 10 then
                eoc_refugee_center_guard_second_position(H.sub_ctx(ctx))
            elseif switch_val == 12 then
                eoc_refugee_center_guard_first_position(H.sub_ctx(ctx))
            elseif switch_val == 14 then
                eoc_refugee_center_guard_second_position(H.sub_ctx(ctx))
            elseif switch_val == 16 then
                eoc_refugee_center_guard_first_position(H.sub_ctx(ctx))
            elseif switch_val == 18 then
                eoc_refugee_center_guard_second_position(H.sub_ctx(ctx))
            elseif switch_val == 20 then
                eoc_refugee_center_guard_first_position(H.sub_ctx(ctx))
            elseif switch_val == 22 then
                eoc_refugee_center_guard_second_position(H.sub_ctx(ctx))
            end
        end
        return true
    end
    return false
    end

    EOC["EOC_RandEnc_Roadstop_add"] = function(ctx)
    ctx:set_conditional("random_enc_condition", ((not (services.time_snapshot().season_id == string.lower("winter"))) and (not services.gameplay.environment.is_night())))
    eoc_randenc(H.sub_ctx(ctx, { ["omt"] = "roadstop_a", ["map_update"] = "nest_RandEnc_roadstop_a_add", ["map_removal"] = "nest_RandEnc_roadstop_a_remove", ["chance"] = 10, ["days_till_spawn"] = 7 }))
    return true
    end

    EOC["EOC_RandEnc_Roadstop_camper_add"] = function(ctx)
    ctx:set_conditional("random_enc_condition", (0 == 0))
    eoc_randenc(H.sub_ctx(ctx, { ["omt"] = "roadstop_a", ["map_update"] = "nest_RandEnc_campervan_traveler_add", ["map_removal"] = "nest_RandEnc_campervan_traveler_remove", ["chance"] = 10, ["days_till_spawn"] = 7 }))
    return true
    end

    EOC["EOC_RandEnc_Roadstop_refugee_add"] = function(ctx)
    ctx:set_conditional("random_enc_condition", ((not (services.time_snapshot().season_id == string.lower("winter"))) and (not services.gameplay.environment.is_night()) and ((services.time.calendar().now.turns_since_cataclysm / 86400) < 45)))
    eoc_randenc(H.sub_ctx(ctx, { ["omt"] = "roadstop_a", ["map_update"] = "nest_RandEnc_roadstop_a_refugee_add", ["map_removal"] = "nest_RandEnc_roadstop_a_refugee_remove", ["chance"] = 10, ["days_till_spawn"] = 7 }))
    return true
    end

    eoc_stare_eff = function(ctx)
    H.eoc_add_effect(H.u(ctx), "taint", H.rand_int(120, 300), nil, (H.creature_effect_intensity(H.u(ctx), "taint") + 1), nil)
    eoc_stare_eff2(H.sub_ctx(ctx))
    eoc_stare_eff3(H.sub_ctx(ctx))
    eoc_stare_eff4(H.sub_ctx(ctx))
    return true
    end
    EOC["EOC_STARE_EFF"] = eoc_stare_eff

    COND["EOC_TOOK_OVER_CAMP_NOTICE"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "old_owner") and H.var_exists('context', nil, ctx, "new_owner") and H.var_exists('context', nil, ctx, "camp_name") and H.var_exists('context', nil, ctx, "was_violent")) == true
    end

    EOC["EOC_TOOK_OVER_CAMP_NOTICE"] = function(ctx)
    if H.var_exists('context', nil, ctx, "old_owner") and H.var_exists('context', nil, ctx, "new_owner") and H.var_exists('context', nil, ctx, "camp_name") and H.var_exists('context', nil, ctx, "was_violent") then
        if "your_followers" == (H.var_str("context", nil, ctx, "new_owner", "")) then
            do local _t = math.max(1, H.rand_int(604800, 1209600)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_camp_rumor_spread", nil) end end
        else
            if services.camps.has_player_owned_camp().value == true then
                ccb.presentation.notice(ctx:expand_text(services.translate("While you've been out of contact with the powers of <context_val:camp_name> it's been taken over by its enemies.")))
            end
        end
        return true
    end
    return false
    end

    eoc_queue_vitrified_int_drain = function(ctx)
    do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_vitrified_int_drain", nil) end end
    return true
    end
    EOC["EOC_queue_vitrified_int_drain"] = eoc_queue_vitrified_int_drain

    EOC["EOC_control_npc"] = function(ctx)
    do local _s = H.char_snap(H.u(ctx)); if _s and _s.id then H.set_var("global", nil, ctx, "player_id", _s.id) end end
    services.messages.add(ctx:expand_text(services.translate("Select point")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "loc") and 1 or 0)) then
        eoc_control_npc_do(H.sub_ctx(ctx))
    else
        services.messages.add(ctx:expand_text(services.translate("Canceled")), "neutral")
    end
    return true
    end

    EOC["EOC_return_to_player"] = function(ctx)
    eoc_return_to_player_do(H.sub_ctx(ctx, nil, services.characters.avatar(), (services.characters.by_id(math.floor(H.global_var_num("player_id") or 0)).value)))
    return true
    end

    COND["EOC_ISHERWOODS_TOO_MUCH_DAMAGE_FLEE"] = function(ctx)
        return (H.char_hp(H.u(ctx), "ALL", false) <= (H.char_hp(H.u(ctx), "bp_null", true) * 0.7)) or (H.creature_effect_intensity(H.u(ctx), "bleed") >= 3)
    end

    EOC["EOC_ISHERWOODS_TOO_MUCH_DAMAGE_FLEE"] = function(ctx)
    if (H.char_hp(H.u(ctx), "ALL", false) <= (H.char_hp(H.u(ctx), "bp_null", true) * 0.7)) or (H.creature_effect_intensity(H.u(ctx), "bleed") >= 3) then
        H.teleport_to_var(ctx, "global", nil, "_teleport_pos", { force = true })
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "isherwood_barry_rescue_field"; local _sp = "Barry's Mi-Go Scout Tower"; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "isherwood_rescue_remove_npcs" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("global", nil, ctx, "currently_invading_map", 0)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:isherwood_mission_damage_flee_message", nil) end end
        return true
    end
    return false
    end

    eoc_isherwood_mission_family_included_eoc = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "invasion_map", { terrain = "barry_mi-go_scout_tower_1" }, { z = 0 }, nil, nil, nil, false, true, {  }, {  })
    H.teleport_to_var(ctx, "global", nil, "invasion_map", { force = true })
    if H.global_var_num("isherwood_gear_status") < 1 then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "isherwood_barry_rescue_field"; local _sp = "Barry's Mi-Go Scout Tower"; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_Isherwood_firing_line_add" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    else
        if H.global_var_num("isherwood_gear_status") == 1 then
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "isherwood_barry_rescue_field"; local _sp = "Barry's Mi-Go Scout Tower"; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_Isherwood_firing_line_swat_add" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        end
    end
    if H.global_var_num("isherwood_wall_status") == 1 then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "isherwood_barry_rescue_field"; local _sp = "Barry's Mi-Go Scout Tower"; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "nest_Isherwood_firing_wall_add" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    end
    eoc_isherwood_mission_chris_spawn_eoc(H.sub_ctx(ctx))
    eoc_isherwood_mission_lisa_spawn_eoc(H.sub_ctx(ctx))
    H.eoc_loc_var(H.u(ctx), ctx, "global", "invasion_map_proper_place", nil, nil, { kind = "terrain", id = H.safe_id("terrain", "t_dirt_isherwood_player_spawnpoint") }, { min_radius = 0, max_radius = 0, target_max_radius = 60 }, nil, false, true, {  }, {  })
    H.teleport_to_var(ctx, "global", nil, "invasion_map_proper_place", { force = true })
    return true
    end
    EOC["isherwood_mission_family_included_eoc"] = eoc_isherwood_mission_family_included_eoc

    COND["EOC_FEAR_PARALYZE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "fearparalyze"))
    end

    EOC["EOC_FEAR_PARALYZE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "fearparalyze")) then
        eoc_fear_paralyze2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_STARE2"] = function(ctx)
        return H.npc(ctx) ~= nil and services.creatures.player_can_see(H.npc(ctx)).value == true
    end

    eoc_stare2 = function(ctx)
    if H.npc(ctx) ~= nil and services.creatures.player_can_see(H.npc(ctx)).value == true then
        services.messages.add(ctx:expand_text(services.translate("The <npc_name> stares at you, and you shudder.")), "bad")
        eoc_stare_eff(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You feel like you're being watched, it makes you sick.")), "bad")
        eoc_stare_eff(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_STARE2"] = eoc_stare2

    COND["EOC_vitrified_farm_explore"] = function(ctx)
        return H.has_effect(H.u(ctx), "VITRIFYING")
    end

    EOC["EOC_vitrified_farm_explore"] = function(ctx)
    if H.has_effect(H.u(ctx), "VITRIFYING") then
        do local _t = math.max(1, 60); if services.characters then ccb.tasks.after(_t, "eoc:EOC_vitrified_farm_explore", nil) end end
        do
            local switch_val = H.var_num(H.u(ctx), "vitri_vitrified")
            if switch_val == 1 then
                services.messages.add((services.snippets.native_random("Vitrifaction_Ambient_1") or ''), "good")
                H.set_var("actor", H.u(ctx), ctx, "vitri_glassed", (H.var_num(H.u(ctx), "vitri_glassed")) + (1))
                do local _g = H.safe_id('morale', "morale_vitri_placid"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 50, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minute') }) end end
                eoc_queue_vitrified_int_drain(H.sub_ctx(ctx))
            elseif switch_val == 2 then
                services.messages.add((services.snippets.native_random("Vitrifaction_Ambient_2") or ''), "good")
                H.set_var("actor", H.u(ctx), ctx, "vitri_glassed", (H.var_num(H.u(ctx), "vitri_glassed")) + (1))
                do local _g = H.safe_id('morale', "morale_vitri_placid"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 5, 99, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minute') }) end end
                eoc_queue_vitrified_int_drain(H.sub_ctx(ctx))
            elseif switch_val == 3 then
                services.messages.add((services.snippets.native_random("Vitrifaction_Ambient_3") or ''), "good")
                H.set_var("actor", H.u(ctx), ctx, "vitri_glassed", (H.var_num(H.u(ctx), "vitri_glassed")) + (1))
                do local _g = H.safe_id('morale', "morale_vitri_placid"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 7, 99, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minute') }) end end
                eoc_queue_vitrified_int_drain(H.sub_ctx(ctx))
            elseif switch_val == 4 then
                services.messages.add((services.snippets.native_random("Vitrifaction_Ambient_4") or ''), "good")
                H.set_var("actor", H.u(ctx), ctx, "vitri_glassed", (H.var_num(H.u(ctx), "vitri_glassed")) + (1))
                do local _g = H.safe_id('morale', "morale_vitri_placid"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 10, 99, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minute') }) end end
                eoc_queue_vitrified_int_drain(H.sub_ctx(ctx))
            elseif switch_val == 5 then
                services.messages.add((services.snippets.native_random("Vitrifaction_Ambient_5") or ''), "good")
                H.set_var("actor", H.u(ctx), ctx, "vitri_glassed", (H.var_num(H.u(ctx), "vitri_glassed")) + (1))
                do local _g = H.safe_id('morale', "morale_vitri_placid"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 15, 99, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minute') }) end end
                eoc_queue_vitrified_int_drain(H.sub_ctx(ctx))
            elseif switch_val == 6 then
                services.messages.add((services.snippets.native_random("Vitrifaction_Ambient_6") or ''), "good")
                H.set_var("actor", H.u(ctx), ctx, "vitri_glassed", (H.var_num(H.u(ctx), "vitri_glassed")) + (1))
                do local _g = H.safe_id('morale', "morale_vitri_placid"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 20, 99, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minute') }) end end
                eoc_queue_vitrified_int_drain(H.sub_ctx(ctx))
            elseif switch_val == 7 then
                ccb.presentation.notice((services.snippets.native_random("Vitrifaction_Final") or ''))
                H.set_char_hp(H.u(ctx), "ALL", 0, "=")
            end
        end
        return true
    end
    return false
    end

    EOC["EOC_control_npc_test"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_control_npc"] == nil or E.cond["EOC_control_npc"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Control an NPC")), description = ctx:expand_text(services.translate("Control an NPC")), enabled = _en, hotkey = "a" }); _targets[tostring(1)] = "EOC_control_npc" end end
        do local _en = (E.cond["EOC_return_to_player"] == nil or E.cond["EOC_return_to_player"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Return to Player")), description = ctx:expand_text(services.translate("Return to Player")), enabled = _en, hotkey = "b" }); _targets[tostring(2)] = "EOC_return_to_player" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    EOC["isherwood_mission_initialization_eoc"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "mission_return_position", nil, nil, nil, nil, nil, false, true, {  }, {  })
    if H.global_var_num("isherwood_family_coming") == 1 then
        eoc_isherwood_mission_family_included_eoc(H.sub_ctx(ctx))
        eoc_isherwood_mission_set_teleport_position(H.sub_ctx(ctx))
        H.set_var("global", nil, ctx, "currently_invading_map", 1)
    else
        if H.global_var_num("isherwood_family_coming") ~= 1 then
            H.eoc_loc_var(H.u(ctx), ctx, "global", "invasion_map", { terrain = "barry_mi-go_scout_tower_1" }, { z = 0 }, nil, nil, nil, false, true, {  }, {  })
            H.teleport_to_var(ctx, "global", nil, "invasion_map", { force = true })
            eoc_isherwood_mission_chris_spawn_eoc(H.sub_ctx(ctx))
            eoc_isherwood_mission_lisa_spawn_eoc(H.sub_ctx(ctx))
            H.teleport_to_var(ctx, "actor", H.u(ctx), "mission_return_position", { force = true })
            H.set_var("global", nil, ctx, "is_isherwood_flee_eoc_activated", 0)
        end
    end
    if H.global_var_num("isherwood_luke_truck_coming") == 1 then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "barry_mi-go_scout_tower_1"; local _sp = "Barry's Mi-Go Scout Tower"; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "truck_bomb_spawn" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    end
    return true
    end

    COND["EOC_STARE"] = function(ctx)
        return (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true) or H.char_has_flag(H.npc(ctx), "DIMENSIONAL_ANCHOR")
    end

    EOC["EOC_STARE"] = function(ctx)
    if (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true) or H.char_has_flag(H.npc(ctx), "DIMENSIONAL_ANCHOR") then
        services.messages.add(ctx:expand_text(services.translate("You feel a strange reverberation across your body.")), "warning")
        return true
    else
        eoc_stare2(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_vitrified_farm_init"] = function(ctx)
        return ((H.char_at_om_location(H.u(ctx), "unvitrified_farm_0") or H.char_at_om_location(H.u(ctx), "unvitrified_orchard")) and ((not (H.has_effect(H.u(ctx), "VITRIFYING"))) and (not (H.char_has_trait(H.u(ctx), "NOT_GLASS") == 1)) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_quietfarm_border_ground" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_quietfarm_border_fence" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_quietfarm_border_fence_closed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_quietfarm_border_fence_open" end)())) and (H.var_num(H.u(ctx), "vitri_glass_entered") < 2))) == true
    end

    eoc_vitrified_farm_init = function(ctx)
    if (H.char_at_om_location(H.u(ctx), "unvitrified_farm_0") or H.char_at_om_location(H.u(ctx), "unvitrified_orchard")) and ((not (H.has_effect(H.u(ctx), "VITRIFYING"))) and (not (H.char_has_trait(H.u(ctx), "NOT_GLASS") == 1)) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_quietfarm_border_ground" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_quietfarm_border_fence" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_quietfarm_border_fence_closed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_quietfarm_border_fence_open" end)())) and (H.var_num(H.u(ctx), "vitri_glass_entered") < 2)) then
        services.world.override_place_name(H.var_str("global", nil, ctx, "place_name", "Quiet Farmhouse"), services.time.duration_from_turns(86400))
        services.weather.override_light(70, services.time.duration_from_turns(86400), "vitrified_farm_escape_key")
        H.set_var("actor", H.u(ctx), ctx, "glass_health_head", H.char_hp(H.u(ctx), "head", false))
        H.set_var("actor", H.u(ctx), ctx, "glass_health_torso", H.char_hp(H.u(ctx), "torso", false))
        H.set_var("actor", H.u(ctx), ctx, "glass_health_arm_l", H.char_hp(H.u(ctx), "arm_l", false))
        H.set_var("actor", H.u(ctx), ctx, "glass_health_arm_r", H.char_hp(H.u(ctx), "arm_r", false))
        H.set_var("actor", H.u(ctx), ctx, "glass_health_leg_l", H.char_hp(H.u(ctx), "leg_l", false))
        H.set_var("actor", H.u(ctx), ctx, "glass_health_leg_r", H.char_hp(H.u(ctx), "leg_r", false))
        H.set_var("actor", H.u(ctx), ctx, "glass_sleepiness", (((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0))
        H.eoc_loc_var(H.u(ctx), ctx, "global", "vitrified_farm_ground", { terrain = "unvitrified_farm_0" }, { z = 0, min_distance = 0 }, nil, nil, { dz = 6 }, true, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "vitrified_farm_upper", { terrain = "unvitrified_farm_1" }, { z = 0, min_distance = 0 }, nil, nil, { dz = 7 }, true, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "vitrified_farm_basement", { terrain = "unvitrified_farm_neg_1" }, { z = 0, min_distance = 0 }, nil, nil, { dz = 5 }, true, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "vitrified_farm_roof", { terrain = "unvitrified_farm_2" }, { z = 0, min_distance = 0 }, nil, nil, { dz = 8 }, true, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "vitrified_sky_1", { terrain = "unvitrified_farm_2" }, { z = 0, min_distance = 0 }, nil, nil, { dz = 9 }, true, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "vitrified_apples", { terrain = "unvitrified_orchard" }, { z = 0, min_distance = 0 }, nil, nil, { dz = 6 }, true, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "vitrified_apples_sky_lower", { terrain = "unvitrified_orchard" }, { z = 0, min_distance = 0 }, nil, nil, { dz = 7 }, true, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "vitrified_apples_sky_upper", { terrain = "unvitrified_orchard" }, { z = 0, min_distance = 0 }, nil, nil, { dz = 8 }, true, true, {  }, {  })
        H.eoc_loc_var(H.u(ctx), ctx, "global", "vitrified_sky_2", { terrain = "unvitrified_orchard" }, { z = 0, min_distance = 0 }, nil, nil, { dz = 9 }, true, true, {  }, {  })
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_farm_ground"); if _p then services.world.schedule_location_revert(_p, services.time.duration_from_turns(-1), "vitrified_farm_escape_key") end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_farm_upper"); if _p then services.world.schedule_location_revert(_p, services.time.duration_from_turns(-1), "vitrified_farm_escape_key") end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_farm_basement"); if _p then services.world.schedule_location_revert(_p, services.time.duration_from_turns(-1), "vitrified_farm_escape_key") end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_farm_roof"); if _p then services.world.schedule_location_revert(_p, services.time.duration_from_turns(-1), "vitrified_farm_escape_key") end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_sky_1"); if _p then services.world.schedule_location_revert(_p, services.time.duration_from_turns(-1), "vitrified_farm_escape_key") end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_apples"); if _p then services.world.schedule_location_revert(_p, services.time.duration_from_turns(-1), "vitrified_farm_escape_key") end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_apples_sky_lower"); if _p then services.world.schedule_location_revert(_p, services.time.duration_from_turns(-1), "vitrified_farm_escape_key") end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_apples_sky_upper"); if _p then services.world.schedule_location_revert(_p, services.time.duration_from_turns(-1), "vitrified_farm_escape_key") end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_sky_2"); if _p then services.world.schedule_location_revert(_p, services.time.duration_from_turns(-1), "vitrified_farm_escape_key") end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_farm_ground"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "vitrified_farm_0" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_farm_upper"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "vitrified_farm_1" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_farm_basement"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "vitrified_farm_-1" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_farm_roof"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "vitrified_farm_2" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_sky_1"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "vitrified_sky" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_apples"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "vitrified_orchard" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_apples_sky_lower"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "vitrified_orchard_sky" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_apples_sky_upper"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "vitrified_orchard_sky" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        do local _p = H.get_tripoint_var("global", nil, ctx, "vitrified_sky_2"); if _p then local _omt = _p:project_to('omt'); local _om = nil; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "vitrified_sky" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "vitrifaction_entry", nil, nil, nil, nil, { dz = 6 }, false, true, {  }, {  })
        H.teleport_to_var(ctx, "actor", H.u(ctx), "vitrifaction_entry", { force = true })
        H.run_eoc("EOC_quietfarm_nearby_popup_welcome_message", ctx, nil, nil, nil)
        H.set_var("actor", H.u(ctx), ctx, "vitri_vitrified", 1)
        H.set_var("actor", H.u(ctx), ctx, "vitri_glassed", 0)
        H.set_var("actor", H.u(ctx), ctx, "vitri_glass_entered", 2)
        H.eoc_add_effect(H.u(ctx), "VITRIFYING", -1, nil, H.var_num(H.u(ctx), "vitri_vitrified"), nil)
        do local _t = math.max(1, 60); if services.characters then ccb.tasks.after(_t, "eoc:EOC_vitrified_farm_explore", nil) end end
        return true
    else
        if (not (H.char_has_trait(H.u(ctx), "NOT_GLASS") == 1)) and (H.char_at_om_location(H.u(ctx), "unvitrified_farm_0") or H.char_at_om_location(H.u(ctx), "unvitrified_orchard")) then
            do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_vitrified_farm_init", nil) end end
        end
        return false
    end
    end
    EOC["EOC_vitrified_farm_init"] = eoc_vitrified_farm_init

    COND["EOC_vitrified_farm_entry_event"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "unvitrified_farm_0") or H.char_at_om_location(H.u(ctx), "unvitrified_orchard")) == true
    end

    EOC["EOC_vitrified_farm_entry_event"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "unvitrified_farm_0") or H.char_at_om_location(H.u(ctx), "unvitrified_orchard") then
        eoc_vitrified_farm_init(H.sub_ctx(ctx))
        return true
    end
    return false
    end

end
