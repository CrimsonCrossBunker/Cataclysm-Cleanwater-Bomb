-- Native MindOverMatter dialogue condition and action handlers.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local ALL_SCHOOL_TRAITS = {
    "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC",
    "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC",
    "TELEPATH", "TELEPORTER", "VITAKINETIC",
}

local function dlg_cond(id, pred)
    ccb.runtime.handler(id, function(ctx)
        local u = ctx and ctx:speaker() or nil
        local npc = ctx and ctx:interlocutor() or nil
        return pred(u, npc, ctx) == true
    end)
end

local function dlg_act(id, fn)
    ccb.runtime.handler(id, function(ctx)
        local u = ctx and ctx:speaker() or nil
        local npc = ctx and ctx:interlocutor() or nil
        fn(u, npc, ctx)
    end)
end

local function is_driving(ch)
    local cs = helpers.char_snap(ch)
    return (cs and cs.movement and cs.movement.driving) == true
end

local function has_weapon(ch)
    local cs = helpers.char_snap(ch)
    return (cs and cs.has_weapon == true) or false
end

local function set_faction(npc, fac_id)
    local gid = helpers.safe_id("faction", fac_id)
    if npc and gid then
        services.npcs.set_faction(npc, gid)
    end
end

local function can_telepathy_affect(u, npc, spell_id, knack_id, use_ge_knack)
    local base_ok = helpers.spell_level(u, spell_id) >= 1
    local knack_ok = use_ge_knack and (helpers.spell_level(u, knack_id) >= 1) or (helpers.spell_level(u, knack_id) > 1)
    return (base_ok or knack_ok)
        and helpers.has_trait(npc, "NPC_TELEPATHY_IMMUNE") ~= 1
        and not helpers.has_flag(npc, "TEEPSHIELD")
end

-- Simple dialogue conditions
dlg_cond("dlg_cond_shared_6", function(u)
    return helpers.spell_level(u, "clair_danger_sense") >= 2
        or helpers.spell_level(u, "clair_danger_sense_knack") >= 8
end)

dlg_cond("dlg_cond_shared_7", function(u)
    return helpers.spell_level(u, "clair_sense_hostile_creatures") >= 1
end)

dlg_cond("dlg_cond_shared_8", function(u)
    return helpers.has_trait(u, "TELEPATH") == 1
        or psionics.telepathy_knacks_combined_level(u) > 10
end)

dlg_cond("dlg_cond_exodii_merchant_new_exodii_merchant_scan", function(u)
    return psionics.telepathy_knacks_combined_level(u) > 10
        or helpers.has_trait(u, "TELEPATH") == 1
end)

dlg_cond("dlg_cond_exodii_merchant_scan_exodii_merchant_deep_scan", function(u)
    return helpers.school_level(u, "TELEPATH") >= 10
        or psionics.telepathy_knacks_combined_level(u) > 20
end)

dlg_cond("dlg_cond_exodii_merchant_talk_exodii_merchant_alien_flora", function()
    return helpers.days_since_cataclysm() >= 30
end)

dlg_cond("dlg_cond_evac_guard1_scan_choices", function()
    return helpers.days_since_cataclysm() >= 60
end)

dlg_cond("dlg_cond_evac_guard3_scan_evac_guard3_deep_scan", function(u)
    return helpers.school_level(u, "TELEPATH") >= 8
        or psionics.telepathy_knacks_combined_level(u) > 18
end)

-- Vitakinetic NPC healing conditions
dlg_cond("dlg_cond_friend_vitakinetic_cure_trial", function(u, npc)
    return helpers.char_need(npc, "thirst") > 80
        or helpers.char_need(npc, "hunger") > 160
        or helpers.char_need(npc, "sleepiness") > 191
        or is_driving(u)
        or is_driving(npc)
        or helpers.has_effect(npc, "asked_to_vitakinetic_heal")
end)

