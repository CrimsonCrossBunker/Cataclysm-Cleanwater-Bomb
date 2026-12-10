-- MindOverMatter dialogue handlers
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

if H.jmath_jmath_telepathy_knacks_combined_level == nil then
    H.jmath_jmath_telepathy_knacks_combined_level = function(ctx)
        return (((((((H.char_spell_level(H.u(ctx), "telepathic_shield_knack") + H.char_spell_level(H.u(ctx), "telepathic_mind_sense_knack")) + H.char_spell_level(H.u(ctx), "telepathic_morale_knack")) + H.char_spell_level(H.u(ctx), "telepathic_blast_knack")) + H.char_spell_level(H.u(ctx), "telepathic_mesmerize_knack")) + H.char_spell_level(H.u(ctx), "telepathic_animal_mind_control_knack")) + H.char_spell_level(H.u(ctx), "telepathic_invisibility_knack")) + H.char_spell_level(H.u(ctx), "telepathic_blast_radius_knack"))
    end
end

if H._jm_scaling_factor == nil then
H._jm_scaling_factor = function(ctx, arg0)
    return ((arg0 + 10) / 20)
end
end

ccb.runtime.handler("dlg_cond_shared_6", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "clair_danger_sense") >= 2) or (H.char_spell_level(H.u(ctx), "clair_danger_sense_knack") >= 8))
end)

ccb.runtime.handler("dlg_cond_shared_7", function(ctx)
    return (H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") >= 1)
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_new_exodii_merchant_scan", function(ctx)
    return ((H.jmath_jmath_telepathy_knacks_combined_level(ctx) > 10) or (H.char_has_trait(H.u(ctx), "TELEPATH") == 1))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_scan_exodii_merchant_deep_scan", function(ctx)
    return ((H.char_school_level(H.u(ctx), "TELEPATH") >= 10) or (H.jmath_jmath_telepathy_knacks_combined_level(ctx) > 20))
end)

ccb.runtime.handler("dlg_cond_exodii_merchant_talk_exodii_merchant_alien_flora", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 30)
end)

ccb.runtime.handler("dlg_cond_friend_vitakinetic_cure_trial", function(ctx)
    return ((H.char_need(H.npc(ctx), "thirst") > (80)) or (H.char_need(H.npc(ctx), "hunger") > (160)) or (H.char_need(H.npc(ctx), "sleepiness") > (191)) or (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true) or (((H.char_snap(H.npc(ctx)) or {}).movement or {}).driving == true) or H.creature_has_effect(H.npc(ctx), "asked_to_vitakinetic_heal", nil, nil))
end)

ccb.runtime.handler("dlg_cond_deny_vitakinetic_healing_line", function(ctx)
    return (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)
end)

ccb.runtime.handler("dlg_cond_deny_vitakinetic_healing_no_2", function(ctx)
    return (((H.char_snap(H.npc(ctx)) or {}).movement or {}).driving == true)
end)

ccb.runtime.handler("dlg_cond_deny_vitakinetic_healing_no_3", function(ctx)
    return (H.char_need(H.npc(ctx), "thirst") > (80))
end)

ccb.runtime.handler("dlg_cond_deny_vitakinetic_healing_no", function(ctx)
    return (H.char_need(H.npc(ctx), "hunger") > (160))
end)

ccb.runtime.handler("dlg_cond_deny_vitakinetic_healing_no_4", function(ctx)
    return (H.char_need(H.npc(ctx), "sleepiness") > (191))
end)

ccb.runtime.handler("dlg_cond_shared_8", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "TELEPATH") == 1) or (H.jmath_jmath_telepathy_knacks_combined_level(ctx) > 10))
end)

ccb.runtime.handler("dlg_cond_stranger", function(ctx)
    return (((H.char_spell_level(H.u(ctx), "telepathic_morale") >= 1) or (H.char_spell_level(H.u(ctx), "telepathic_morale_knack") > 1)) and (not (H.char_has_trait(H.npc(ctx), "NPC_TELEPATHY_IMMUNE") == 1)) and (not (H.char_has_flag(H.npc(ctx), "TEEPSHIELD"))))
end)

