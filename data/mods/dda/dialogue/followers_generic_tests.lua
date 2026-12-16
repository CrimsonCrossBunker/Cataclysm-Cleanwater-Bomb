local ccb = require("ccb")
local dlg = require("dialogue.shared_helpers")
local services = ccb.services

local TEST_GROUP_1 = {
    { "dlg_cond_test_show_when", 0, 1 },
    { "dlg_cond_test_compare_int_op_7", 2, 5 },
    { "dlg_cond_test_compare_int_op", 5, 5 },
    { "dlg_cond_test_compare_int_op_16", 5, 2 },
    { "dlg_cond_test_show_show_when", 1, 0 },
}
for _, entry in ipairs(TEST_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (entry[2] > entry[3])
    end)
end

local TEST_GROUP_2 = {
    { "dlg_cond_test_text_when_char_cash", 500 },
    { "dlg_cond_test_switch_char_cash_2", 50 },
    { "dlg_cond_test_switch_char_cash", 5 },
    { "dlg_cond_test_speaker_effect_simple_conditional_on_enter_char_cash", 750 },
}
for _, entry in ipairs(TEST_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.char_cash(dlg.u(ctx)) >= (entry[2]))
    end)
end

ccb.runtime.handler("dlg_cond_test_service_char_cash", function(ctx)
    return ((not dlg.has_effect(dlg.npc(ctx), "currently_busy")) and (dlg.char_cash(dlg.u(ctx)) >= (500)))
end)

local TEST_GROUP_3 = {
    { "dlg_cond_test_location_2", "field" },
    { "dlg_cond_test_location", "FACTION_CAMP_ANY" },
    { "dlg_cond_test_location_3", "evac_center_7" },
}
for _, entry in ipairs(TEST_GROUP_3) do
    ccb.runtime.handler(entry[1], function(ctx)
        return dlg.at_om_location(dlg.u(ctx), entry[2])
    end)
end

ccb.runtime.handler("dlg_cond_test_npc_role", function(ctx)
    return dlg.npc_role_nearby(dlg.u(ctx), "TEST_ROLE")
end)

ccb.runtime.handler("dlg_cond_test_npc_class", function(ctx)
    return dlg.npc_has_class(dlg.npc(ctx), "NC_TEST_CLASS")
end)

ccb.runtime.handler("dlg_cond_test_npc_allies_count_allies_2", function(ctx)
    return (services.npcs.count_allies(false) >= (2))
end)

local TEST_GROUP_4 = {
    { "dlg_cond_test_npc_rules_3", "engagement", "ENGAGE_ALL" },
    { "dlg_cond_test_npc_rules", "aim", "AIM_SPRAY" },
    { "dlg_cond_test_npc_rules_2", "ally", "avoid_doors" },
}
for _, entry in ipairs(TEST_GROUP_4) do
    ccb.runtime.handler(entry[1], function(ctx)
        return dlg.npc_has_rule(dlg.npc(ctx), entry[2], entry[3])
    end)
end

local TEST_GROUP_5 = {
    { "dlg_cond_test_npc_needs", "thirst", 75 },
    { "dlg_cond_test_npc_needs_2", "hunger", 75 },
    { "dlg_cond_test_npc_needs_no", "sleepiness", 383 },
}
for _, entry in ipairs(TEST_GROUP_5) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.char_need(dlg.npc(ctx), entry[2]) > (entry[3]))
    end)
end

ccb.runtime.handler("dlg_cond_test_mission_goal_text_when", function(ctx)
    return (services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_ASSASSINATE").value == true)
end)

local TEST_GROUP_6 = {
    { "dlg_cond_test_season_5", "spring" },
    { "dlg_cond_test_season_choices_2", "summer" },
    { "dlg_cond_test_season_4", "autumn" },
    { "dlg_cond_test_season_choices", "winter" },
}
for _, entry in ipairs(TEST_GROUP_6) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (services.time_snapshot().season_id == string.lower(entry[2]))
    end)
end