dlg_cond("dlg_cond_deny_vitakinetic_healing_line", function(u) return is_driving(u) end)
dlg_cond("dlg_cond_deny_vitakinetic_healing_no_2", function(_, npc) return is_driving(npc) end)
dlg_cond("dlg_cond_deny_vitakinetic_healing_no_3", function(_, npc) return helpers.char_need(npc, "thirst") > 80 end)
dlg_cond("dlg_cond_deny_vitakinetic_healing_no", function(_, npc) return helpers.char_need(npc, "hunger") > 160 end)
dlg_cond("dlg_cond_deny_vitakinetic_healing_no_4", function(_, npc) return helpers.char_need(npc, "sleepiness") > 191 end)

dlg_cond("dlg_cond_accept_vitakinetic_healing_bio_synlungs", function(u, npc)
    return helpers.has_trait(npc, "ASTHMA") == 1
        and helpers.has_trait(u, "ASTHMA") ~= 1
        and not helpers.has_bionic(u, "bio_synlungs")
end)

dlg_cond("dlg_cond_accept_vitakinetic_healing_effect_effect_asthma_disease", function(u, npc)
    return helpers.has_trait(npc, "ASTHMA") == 1
        and not helpers.has_effect(u, "effect_asthma_disease_absorbed")
        and helpers.has_bionic(u, "bio_synlungs")
end)

-- Stranger / steal / portal storm dialogue conditions
dlg_cond("dlg_cond_stranger", function(u, npc)
    return can_telepathy_affect(u, npc, "telepathic_morale", "telepathic_morale_knack", false)
end)

dlg_cond("dlg_cond_stranger_trial", function(u, npc)
    return (helpers.rand_int(1, 10) + helpers.spell_level(u, "telepathic_morale") + helpers.spell_level(u, "telepathic_morale_knack"))
        > helpers.char_stat(npc, "intelligence")
end)

dlg_cond("dlg_cond_stole_item_trial_telepathically_stole_recently", function(u, npc)
    return (helpers.rand_int(1, 5) + helpers.school_level(u, "TELEPATH") + (psionics.telepathy_knacks_combined_level(u) - 5))
        > helpers.char_stat(npc, "intelligence")
        and helpers.global_num("telepathically_stole_recently") <= 15
end)

dlg_cond("dlg_cond_portal_storm_what_do_you_get_portal_storm_clarity", function(u)
    return helpers.spell_level(u, "clair_clear_sight") >= 3
end)

dlg_cond("dlg_cond_portal_storm_i_need_to_do_portal_storm_teleport_out", function(u)
    return helpers.spell_level(u, "teleport_gateway") >= 8
end)

dlg_cond("dlg_cond_portal_storm_what_are_you_portal_storm_danger_sense_fail", function(u)
    local k_lvl = helpers.spell_level(u, "knack_clair_danger_sense")
    local s_lvl = helpers.spell_level(u, "clair_danger_sense")
    return (k_lvl <= 11 and k_lvl ~= -1) or (s_lvl <= 7 and s_lvl ~= -1)
end)

dlg_cond("dlg_cond_portal_storm_what_are_you_portal_storm_danger_sense_succeed", function(u)
    return helpers.spell_level(u, "clair_danger_sense") > 7
        or helpers.spell_level(u, "clair_danger_sense") > 11
end)

dlg_cond("dlg_cond_portal_storm_what_are_you_portal_storm_danger_sense_hostility", function(u)
    return helpers.spell_level(u, "clair_sense_hostile_creatures") >= 4
end)

-- Shadow Urge machine conditions
dlg_cond("dlg_cond_mom_shadow_urge_machine_choices", function(u)
    return helpers.on_furniture(u, "f_biokinetic_physiology_improver")
end)

dlg_cond("dlg_cond_mom_shadow_urge_machine_comp_mom_shadow_urge_computer_known", function(u)
    return helpers.on_furniture(u, "f_biokinetic_physiology_improver")
        and helpers.has_item(u, "lab_file_shadow_urge_password")
end)

dlg_cond("dlg_cond_mom_shadow_urge_machine_comp_mom_shadow_urge_computer_random", function(u)
    return helpers.on_furniture(u, "f_biokinetic_physiology_improver")
        and not helpers.has_item(u, "lab_file_shadow_urge_password")
end)