ccb.runtime.handler("dlg_cond_stranger_trial", function(ctx)
    return ((services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "telepathic_morale") + H.char_spell_level(H.u(ctx), "telepathic_morale_knack"))) > (H.char_stat(H.npc(ctx), "intelligence")))
end)

ccb.runtime.handler("dlg_cond_stole_item_trial_telepathically_stole_recently", function(ctx)
    return (((services.random.native_int(1, 5) + (H.char_school_level(H.u(ctx), "TELEPATH") + (H.jmath_jmath_telepathy_knacks_combined_level(ctx) - 5))) > (H.char_stat(H.npc(ctx), "intelligence"))) and (H.global_var_num("telepathically_stole_recently") <= 15))
end)

ccb.runtime.handler("dlg_cond_portal_storm_what_do_you_get_portal_storm_clarity", function(ctx)
    return (H.char_spell_level(H.u(ctx), "clair_clear_sight") >= 3)
end)

ccb.runtime.handler("dlg_cond_portal_storm_i_need_to_do_portal_storm_teleport_out", function(ctx)
    return (H.char_spell_level(H.u(ctx), "teleport_gateway") >= 8)
end)

ccb.runtime.handler("dlg_cond_portal_storm_what_are_you_portal_storm_danger_sense_fail", function(ctx)
    return (((H.char_spell_level(H.u(ctx), "knack_clair_danger_sense") <= 11) and (H.char_spell_level(H.u(ctx), "knack_clair_danger_sense") ~= (-1))) or ((H.char_spell_level(H.u(ctx), "clair_danger_sense") <= 7) and (H.char_spell_level(H.u(ctx), "clair_danger_sense") ~= (-1))))
end)

ccb.runtime.handler("dlg_cond_portal_storm_what_are_you_portal_storm_danger_sense_succeed", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "clair_danger_sense") > 7) or (H.char_spell_level(H.u(ctx), "clair_danger_sense") > 11))
end)

ccb.runtime.handler("dlg_cond_portal_storm_what_are_you_portal_storm_danger_sense_hostility", function(ctx)
    return (H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") >= 4)
end)

ccb.runtime.handler("dlg_cond_evac_guard1_scan_choices", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 60)
end)

ccb.runtime.handler("dlg_cond_evac_guard3_scan_evac_guard3_deep_scan", function(ctx)
    return ((H.char_school_level(H.u(ctx), "TELEPATH") >= 8) or (H.jmath_jmath_telepathy_knacks_combined_level(ctx) > 18))
end)

ccb.runtime.handler("dlg_cond_mom_shadow_urge_machine_choices", function(ctx)
    return H.char_on_furniture(H.u(ctx), "f_biokinetic_physiology_improver")
end)

ccb.runtime.handler("dlg_cond_mom_shadow_urge_machine_comp_mom_shadow_urge_computer_known", function(ctx)
    return (H.char_on_furniture(H.u(ctx), "f_biokinetic_physiology_improver") and H.char_has_item(H.u(ctx), "lab_file_shadow_urge_password"))
end)

ccb.runtime.handler("dlg_cond_mom_shadow_urge_machine_comp_mom_shadow_urge_computer_random", function(ctx)
    return (H.char_on_furniture(H.u(ctx), "f_biokinetic_physiology_improver") and (not (H.char_has_item(H.u(ctx), "lab_file_shadow_urge_password"))))
end)

ccb.runtime.handler("dlg_cond_mom_shadow_urge_machine", function(ctx)
    return (not (H.char_on_furniture(H.u(ctx), "f_biokinetic_physiology_improver")))
end)

ccb.runtime.handler("dlg_act_perk_menu_psionics_perk_menu_select_5", function(ctx)
    ctx:set_conditional("perk_condition", ((services.proficiencies.has_id_text(H.u(ctx), "prof_concentration_basic").value == true) and (not (H.char_has_trait(H.u(ctx), "CONCENTRATION_BAD") == 1))))
end)

