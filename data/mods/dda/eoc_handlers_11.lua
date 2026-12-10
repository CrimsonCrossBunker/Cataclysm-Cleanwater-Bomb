local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    EOC["EOC_DEVOURER_SPAWN_RAPTORS"] = function(ctx)
    H.set_var("context", nil, ctx, "raptor_spawn_lower", math.max((H.creature_effect_intensity(H.u(ctx), "grown_of_fuse") / 160), 1))
    H.set_var("context", nil, ctx, "raptor_spawn_upper", math.max((H.creature_effect_intensity(H.u(ctx), "grown_of_fuse") / 80), 1))
    services.messages.add(ctx:expand_text(services.translate("Devourer can spawn between <context_val:raptor_spawn_lower> and <context_val:raptor_spawn_upper> flesh raptors.")), "debug")
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_spawn_raptor") or H.safe_id('monster_group', "mon_spawn_raptor"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(services.random.native_float((ctx:get_number("raptor_spawn_lower") or 0), (ctx:get_number("raptor_spawn_upper") or 0))), min_radius = math.floor(1), max_radius = math.floor(3) }); 
    end end
    return true
    end
    EOC["EOC_DAITYA_SPAWN_CLONES"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Devourer can spawn clones until it's hp goes too low.")), "debug")
    H.eoc_cast_spell(H.u(ctx), "CLONE_DAMAGE", false, nil)
    do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_devourer_daitya_clone") or H.safe_id('monster_group', "mon_devourer_daitya_clone"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(1), min_radius = math.floor(1), max_radius = math.floor(3) }); 
    end end
    return true
    end
    EOC["EOC_NEMESIS_DIED"] = function(ctx)
    H.set_var("global", nil, ctx, "Nemesis_iteration", (H.global_var_num("Nemesis_iteration")) + (1))
    return true
    end
    COND["PAINREC1_EOC"] = function(ctx)
        return ((((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 0) and (H.char_has_trait(H.u(ctx), "PAINREC1") == 1))) == true
    end
    EOC["PAINREC1_EOC"] = function(ctx)
    if ((((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 0) and (H.char_has_trait(H.u(ctx), "PAINREC1") == 1))) then
        local _a34 = H.u(ctx)
        if _a34 then services.characters.adjust(_a34, { pain = math.floor(-(3)) }) end
        return true
    end
    return false
    end
    COND["PAINREC2_EOC"] = function(ctx)
        return ((((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 0) and (H.char_has_trait(H.u(ctx), "PAINREC2") == 1))) == true
    end
    EOC["PAINREC2_EOC"] = function(ctx)
    if ((((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 0) and (H.char_has_trait(H.u(ctx), "PAINREC2") == 1))) then
        local _a35 = H.u(ctx)
        if _a35 then services.characters.adjust(_a35, { pain = math.floor(-(4)) }) end
        return true
    end
    return false
    end
    COND["PAINREC3_EOC"] = function(ctx)
        return ((((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 0) and (H.char_has_trait(H.u(ctx), "PAINREC3") == 1))) == true
    end
    EOC["PAINREC3_EOC"] = function(ctx)
    if ((((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 0) and (H.char_has_trait(H.u(ctx), "PAINREC3") == 1))) then
        local _a36 = H.u(ctx)
        if _a36 then services.characters.adjust(_a36, { pain = math.floor(-(5)) }) end
        return true
    end
    return false
    end
    EOC["EOC_HOSPITAL_2_MAKE_MISSION"] = function(ctx)
    do local _g = H.safe_id('mission', "directions_hospital_2_CABIN"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
    return true
    end
    EOC["EOC_PREPPER_1_MAKE_MISSION"] = function(ctx)
    do local _g = H.safe_id('mission', "directions_prepper_1_SHELTER"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
    H.set_var("actor", H.u(ctx), ctx, "mission_BGSS_prepper_1_started_quest", "yes")
    return true
    end
    EOC["EOC_RURAL_1_MAKE_MISSION"] = function(ctx)
    do local _g = H.safe_id('mission', "directions_rural_1_FARM"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
    return true
    end
    EOC["EOC_LIXA_personal_computer"] = function(ctx)
    if H.u(ctx) then services.characters.open_topic(H.u(ctx), "LIXA_personal_computer_main") end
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
    EOC["EOC_SHILLS_BRANCH"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end
    EOC["EOC_BUY_NAPALM_TRUE_EFFECT"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "chemist_waiting_for_napalm", 259200, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "currently_busy", 259200, nil, nil, nil)
    return true
    end
    EOC["EOC_BUY_BLACKPOWDER_TRUE_EFFECT"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "chemist_waiting_for_chem_black_powder", 259200, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "currently_busy", 259200, nil, nil, nil)
    return true
    end
    EOC["EOC_BUY_ANTIFUNG_TRUE_EFFECT"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "chemist_waiting_for_antifungal", 345600, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "currently_busy", 345600, nil, nil, nil)
    return true
    end
    EOC["EOC_BUY_ANTIBIO_TRUE_EFFECT"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "chemist_waiting_for_antibiotics", 345600, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "currently_busy", 345600, nil, nil, nil)
    return true
    end
    EOC["EOC_BUY_DISINFECT_TRUE_EFFECT"] = function(ctx)
    H.eoc_add_effect(H.npc(ctx), "chemist_waiting_for_disinfectant", 43200, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "currently_busy", 43200, nil, nil, nil)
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
    EOC["EOC_REFUGEE_CENTER_COMPUTER"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end
    EOC["EOC_MSU14_COMPUTER"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end
    EOC["EOC_NURSING_HOME_RECEP_MANAGER"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end
    EOC["EOC_NURSING_HOME_COO"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end
    EOC["EOC_NURSING_HOME_SCI"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end
    EOC["EOC_NURSING_HOME_RECEPTIONIST"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end
    EOC["EOC_PREPPER_1_COMPUTER"] = function(ctx)
    if H.u(ctx) then services.characters.open_topic(H.u(ctx), "COMP_PREPPER_1_MAIN") end
    return true
    end
    EOC["EOC_RET_COMM_OFFICE"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end
    EOC["EOC_RET_COMM_HOME"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end
    EOC["EOC_TRAIN_DATA_COMPUTER"] = function(ctx)
    if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
    return true
    end
    COND["EOC_exodii_mission_wh_directions_chance"] = function(ctx)
        return (services.random.native_probability(1, (H.global_var_num("exodii_mission_wh_chance")))) == true
    end
    EOC["EOC_exodii_mission_wh_directions_chance"] = function(ctx)
    if (services.random.native_probability(1, (H.global_var_num("exodii_mission_wh_chance")))) then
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
    COND["EOC_CONDITION_EXODII_MERCHANT_HATES_HUB_CYBORGS"] = function(ctx)
        return ((H.char_has_bionic(H.u(ctx), "bio_robofac_xmarm") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmleg") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmback") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))) == true
    end
    EOC["EOC_CONDITION_EXODII_MERCHANT_HATES_HUB_CYBORGS"] = function(ctx)
    if ((H.char_has_bionic(H.u(ctx), "bio_robofac_xmarm") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmleg") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmback") or H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))) then
        return true
    end
    return false
    end
    EOC["EOC_BRIBE_20_FALSE_EFFECT"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "general_trade_u_owe_20", "yes")
    do local _p = (H.creature_snap(H.npc(ctx)) or {}).position; if _p then services.sound.emit(_p, math.floor(2), "speech", ctx:expand_text(services.translate("Come back later when you have the money, then we'll talk.")), false) end end
    return true
    end
    EOC["EOC_BRIBE_50_FALSE_EFFECT"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "general_trade_u_owe_50", "yes")
    do local _p = (H.creature_snap(H.npc(ctx)) or {}).position; if _p then services.sound.emit(_p, math.floor(2), "speech", ctx:expand_text(services.translate("Come back later when you have the money, then we'll talk.")), false) end end
    return true
    end
    EOC["EOC_BRIBE_150_FALSE_EFFECT"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "general_trade_u_owe_150", "yes")
    do local _p = (H.creature_snap(H.npc(ctx)) or {}).position; if _p then services.sound.emit(_p, math.floor(2), "speech", ctx:expand_text(services.translate("Come back later when you have the money, then we'll talk.")), false) end end
    return true
    end
    EOC["EOC_BRIBE_LATER_TRUE_EFFECT"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "general_trade_u_owe_20", nil)
    H.set_var("actor", H.npc(ctx), ctx, "general_trade_u_owe_50", nil)
    H.set_var("actor", H.npc(ctx), ctx, "general_trade_u_owe_150", nil)
    do local _p = (H.creature_snap(H.npc(ctx)) or {}).position; if _p then services.sound.emit(_p, math.floor(1), "speech", ctx:expand_text(services.translate("A pleasure doin' business with you.")), false) end end
    return true
    end
    EOC["EOC_blacksmith_weapon_cleanup"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "general_artisans_blacksmith_weapon", nil)
    H.set_var("actor", H.u(ctx), ctx, "general_artisans_blacksmith_weapon_type", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_weapon_wait", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_weapon_cost", nil)
    H.set_var("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_weapon", nil)
    return true
    end
    COND["EOC_blacksmith_weapon_choose_type"] = function(ctx)
        return ((H.var_exists('context', nil, ctx, "name") and H.var_exists('context', nil, ctx, "cost") and H.var_exists('context', nil, ctx, "wait"))) == true
    end
    EOC["EOC_blacksmith_weapon_choose_type"] = function(ctx)
    if ((H.var_exists('context', nil, ctx, "name") and H.var_exists('context', nil, ctx, "cost") and H.var_exists('context', nil, ctx, "wait"))) then
        H.run_eoc("EOC_blacksmith_weapon_cleanup", ctx, nil, nil, nil)
        H.copy_var("context", nil, "name", "actor", H.u(ctx), "general_artisans_blacksmith_weapon_type", ctx)
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_weapon_cost", (ctx:get_number("cost") or 0))
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_weapon_wait", (ctx:get_number("wait") or 0))
        return true
    end
    return false
    end
    EOC["EOC_gunsmith_cleanup"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "general_artisans_gunsmith_ammo", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum0", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum1", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum3", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum5", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_wait", nil)
    H.set_var("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_rounds", nil)
    return true
    end
    COND["EOC_gunsmith_source"] = function(ctx)
        return ((H.var_exists('context', nil, ctx, "item") and H.var_exists('context', nil, ctx, "coeff"))) == true
    end
    EOC["EOC_gunsmith_source"] = function(ctx)
    if ((H.var_exists('context', nil, ctx, "item") and H.var_exists('context', nil, ctx, "coeff"))) then
        H.consume_item(H.u(ctx), H.var_str("context", nil, ctx, "item", ""), 100, 0)
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_credit", (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit")) + ((ctx:get_number("coeff") or 0)))
        return true
    end
    return false
    end
    COND["EOC_gunsmith_target"] = function(ctx)
        return ((H.var_exists('context', nil, ctx, "item") and H.var_exists('context', nil, ctx, "coeff"))) == true
    end
    EOC["EOC_gunsmith_target"] = function(ctx)
    if ((H.var_exists('context', nil, ctx, "item") and H.var_exists('context', nil, ctx, "coeff"))) then
        H.set_var("actor", H.u(ctx), ctx, "general_artisans_gunsmith_ammo", H.var_str("context", nil, ctx, "item", ""))
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum0", math.ceil(((ctx:get_number("coeff") or 0) / 2)))
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum1", ((ctx:get_number("coeff") or 0) * 2))
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum3", ((ctx:get_number("coeff") or 0) * 6))
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum5", ((ctx:get_number("coeff") or 0) * 10))
        return true
    end
    return false
    end
    EOC["EOC_LUMBERMILL_FABRICATE_cleanup"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "timer_fabricate_waiting", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wait", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_2x4", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_plank_short", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_plank_long", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wooden_post", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wooden_post_short", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wooden_post_long", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wood_panel", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wood_sheet", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wood_beam", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_log", nil)
    return true
    end
    COND["EOC_LUMBERMILL_FABRICATE_order"] = function(ctx)
        return ((H.var_exists('context', nil, ctx, "name") and H.var_exists('context', nil, ctx, "max"))) == true
    end
    EOC["EOC_LUMBERMILL_FABRICATE_order"] = function(ctx)
    if ((H.var_exists('context', nil, ctx, "name") and H.var_exists('context', nil, ctx, "max"))) then
        H.set_var("context", nil, ctx, "item", ctx:expand_text("n_number_fabricate_<context_val:name>"))
        H.set_var("global", nil, ctx, "v_item", H.clamp_num((services.interaction.input_number(services.translate(""), math.floor(H.global_var_num("v_item"))).value), 0, (ctx:get_number("max") or 0)))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", 0)
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + ((1 * H.var_num(H.npc(ctx), "number_fabricate_2x4"))))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + ((0.7 * H.var_num(H.npc(ctx), "number_fabricate_plank_short"))))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + ((1.5 * H.var_num(H.npc(ctx), "number_fabricate_plank_long"))))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + ((1 * H.var_num(H.npc(ctx), "number_fabricate_wooden_post"))))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + ((0.7 * H.var_num(H.npc(ctx), "number_fabricate_wooden_post_short"))))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + ((1.5 * H.var_num(H.npc(ctx), "number_fabricate_wooden_post_long"))))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + ((8 * H.var_num(H.npc(ctx), "number_fabricate_wood_panel"))))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + ((16 * H.var_num(H.npc(ctx), "number_fabricate_wood_sheet"))))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + ((25 * H.var_num(H.npc(ctx), "number_fabricate_wood_beam"))))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + ((5 * H.var_num(H.npc(ctx), "number_fabricate_log"))))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wait", math.max(1, math.ceil((H.var_num(H.npc(ctx), "number_fabricate_price") / 150))))
        return true
    end
    return false
    end
    EOC["EOC_FACTION_SUCCESSION_CHANGE_REINIT"] = function(ctx)
    if services.gameplay and services.gameplay.mods and services.gameplay.mods.is_active_in_world("test_data") then return true end
    do local _mid = "MISSION_CAMP_LEADERSHIP_CHANGE"; if H.u(ctx) then local _pg = services.missions.active(H.u(ctx), { limit = 64 }); for _, _m in ipairs((_pg and _pg.items) or {}) do if _m.id and _m.id.value == _mid and _m.token then services.missions.abandon(H.u(ctx), _m.token); break end end end end
    do local _g = H.safe_id('mission', "MISSION_CAMP_LEADERSHIP_CHANGE"); if H.u(ctx) and _g then local _res = services.missions.reserve(_g); if _res.ok and _res.value and _res.value.token then services.missions.assign(H.u(ctx), _res.value.token) end end end
    return true
    end
end