dlg_cond("dlg_cond_mom_shadow_urge_machine", function(u)
    return not helpers.on_furniture(u, "f_biokinetic_physiology_improver")
end)

-- Mugging / Evac guard 3 conditions
dlg_cond("dlg_cond_mug_3", function(u, npc)
    return has_weapon(npc) and helpers.spell_level(u, "telekinetic_pull") >= 1
end)

dlg_cond("dlg_cond_mug_trial_2", function(u, npc)
    return (helpers.rand_int(1, 5) + helpers.spell_level(u, "telekinetic_pull")) > helpers.char_stat(npc, "strength")
end)

dlg_cond("dlg_cond_mug_json_flag_flash_protection", function(u, npc)
    return helpers.spell_level(u, "pyrokinetic_flash") >= 1
        and not helpers.has_worn_flag(npc, "FLASH_PROTECTION")
end)

dlg_cond("dlg_cond_mug_trial", function(u, npc)
    return (helpers.rand_int(1, 10) + helpers.spell_level(u, "pyrokinetic_flash")) > helpers.char_stat(npc, "perception")
end)

dlg_cond("dlg_cond_mug_6", function(u, npc)
    return can_telepathy_affect(u, npc, "telepathic_morale", "telepathic_morale_knack", true)
end)

dlg_cond("dlg_cond_mug_trial_3", function(u, npc)
    return (helpers.rand_int(1, 10) + helpers.spell_level(u, "telepathic_morale") + helpers.spell_level(u, "telepathic_morale_knack"))
        > helpers.char_stat(npc, "intelligence")
end)

dlg_cond("dlg_cond_mug_4", function(u) return helpers.spell_level(u, "telepathic_confusion") >= 1 end)

dlg_cond("dlg_cond_mug_trial_4", function(u, npc)
    return (helpers.rand_int(1, 10) + helpers.spell_level(u, "telepathic_confusion")) > helpers.char_stat(npc, "perception")
end)

dlg_cond("dlg_cond_mug_2", function(u) return helpers.spell_level(u, "electrokinetic_paralysis") >= 1 end)

dlg_cond("dlg_cond_mug_trial_5", function(u, npc)
    return (helpers.rand_int(1, 10) + helpers.spell_level(u, "electrokinetic_paralysis")) > helpers.char_stat(npc, "strength")
end)

dlg_cond("dlg_cond_mug_5", function(u, npc)
    return helpers.spell_level(u, "telepathic_blast") >= 1
        and not helpers.has_flag(npc, "TEEPSHIELD")
        and helpers.has_trait(npc, "NPC_TELEPATHY_IMMUNE") ~= 1
end)

dlg_cond("dlg_cond_mug_trial_6", function(u, npc)
    return (helpers.rand_int(1, 10) + helpers.spell_level(u, "telepathic_blast")) > helpers.char_stat(npc, "intelligence")
end)

dlg_cond("dlg_cond_evac_guard3_dead_trial_3", function(u, npc)
    return (helpers.rand_int(1, 5) + helpers.school_level(u, "TELEKINETIC")) > helpers.char_stat(npc, "strength")
end)

dlg_cond("dlg_cond_evac_guard3_dead_trial_5", function(u, npc)
    return (helpers.rand_int(1, 10) + helpers.spell_level(u, "telepathic_confusion")) > helpers.char_stat(npc, "perception")
        and helpers.has_trait(npc, "NPC_TELEPATHY_IMMUNE") ~= 1
end)

dlg_cond("dlg_cond_evac_guard3_dead_2", function(u) return helpers.spell_level(u, "telepathic_blast") >= 1 end)

dlg_cond("dlg_cond_evac_guard3_dead_trial_4", function(u, npc)
    return (helpers.rand_int(1, 10) + helpers.spell_level(u, "telepathic_blast")) > helpers.char_stat(npc, "intelligence")
        and helpers.has_trait(npc, "NPC_TELEPATHY_IMMUNE") ~= 1
end)