ccb.runtime.handler("dlg_act_perk_menu_psionics_perk_menu_select_10", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_spell_level(H.u(ctx), "telekinetic_hammer") >= 1) or (H.char_spell_level(H.u(ctx), "telekinetic_explosion") >= 1)))
end)

ccb.runtime.handler("dlg_act_perk_menu_psionics_perk_menu_select_3", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_spell_level(H.u(ctx), "biokin_metabolism_enhance") >= 6) or (H.char_spell_level(H.u(ctx), "vita_sleeping_trance") >= 5)))
end)

ccb.runtime.handler("dlg_act_perk_menu_psionics_perk_menu_select_2", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_spell_level(H.u(ctx), "biokin_overcome_pain") >= 5) or (H.char_spell_level(H.u(ctx), "electrokinetic_reduce_pain") >= 6) or (H.char_spell_level(H.u(ctx), "telepathic_morale") >= 8)))
end)

ccb.runtime.handler("dlg_act_perk_menu_psionics_perk_menu_select_6", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_spell_level_sum(H.u(ctx), "BIOKINETIC") >= 40) or (H.char_spell_level_sum(H.u(ctx), "CLAIRSENTIENT") >= 40) or (H.char_spell_level_sum(H.u(ctx), "ELECTROKINETIC") >= 40) or (H.char_spell_level_sum(H.u(ctx), "PHOTOKINETIC") >= 40) or (H.char_spell_level_sum(H.u(ctx), "PYROKINETIC") >= 40) or (H.char_spell_level_sum(H.u(ctx), "TELEPATH") >= 40) or (H.char_spell_level_sum(H.u(ctx), "TELEKINETIC") >= 40) or (H.char_spell_level_sum(H.u(ctx), "TELEPORTER") >= 40) or (H.char_spell_level_sum(H.u(ctx), "VITAKINETIC") >= 40)))
end)

ccb.runtime.handler("dlg_act_perk_menu_psionics_perk_menu_select_9", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_spell_level(H.u(ctx), "telepathic_blast") >= 5) or (H.char_spell_level(H.u(ctx), "telepathic_blast_radius") >= 5) or (H.char_spell_level(H.u(ctx), "telepathic_blast_knack") >= 5) or (H.char_spell_level(H.u(ctx), "telepathic_blast_radius_knack") >= 5)))
end)

ccb.runtime.handler("dlg_act_perk_menu_psionics_perk_menu_select", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_spell_level_sum(H.u(ctx), "BIOKINETIC") + H.char_spell_level_sum(H.u(ctx), "VITAKINETIC")) >= 100))
end)

ccb.runtime.handler("dlg_act_perk_menu_psionics_perk_menu_select_8", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "TELEPATH") == 1) or (H.char_has_trait(H.u(ctx), "VITAKINETIC") == 1)))
end)

ccb.runtime.handler("dlg_act_perk_menu_psionics_perk_menu_select_12", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_spell_level_sum(H.u(ctx), "PYROKINETIC") >= 30))
end)

ccb.runtime.handler("dlg_act_perk_menu_psionics_perk_menu_select_11", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_spell_level(H.u(ctx), "clair_danger_sense") >= 5))
end)