local TEST_GROUP_7 = {
    { "dlg_cond_test_season_2", 10368000 },
    { "dlg_cond_test_season", 18144000 },
    { "dlg_cond_test_season_3", 25920000 },
}
for _, entry in ipairs(TEST_GROUP_7) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (services.time.calendar().now.turns_since_cataclysm >= entry[2])
    end)
end

ccb.runtime.handler("dlg_cond_test_or_char_cash", function(ctx)
    return (dlg.has_any_trait(dlg.u(ctx), { "CANINE_EARS", "LUPINE_EARS", "FELINE_EARS", "URSINE_EARS", "ELFA_EARS" }) or (not dlg.has_effect(dlg.npc(ctx), "currently_busy")) or (dlg.char_cash(dlg.u(ctx)) >= (500)))
end)

ccb.runtime.handler("dlg_cond_test_and_char_cash", function(ctx)
    return (dlg.has_any_trait(dlg.u(ctx), { "CANINE_EARS", "LUPINE_EARS", "FELINE_EARS", "URSINE_EARS", "ELFA_EARS" }) and (not dlg.has_effect(dlg.npc(ctx), "currently_busy")) and (dlg.char_cash(dlg.u(ctx)) >= (500)))
end)

ccb.runtime.handler("dlg_cond_test_nested_char_cash", function(ctx)
    return ((not ((dlg.char_stat(dlg.u(ctx), "strength") >= (10)) or (dlg.char_stat(dlg.u(ctx), "dexterity") >= (10)))) and ((not (not dlg.has_effect(dlg.npc(ctx), "currently_busy"))) or (dlg.char_stat(dlg.u(ctx), "intelligence") >= (10))) and (dlg.char_cash(dlg.u(ctx)) >= (500)))
end)

local TEST_GROUP_8 = {
    { "dlg_cond_test_has_item_3", 1 },
    { "dlg_cond_test_has_item", 2 },
    { "dlg_cond_test_has_item_2", 3 },
}
for _, entry in ipairs(TEST_GROUP_8) do
    ccb.runtime.handler(entry[1], function(ctx)
        return dlg.has_item_cat(dlg.u(ctx), "manuals", (entry[2]))
    end)
end

ccb.runtime.handler("dlg_cond_test_item_wielded", function(ctx)
    return dlg.has_wielded_cat(dlg.u(ctx), "LONG_SWORDS")
end)

ccb.runtime.handler("dlg_cond_test_item_wielded_2", function(ctx)
    return dlg.has_wielded_cat(dlg.u(ctx), "KNIVES")
end)

ccb.runtime.handler("dlg_cond_test_vars_time_2", function(ctx)
    return (not dlg.var_exists(dlg.u(ctx), "test_var_time_test_test"))
end)

ccb.runtime.handler("dlg_cond_test_vars_time", function(ctx)
    return (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "test_var_time_test_test"), 1) > 259200)
end)

ccb.runtime.handler("dlg_cond_test_bionics_bio_ads_2", function(ctx)
    return dlg.char_has_bionic(dlg.u(ctx), "bio_ads")
end)

ccb.runtime.handler("dlg_cond_test_bionics_bio_ads", function(ctx)
    return dlg.char_has_bionic(dlg.npc(ctx), "bio_ads")
end)

ccb.runtime.handler("dlg_cond_test_bionics", function(ctx)
    return dlg.char_has_bionic(dlg.npc(ctx), "ANY")
end)

ccb.runtime.handler("dlg_cond_test_speaker_effect_on_enter", function(ctx)
    return (dlg.npc_opinion(dlg.npc(ctx), "owed") >= (750))
end)

ccb.runtime.handler("dlg_cond_test_speaker_effect_compound_conditional_on_enter", function(ctx)
    return (dlg.npc_opinion(dlg.npc(ctx), "owed") >= (1500))
end)

ccb.runtime.handler("dlg_cond_test_simple_skills", function(ctx)
    return (dlg.char_skill(dlg.u(ctx), "driving") >= 7)
end)

ccb.runtime.handler("dlg_cond_test_negated_skills", function(ctx)
    return (dlg.char_skill(dlg.u(ctx), "driving") < 7)
end)