dlg_cond("dlg_cond_evac_guard3_dead", function(u) return helpers.spell_level(u, "teleport_transpose") >= 1 end)
dlg_cond("dlg_cond_evac_guard3_dead_trial", function(u) return (helpers.rand_int(1, 10) + helpers.spell_level(u, "teleport_transpose")) > 10 end)
dlg_cond("dlg_cond_evac_guard3_dead_3", function(u) return helpers.spell_level(u, "teleport_banish") >= 1 end)
dlg_cond("dlg_cond_evac_guard3_dead_trial_2", function(u) return (helpers.rand_int(1, 10) + helpers.spell_level(u, "teleport_banish")) > 15 end)

-- BombasticPerks psionics perk menu conditionals
local PERK_MENU_CHECKS = {
    dlg_act_perk_menu_psionics_perk_menu_select_5 = function(u)
        return helpers.has_proficiency(u, "prof_concentration_basic") and helpers.has_trait(u, "CONCENTRATION_BAD") ~= 1
    end,
    dlg_act_perk_menu_psionics_perk_menu_select_10 = function(u)
        return helpers.spell_level(u, "telekinetic_hammer") >= 1 or helpers.spell_level(u, "telekinetic_explosion") >= 1
    end,
    dlg_act_perk_menu_psionics_perk_menu_select_3 = function(u)
        return helpers.spell_level(u, "biokin_metabolism_enhance") >= 6 or helpers.spell_level(u, "vita_sleeping_trance") >= 5
    end,
    dlg_act_perk_menu_psionics_perk_menu_select_2 = function(u)
        return helpers.spell_level(u, "biokin_overcome_pain") >= 5
            or helpers.spell_level(u, "electrokinetic_reduce_pain") >= 6
            or helpers.spell_level(u, "telepathic_morale") >= 8
    end,
    dlg_act_perk_menu_psionics_perk_menu_select_6 = function(u)
        for _, sc in ipairs(ALL_SCHOOL_TRAITS) do
            if helpers.spell_level_sum(u, sc) >= 40 then
                return true
            end
        end
        return false
    end,
    dlg_act_perk_menu_psionics_perk_menu_select_9 = function(u)
        return helpers.spell_level(u, "telepathic_blast") >= 5
            or helpers.spell_level(u, "telepathic_blast_radius") >= 5
            or helpers.spell_level(u, "telepathic_blast_knack") >= 5
            or helpers.spell_level(u, "telepathic_blast_radius_knack") >= 5
    end,
    dlg_act_perk_menu_psionics_perk_menu_select = function(u)
        return (helpers.spell_level_sum(u, "BIOKINETIC") + helpers.spell_level_sum(u, "VITAKINETIC")) >= 100
    end,
    dlg_act_perk_menu_psionics_perk_menu_select_8 = function(u)
        return helpers.has_trait(u, "TELEPATH") == 1 or helpers.has_trait(u, "VITAKINETIC") == 1
    end,
    dlg_act_perk_menu_psionics_perk_menu_select_12 = function(u)
        return helpers.spell_level_sum(u, "PYROKINETIC") >= 30
    end,
    dlg_act_perk_menu_psionics_perk_menu_select_11 = function(u)
        return helpers.spell_level(u, "clair_danger_sense") >= 5
    end,
    dlg_act_perk_menu_psionics_perk_menu_select_4 = function(u)
        return helpers.has_trait(u, "PSI_TORRENTIAL_CHANNELING") == 1
    end,
    dlg_act_perk_menu_psionics_perk_menu_select_7 = function(u)
        return helpers.has_any_trait(u, ALL_SCHOOL_TRAITS)
    end,
}

for handler_id, pred in pairs(PERK_MENU_CHECKS) do
    dlg_act(handler_id, function(u, _, ctx)
        ctx:set_conditional("perk_condition", pred(u) == true)
    end)
end

-- Simple dialogue actions & messages
dlg_act("dlg_act_exodii_merchant_deep_scan_achievement_mom_read_rubiks_mind", function()
    helpers.complete_achievement("mom_read_rubiks_mind")
end)

dlg_act("dlg_act_stranger_failure", function(u, npc)
    helpers.msg("Your telepathy attempt failed!", "bad", u, npc)
end)