ccb.runtime.handler("dlg_act_perk_menu_psionics_perk_menu_select_4", function(ctx)
    ctx:set_conditional("perk_condition", (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING") == 1))
end)

ccb.runtime.handler("dlg_act_perk_menu_psionics_perk_menu_select_7", function(ctx)
    ctx:set_conditional("perk_condition", H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC" }))
end)

ccb.runtime.handler("dlg_act_exodii_merchant_deep_scan_achievement_mom_read_rubiks_mind", function(ctx)
    local _ach1 = H.safe_id("achievement", "mom_read_rubiks_mind")
    if _ach1 then services.achievements.complete(_ach1) end
end)

ccb.runtime.handler("dlg_act_stranger_failure", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Your telepathy attempt failed!")), "bad")
end)

ccb.runtime.handler("dlg_act_telepathy_allow_keep_item_telepathically_stole_recently", function(ctx)
    H.set_var("global", nil, ctx, "telepathically_stole_recently", (H.global_var_num("telepathically_stole_recently")) + (services.random.native_int(0, H.round_half_away(5))))
    local _ach2 = H.safe_id("achievement", "mom_use_telepathy_to_steal")
    if _ach2 then services.achievements.complete(_ach2) end
end)

ccb.runtime.handler("dlg_act_portal_storm_i_need_to_do_achievement_teleported_offworld", function(ctx)
    local _ach3 = H.safe_id("achievement", "teleported_offworld")
    if _ach3 then services.achievements.complete(_ach3) end
end)

ccb.runtime.handler("dlg_act_portal_storm_telepathy_portal_storm_conversation", function(ctx)
    local _a4 = H.u(ctx)
    if _a4 then services.characters.adjust(_a4, { pain = 5 }) end
end)

ccb.runtime.handler("dlg_act_evac_guard3_witch_faction_hells_raiders", function(ctx)
    local _n5 = H.npc(ctx)
    local _fac6 = H.safe_id("faction", "hells_raiders")
    if _n5 and _fac6 then services.npcs.set_faction(_n5, _fac6) end
end)

ccb.runtime.handler("dlg_act_evac_guard3_weapon_teleport_disamed_success_faction_old_guard", function(ctx)
    local _n7 = H.npc(ctx)
    local _fac8 = H.safe_id("faction", "old_guard")
    if _n7 and _fac8 then services.npcs.set_faction(_n7, _fac8) end
end)

ccb.runtime.handler("dlg_act_evac_guard3_weapon_telekin_disamed_success_faction_old_guard", function(ctx)
    local _n9 = H.npc(ctx)
    local _fac10 = H.safe_id("faction", "old_guard")
    if _n9 and _fac10 then services.npcs.set_faction(_n9, _fac10) end
end)

ccb.runtime.handler("dlg_act_comp_mom_shadow_urge_computer_improve_strength_fuel_duration", function(ctx)
    H.set_var("context", nil, ctx, "duration", (14400 + services.random.native_int(0, H.round_half_away(7200))))
    H.add_effect(H.u(ctx), "effect_mom_shadow_urge_process_operation", (ctx:get_number("duration") or 0))
    H.assign_activity(H.u(ctx), "ACT_MOM_SHADOW_URGE_GAIN_STRENGTH", (ctx:get_number("duration") or 0))
end)

ccb.runtime.handler("dlg_act_comp_mom_shadow_urge_computer_improve_agility_fuel_duration", function(ctx)
    H.set_var("context", nil, ctx, "duration", (14400 + services.random.native_int(0, H.round_half_away(7200))))
    H.add_effect(H.u(ctx), "effect_mom_shadow_urge_process_operation", (ctx:get_number("duration") or 0))
    H.assign_activity(H.u(ctx), "ACT_MOM_SHADOW_URGE_GAIN_AGILITY", (ctx:get_number("duration") or 0))
end)

ccb.runtime.handler("dlg_act_comp_mom_shadow_urge_computer_improve_resilience_fuel_duration", function(ctx)
    H.set_var("context", nil, ctx, "duration", (14400 + services.random.native_int(0, H.round_half_away(7200))))
    H.add_effect(H.u(ctx), "effect_mom_shadow_urge_process_operation", (ctx:get_number("duration") or 0))
    H.assign_activity(H.u(ctx), "ACT_MOM_SHADOW_URGE_GAIN_RESILIENCE", (ctx:get_number("duration") or 0))
end)

ccb.runtime.handler("dlg_act_comp_mom_shadow_urge_computer_improve_recovery_fuel_duration", function(ctx)
    H.set_var("context", nil, ctx, "duration", (14400 + services.random.native_int(0, H.round_half_away(7200))))
    H.add_effect(H.u(ctx), "effect_mom_shadow_urge_process_operation", (ctx:get_number("duration") or 0))
    H.assign_activity(H.u(ctx), "ACT_MOM_SHADOW_URGE_GAIN_RECOVERY", (ctx:get_number("duration") or 0))
end)

ccb.runtime.handler("dlg_cond_accept_vitakinetic_healing_bio_synlungs", function(ctx)
    return ((H.char_has_trait(H.npc(ctx), "ASTHMA") == 1) and (not (H.char_has_trait(H.u(ctx), "ASTHMA") == 1)) and (not (H.char_has_bionic(H.u(ctx), "bio_synlungs"))))
end)

ccb.runtime.handler("dlg_cond_accept_vitakinetic_healing_effect_effect_asthma_disease", function(ctx)
    return ((H.char_has_trait(H.npc(ctx), "ASTHMA") == 1) and (not (H.has_effect(H.u(ctx), "effect_asthma_disease_absorbed"))) and H.char_has_bionic(H.u(ctx), "bio_synlungs"))
end)

ccb.runtime.handler("dlg_cond_mug_3", function(ctx)
    return ((((H.char_snap(H.npc(ctx)) or {}).creature or {}).has_weapon == true) and (H.char_spell_level(H.u(ctx), "telekinetic_pull") >= 1))
end)

ccb.runtime.handler("dlg_cond_mug_trial_2", function(ctx)
    return ((services.random.native_int(1, 5) + (H.char_spell_level(H.u(ctx), "telekinetic_pull"))) > (((H.char_snap(H.npc(ctx)) or {}).stats or {}).strength or 0))
end)

ccb.runtime.handler("dlg_cond_mug_json_flag_flash_protection", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "pyrokinetic_flash") >= 1) and (not (H.npc(ctx) ~= nil and H.safe_id('json_flag', "FLASH_PROTECTION") ~= nil and services.inventory.has_worn_flag(H.npc(ctx), H.safe_id('json_flag', "FLASH_PROTECTION")).value == true)))
end)