local TEST_GROUP_9 = {
    { "dlg_cond_test_compare_int_op_13", 2, 5 },
    { "dlg_cond_test_compare_int_op_2", 5, 5 },
    { "dlg_cond_test_compare_int_op_4", 5, 2 },
}
for _, entry in ipairs(TEST_GROUP_9) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (entry[2] == entry[3])
    end)
end

local TEST_GROUP_10 = {
    { "dlg_cond_test_compare_int_op_10", 2, 5 },
    { "dlg_cond_test_compare_int_op_8", 5, 5 },
    { "dlg_cond_test_compare_int_op_14", 5, 2 },
}
for _, entry in ipairs(TEST_GROUP_10) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (entry[2] ~= entry[3])
    end)
end

local TEST_GROUP_11 = {
    { "dlg_cond_test_compare_int_op_11", 2, 5 },
    { "dlg_cond_test_compare_int_op_5", 5, 5 },
    { "dlg_cond_test_compare_int_op_9", 5, 2 },
}
for _, entry in ipairs(TEST_GROUP_11) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (entry[2] <= entry[3])
    end)
end

local TEST_GROUP_12 = {
    { "dlg_cond_test_compare_int_op_3", 2, 5 },
    { "dlg_cond_test_compare_int_op_6", 5, 5 },
    { "dlg_cond_test_compare_int_op_12", 5, 2 },
}
for _, entry in ipairs(TEST_GROUP_12) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (entry[2] >= entry[3])
    end)
end

local TEST_GROUP_13 = {
    { "dlg_cond_test_compare_int_op_17", 2, 5 },
    { "dlg_cond_test_compare_int_op_18", 5, 5 },
    { "dlg_cond_test_compare_int_op_15", 5, 2 },
}
for _, entry in ipairs(TEST_GROUP_13) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (entry[2] < entry[3])
    end)
end

ccb.runtime.handler("dlg_cond_test_random", function(ctx)
    return (services.random.native_int(0, dlg.round_half_away(10)) > 5)
end)

ccb.runtime.handler("dlg_act_test_effects_6", function(ctx)
    dlg.lose_trait(dlg.u(ctx), "PROF_FED")
end)

ccb.runtime.handler("dlg_act_test_effects_3", function(ctx)
    dlg.lose_trait(dlg.npc(ctx), "PROF_FED")
end)