dlg_act("dlg_act_telepathy_allow_keep_item_telepathically_stole_recently", function()
    helpers.set_global("telepathically_stole_recently", helpers.global_num("telepathically_stole_recently") + helpers.rand_int(0, 5))
    helpers.complete_achievement("mom_use_telepathy_to_steal")
end)

dlg_act("dlg_act_portal_storm_i_need_to_do_achievement_teleported_offworld", function()
    helpers.complete_achievement("teleported_offworld")
end)

dlg_act("dlg_act_portal_storm_telepathy_portal_storm_conversation", function(u)
    if u then
        services.characters.adjust(u, { pain = 5 })
    end
end)

dlg_act("dlg_act_evac_guard3_witch_faction_hells_raiders", function(_, npc) set_faction(npc, "hells_raiders") end)
dlg_act("dlg_act_evac_guard3_weapon_teleport_disamed_success_faction_old_guard", function(_, npc) set_faction(npc, "old_guard") end)
dlg_act("dlg_act_evac_guard3_weapon_telekin_disamed_success_faction_old_guard", function(_, npc) set_faction(npc, "old_guard") end)
dlg_act("dlg_act_evac_guard3_success_telekin_leave_faction_hells_raiders", function(_, npc) set_faction(npc, "hells_raiders") end)

for _, spec in ipairs({
    { id = "dlg_act_comp_mom_shadow_urge_computer_improve_strength_fuel_duration", act = "ACT_MOM_SHADOW_URGE_GAIN_STRENGTH" },
    { id = "dlg_act_comp_mom_shadow_urge_computer_improve_agility_fuel_duration", act = "ACT_MOM_SHADOW_URGE_GAIN_AGILITY" },
    { id = "dlg_act_comp_mom_shadow_urge_computer_improve_resilience_fuel_duration", act = "ACT_MOM_SHADOW_URGE_GAIN_RESILIENCE" },
    { id = "dlg_act_comp_mom_shadow_urge_computer_improve_recovery_fuel_duration", act = "ACT_MOM_SHADOW_URGE_GAIN_RECOVERY" },
}) do
    dlg_act(spec.id, function(u)
        local dur = 14400 + helpers.rand_int(0, 7200)
        helpers.add_effect(u, "effect_mom_shadow_urge_process_operation", dur)
        helpers.assign_activity(u, spec.act, dur)
    end)
end

-- Vitakinetic NPC follower curing actions
for _, spec in ipairs({
    {
        id = "dlg_act_accept_vitakinetic_healing_timer_mindovermatter_pre_cold_to",
        delay = { 64800, 129600 },
        hook = "mom:psionic_learning.mindovermatter_pre_cold_to_cold",
        msg = "You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their lungs, and draw it into yourself.",
    },
    {
        id = "dlg_act_accept_vitakinetic_healing_timer_mindovermatter_pre_flu_to_flu",
        delay = { 64800, 129600 },
        hook = "mom:psionic_learning.mindovermatter_pre_flu_to_flu",
        msg = "You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their lungs, and draw it into yourself.",
    },
    {
        id = "dlg_act_accept_vitakinetic_healing_timer_mindovermatter_pre_2",
        delay = { 86400, 259200 },
        hook = "mom:psionic_learning.mindovermatter_pre_conjunctivitis_viral_to_conjunctivitis_viral",
        msg = "You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their eyes, and draw it into yourself.",
    },
    {
        id = "dlg_act_accept_vitakinetic_healing_timer_mindovermatter_pre",
        delay = { 86400, 259200 },
        hook = "mom:psionic_learning.mindovermatter_pre_conjunctivitis_bacterial_to_conjunctivitis_bacterial",
        msg = "You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their eyes, and draw it into yourself.",
    },
}) do
    dlg_act(spec.id, function(u, npc)
        hooks.schedule(helpers.rand_int(spec.delay[1], spec.delay[2]), spec.hook, { actor = u }, u and { scope = "character", actor = u } or nil)
        helpers.notice(spec.msg, u, npc)
        helpers.assign_activity(u, "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS", 600)
    end)