ccb.runtime.handler("dlg_cond_mug_trial", function(ctx)
    return ((services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "pyrokinetic_flash"))) > (((H.char_snap(H.npc(ctx)) or {}).stats or {}).perception or 0))
end)

ccb.runtime.handler("dlg_cond_mug_6", function(ctx)
    return (((H.char_spell_level(H.u(ctx), "telepathic_morale") >= 1) or (H.char_spell_level(H.u(ctx), "telepathic_morale_knack") >= 1)) and (not (H.char_has_trait(H.npc(ctx), "NPC_TELEPATHY_IMMUNE") == 1)) and (not (H.char_has_flag(H.npc(ctx), "TEEPSHIELD"))))
end)

ccb.runtime.handler("dlg_cond_mug_trial_3", function(ctx)
    return ((services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "telepathic_morale") + H.char_spell_level(H.u(ctx), "telepathic_morale_knack"))) > (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0))
end)

ccb.runtime.handler("dlg_cond_mug_4", function(ctx)
    return (H.char_spell_level(H.u(ctx), "telepathic_confusion") >= 1)
end)

ccb.runtime.handler("dlg_cond_mug_trial_4", function(ctx)
    return ((services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "telepathic_confusion"))) > (((H.char_snap(H.npc(ctx)) or {}).stats or {}).perception or 0))
end)

ccb.runtime.handler("dlg_cond_mug_2", function(ctx)
    return (H.char_spell_level(H.u(ctx), "electrokinetic_paralysis") >= 1)
end)

ccb.runtime.handler("dlg_cond_mug_trial_5", function(ctx)
    return ((services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "electrokinetic_paralysis"))) > (((H.char_snap(H.npc(ctx)) or {}).stats or {}).strength or 0))
end)

ccb.runtime.handler("dlg_cond_mug_5", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "telepathic_blast") >= 1) and (not (H.char_has_flag(H.npc(ctx), "TEEPSHIELD"))) and (not (H.char_has_trait(H.npc(ctx), "NPC_TELEPATHY_IMMUNE") == 1)))
end)

ccb.runtime.handler("dlg_cond_mug_trial_6", function(ctx)
    return ((services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "telepathic_blast"))) > (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0))