ccb.runtime.handler("dlg_act_test_effects_beer_bottle_glass", function(ctx)
    local _n1, _u2 = dlg.npc(ctx), dlg.u(ctx)
    if _n1 and _u2 then
        local _pay3 = services.trade.pay(_n1, _u2, 500)
        if _pay3.ok and _pay3.value == true then
            dlg.receive_item(_u2, "beer", 2, "bottle_glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_test_effects_8", function(ctx)
    dlg.receive_item(dlg.u(ctx), "bottle_plastic", 1, nil)
end)

ccb.runtime.handler("dlg_act_test_effects", function(ctx)
    local _n4, _u5 = dlg.npc(ctx), dlg.u(ctx)
    if _n4 and _u5 then services.trade.pay(_n4, _u5, 500) end
end)

ccb.runtime.handler("dlg_act_test_effects_4", function(ctx)
    local _n6, _u7 = dlg.npc(ctx), dlg.u(ctx)
    if _n6 and _u7 then services.trade.pay(_n6, _u7, 1000) end
    dlg.receive_item(dlg.u(ctx), "manual_speech", 1, nil)
    dlg.receive_item(dlg.u(ctx), "dnd_handbook", 1, nil)
end)

ccb.runtime.handler("dlg_act_test_effects_5", function(ctx)
    dlg.consume_item(dlg.npc(ctx), "beer", 1, 0)
end)

ccb.runtime.handler("dlg_act_test_effects_2", function(ctx)
    dlg.receive_item(dlg.u(ctx), "beer", 1, "bottle_glass")
end)

ccb.runtime.handler("dlg_act_test_effects_7", function(ctx)
    dlg.consume_item(dlg.u(ctx), "beer", 1, 0)
end)

ccb.runtime.handler("dlg_act_test_effects_npc_class_nc_none", function(ctx)
    local _n8 = dlg.npc(ctx)
    local _cls9 = dlg.safe_id("npc_class", "NC_NONE")
    if _n8 and _cls9 then services.npcs.set_class(_n8, _cls9) end
end)

ccb.runtime.handler("dlg_act_test_vars_time", function(ctx)
    dlg.set_var(dlg.u(ctx), "test_var_time_test_test", services.turn())
end)

ccb.runtime.handler("dlg_act_test_vars_time_2", function(ctx)
    dlg.set_var(dlg.npc(ctx), "test_var_time_test_test", services.turn())
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_simple_on_enter", function(ctx)
    local _n10, _u11 = dlg.npc(ctx), dlg.u(ctx)
    if _n10 and _u11 then services.trade.pay(_n10, _u11, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_simple_conditional_on_enter", function(ctx)
    local _n12, _u13 = dlg.npc(ctx), dlg.u(ctx)
    if _n12 and _u13 then services.trade.pay(_n12, _u13, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_sentinel_on_enter", function(ctx)
    local _n14, _u15 = dlg.npc(ctx), dlg.u(ctx)
    if _n14 and _u15 then services.trade.pay(_n14, _u15, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_sentinel_conditional_on_enter", function(ctx)
    local _n16, _u17 = dlg.npc(ctx), dlg.u(ctx)
    if _n16 and _u17 then services.trade.pay(_n16, _u17, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_on_enter", function(ctx)
    local _n18, _u19 = dlg.npc(ctx), dlg.u(ctx)
    if _n18 and _u19 then services.trade.pay(_n18, _u19, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_on_enter_2", function(ctx)
    local _n20, _u21 = dlg.npc(ctx), dlg.u(ctx)
    if _n20 and _u21 then services.trade.pay(_n20, _u21, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_conditional_on_enter", function(ctx)
    local _n22, _u23 = dlg.npc(ctx), dlg.u(ctx)
    if _n22 and _u23 then services.trade.pay(_n22, _u23, 1000) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_conditional_on_enter_2", function(ctx)
    local _n24, _u25 = dlg.npc(ctx), dlg.u(ctx)
    if _n24 and _u25 then services.trade.pay(_n24, _u25, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_sentinel_on_enter_2", function(ctx)
    local _n26, _u27 = dlg.npc(ctx), dlg.u(ctx)
    if _n26 and _u27 then services.trade.pay(_n26, _u27, 250) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_sentinel_on_enter", function(ctx)
    local _n28, _u29 = dlg.npc(ctx), dlg.u(ctx)
    if _n28 and _u29 then services.trade.pay(_n28, _u29, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_sentinel_conditional_on_enter", function(ctx)
    local _n30, _u31 = dlg.npc(ctx), dlg.u(ctx)
    if _n30 and _u31 then services.trade.pay(_n30, _u31, 250) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_sentinel_conditional_on_enter_2", function(ctx)
    local _n32, _u33 = dlg.npc(ctx), dlg.u(ctx)
    if _n32 and _u33 then services.trade.pay(_n32, _u33, 500) end
end)

ccb.runtime.handler("dlg_act_test_mapgen", function(ctx)
    dlg.mapgen_update(dlg.npc(ctx), "faction_wall_level_N_0", nil, 0, 0, 0)
end)

ccb.runtime.handler("dlg_act_test_mapgen_3", function(ctx)
    dlg.mapgen_update(dlg.npc(ctx), "faction_wall_level_E_0", nil, 0, 1, 0)
    dlg.mapgen_update(dlg.npc(ctx), "faction_wall_level_W_0", nil, 1, 0, 0)
end)

ccb.runtime.handler("dlg_act_test_mapgen_2", function(ctx)
    dlg.mapgen_update_list(dlg.npc(ctx), { "faction_wall_level_S_1", "faction_wall_level_N_1" }, nil, 0, -1, 0)
end)

ccb.runtime.handler("dlg_act_test_topic_item_mutator_2_key1", function(ctx)
    dlg.set_global("key1", (ctx:topic_item() or ""))
end)

ccb.runtime.handler("dlg_cond_test_compare_int_2", function(ctx)
    return (not dlg.var_exists(dlg.u(ctx), "test_var_time_test_test"))
end)

ccb.runtime.handler("dlg_cond_test_compare_int_44", function(ctx)
    return ((((dlg.char_snap(dlg.u(ctx)) or {}).stats or {}).strength or 0) == 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_18", function(ctx)
    return ((((dlg.char_snap(dlg.u(ctx)) or {}).stats or {}).dexterity or 0) == 6)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_11", function(ctx)
    return ((((dlg.char_snap(dlg.u(ctx)) or {}).stats or {}).intelligence or 0) == 7)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_34", function(ctx)
    return ((((dlg.char_snap(dlg.u(ctx)) or {}).stats or {}).perception or 0) == 8)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_37", function(ctx)
    return ((((dlg.char_snap(dlg.npc(ctx)) or {}).stats or {}).strength or 0) == 9)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_8", function(ctx)
    return ((((dlg.char_snap(dlg.npc(ctx)) or {}).stats or {}).dexterity or 0) == 10)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_42", function(ctx)
    return ((((dlg.char_snap(dlg.npc(ctx)) or {}).stats or {}).intelligence or 0) == 11)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_3", function(ctx)
    return ((((dlg.char_snap(dlg.npc(ctx)) or {}).stats or {}).perception or 0) == 12)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_23", function(ctx)
    return (dlg.var_num(dlg.u(ctx), "test_var_compare_test_test") == 1)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_32", function(ctx)
    return (dlg.var_num(dlg.npc(ctx), "test_var_compare_test_test") == 2)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_19", function(ctx)
    return (dlg.var_num(dlg.u(ctx), "test_var_time_test_test") > 259200)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_36", function(ctx)
    return (services.time.calendar().now.turns_since_cataclysm > 259200)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_31", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) > 3)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_41", function(ctx)
    return (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "test_var_time_test_test"), 86400) > 3)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_count_allies", function(ctx)
    return ((services.npcs.count_allies(false) or 0) == 1)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_char_cash", function(ctx)
    return (dlg.char_cash(dlg.u(ctx)) == 13)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_6", function(ctx)
    return (dlg.npc_opinion(dlg.npc(ctx), "owed") == 14)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_39", function(ctx)
    return (dlg.char_skill(dlg.u(ctx), "driving") >= 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_4", function(ctx)
    local tf = (((dlg.weather_val("temperature")) - 273.15) * 9 / 5 + 32)
    return (math.abs(tf - 21) < 1e-4)
end)

local TEST_GROUP_14 = {
    { "dlg_cond_test_compare_int_28", "windpower", 15 },
    { "dlg_cond_test_compare_int_15", "humidity", 16 },
    { "dlg_cond_test_compare_int_46", "pressure", 17 },
}
for _, entry in ipairs(TEST_GROUP_14) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.weather_val(entry[2]) == entry[3])
    end)
end

ccb.runtime.handler("dlg_cond_test_compare_int_30", function(ctx)
    return (((function() local cs = dlg.creature_snap(dlg.u(ctx)); return cs and cs.position and cs.position.x or 0 end)()) == (-1))
end)

ccb.runtime.handler("dlg_cond_test_compare_int_5", function(ctx)
    return (((function() local cs = dlg.creature_snap(dlg.u(ctx)); return cs and cs.position and cs.position.y or 0 end)()) == (-2))
end)

ccb.runtime.handler("dlg_cond_test_compare_int_29", function(ctx)
    return ((dlg.creature_z(dlg.u(ctx))) == (-3))
end)

ccb.runtime.handler("dlg_cond_test_compare_int_33", function(ctx)
    return ((((dlg.char_snap(dlg.u(ctx)) or {}).creature or {}).pain or 0) == 21)
end)

local TEST_GROUP_15 = {
    { "dlg_cond_test_compare_int_35", "power", 22 },
    { "dlg_cond_test_compare_int_25", "power_max", 44 },
    { "dlg_cond_test_compare_int_45", "power_percentage", 50 },
}
for _, entry in ipairs(TEST_GROUP_15) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.char_bionic_power(dlg.u(ctx), entry[2]) == entry[3])
    end)
end

ccb.runtime.handler("dlg_cond_test_compare_int_16", function(ctx)
    return (dlg.char_val_extra(dlg.u(ctx), "morale") == 23)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_10", function(ctx)
    return (dlg.char_val_extra(dlg.u(ctx), "focus") == 24)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_9", function(ctx)
    return (dlg.char_mana(dlg.u(ctx), "current") == 25)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_20", function(ctx)
    return (dlg.char_mana(dlg.u(ctx), "maximum") == 900)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_13", function(ctx)
    return (dlg.round_half_away(((function() local m, mx = dlg.char_mana(dlg.u(ctx), 'current'), dlg.char_mana(dlg.u(ctx), 'maximum'); if mx == 0 then return 0 end; return m * 100.0 / mx end)())) == 3)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_21", function(ctx)
    return ((((dlg.char_snap(dlg.u(ctx)) or {}).needs or {}).hunger or 0) == 26)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_38", function(ctx)
    return ((((dlg.char_snap(dlg.u(ctx)) or {}).needs or {}).thirst or 0) == 27)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_12", function(ctx)
    return ((((dlg.char_snap(dlg.u(ctx)) or {}).needs or {}).stored_kcal or 0) == 118169)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_item_bottle_glass", function(ctx)
    return (((function() local g = dlg.safe_id('item', "bottle_glass"); if not g or not dlg.u(ctx) then return 0 end; local r = services.inventory.resources(dlg.u(ctx), g, 0); return (r.ok and r.value and r.value.amount) or 0 end)()) == 3)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_22", function(ctx)
    return (dlg.char_val_extra(dlg.u(ctx), "exp") >= 35)
end)

ccb.runtime.handler("dlg_cond_test_compare_int", function(ctx)
    return (dlg.char_school_level(dlg.u(ctx), "test_trait") == 1)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_26", function(ctx)
    return (dlg.char_spell_level(dlg.u(ctx), "test_spell_pew") == 4)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_43", function(ctx)
    return (dlg.char_spell_level(dlg.u(ctx), "null") == 12)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_7", function(ctx)
    return (dlg.char_spell_exp(dlg.u(ctx), "test_spell_pew") == (-1))
end)

ccb.runtime.handler("dlg_cond_test_compare_int_47", function(ctx)
    return (dlg.char_spell_exp(dlg.u(ctx), "test_spell_pew") == 11006)
end)

local TEST_GROUP_16 = {
    { "dlg_cond_test_compare_int_14", "percent", 50 },
    { "dlg_cond_test_compare_int_27", "time_spent", 43200 },
    { "dlg_cond_test_compare_int_17", "permille", 500 },
    { "dlg_cond_test_compare_int_24", "total_time_required", 86400 },
    { "dlg_cond_test_compare_int_40", "time_left", 43200 },
}
for _, entry in ipairs(TEST_GROUP_16) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.char_proficiency(dlg.u(ctx), "prof_test", entry[2]) == entry[3])
    end)
end

ccb.runtime.handler("dlg_cond_test_faction_trust_npc_faction_trust", function(ctx)
    return (dlg.npc_faction_trust(dlg.npc(ctx)) >= (20))
end)

ccb.runtime.handler("dlg_cond_test_meta_test_data", function(ctx)
    return services.gameplay.mods.is_loaded("test_data")
end)

ccb.runtime.handler("dlg_cond_test_meta_innawood", function(ctx)
    return services.gameplay.mods.is_loaded("innawood")
end)

ccb.runtime.handler("dlg_act_test_compare_int_2", function(ctx)
    dlg.set_var(dlg.u(ctx), "test_var_compare_test_test", (dlg.var_num(dlg.u(ctx), "test_var_compare_test_test")) + (1))
end)

ccb.runtime.handler("dlg_act_test_compare_int_3", function(ctx)
    dlg.set_var(dlg.npc(ctx), "test_var_compare_test_test", (dlg.var_num(dlg.npc(ctx), "test_var_compare_test_test")) + (2))
end)

ccb.runtime.handler("dlg_act_test_compare_int", function(ctx)
    dlg.set_var(dlg.u(ctx), "test_var_time_test_test", services.turn())
end)

ccb.runtime.handler("dlg_act_test_arithmetic_17", function(ctx)
    do local _cur = services.turn(); local _nxt = (services.time.calendar().start_of_cataclysm.turn + 1); local _val = _nxt; services.time.set_now(services.time.point(math.floor(_val + 0.5))) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic", function(ctx)
    do local _cur = dlg.weather_val('temperature'); local _nxt = ((((2) - 32) * 5 / 9) + 273.15); local _val = _nxt; services.weather.set_current_temperature(services.units.new('temperature', _val, 'kelvin')) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_12", function(ctx)
    do local _cur = dlg.weather_val('windpower'); local _nxt = 3; local _val = _nxt; services.weather.set_windpower(_val) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_5", function(ctx)
    do local _cur = dlg.weather_val('humidity'); local _nxt = 4; local _val = _nxt; services.weather.set_humidity(_val) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_9", function(ctx)
    do local _cur = dlg.weather_val('pressure'); local _nxt = 5; local _val = _nxt; services.weather.set_pressure(_val) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_strength_base", function(ctx)
    do local _a = dlg.u(ctx); if _a then local _cur = dlg.char_stat(_a, "strength_base"); local _nxt = 6; local _val = _nxt; services.characters.set_attributes(_a, { strength_base = math.modf(_val) }) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_dexterity_base", function(ctx)
    do local _a = dlg.u(ctx); if _a then local _cur = dlg.char_stat(_a, "dexterity_base"); local _nxt = 7; local _val = _nxt; services.characters.set_attributes(_a, { dexterity_base = math.modf(_val) }) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_intelligence_base", function(ctx)
    do local _a = dlg.u(ctx); if _a then local _cur = dlg.char_stat(_a, "intelligence_base"); local _nxt = 8; local _val = _nxt; services.characters.set_attributes(_a, { intelligence_base = math.modf(_val) }) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_perception_base", function(ctx)
    do local _a = dlg.u(ctx); if _a then local _cur = dlg.char_stat(_a, "perception_base"); local _nxt = 9; local _val = _nxt; services.characters.set_attributes(_a, { perception_base = math.modf(_val) }) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_16", function(ctx)
    dlg.set_var(dlg.u(ctx), "test_var_time_test_test", 10)
end)

ccb.runtime.handler("dlg_act_test_arithmetic_owed", function(ctx)
    do local _a = dlg.npc(ctx); if _a then local _cur = dlg.npc_opinion(_a, 'owed'); local _nxt = 12; local _val = _nxt; services.npcs.add_debt(_a, math.modf(_val) - math.modf(_cur)) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_skill_driving", function(ctx)
    local _a1 = dlg.u(ctx)
    local _skg2 = dlg.safe_id("skill", "driving")
    if _a1 and _skg2 then
        local _lv3 = math.max(0, math.min(10, 10))
        local _sr4 = services.skills.get(_a1, _skg2)
        local _kv5 = (_sr4.ok and _sr4.value and _sr4.value.knowledge) or 0
        services.skills.set(_a1, _skg2, { practical = _lv3, knowledge = math.max(_kv5, _lv3) })
    end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_20", function(ctx)
    do local _a = dlg.u(ctx); local _cs = dlg.creature_snap(_a); local _p = _cs and _cs.position; if _a and _p then local _cur = _p.x; local _nxt = (((function() local cs = dlg.creature_snap(dlg.u(ctx)); return cs and cs.position and cs.position.x or 0 end)()) - 1); local _val = _nxt; local _iv = math.modf(_val); services.relocation.set_position(_a, services.coords.tripoint_abs_ms(_iv, _p.y, _p.z)) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_15", function(ctx)
    do local _a = dlg.u(ctx); local _cs = dlg.creature_snap(_a); local _p = _cs and _cs.position; if _a and _p then local _cur = _p.y; local _nxt = (((function() local cs = dlg.creature_snap(dlg.u(ctx)); return cs and cs.position and cs.position.y or 0 end)()) + 2); local _val = _nxt; local _iv = math.modf(_val); services.relocation.set_position(_a, services.coords.tripoint_abs_ms(_p.x, _iv, _p.z)) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_3", function(ctx)
    do local _a = dlg.u(ctx); local _cs = dlg.creature_snap(_a); local _p = _cs and _cs.position; if _a and _p then local _cur = _p.z; local _nxt = (-3); local _val = _nxt; local _iv = math.modf(_val); services.relocation.set_position(_a, services.coords.tripoint_abs_ms(_p.x, _p.y, _iv)) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_19", function(ctx)
    local _a6 = dlg.u(ctx)
    if _a6 then services.characters.adjust(_a6, { pain = math.floor((17) - (dlg.char_pain(_a6))) }) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_10", function(ctx)
    dlg.set_bionic_power(dlg.u(ctx), 18, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_18", function(ctx)
    do local _a = dlg.u(ctx); if _a then local _cur = dlg.char_bionic_power(_a, 'power_percentage'); local _nxt = 20; local _pct = _nxt; local _tv = math.modf((dlg.char_bionic_power(_a, 'power_max') * _pct) / 100); dlg.set_bionic_power(_a, _tv, '=') end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_4", function(ctx)
    dlg.set_char_val_extra(dlg.u(ctx), "focus", 19, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_8", function(ctx)
    local _a7 = dlg.u(ctx)
    if _a7 then services.spells.set_mana_raw(_a7, 21) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_14", function(ctx)
    do local _a = dlg.u(ctx); if _a then local _mx = dlg.char_mana(_a, 'maximum'); local _cur = (_mx == 0) and 0 or (dlg.char_mana(_a, 'current') * 100.0 / _mx); local _nxt = 25; local _pct = _nxt; local _tv = math.modf((_mx * _pct) / 100); services.spells.set_mana_raw(_a, _tv) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_11", function(ctx)
    dlg.set_char_val_extra(dlg.u(ctx), "thirst", 22, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_13", function(ctx)
    dlg.adjust_calories(dlg.u(ctx), 23, "=", false)
end)

ccb.runtime.handler("dlg_act_test_arithmetic_spell_4", function(ctx)
    local _a8 = dlg.u(ctx)
    local _sn9 = "test_spell_pew"
    local _sg10 = (_sn9 ~= "") and dlg.safe_id("spell", _sn9) or nil
    if _a8 and _sg10 then services.spells.set_level(_a8, _sg10, -1) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_spell_2", function(ctx)
    local _a11 = dlg.u(ctx)
    local _sn12 = "test_spell_pew"
    local _sg13 = (_sn12 ~= "") and dlg.safe_id("spell", _sn12) or nil
    if _a11 and _sg13 then services.spells.set_level(_a11, _sg13, 4) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_spell", function(ctx)
    dlg.adjust_spell_exp(dlg.u(ctx), "test_spell_pew", (-1), "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_spell_3", function(ctx)
    dlg.adjust_spell_exp(dlg.u(ctx), "test_spell_pew", 11006, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_6", function(ctx)
    dlg.add_proficiency_progress(dlg.u(ctx), "prof_test", 43200, "time_spent", true, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_21", function(ctx)
    dlg.add_proficiency_progress(dlg.u(ctx), "prof_test", (-1), "time_spent", true, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_7", function(ctx)
    dlg.add_proficiency_progress(dlg.u(ctx), "prof_test", 86400, "time_spent", true, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_2", function(ctx)
    dlg.add_proficiency_progress(dlg.u(ctx), "prof_test", 3600, "time_spent", false, "+=")
end)