end

for _, spec in ipairs({
    { id = "dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_7", eff = "common_cold", range = { 86400, 1209600 }, int_mode = false, part = "lungs" },
    { id = "dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_11", eff = "flu", range = { 259200, 864000 }, int_mode = false, part = "lungs" },
    { id = "dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_4", eff = "conjunctivitis_viral", range = { 432000, 691200 }, int_mode = true, part = "eyes" },
    { id = "dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_6", eff = "conjunctivitis_bacterial", range = { 432000, 691200 }, int_mode = true, part = "eyes" },
}) do
    dlg_act(spec.id, function(u, npc)
        local dur = spec.int_mode and (helpers.rand_int(0, 259200) + 432000) or helpers.rand_float(spec.range[1], spec.range[2])
        helpers.add_effect(u, spec.eff, dur)
        helpers.notice(string.format("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their %s, and draw it into yourself.", spec.part), u, npc)
        helpers.assign_activity(u, "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS", 600)
    end)
end

for _, spec in ipairs({
    { id = "dlg_act_accept_vitakinetic_healing_8", trait = "ASTHMA" },
    { id = "dlg_act_accept_vitakinetic_healing_3", trait = "CHEMIMBALANCE" },
    { id = "dlg_act_accept_vitakinetic_healing_6", trait = "SCHIZOPHRENIC" },
    { id = "dlg_act_accept_vitakinetic_healing_4", trait = "JITTERY" },
    { id = "dlg_act_accept_vitakinetic_healing_2", trait = "MOODSWINGS" },
    { id = "dlg_act_accept_vitakinetic_healing_5", trait = "ROT1" },
    { id = "dlg_act_accept_vitakinetic_healing_7", trait = "NARCOLEPTIC" },
    { id = "dlg_act_accept_vitakinetic_healing_9", trait = "SEASONAL_ALLERGIES" },
    { id = "dlg_act_accept_vitakinetic_healing", trait = "SEASONAL_AFFECTIVE" },
}) do
    dlg_act(spec.id, function(_, npc) helpers.lose_trait(npc, spec.trait) end)
end

for _, spec in ipairs({
    { id = "dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_8", part = "lungs", dur = 600 },
    { id = "dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_13", part = "mind", dur = 900 },
    { id = "dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_9", part = "mind", dur = 1800 },
    { id = "dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_10", part = "limbs", dur = 900 },
    { id = "dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_2", part = "mind", dur = 1200 },
    { id = "dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_5", part = "entire body", dur = 1200 },
    { id = "dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_3", part = "mind", dur = 600 },
    { id = "dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_12", part = "head and lungs", dur = 600 },
}) do
    dlg_act(spec.id, function(u, npc)
        helpers.notice(string.format("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their %s, and draw it into yourself.", spec.part), u, npc)
        helpers.assign_activity(u, "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS", spec.dur)
    end)
end

dlg_act("dlg_act_accept_vitakinetic_healing_activity_act_vitakin_banish_follower", function(u, npc)
    helpers.notice("You touch <npc_name> and reach out with your powers, looking for the illness within them.  You soon find it, a shadow over their lungs, and draw it into yourself.  It tries to find purchase in your lungs, but it can't; plastic and steel are immune to the weaknesses of the flesh.  Denied purchase there, it settles into the surrounding tissue.", u, npc)
    helpers.assign_activity(u, "ACT_VITAKIN_BANISH_FOLLOWER_ILLNESS", 600)
end)

-- Mug / Evac guard outcomes
for _, spec in ipairs({
    { id = "dlg_act_mug_failure_5", msg = "Your telekinesis attempt failed!" },
    { id = "dlg_act_mug_failure_4", msg = "<npc_name> looks away as the air erupts in a burst of light!" },
    { id = "dlg_act_mug_failure_6", msg = "Your telepathy attempt failed!" },
    { id = "dlg_act_mug_failure_7", msg = "You failed to affect <npc_name>'s senses!" },
    { id = "dlg_act_mug_failure_3", msg = "You failed to paralyze <npc_name>!" },
    { id = "dlg_act_mug_failure_2", msg = "<npc_name> repelled your attack on their mind!" },
    { id = "dlg_act_evac_guard3_dead_failure_2", msg = "You failed to teleport <npc_name>'s weapon!" },
    { id = "dlg_act_evac_guard3_dead_failure", msg = "You failed to teleport <npc_name>!" },
}) do
    dlg_act(spec.id, function(u, npc) helpers.msg(spec.msg, "bad", u, npc) end)