end)

ccb.runtime.handler("dlg_cond_evac_guard3_dead_trial_3", function(ctx)
    return ((services.random.native_int(1, 5) + (H.char_school_level(H.u(ctx), "TELEKINETIC"))) > (((H.char_snap(H.npc(ctx)) or {}).stats or {}).strength or 0))
end)

ccb.runtime.handler("dlg_cond_evac_guard3_dead_trial_5", function(ctx)
    return (((services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "telepathic_confusion"))) > (((H.char_snap(H.npc(ctx)) or {}).stats or {}).perception or 0)) and (not (H.char_has_trait(H.npc(ctx), "NPC_TELEPATHY_IMMUNE") == 1)))
end)

ccb.runtime.handler("dlg_cond_evac_guard3_dead_2", function(ctx)
    return (H.char_spell_level(H.u(ctx), "telepathic_blast") >= 1)
end)

ccb.runtime.handler("dlg_cond_evac_guard3_dead_trial_4", function(ctx)
    return (((services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "telepathic_blast"))) > (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0)) and (not (H.char_has_trait(H.npc(ctx), "NPC_TELEPATHY_IMMUNE") == 1)))
end)

ccb.runtime.handler("dlg_cond_evac_guard3_dead", function(ctx)
    return (H.char_spell_level(H.u(ctx), "teleport_transpose") >= 1)
end)

ccb.runtime.handler("dlg_cond_evac_guard3_dead_trial", function(ctx)
    return ((services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "teleport_transpose"))) > (10))
end)

ccb.runtime.handler("dlg_cond_evac_guard3_dead_3", function(ctx)
    return (H.char_spell_level(H.u(ctx), "teleport_banish") >= 1)
end)

ccb.runtime.handler("dlg_cond_evac_guard3_dead_trial_2", function(ctx)
    return ((services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "teleport_banish"))) > (15))
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_timer_mindovermatter_pre_cold_to", function(ctx)
    do local _t = math.max(1, H.rand_int(64800, 129600)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MINDOVERMATTER_PRE_COLD_TO_COLD", nil) end end
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their lungs, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 600))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_7", function(ctx)
    H.eoc_add_effect(H.u(ctx), "common_cold", services.random.native_float(86400, 1209600), nil, nil, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their lungs, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 600))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_timer_mindovermatter_pre_flu_to_flu", function(ctx)
    do local _t = math.max(1, H.rand_int(64800, 129600)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MINDOVERMATTER_PRE_FLU_TO_FLU", nil) end end
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their lungs, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 600))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_11", function(ctx)
    H.eoc_add_effect(H.u(ctx), "flu", services.random.native_float(259200, 864000), nil, nil, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their lungs, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 600))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_timer_mindovermatter_pre_2", function(ctx)
    do local _t = math.max(1, H.rand_int(86400, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MINDOVERMATTER_PRE_CONJUNCTIVITIS_VIRAL_TO_CONJUNCTIVITIS_VIRAL", nil) end end
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their eyes, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 600))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_4", function(ctx)
    H.eoc_add_effect(H.u(ctx), "conjunctivitis_viral", (services.random.native_int(0, H.round_half_away(259200)) + 432000), nil, nil, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their eyes, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 600))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_timer_mindovermatter_pre", function(ctx)
    do local _t = math.max(1, H.rand_int(86400, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MINDOVERMATTER_PRE_CONJUNCTIVITIS_BACTERIAL_TO_CONJUNCTIVITIS_BACTERIAL", nil) end end
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their eyes, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 600))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_6", function(ctx)
    H.eoc_add_effect(H.u(ctx), "conjunctivitis_bacterial", (services.random.native_int(0, H.round_half_away(259200)) + 432000), nil, nil, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their eyes, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 600))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_8", function(ctx)
    H.lose_trait(H.npc(ctx), "ASTHMA")
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_8", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their lungs, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 600))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_follower", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their lungs, and draw it into yourself.  It tries to find purchase in your lungs, but it can't; plastic and steel are immune to the weaknesses of the flesh.  Denied purchase there, it settles into the surrounding tissue.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 600))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_3", function(ctx)
    H.lose_trait(H.npc(ctx), "CHEMIMBALANCE")
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_13", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their mind, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 900))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_6", function(ctx)
    H.lose_trait(H.npc(ctx), "SCHIZOPHRENIC")
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_9", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their mind, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 1800))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_4", function(ctx)
    H.lose_trait(H.npc(ctx), "JITTERY")
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_10", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their limbs, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 900))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_2", function(ctx)
    H.lose_trait(H.npc(ctx), "MOODSWINGS")
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_2", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their mind, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 1200))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_5", function(ctx)
    H.lose_trait(H.npc(ctx), "ROT1")
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_5", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their entire body, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 1200))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_7", function(ctx)
    H.lose_trait(H.npc(ctx), "NARCOLEPTIC")
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_3", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their mind, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 600))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_9", function(ctx)
    H.lose_trait(H.npc(ctx), "SEASONAL_ALLERGIES")
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_12", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their head and lungs, and draw it into yourself.")))
    do local _g = H.safe_id('activity', "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 600))) end end
end)

