-- Domain EOC handlers: MindOverMatter / eoc_psionic_learning
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_defense_mode_wave_control_actual
    local eoc_bandit_assassin_1_actual_near
    local eoc_bandit_assassin_2_actual_near
    local eoc_bandit_assassin_3_actual_near
    local eoc_electronkinetic_monster_power_draining_character_check
    local eoc_electronkinetic_monster_power_draining_monster_check
    local eoc_fear_paralyze1
    local eoc_mom_dimensional_anchor_will_cancel_powers_escalating_checker
    local eoc_old_guard_assassin_actual_near
    local eoc_powers_in_nether_location_checker_in_nether_3
    local eoc_powers_in_nether_location_checker_near_nether_3
    local eoc_defense_mode_wave_control_premenition
    local eoc_bandit_assassin_1_premonition
    local eoc_bandit_assassin_2_premonition
    local eoc_bandit_assassin_3_premonition
    local eoc_old_guard_assassin_premonition
    local eoc_powers_in_nether_location_checker_in_nether_2
    local eoc_powers_in_nether_location_checker_near_nether_2

    eoc_defense_mode_wave_control_actual = function(ctx)
    H.teleport_to_var(ctx, "global", nil, "your_spawnpoint")
    H.set_var("global", nil, ctx, "wave_number", (H.global_var_num("wave_number")) + (1))
    services.messages.add(ctx:expand_text(services.translate("Welcome to wave <global_val:wave_number>!")), "bad")
    H.run_eoc("DEFENSE_MODE_WAVE_SPECIAL_DECIDER", ctx, nil, nil, nil)
    return true
    end
    EOC["DEFENSE_MODE_WAVE_CONTROL_ACTUAL"] = eoc_defense_mode_wave_control_actual

    EOC["EOC_BANDIT_ASSASSIN_1_ACTUAL_FAR"] = function(ctx)
    H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 25, max_radius = 40, outdoor_only = false }, "A rough-looking person steps out of hiding and begins rapidly approaching you.")
    H.set_var("actor", H.u(ctx), ctx, "bandit_assassins_sent", (H.var_num(H.u(ctx), "bandit_assassins_sent")) + (1))
    return true
    end

    eoc_bandit_assassin_1_actual_near = function(ctx)
    H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 15, max_radius = 25, outdoor_only = false }, "A rough-looking person steps out of hiding and begins rapidly approaching you.")
    H.set_var("actor", H.u(ctx), ctx, "bandit_assassins_sent", (H.var_num(H.u(ctx), "bandit_assassins_sent")) + (1))
    return true
    end
    EOC["EOC_BANDIT_ASSASSIN_1_ACTUAL_NEAR"] = eoc_bandit_assassin_1_actual_near

    EOC["EOC_BANDIT_ASSASSIN_2_ACTUAL_FAR"] = function(ctx)
    H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 25, max_radius = 40, outdoor_only = false }, "A rough-looking person steps out of hiding and begins rapidly approaching you.")
    H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 25, max_radius = 40, outdoor_only = false }, "A rough-looking person steps out of hiding and begins rapidly approaching you.")
    H.set_var("actor", H.u(ctx), ctx, "bandit_assassins_sent", (H.var_num(H.u(ctx), "bandit_assassins_sent")) + (1))
    return true
    end

    eoc_bandit_assassin_2_actual_near = function(ctx)
    H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 15, max_radius = 25, outdoor_only = false }, "A rough-looking person steps out of hiding and begins rapidly approaching you.")
    H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 15, max_radius = 25, outdoor_only = false }, "A rough-looking person steps out of hiding and begins rapidly approaching you.")
    H.set_var("actor", H.u(ctx), ctx, "bandit_assassins_sent", (H.var_num(H.u(ctx), "bandit_assassins_sent")) + (1))
    return true
    end
    EOC["EOC_BANDIT_ASSASSIN_2_ACTUAL_NEAR"] = eoc_bandit_assassin_2_actual_near

    EOC["EOC_BANDIT_ASSASSIN_3_ACTUAL_FAR"] = function(ctx)
    H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 25, max_radius = 40, outdoor_only = false }, "A rough-looking person steps out of hiding and begins rapidly approaching you.")
    H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 25, max_radius = 40, outdoor_only = false }, "A rough-looking person steps out of hiding and begins rapidly approaching you.")
    H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 25, max_radius = 40, outdoor_only = false }, "A rough-looking person steps out of hiding and begins rapidly approaching you.")
    H.set_var("actor", H.u(ctx), ctx, "bandit_assassins_sent", (H.var_num(H.u(ctx), "bandit_assassins_sent")) + (1))
    return true
    end

    eoc_bandit_assassin_3_actual_near = function(ctx)
    H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 15, max_radius = 25, outdoor_only = false }, "A rough-looking person steps out of hiding and begins rapidly approaching you.")
    H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 15, max_radius = 25, outdoor_only = false }, "A rough-looking person steps out of hiding and begins rapidly approaching you.")
    H.spawn_npc(H.u(ctx), "hells_raiders_assassin", { min_radius = 15, max_radius = 25, outdoor_only = false }, "A rough-looking person steps out of hiding and begins rapidly approaching you.")
    H.set_var("actor", H.u(ctx), ctx, "bandit_assassins_sent", (H.var_num(H.u(ctx), "bandit_assassins_sent")) + (1))
    return true
    end
    EOC["EOC_BANDIT_ASSASSIN_3_ACTUAL_NEAR"] = eoc_bandit_assassin_3_actual_near

    COND["EOC_CONDITION_MONSTER_MAINTAINING_PSI_POWER"] = function(ctx)
        return H.creature_has_effect(H.u(ctx), "effect_monster_hardened_skin") or H.creature_has_effect(H.u(ctx), "effect_monster_heightened_reflex") or H.creature_has_effect(H.u(ctx), "effect_monster_heightened_reflex_enhanced") or H.creature_has_effect(H.u(ctx), "effect_psi_biokin3_hurricane_blows") or H.creature_has_effect(H.u(ctx), "effect_feral_heightened_senses") or H.creature_has_effect(H.u(ctx), "effect_feral_heightened_senses_2") or H.creature_has_effect(H.u(ctx), "effect_feral_combat_sense_2") or H.creature_has_effect(H.u(ctx), "effect_feral_combat_sense_3") or H.creature_has_effect(H.u(ctx), "effect_feral_heightened_senses_3") or H.creature_has_effect(H.u(ctx), "effect_feral_regeneration") or H.creature_has_effect(H.u(ctx), "effect_pattern_screamer_rock_thrower") or H.creature_has_effect(H.u(ctx), "effect_monster_neuro_acceleration") or H.creature_has_effect(H.u(ctx), "effect_monster_neuro_acceleration_enhanced") or H.creature_has_effect(H.u(ctx), "effect_monster_pyrokinetic_fire_immunity") or H.creature_has_effect(H.u(ctx), "effect_monster_momentum_alteration") or H.creature_has_effect(H.u(ctx), "effect_monster_inertial_barrier") or H.creature_has_effect(H.u(ctx), "effect_monster_inertial_barrier_improved") or H.creature_has_effect(H.u(ctx), "effect_telepath_network_monster_effect")
    end

    EOC["EOC_CONDITION_MONSTER_MAINTAINING_PSI_POWER"] = function(ctx)
    if H.creature_has_effect(H.u(ctx), "effect_monster_hardened_skin") or H.creature_has_effect(H.u(ctx), "effect_monster_heightened_reflex") or H.creature_has_effect(H.u(ctx), "effect_monster_heightened_reflex_enhanced") or H.creature_has_effect(H.u(ctx), "effect_psi_biokin3_hurricane_blows") or H.creature_has_effect(H.u(ctx), "effect_feral_heightened_senses") or H.creature_has_effect(H.u(ctx), "effect_feral_heightened_senses_2") or H.creature_has_effect(H.u(ctx), "effect_feral_combat_sense_2") or H.creature_has_effect(H.u(ctx), "effect_feral_combat_sense_3") or H.creature_has_effect(H.u(ctx), "effect_feral_heightened_senses_3") or H.creature_has_effect(H.u(ctx), "effect_feral_regeneration") or H.creature_has_effect(H.u(ctx), "effect_pattern_screamer_rock_thrower") or H.creature_has_effect(H.u(ctx), "effect_monster_neuro_acceleration") or H.creature_has_effect(H.u(ctx), "effect_monster_neuro_acceleration_enhanced") or H.creature_has_effect(H.u(ctx), "effect_monster_pyrokinetic_fire_immunity") or H.creature_has_effect(H.u(ctx), "effect_monster_momentum_alteration") or H.creature_has_effect(H.u(ctx), "effect_monster_inertial_barrier") or H.creature_has_effect(H.u(ctx), "effect_monster_inertial_barrier_improved") or H.creature_has_effect(H.u(ctx), "effect_telepath_network_monster_effect") then
        return true
    end
    return false
    end

    EOC["EOC_DEFENSE_MODE_BANDIT_ATTACK_ACTUAL"] = function(ctx)
    H.spawn_npc(H.u(ctx), "defense_mode_raider", { min_radius = 15, max_radius = 25, outdoor_only = true }, nil)
    H.spawn_npc(H.u(ctx), "defense_mode_raider", { min_radius = 15, max_radius = 25, outdoor_only = true }, nil)
    H.spawn_npc(H.u(ctx), "defense_mode_raider", { min_radius = 15, max_radius = 25, outdoor_only = true }, nil)
    H.spawn_npc(H.u(ctx), "defense_mode_raider", { min_radius = 15, max_radius = 25, outdoor_only = true }, nil)
    H.spawn_npc(H.u(ctx), "defense_mode_raider", { min_radius = 15, max_radius = 25, outdoor_only = true }, nil)
    return true
    end

    EOC["EOC_DEFENSE_MODE_RANDOM_NPC_ROBBER_ACTUAL"] = function(ctx)
    H.spawn_npc(H.u(ctx), "random_survivor_nefarious", { min_radius = 15, max_radius = 40, outdoor_only = true }, nil)
    return true
    end

    COND["EOC_DRINKING_NETHER_WATER_NIGHTMARES_GAIN"] = function(ctx)
        return ("effect_black_nether_water_disease" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_DRINKING_NETHER_WATER_NIGHTMARES_GAIN"] = function(ctx)
    if "effect_black_nether_water_disease" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.eoc_add_effect(H.u(ctx), "effect_black_nether_water_nightmares", 86400, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_DRINKING_NETHER_WATER_NIGHTMARES_OCCUR"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "effect_black_nether_water_nightmares")) and services.random.native_probability((1), (4))) == true
    end

    EOC["EOC_DRINKING_NETHER_WATER_NIGHTMARES_OCCUR"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_black_nether_water_nightmares")) and services.random.native_probability((1), (4)) then
        services.messages.add((services.snippets.native_random("black_nether_water_nightmares") or ''), "bad")
        do local _g = H.safe_id('morale', "morale_nightmare"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(services.random.native_int(-30, -15)), -30, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        do local _eg = H.safe_id('effect', "effect_black_nether_water_nightmares"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    else
        do local _eg = H.safe_id('effect', "effect_black_nether_water_nightmares"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return false
    end
    end

    COND["EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_CHARACTER_CHECK"] = function(ctx)
        return (services.random.native_probability((1), (3))) == true
    end

    eoc_electronkinetic_monster_power_draining_character_check = function(ctx)
    if services.random.native_probability((1), (3)) then
        H.run_eoc("EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_ELECTROKINETIC_CHECK", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_CHARACTER_CHECK"] = eoc_electronkinetic_monster_power_draining_character_check

    EOC["EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_INV_RESULT"] = function(ctx)
    H.set_bionic_power(H.npc(ctx), (services.random.native_int(0, H.round_half_away(200)) + 50), "-=")
    return true
    end

    COND["EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_MONSTER_CHECK"] = function(ctx)
        return (services.random.native_probability((1), (3)) and H.char_has_flag(H.u(ctx), "ELECTRIC")) == true
    end

    eoc_electronkinetic_monster_power_draining_monster_check = function(ctx)
    if services.random.native_probability((1), (3)) and H.char_has_flag(H.u(ctx), "ELECTRIC") then
        H.eoc_cast_spell(H.u(ctx), "electrokinetic_power_draining_electric_monster", false, nil)
        return true
    end
    return false
    end
    EOC["EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING_MONSTER_CHECK"] = eoc_electronkinetic_monster_power_draining_monster_check

    COND["EOC_FEAR_PARALYZE1"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor"))
    end

    eoc_fear_paralyze1 = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")) then
        H.run_eoc("EOC_FEAR_PARALYZE2", ctx, nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Some <npc_name> tries to intrude into your thoughts, but your telepathic shield reflects it!")), "warning")
        return false
    end
    end
    EOC["EOC_FEAR_PARALYZE1"] = eoc_fear_paralyze1

    COND["EOC_INTERSTICE_MOM_PHYSIOLOGY_REDUCES_POWER_COST"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "INTERSTICE_PHYSIOLOGY") == 1
    end

    EOC["EOC_INTERSTICE_MOM_PHYSIOLOGY_REDUCES_POWER_COST"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "INTERSTICE_PHYSIOLOGY") == 1 then
        H.set_spell_adj(H.u(ctx), "cost", "", "", "", (-0.9), "=")
        return true
    end
    return false
    end

    COND["EOC_MINDOVERMATTER_PRE_COLD_TO_COLD"] = function(ctx)
        return H.has_effect(H.u(ctx), "pre_cold")
    end

    EOC["EOC_MINDOVERMATTER_PRE_COLD_TO_COLD"] = function(ctx)
    if H.has_effect(H.u(ctx), "pre_cold") then
        do local _eg = H.safe_id('effect', "pre_cold"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "cold", services.random.native_float(86400, 1209600), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_MINDOVERMATTER_PRE_CONJUNCTIVITIS_BACTERIAL_TO_CONJUNCTIVITIS_BACTERIAL"] = function(ctx)
        return H.has_effect(H.u(ctx), "pre_conjunctivitis_bacterial")
    end

    EOC["EOC_MINDOVERMATTER_PRE_CONJUNCTIVITIS_BACTERIAL_TO_CONJUNCTIVITIS_BACTERIAL"] = function(ctx)
    if H.has_effect(H.u(ctx), "pre_conjunctivitis_bacterial") then
        do local _eg = H.safe_id('effect', "pre_conjunctivitis_viral"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "pre_conjunctivitis_bacterial"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "conjunctivitis_bacterial", (services.random.native_int(0, H.round_half_away(259200)) + 432000), "eyes", nil, nil)
        return true
    end
    return false
    end

    COND["EOC_MINDOVERMATTER_PRE_CONJUNCTIVITIS_VIRAL_TO_CONJUNCTIVITIS_VIRAL"] = function(ctx)
        return H.has_effect(H.u(ctx), "pre_conjunctivitis_viral")
    end

    EOC["EOC_MINDOVERMATTER_PRE_CONJUNCTIVITIS_VIRAL_TO_CONJUNCTIVITIS_VIRAL"] = function(ctx)
    if H.has_effect(H.u(ctx), "pre_conjunctivitis_viral") then
        do local _eg = H.safe_id('effect', "pre_conjunctivitis_viral"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "pre_conjunctivitis_bacterial"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "conjunctivitis_viral", (services.random.native_int(0, H.round_half_away(259200)) + 432000), "eyes", nil, nil)
        return true
    end
    return false
    end

    COND["EOC_MINDOVERMATTER_PRE_FLU_TO_FLU"] = function(ctx)
        return H.has_effect(H.u(ctx), "pre_flu")
    end

    EOC["EOC_MINDOVERMATTER_PRE_FLU_TO_FLU"] = function(ctx)
    if H.has_effect(H.u(ctx), "pre_flu") then
        do local _eg = H.safe_id('effect', "pre_flu"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "flu", services.random.native_float(259200, 864000), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_MOM_DIMENSIONAL_ANCHOR_WILL_CANCEL_POWERS_ESCALATING_CHECKER"] = function(ctx)
        return (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true) and (H.has_effect(H.u(ctx), "effect_mom_dimensionally_anchored_eventually_cancel_concentration"))
    end

    eoc_mom_dimensional_anchor_will_cancel_powers_escalating_checker = function(ctx)
    if (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true) and (H.has_effect(H.u(ctx), "effect_mom_dimensionally_anchored_eventually_cancel_concentration")) then
        if services.random.native_probability((H.creature_effect_intensity(H.u(ctx), "effect_mom_dimensionally_anchored_eventually_cancel_concentration")), (100)) then
            do local _eg = H.safe_id('effect', "effect_mom_dimensionally_anchored_eventually_cancel_concentration"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
            H.run_eoc("EOC_END_PSI_POWERS", ctx, nil, nil, nil)
        else
            do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MOM_DIMENSIONAL_ANCHOR_WILL_CANCEL_POWERS_ESCALATING_CHECKER", nil) end end
        end
        return true
    end
    return false
    end
    EOC["EOC_MOM_DIMENSIONAL_ANCHOR_WILL_CANCEL_POWERS_ESCALATING_CHECKER"] = eoc_mom_dimensional_anchor_will_cancel_powers_escalating_checker

    COND["EOC_MOM_FIFTH_SUN_ON_SEEING_YRAX_APEIROHEDRON"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "FIFTH_SUN_PEOPLE") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "fifth_sun_and_seen_yrax_apeirohedron", ""))))
    end

    EOC["EOC_MOM_FIFTH_SUN_ON_SEEING_YRAX_APEIROHEDRON"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "FIFTH_SUN_PEOPLE") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "fifth_sun_and_seen_yrax_apeirohedron", "")))) then
        H.set_var("actor", H.u(ctx), ctx, "fifth_sun_and_seen_yrax_apeirohedron", "yes")
        services.messages.add(ctx:expand_text(services.translate("A shiver runs down your spine as the golden shape suddenly looms out of the impenetrable abyss.  This is beyond anything possible on this primitive world.  It is beyond even anything in the huecachane civilizations known to the Ēxcan Tlahtōlōyan.  This is a thing of the First Sun, and before it you are as an ant at the feet of the gods.")), "mixed")
        return true
    end
    return false
    end

    COND["EOC_MOM_HOUND_SPEED_ADJUSTMENT"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_hound_extended_speed_bonus"))
    end

    EOC["EOC_MOM_HOUND_SPEED_ADJUSTMENT"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_hound_extended_speed_bonus")) then
        H.eoc_add_effect(H.u(ctx), "effect_hound_extended_speed_bonus", 300, nil, nil, nil)
        H.eoc_add_effect(H.npc(ctx), "effect_mom_tindalos_hounds_corrupted_stride", 300, nil, nil, nil)
        return true
    else
        do local _eg = H.safe_id('effect', "effect_hound_extended_speed_bonus"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_mom_tindalos_hounds_corrupted_stride"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.npc(ctx) and _eg then services.effects.remove(H.npc(ctx), _eg, _bp) end end
        return false
    end
    end

    COND["EOC_MOM_PREMONITION_QUIET_FARMSTEAD_WARNING"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "effect_clair_premonition")) and (not (H.has_effect(H.u(ctx), "effect_premonition_quiet_farm_limiter"))) and (not (H.char_has_trait(H.u(ctx), "NOT_GLASS") == 1)) and (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_0", 2) end)()))) == true
    end

    EOC["EOC_MOM_PREMONITION_QUIET_FARMSTEAD_WARNING"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_clair_premonition")) and (not (H.has_effect(H.u(ctx), "effect_premonition_quiet_farm_limiter"))) and (not (H.char_has_trait(H.u(ctx), "NOT_GLASS") == 1)) and (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_0", 2) end)())) then
        ccb.presentation.notice(ctx:expand_text(services.translate("As you approach the farmhouse the hair rises on the back of your neck.  Despite the calm appearance you have a distinct sense of danger here.  Things are not as they seem.")))
        H.eoc_add_effect(H.u(ctx), "effect_premonition_quiet_farm_limiter", 86400, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_MOM_XE_NOETIC_RANGE_BOOSTER_ACTIVE_CHECK"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_ench_bio_psi_range_increaser")
    end

    EOC["EOC_MOM_XE_NOETIC_RANGE_BOOSTER_ACTIVE_CHECK"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_ench_bio_psi_range_increaser") then
        H.set_spell_adj(H.u(ctx), "range", "", "", "", 1, "=")
        return true
    end
    return false
    end

    COND["EOC_MOM_XE_NOETIC_RANGE_BOOSTER_ACTIVE_HEADACHES_AND_FEVER"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_ench_bio_psi_range_increaser")
    end

    EOC["EOC_MOM_XE_NOETIC_RANGE_BOOSTER_ACTIVE_HEADACHES_AND_FEVER"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_ench_bio_psi_range_increaser") then
        services.messages.add(ctx:expand_text(services.translate("Your head begins to pound.")), "bad")
        H.eoc_add_effect(H.u(ctx), "psionic_overload", services.random.native_float(900, 1800), nil, nil, nil)
        if services.random.native_int(0, H.round_half_away(10)) > 5 then
            H.eoc_add_effect(H.u(ctx), "effect_pyrokin_overload", services.random.native_float(1800, 10800), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("You feel feverish.")), "bad")
        end
        return true
    end
    return false
    end

    COND["EOC_MOM_XE_NOETIC_RANGE_BOOSTER_POSSESSION_HEADACHES_AND_FEVER"] = function(ctx)
        return H.char_has_bionic(H.u(ctx), "bio_psi_range_increaser")
    end

    EOC["EOC_MOM_XE_NOETIC_RANGE_BOOSTER_POSSESSION_HEADACHES_AND_FEVER"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_psi_range_increaser") then
        if services.random.native_int(0, H.round_half_away(1)) == 1 then
            services.messages.add(ctx:expand_text(services.translate("Your head begins to pound.")), "bad")
            H.eoc_add_effect(H.u(ctx), "psionic_overload", services.random.native_float(900, 1800), nil, nil, nil)
        end
        if services.random.native_int(0, H.round_half_away(10)) > 8 then
            H.eoc_add_effect(H.u(ctx), "effect_pyrokin_overload", services.random.native_float(1800, 10800), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("You feel feverish.")), "bad")
        end
        return true
    end
    return false
    end

    COND["EOC_MOM_XE_TORPOR_ENDS_POWERS"] = function(ctx)
        return ("effect_vampire_torpor" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_MOM_XE_TORPOR_ENDS_POWERS"] = function(ctx)
    if "effect_vampire_torpor" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.run_eoc("EOC_END_PSI_POWERS_MAINTAINED", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_MoM_AEA_FEAR_AURA"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_MoM_AEA_FEAR_AURA"] = function(ctx)
    if ctx:has_speaker() then
        if (not (H.char_has_flag(H.u(ctx), "TEEP_IMMUNE"))) and (not (H.char_has_flag(H.u(ctx), "TEEPSHIELD"))) then
            H.eoc_add_effect(H.u(ctx), "psi_stunned", (1 + services.random.native_int(0, H.round_half_away(4))), nil, nil, nil)
            H.set_char_val_extra(H.u(ctx), "morale", (20 + services.random.native_int(0, H.round_half_away(40))), "-=")
        end
        return true
    end
    return false
    end

    EOC["EOC_MoM_AEA_INTENSIFY_NEARBY_FLAMES"] = function(ctx)
    do local _o = (H.char_snap(H.u(ctx)) or {}).creature.position; if _o then local _pg = services.world.points_nearby(_o, { max_radius = math.floor((5 + services.random.native_int(0, H.round_half_away(10)))) }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "MoM_AEA_val", _p); if (function() local p = H.get_tripoint_var("context", nil, ctx, "MoM_AEA_val"); local fg = H.safe_id('field', "fd_fire"); return p ~= nil and fg ~= nil and services.gameplay.environment.field_exists(p, "fd_fire", true) end)() then for _, _eid in ipairs({ "EOC_MoM_AEA_INTENSIFY_NEARBY_FLAMES_ACTION" }) do H.run_eoc(_eid, ctx) end; if false then break end end end end end
    return true
    end

    EOC["EOC_MoM_AEA_INTENSIFY_NEARBY_FLAMES_ACTION"] = function(ctx)
    do local _p, _g = H.get_tripoint_var("context", nil, ctx, "MoM_AEA_val"), H.safe_id('field', "fd_fire"); if _p and _g then services.gameplay.environment.add_field_area(_p, "fd_fire", { radius = 0, intensity = 1 }) end end
    return true
    end

    EOC["EOC_OBSERVED_EFFECT_HEARING_SOUNDS"] = function(ctx)
    services.messages.add((services.snippets.native_random("observed_effect_hearing_sounds") or ''), "neutral")
    return true
    end

    EOC["EOC_OLD_GUARD_ASSASSIN_ACTUAL_FAR"] = function(ctx)
    H.spawn_npc(H.u(ctx), "old_guard_assassin", { min_radius = 25, max_radius = 40, outdoor_only = false }, "A professional-looking individual steps out of hiding and begins rapidly approaching you.")
    H.spawn_npc(H.u(ctx), "old_guard_assassin", { min_radius = 25, max_radius = 40, outdoor_only = false }, "A professional-looking individual steps out of hiding and begins rapidly approaching you.")
    H.set_var("actor", H.u(ctx), ctx, "government_assassins_sent", (H.var_num(H.u(ctx), "government_assassins_sent")) + (2))
    return true
    end

    eoc_old_guard_assassin_actual_near = function(ctx)
    H.spawn_npc(H.u(ctx), "old_guard_assassin", { min_radius = 15, max_radius = 25, outdoor_only = false }, "A professional-looking individual steps out of hiding and begins rapidly approaching you.")
    H.spawn_npc(H.u(ctx), "old_guard_assassin", { min_radius = 15, max_radius = 25, outdoor_only = false }, "A professional-looking individual steps out of hiding and begins rapidly approaching you.")
    H.set_var("actor", H.u(ctx), ctx, "government_assassins_sent", (H.var_num(H.u(ctx), "government_assassins_sent")) + (2))
    return true
    end
    EOC["EOC_OLD_GUARD_ASSASSIN_ACTUAL_NEAR"] = eoc_old_guard_assassin_actual_near

    COND["EOC_PERK_IN_THE_ZONE_ACTUAL_COST_ADJUSTMENT"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_perk_in_the_zone")
    end

    EOC["EOC_PERK_IN_THE_ZONE_ACTUAL_COST_ADJUSTMENT"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_perk_in_the_zone") then
        H.set_spell_adj(H.u(ctx), "cost", "", "", "", (-0.25), "=")
        return true
    end
    return false
    end

    COND["EOC_PERK_MIND_CRY_TAKE_DAMAGE"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "perk_mind_cry") == 1) and (((H.creature_snap(H.u(ctx)) or {}).perceived_pain or 0) >= 10) and services.random.native_probability((1), (100))) == true
    end

    EOC["EOC_PERK_MIND_CRY_TAKE_DAMAGE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_mind_cry") == 1) and (((H.creature_snap(H.u(ctx)) or {}).perceived_pain or 0) >= 10) and services.random.native_probability((1), (100)) then
        H.eoc_cast_spell(H.u(ctx), "telepathic_blast_radius_mind_cry", false, nil)
        services.messages.add(ctx:expand_text(services.translate("You involuntarily let out a psychic shriek.")), "mixed")
        return true
    end
    return false
    end

    COND["EOC_POWERS_IN_NETHER_LOCATION_CHECKER_IN_NETHER_3"] = function(ctx)
        return H.var_num(H.u(ctx), "using_appropriate_matrix_crystal_for_dissipation") ~= 1
    end

    eoc_powers_in_nether_location_checker_in_nether_3 = function(ctx)
    if H.var_num(H.u(ctx), "using_appropriate_matrix_crystal_for_dissipation") ~= 1 then
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away(7)) + 1); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    else
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = services.random.native_int(0, H.round_half_away(2)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return false
    end
    end
    EOC["EOC_POWERS_IN_NETHER_LOCATION_CHECKER_IN_NETHER_3"] = eoc_powers_in_nether_location_checker_in_nether_3

    COND["EOC_POWERS_IN_NETHER_LOCATION_CHECKER_NEAR_NETHER_3"] = function(ctx)
        return H.var_num(H.u(ctx), "using_appropriate_matrix_crystal_for_dissipation") ~= 1
    end

    eoc_powers_in_nether_location_checker_near_nether_3 = function(ctx)
    if H.var_num(H.u(ctx), "using_appropriate_matrix_crystal_for_dissipation") ~= 1 then
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = services.random.native_int(0, H.round_half_away(4)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    else
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = services.random.native_int(0, H.round_half_away(1)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return false
    end
    end
    EOC["EOC_POWERS_IN_NETHER_LOCATION_CHECKER_NEAR_NETHER_3"] = eoc_powers_in_nether_location_checker_near_nether_3

    COND["EOC_PSIONICS_METAPHYSICS_SKILL_EXP_FAILURE"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and ((ctx:get_number("success") or 0) == H.global_var_num("false"))
    end

    EOC["EOC_PSIONICS_METAPHYSICS_SKILL_EXP_FAILURE"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and ((ctx:get_number("success") or 0) == H.global_var_num("false")) then
        local _a7 = H.u(ctx)
        local _sg8 = H.safe_id("skill", "metaphysics")
        if _a7 and _sg8 then services.skills.set(_a7, _sg8, { exercise_raw = math.floor((H.char_skill_exp(_a7, "metaphysics", true)) + ((25 * (ctx:get_number("difficulty") or 0)) * (services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0))) }) end
        return true
    end
    return false
    end

    COND["EOC_PSIONICS_METAPHYSICS_SKILL_EXP_SUCCESS"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and ((ctx:get_number("success") or 0) ~= H.global_var_num("false"))
    end

    EOC["EOC_PSIONICS_METAPHYSICS_SKILL_EXP_SUCCESS"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and ((ctx:get_number("success") or 0) ~= H.global_var_num("false")) then
        local _a5 = H.u(ctx)
        local _sg6 = H.safe_id("skill", "metaphysics")
        if _a5 and _sg6 then services.skills.set(_a5, _sg6, { exercise_raw = math.floor((H.char_skill_exp(_a5, "metaphysics", true)) + ((100 * (ctx:get_number("difficulty") or 0)) * (services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0))) }) end
        return true
    end
    return false
    end

    COND["EOC_PSIONICS_PSI_NEUTRALIZED_ENDS_ALL_POWERS"] = function(ctx)
        return ("effect_psi_neutralized" == (H.var_str("context", nil, ctx, "effect", ""))) or ("effect_psi_turn_off_powers" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_PSIONICS_PSI_NEUTRALIZED_ENDS_ALL_POWERS"] = function(ctx)
    if ("effect_psi_neutralized" == (H.var_str("context", nil, ctx, "effect", ""))) or ("effect_psi_turn_off_powers" == (H.var_str("context", nil, ctx, "effect", ""))) then
        H.run_eoc("EOC_END_PSI_POWERS", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    EOC["EOC_REMOVE_REFUGEE_CENTER_TRAITOR_BANISHED"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then local _omt = _p:project_to('omt'); local _om = "evac_center_19"; local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ "remove_refugee_center_traitor_because_banished" }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
    return true
    end

    COND["EOC_STARE1_5"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")) or H.char_has_flag(H.u(ctx), "TEEPSHIELD")
    end

    EOC["EOC_STARE1_5"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")) or H.char_has_flag(H.u(ctx), "TEEPSHIELD") then
        services.messages.add(ctx:expand_text(services.translate("You sense <npc_name> trying to enter your mind, but you repel it!")), "warning")
        return true
    else
        H.run_eoc("EOC_STARE2", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_YOU_ARE_IN_NETHER_POWER_BOOST"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC", "PSYCHIC_KNACK" }) and H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)
    end

    EOC["EOC_YOU_ARE_IN_NETHER_POWER_BOOST"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC", "PSYCHIC_KNACK" }) and H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx) then
        H.set_spell_adj(H.u(ctx), "caster_level", "BIOKINETIC", "", "", 4, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "CLAIRSENTIENT", "", "", 4, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "ELECTROKINETIC", "", "", 4, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "PHOTOKINETIC", "", "", 4, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "PYROKINETIC", "", "", 4, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "TELEKINETIC", "", "", 4, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "TELEPATH", "", "", 4, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "TELEPORTER", "", "", 4, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "VITAKINETIC", "", "", 4, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "PSYCHIC_KNACK", "", "", 4, "=")
        return true
    end
    return false
    end

    COND["EOC_YOU_ARE_NEAR_NETHER_POWER_BOOST"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC", "PSYCHIC_KNACK" }) and H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx)
    end

    EOC["EOC_YOU_ARE_NEAR_NETHER_POWER_BOOST"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC", "PSYCHIC_KNACK" }) and H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) then
        H.set_spell_adj(H.u(ctx), "caster_level", "BIOKINETIC", "", "", 2, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "CLAIRSENTIENT", "", "", 2, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "ELECTROKINETIC", "", "", 2, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "PHOTOKINETIC", "", "", 2, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "PYROKINETIC", "", "", 2, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "TELEKINETIC", "", "", 2, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "TELEPATH", "", "", 2, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "TELEPORTER", "", "", 2, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "VITAKINETIC", "", "", 2, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "PSYCHIC_KNACK", "", "", 2, "=")
        return true
    end
    return false
    end

    COND["EOC_quietfarm_nearby_popup_welcome_message"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_clair_premonition"))
    end

    EOC["EOC_quietfarm_nearby_popup_welcome_message"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_clair_premonition")) then
        ccb.presentation.notice(ctx:expand_text(services.translate("You arrive at the farmhouse, after what feels like an eternity.  It's not quite what you were expecting, but it's very peaceful.")))
        return true
    else
        ccb.presentation.notice(ctx:expand_text(services.translate("You arrive at the farmhouse, after what feels like an eternity.  Despite the peaceful surroundings, your sense of danger only grows.  Something is very wrong here.")))
        return false
    end
    end

    COND["pigeon_aura"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    EOC["pigeon_aura"] = function(ctx)
    if H.u(ctx) ~= nil then
        do local _a, _v = H.u(ctx), "passenger_pigeon_aura"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (400 + services.random.native_int(0, H.round_half_away(100))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["DEFENSE_MODE_WAVE_CONTROL_PREMENITION"] = function(ctx)
        return H.char_spell_level(H.u(ctx), "clair_danger_sense") >= 1
    end

    eoc_defense_mode_wave_control_premenition = function(ctx)
    if H.char_spell_level(H.u(ctx), "clair_danger_sense") >= 1 then
        ccb.presentation.notice(ctx:expand_text(services.translate("You feel a multitude of foes coming for you, bleary-eyed and full of bloodlust.  Steel yourself, for the horde is coming.")))
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "clair_danger_sense") * 4) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:DEFENSE_MODE_WAVE_CONTROL_ACTUAL", nil) end end
        return true
    else
        eoc_defense_mode_wave_control_actual(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["DEFENSE_MODE_WAVE_CONTROL_PREMENITION"] = eoc_defense_mode_wave_control_premenition

    COND["EOC_BANDIT_ASSASSIN_1_PREMONITION"] = function(ctx)
        return H.creature_has_effect(H.u(ctx), "effect_clair_premonition") or H.creature_has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures")
    end

    eoc_bandit_assassin_1_premonition = function(ctx)
    if H.creature_has_effect(H.u(ctx), "effect_clair_premonition") or H.creature_has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures") then
        ccb.presentation.notice(ctx:expand_text(services.translate("You feel hostile eyes watching you and rapidly getting closer.  Someone has it in for you.")))
        if (H.has_effect(H.u(ctx), "effect_clair_premonition")) and (H.has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures")) then
            do local _t = math.max(1, math.floor(((((H.char_spell_level(H.u(ctx), "clair_danger_sense") + H.char_spell_level(H.u(ctx), "clair_danger_sense_knack")) * 4) + (H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") * 8)) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BANDIT_ASSASSIN_1_ACTUAL_FAR", nil) end end
        end
        if H.has_effect(H.u(ctx), "effect_clair_premonition") then
            do local _t = math.max(1, math.floor((((H.char_spell_level(H.u(ctx), "clair_danger_sense") + H.char_spell_level(H.u(ctx), "clair_danger_sense_knack")) * 4) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BANDIT_ASSASSIN_1_ACTUAL_FAR", nil) end end
        else
            do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") * 8) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BANDIT_ASSASSIN_1_ACTUAL_FAR", nil) end end
        end
        return true
    else
        eoc_bandit_assassin_1_actual_near(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_BANDIT_ASSASSIN_1_PREMONITION"] = eoc_bandit_assassin_1_premonition

    COND["EOC_BANDIT_ASSASSIN_2_PREMONITION"] = function(ctx)
        return H.creature_has_effect(H.u(ctx), "effect_clair_premonition") or H.creature_has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures")
    end

    eoc_bandit_assassin_2_premonition = function(ctx)
    if H.creature_has_effect(H.u(ctx), "effect_clair_premonition") or H.creature_has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures") then
        ccb.presentation.notice(ctx:expand_text(services.translate("You feel hostile eyes watching you and rapidly getting closer.  Someone has it in for you.")))
        if (H.has_effect(H.u(ctx), "effect_clair_premonition")) and (H.has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures")) then
            do local _t = math.max(1, math.floor(((((H.char_spell_level(H.u(ctx), "clair_danger_sense") + H.char_spell_level(H.u(ctx), "clair_danger_sense_knack")) * 4) + (H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") * 8)) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BANDIT_ASSASSIN_2_ACTUAL_FAR", nil) end end
        end
        if H.has_effect(H.u(ctx), "effect_clair_premonition") then
            do local _t = math.max(1, math.floor((((H.char_spell_level(H.u(ctx), "clair_danger_sense") + H.char_spell_level(H.u(ctx), "clair_danger_sense_knack")) * 4) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BANDIT_ASSASSIN_2_ACTUAL_FAR", nil) end end
        else
            do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") * 8) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BANDIT_ASSASSIN_2_ACTUAL_FAR", nil) end end
        end
        return true
    else
        eoc_bandit_assassin_2_actual_near(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_BANDIT_ASSASSIN_2_PREMONITION"] = eoc_bandit_assassin_2_premonition

    COND["EOC_BANDIT_ASSASSIN_3_PREMONITION"] = function(ctx)
        return H.creature_has_effect(H.u(ctx), "effect_clair_premonition") or H.creature_has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures")
    end

    eoc_bandit_assassin_3_premonition = function(ctx)
    if H.creature_has_effect(H.u(ctx), "effect_clair_premonition") or H.creature_has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures") then
        ccb.presentation.notice(ctx:expand_text(services.translate("You feel several sets of hostile eyes watching you and rapidly getting closer.  Someone has it in for you.")))
        if (H.has_effect(H.u(ctx), "effect_clair_premonition")) and (H.has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures")) then
            do local _t = math.max(1, math.floor(((((H.char_spell_level(H.u(ctx), "clair_danger_sense") + H.char_spell_level(H.u(ctx), "clair_danger_sense_knack")) * 4) + (H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") * 8)) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BANDIT_ASSASSIN_3_ACTUAL_FAR", nil) end end
        end
        if H.has_effect(H.u(ctx), "effect_clair_premonition") then
            do local _t = math.max(1, math.floor((((H.char_spell_level(H.u(ctx), "clair_danger_sense") + H.char_spell_level(H.u(ctx), "clair_danger_sense_knack")) * 4) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BANDIT_ASSASSIN_3_ACTUAL_FAR", nil) end end
        else
            do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") * 8) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BANDIT_ASSASSIN_3_ACTUAL_FAR", nil) end end
        end
        return true
    else
        eoc_bandit_assassin_3_actual_near(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_BANDIT_ASSASSIN_3_PREMONITION"] = eoc_bandit_assassin_3_premonition

    COND["EOC_DEFENSE_MODE_BANDIT_ATTACK"] = function(ctx)
        return H.char_spell_level(H.u(ctx), "clair_danger_sense") >= 1
    end

    EOC["EOC_DEFENSE_MODE_BANDIT_ATTACK"] = function(ctx)
    if H.char_spell_level(H.u(ctx), "clair_danger_sense") >= 1 then
        ccb.presentation.notice(ctx:expand_text(services.translate("You feel a multitude of hostile eyes watching you and rapidly getting closer.  The masses have it in for you.")))
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "clair_danger_sense") * 4) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_DEFENSE_MODE_BANDIT_ATTACK_ACTUAL", nil) end end
        return true
    end
    return false
    end

    COND["EOC_DEFENSE_MODE_RANDOM_NPC_ROBBER"] = function(ctx)
        return H.char_spell_level(H.u(ctx), "clair_danger_sense") >= 1
    end

    EOC["EOC_DEFENSE_MODE_RANDOM_NPC_ROBBER"] = function(ctx)
    if H.char_spell_level(H.u(ctx), "clair_danger_sense") >= 1 then
        ccb.presentation.notice(ctx:expand_text(services.translate("You feel greedy, insidious eyes watching you and rapidly getting closer.  Someone has it out for your stuff.")))
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "clair_danger_sense") * 4) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_DEFENSE_MODE_RANDOM_NPC_ROBBER_ACTUAL", nil) end end
        return true
    end
    return false
    end

    COND["EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    EOC["EOC_ELECTRONKINETIC_MONSTER_POWER_DRAINING"] = function(ctx)
    if H.u(ctx) ~= nil then
        eoc_electronkinetic_monster_power_draining_character_check(H.sub_ctx(ctx))
        return true
    else
        eoc_electronkinetic_monster_power_draining_monster_check(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_FEAR_PARALYZE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "fearparalyze"))
    end

    EOC["EOC_FEAR_PARALYZE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "fearparalyze")) then
        eoc_fear_paralyze1(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_MOM_DIMENSIONAL_ANCHOR_WILL_CANCEL_POWERS"] = function(ctx)
        return ("effect_psi_dimensionally_anchored" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_MOM_DIMENSIONAL_ANCHOR_WILL_CANCEL_POWERS"] = function(ctx)
    if "effect_psi_dimensionally_anchored" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.eoc_add_effect(H.u(ctx), "effect_mom_dimensionally_anchored_eventually_cancel_concentration", 100, nil, nil, nil)
        eoc_mom_dimensional_anchor_will_cancel_powers_escalating_checker(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_OLD_GUARD_ASSASSIN_PREMONITION"] = function(ctx)
        return H.creature_has_effect(H.u(ctx), "effect_clair_premonition") or H.creature_has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures")
    end

    eoc_old_guard_assassin_premonition = function(ctx)
    if H.creature_has_effect(H.u(ctx), "effect_clair_premonition") or H.creature_has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures") then
        ccb.presentation.notice(ctx:expand_text(services.translate("You feel several sets of hostile eyes watching you and rapidly getting closer.  Someone has it in for you.")))
        if (H.has_effect(H.u(ctx), "effect_clair_premonition")) and (H.has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures")) then
            do local _t = math.max(1, math.floor(((((H.char_spell_level(H.u(ctx), "clair_danger_sense") + H.char_spell_level(H.u(ctx), "clair_danger_sense_knack")) * 4) + (H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") * 8)) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_OLD_GUARD_ASSASSIN_ACTUAL_FAR", nil) end end
        end
        if H.has_effect(H.u(ctx), "effect_clair_premonition") then
            do local _t = math.max(1, math.floor((((H.char_spell_level(H.u(ctx), "clair_danger_sense") + H.char_spell_level(H.u(ctx), "clair_danger_sense_knack")) * 4) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_OLD_GUARD_ASSASSIN_ACTUAL_FAR", nil) end end
        else
            do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") * 8) + 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_OLD_GUARD_ASSASSIN_ACTUAL_FAR", nil) end end
        end
        return true
    else
        eoc_old_guard_assassin_actual_near(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_OLD_GUARD_ASSASSIN_PREMONITION"] = eoc_old_guard_assassin_premonition

    COND["EOC_POWERS_IN_NETHER_LOCATION_CHECKER_IN_NETHER_2"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)
    end

    eoc_powers_in_nether_location_checker_in_nether_2 = function(ctx)
    if H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx) then
        eoc_powers_in_nether_location_checker_in_nether_3(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_POWERS_IN_NETHER_LOCATION_CHECKER_IN_NETHER_2"] = eoc_powers_in_nether_location_checker_in_nether_2

    COND["EOC_POWERS_IN_NETHER_LOCATION_CHECKER_NEAR_NETHER_2"] = function(ctx)
        return (services.random.native_probability(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2) + 250), (1000))) == true
    end

    eoc_powers_in_nether_location_checker_near_nether_2 = function(ctx)
    if services.random.native_probability(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2) + 250), (1000)) then
        eoc_powers_in_nether_location_checker_near_nether_3(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_POWERS_IN_NETHER_LOCATION_CHECKER_NEAR_NETHER_2"] = eoc_powers_in_nether_location_checker_near_nether_2

    COND["EOC_STARE1"] = function(ctx)
        return H.u(ctx) ~= nil and H.safe_id('json_flag', "MAGICAL_MIND_PROTECTION") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "MAGICAL_MIND_PROTECTION")).value == true
    end

    EOC["EOC_STARE1"] = function(ctx)
    if H.u(ctx) ~= nil and H.safe_id('json_flag', "MAGICAL_MIND_PROTECTION") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "MAGICAL_MIND_PROTECTION")).value == true then
        services.messages.add(ctx:expand_text(services.translate("You sense <npc_name> trying to enter your mind, but your magic protects you!")), "warning")
        return true
    else
        H.run_eoc("EOC_STARE1_5", ctx, nil, nil, nil)
        return false
    end
    end

    COND["DEFENSE_MODE_WAVE_CONTROL"] = function(ctx)
        return (services.gameplay.mods.is_loaded("defense_mode")) == true
    end

    EOC["DEFENSE_MODE_WAVE_CONTROL"] = function(ctx)
    if services.gameplay.mods.is_loaded("defense_mode") then
        eoc_defense_mode_wave_control_premenition(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_BANDIT_ASSASSIN"] = function(ctx)
        return (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-40)) and (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) > (-60)) and (H.var_num(H.u(ctx), "bandit_assassins_sent") <= 10) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 9) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)()))
    end

    EOC["EOC_BANDIT_ASSASSIN"] = function(ctx)
    if (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-40)) and (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) > (-60)) and (H.var_num(H.u(ctx), "bandit_assassins_sent") <= 10) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 9) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)())) then
        eoc_bandit_assassin_1_premonition(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_BANDIT_ASSASSIN_2"] = function(ctx)
        return (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-60)) and (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) > (-90)) and (H.var_num(H.u(ctx), "bandit_assassins_sent") <= 10) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 15) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)()))
    end

    EOC["EOC_BANDIT_ASSASSIN_2"] = function(ctx)
    if (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-60)) and (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) > (-90)) and (H.var_num(H.u(ctx), "bandit_assassins_sent") <= 10) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 15) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)())) then
        eoc_bandit_assassin_2_premonition(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_BANDIT_ASSASSIN_3"] = function(ctx)
        return (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-90)) and (H.var_num(H.u(ctx), "bandit_assassins_sent") <= 10) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 21) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)()))
    end

    EOC["EOC_BANDIT_ASSASSIN_3"] = function(ctx)
    if (((function() local g = H.safe_id('faction', "hells_raiders"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-90)) and (H.var_num(H.u(ctx), "bandit_assassins_sent") <= 10) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 21) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)())) then
        eoc_bandit_assassin_3_premonition(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_OLD_GUARD_ASSASSIN"] = function(ctx)
        return (((function() local g = H.safe_id('faction', "old_guard"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-45)) and (H.var_num(H.u(ctx), "government_assassins_sent") <= 6) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 9) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)()))
    end

    EOC["EOC_OLD_GUARD_ASSASSIN"] = function(ctx)
    if (((function() local g = H.safe_id('faction', "old_guard"); local r = g and services.factions.get(g); return (r and r.ok and r.value and r.value.reputation and r.value.reputation.likes) or 0 end)()) < (-45)) and (H.var_num(H.u(ctx), "government_assassins_sent") <= 6) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 9) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm")) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_enter", 8) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pagan_cult_enter", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 4) end)())) then
        eoc_old_guard_assassin_premonition(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_POWERS_IN_NETHER_LOCATION_CHECKER"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx)
    end

    EOC["EOC_POWERS_IN_NETHER_LOCATION_CHECKER"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) then
        eoc_powers_in_nether_location_checker_near_nether_2(H.sub_ctx(ctx))
        return true
    else
        eoc_powers_in_nether_location_checker_in_nether_2(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_STARE"] = function(ctx)
        return (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true) or H.char_has_flag(H.npc(ctx), "DIMENSIONAL_ANCHOR")
    end

    EOC["EOC_STARE"] = function(ctx)
    if (H.u(ctx) ~= nil and H.safe_id('json_flag', "DIMENSIONAL_ANCHOR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "DIMENSIONAL_ANCHOR")).value == true) or H.char_has_flag(H.npc(ctx), "DIMENSIONAL_ANCHOR") then
        services.messages.add(ctx:expand_text(services.translate("You feel a strange reverberation across your body.")), "warning")
        return true
    else
        H.run_eoc("EOC_STARE1", ctx, nil, nil, nil)
        return false
    end
    end

end