end

dlg_act("dlg_act_mug_success_electrokin_paralysis_npc", function(u, npc)
    hooks.call("mom:electrokinesis.electrokin_paralysis", { actor = npc, target = u })
end)

dlg_act("dlg_act_mug_success", function(u, npc)
    local head_hp = helpers.char_hp(npc, "head", false)
    local dmg_bound = ((helpers.spell_level(u, "telepathic_blast") * 3) + 5)
        * psionics.scaling_factor(helpers.char_stat(u, "intelligence"))
        * helpers.var_num(u, "nether_attunement_power_scaling")
    local pct = helpers.rand_float(dmg_bound, dmg_bound)
    helpers.set_var(npc, "head_hp", head_hp)
    helpers.set_var(npc, "percentage_damage_low", dmg_bound)
    helpers.set_var(npc, "percentage_damage_high", dmg_bound)
    helpers.set_var(npc, "percentage_damage", pct)
    helpers.set_char_hp(npc, "head", head_hp * ((100 - pct) / 100), "=")
end)

dlg_act("dlg_act_evac_guard3_dead_success", function(u, npc)
    helpers.set_char_hp(npc, "head", 80 - (6 * helpers.spell_level(u, "telepathic_blast")), "=")
end)

local EVAC_TRAITOR_WEAPONS = {
    "spear_knife_proper", "spear_pipe", "spear_homemade_halfpike", "makeshift_glaive",
    "modular_m4_carbine", "aksemi", "ar15_50short", "ar15_223short", "mp40", "modular_m16a4",
}

dlg_act("dlg_act_evac_guard3_dead_success_item_spear_knife_proper_spear_pipe", function(_, npc)
    for _, item_id in ipairs(EVAC_TRAITOR_WEAPONS) do
        helpers.remove_item(npc, item_id)
    end
end)

dlg_act("dlg_act_evac_guard3_dead_success_timer_remove_refugee_center_traitor", function(u, npc)
    hooks.schedule(0, "mom:psionic_learning.remove_refugee_center_traitor_banished", { actor = u, target = npc }, u and { scope = "character", actor = u } or nil)
end)

dlg_act("dlg_act_evac_guard3_success_tele_timer_remove_refugee_center_traitor", function(u, npc)
    hooks.schedule(4, "mom:psionic_learning.remove_refugee_center_traitor_banished", { actor = u, target = npc }, u and { scope = "character", actor = u } or nil)
end)

dlg_act("dlg_act_evac_guard3_dead_success_achievement_mom_oublietted_refugee", function(u, npc)
    helpers.notice("<npc_name> seems ready to attack you but suddenly freezes in place.  For a moment, caught between worlds, they stare straight ahead.  As the cold and the darkness of a teleport begin to overtake them and the air around them wavers like summer heat, they open their mouth to scream.\n\nAnd then, they are gone.", u, npc)
    helpers.complete_achievement("mom_oublietted_refugee_center_traitor")
end)

dlg_act("dlg_act_comp_mom_shadow_urge_computer_improve_mom_biokinesis", function(u)
    hooks.call("mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_select_biokinetic_crystal", { actor = u })
    hooks.call("mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_selected_biokinetic_crystal_consume", { actor = u })
end)

dlg_act("dlg_act_comp_mom_shadow_urge_computer_improve_re_mom_biokinesis", function(u)
    hooks.call("mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_select_vitakinetic_crystal", { actor = u })
    hooks.call("mom:vitakinesis.biokinesis_vitakinesis_lab_shadow_urge_selected_vitakinetic_crystal_consume", { actor = u })
end)