ccb.runtime.handler("dlg_act_accept_vitakinetic_healing", function(ctx)
    H.lose_trait(H.npc(ctx), "SEASONAL_AFFECTIVE")
end)

ccb.runtime.handler("dlg_act_mug_failure_5", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Your telekinesis attempt failed!")), "bad")
end)

ccb.runtime.handler("dlg_act_mug_failure_4", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("<npc_name> looks away as the air erupts in a burst of light!")), "bad")
end)

ccb.runtime.handler("dlg_act_mug_failure_6", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Your telepathy attempt failed!")), "bad")
end)

ccb.runtime.handler("dlg_act_mug_failure_7", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You failed to affect <npc_name>'s senses!")), "bad")
end)

ccb.runtime.handler("dlg_act_mug_success_electrokin_paralysis_npc", function(ctx)
    H.run_eoc("EOC_ELECTROKIN_PARALYSIS", ctx, nil, "npc", "u")
end)

ccb.runtime.handler("dlg_act_mug_failure_3", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You failed to paralyze <npc_name>!")), "bad")
end)

ccb.runtime.handler("dlg_act_mug_success", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "head_hp", H.char_hp(H.npc(ctx), "head", false))
    H.set_var("actor", H.npc(ctx), ctx, "percentage_damage_low", ((((H.char_spell_level(H.u(ctx), "telepathic_blast") * 3) + 5) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0))) * H.var_num(H.u(ctx), "nether_attunement_power_scaling")))
    H.set_var("actor", H.npc(ctx), ctx, "percentage_damage_high", ((((H.char_spell_level(H.u(ctx), "telepathic_blast") * 3) + 5) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0))) * H.var_num(H.u(ctx), "nether_attunement_power_scaling")))
    H.set_var("actor", H.npc(ctx), ctx, "percentage_damage", services.random.native_float(H.var_num(H.npc(ctx), "percentage_damage_low"), H.var_num(H.npc(ctx), "percentage_damage_high")))
    H.set_char_hp(H.npc(ctx), "head", (H.var_num(H.npc(ctx), "head_hp") * ((100 - H.var_num(H.npc(ctx), "percentage_damage")) / 100)), "=")
end)

ccb.runtime.handler("dlg_act_mug_failure_2", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("<npc_name> repelled your attack on their mind!")), "bad")
end)

ccb.runtime.handler("dlg_act_evac_guard3_dead_success", function(ctx)
    H.set_char_hp(H.npc(ctx), "head", (80 - (6 * H.char_spell_level(H.u(ctx), "telepathic_blast"))), "=")
end)

ccb.runtime.handler("dlg_act_evac_guard3_dead_success_item_spear_knife_proper_spear_pipe", function(ctx)
    do local g = H.safe_id('item', "spear_knife_proper"); if g and H.npc(ctx) then services.inventory.remove_type(H.npc(ctx), g) end end
    do local g = H.safe_id('item', "spear_pipe"); if g and H.npc(ctx) then services.inventory.remove_type(H.npc(ctx), g) end end
    do local g = H.safe_id('item', "spear_homemade_halfpike"); if g and H.npc(ctx) then services.inventory.remove_type(H.npc(ctx), g) end end
    do local g = H.safe_id('item', "makeshift_glaive"); if g and H.npc(ctx) then services.inventory.remove_type(H.npc(ctx), g) end end
    do local g = H.safe_id('item', "modular_m4_carbine"); if g and H.npc(ctx) then services.inventory.remove_type(H.npc(ctx), g) end end
    do local g = H.safe_id('item', "aksemi"); if g and H.npc(ctx) then services.inventory.remove_type(H.npc(ctx), g) end end
    do local g = H.safe_id('item', "ar15_50short"); if g and H.npc(ctx) then services.inventory.remove_type(H.npc(ctx), g) end end
    do local g = H.safe_id('item', "ar15_223short"); if g and H.npc(ctx) then services.inventory.remove_type(H.npc(ctx), g) end end
    do local g = H.safe_id('item', "mp40"); if g and H.npc(ctx) then services.inventory.remove_type(H.npc(ctx), g) end end
    do local g = H.safe_id('item', "modular_m16a4"); if g and H.npc(ctx) then services.inventory.remove_type(H.npc(ctx), g) end end
end)

ccb.runtime.handler("dlg_act_evac_guard3_dead_failure_2", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You failed to teleport <npc_name>'s weapon!")), "bad")
end)

ccb.runtime.handler("dlg_act_evac_guard3_dead_success_timer_remove_refugee_center_traitor", function(ctx)
    do local _t = math.max(1, 0); if services.characters then ccb.tasks.after(_t, "eoc:EOC_REMOVE_REFUGEE_CENTER_TRAITOR_BANISHED", nil) end end
end)

ccb.runtime.handler("dlg_act_evac_guard3_dead_success_achievement_mom_oublietted_refugee", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> seems ready to attack you but suddenly freezes in place.  For a moment, caught between worlds, they stare straight ahead.  As the cold and the darkness of a teleport begin to overtake them and the air around them wavers like summer heat, they open their mouth to scream.\n\nAnd then, they are gone.")))
    local _ach1 = H.safe_id("achievement", "mom_oublietted_refugee_center_traitor")
    if _ach1 then services.achievements.complete(_ach1) end
end)

ccb.runtime.handler("dlg_act_evac_guard3_dead_failure", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You failed to teleport <npc_name>!")), "bad")
end)

ccb.runtime.handler("dlg_act_evac_guard3_success_tele_timer_remove_refugee_center_traitor", function(ctx)
    do local _t = math.max(1, 4); if services.characters then ccb.tasks.after(_t, "eoc:EOC_REMOVE_REFUGEE_CENTER_TRAITOR_BANISHED", nil) end end
end)

ccb.runtime.handler("dlg_act_evac_guard3_success_telekin_leave_faction_hells_raiders", function(ctx)
    local _n2 = H.npc(ctx)
    local _fac3 = H.safe_id("faction", "hells_raiders")
    if _n2 and _fac3 then services.npcs.set_faction(_n2, _fac3) end
end)

ccb.runtime.handler("dlg_act_comp_mom_shadow_urge_computer_improve_mom_biokinesis", function(ctx)
    H.run_eoc("EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECT_BIOKINETIC_CRYSTAL", ctx, nil, nil, nil)
    H.run_eoc("EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECTED_BIOKINETIC_CRYSTAL_CONSUME", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_comp_mom_shadow_urge_computer_improve_re_mom_biokinesis", function(ctx)
    H.run_eoc("EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECT_VITAKINETIC_CRYSTAL", ctx, nil, nil, nil)
    H.run_eoc("EOC_MOM_BIOKINESIS_VITAKINESIS_LAB_SHADOW_URGE_SELECTED_VITAKINETIC_CRYSTAL_CONSUME", ctx, nil, nil, nil)
end)
