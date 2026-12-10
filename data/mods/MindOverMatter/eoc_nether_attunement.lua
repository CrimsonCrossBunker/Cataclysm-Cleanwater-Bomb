-- Domain EOC handlers: MindOverMatter / eoc_nether_attunement
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_nether_attunement_mutation_gainer
    local eoc_nether_conduit_value_increaser_2
    local eoc_perk_burning_bright_raise_attunement
    local eoc_psionics_gain_nether_attunement_torrential_maintenance
    local eoc_psionics_nether_attunement_consequences
    local eoc_psionics_set_nether_attunement_boost_2
    local eoc_psi_gain_nether_attunement_achievement_further_checks
    local eoc_raise_attunement_below_threshold
    local eoc_xe_raise_attunement_nether_sorcery_interaction
    local eoc_psionics_nether_area_attention_check
    local eoc_psionics_nether_attunement_consequences_check_extended_2
    local eoc_raise_attunement_above_threshold_checker
    local eoc_raise_attunement_below_threshold_checker
    local eoc_psionics_nether_attunement_consequences_check_extended
    local eoc_psionics_gain_nether_attunement_scaling_check

    COND["EOC_BIOKIN_GUIDED_EVOLUTION_NETHER_ATTUNEMENT_BACKFIRE"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_biokin_guided_evolution")) and ((100 * (math.max((H.var_num(H.u(ctx), "nether_attunement_power_scaling") - 1.05), 0) / 2.95)) > services.random.native_int(0, H.round_half_away(100)))
    end

    EOC["EOC_BIOKIN_GUIDED_EVOLUTION_NETHER_ATTUNEMENT_BACKFIRE"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_biokin_guided_evolution")) and ((100 * (math.max((H.var_num(H.u(ctx), "nether_attunement_power_scaling") - 1.05), 0) / 2.95)) > services.random.native_int(0, H.round_half_away(100))) then
        H.eoc_add_effect(H.u(ctx), "effect_biokin_guided_evolution_backfire", 1, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_BIOKIN_VITAMINOSIS_ONGOING_NETHER_ATTUNEMENT"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_biokin_vitaminosis")
    end

    EOC["EOC_BIOKIN_VITAMINOSIS_ONGOING_NETHER_ATTUNEMENT"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_biokin_vitaminosis") then
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = services.random.native_int(0, H.round_half_away(4)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _t = math.max(1, H.rand_int(120 + (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 2), 300 + (H.char_spell_level(H.u(ctx), "biokin_vitaminosis") * 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BIOKIN_VITAMINOSIS_ONGOING_NETHER_ATTUNEMENT", nil) end end
        return true
    end
    return false
    end

    COND["EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER"] = function(ctx)
        return ((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_2") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_5")
    end

    EOC["EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER"] = function(ctx)
    if ((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_2") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_3") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_4") or ((services.weather.current().weather and services.weather.current().weather.value) == "scarlet_storm_5") then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_0", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_neg_1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_2", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "vitrified_farm_0", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "vitrified_farm_1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "vitrified_farm_neg_1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "vitrified_farm_2", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_portal_elevator_physics_glass", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_distorted_hallway", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_distorted", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_distorted_edge", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_portal_elevator_physics_glass", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_surface", 0) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_neck_right", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_neck_left", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_neck_edge_center", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_rcorner", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_lcorner", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_empty_edge", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_mid", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_tentacle", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_tentacle_entry", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_tentacle_surface_entry", 0) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_tentacle_edge", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_empty_edge", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_brain", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_under_brain", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_edge", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_fin", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_lcorner", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_rcorner", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_l", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_r", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_center", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_l_decap", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_r", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_r_decap", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_center_decap", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "nether_crystal_field", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_blockB1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_blockD1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_blockB3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_blockD3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block2B1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block2D1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block2B3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block2D3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block3B1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block3D1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block3B3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block3D3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block4B1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block4D1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block4B3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block4D3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block5B1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block5D1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block5B3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block5D3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_surface_1b_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_roof_1a_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_stairshaft_1a_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_stairshaft_2a_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_device_2_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_device_unfolded_noaccess_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_entry_2_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_road_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_road_guard_north", 2) end)())) == true
    end

    EOC["EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION"] = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_0", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_neg_1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "unvitrified_farm_2", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "vitrified_farm_0", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "vitrified_farm_1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "vitrified_farm_neg_1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "vitrified_farm_2", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_portal_elevator_physics_glass", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_distorted_hallway", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_distorted", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_distorted_edge", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "microlab_portal_elevator_physics_glass", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_surface", 0) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_neck_right", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_neck_left", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_neck_edge_center", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_rcorner", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_lcorner", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_empty_edge", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_mid", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_tentacle", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_tentacle_entry", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_tentacle_surface_entry", 0) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_tentacle_edge", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_bowels_empty_edge", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_brain", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_under_brain", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_edge", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_fin", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_lcorner", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_rcorner", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_l", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_r", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_center", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_l_decap", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_r", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_r_decap", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "corpse_head_neck_center_decap", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "nether_crystal_field", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_blockB1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_blockD1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_blockB3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_blockD3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block2B1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block2D1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block2B3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block2D3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block3B1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block3D1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block3B3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block3D3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block4B1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block4D1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block4B3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block4D3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block5B1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block5D1", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block5B3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "psi_phavian_lab_block5D3", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_surface_1b_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_roof_1a_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_stairshaft_1a_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_stairshaft_2a_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_device_2_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_device_unfolded_noaccess_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_entry_2_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_road_north", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "LIXA_road_guard_north", 2) end)()) then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC", "PSYCHIC_KNACK" }) and (("BIOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("CLAIRSENTIENT" == (H.var_str("context", nil, ctx, "school", ""))) or ("ELECTROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("PHOTOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("PYROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("TELEKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("TELEPATH" == (H.var_str("context", nil, ctx, "school", ""))) or ("TELEPORTER" == (H.var_str("context", nil, ctx, "school", ""))) or ("VITAKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("PSYCHIC_KNACK" == (H.var_str("context", nil, ctx, "school", ""))))
    end

    EOC["EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC", "PSYCHIC_KNACK" }) and (("BIOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("CLAIRSENTIENT" == (H.var_str("context", nil, ctx, "school", ""))) or ("ELECTROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("PHOTOKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("PYROKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("TELEKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("TELEPATH" == (H.var_str("context", nil, ctx, "school", ""))) or ("TELEPORTER" == (H.var_str("context", nil, ctx, "school", ""))) or ("VITAKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("PSYCHIC_KNACK" == (H.var_str("context", nil, ctx, "school", "")))) then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "nether_glass_deep", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "nether_glass", 2) end)()) or H.char_at_om_location(H.u(ctx), "microlab_portal_elevator_nether_glass") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "void_spider_lair", 2) end)()) or (services.gameplay.environment.dimension() == "string_dimension") or (services.gameplay.environment.dimension() == "netherum_labyrinth") or (services.gameplay.environment.dimension() == "netherum_labyrinth2") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "inner_cabins_depths", 2) end)()) or ((((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 6) and (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_floor_warped" end)())) or (H.char_has_trait(H.u(ctx), "DEFORMED_INTERSTICE") == 1)) == true
    end

    EOC["EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION"] = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "nether_glass_deep", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "nether_glass", 2) end)()) or H.char_at_om_location(H.u(ctx), "microlab_portal_elevator_nether_glass") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "void_spider_lair", 2) end)()) or (services.gameplay.environment.dimension() == "string_dimension") or (services.gameplay.environment.dimension() == "netherum_labyrinth") or (services.gameplay.environment.dimension() == "netherum_labyrinth2") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "inner_cabins_depths", 2) end)()) or ((((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 6) and (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_floor_warped" end)())) or (H.char_has_trait(H.u(ctx), "DEFORMED_INTERSTICE") == 1) then
        return true
    end
    return false
    end

    EOC["EOC_MOM_ABJURATION_STONE_EFFECTS"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "mom_abjuration_stone_effects", false, nil)
    return true
    end

    EOC["EOC_MOM_ABJURATION_STONE_SPELL_EFFECTS"] = function(ctx)
    if H.u(ctx) then services.characters.die(H.u(ctx), { remove_corpse = true, suppress_message = false }) end
    return true
    end

    EOC["EOC_MOM_CASCADE_STONE_EFFECTS"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_mom_cascade_stone", (180 + services.random.native_int(0, H.round_half_away(3600))), nil, nil, nil)
    do local _g = H.safe_id('mutation', "PSI_TORRENTIAL_CHANNELING_active"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    COND["EOC_MOM_CASCADE_STONE_POWER_BOOST"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_mom_cascade_stone")
    end

    EOC["EOC_MOM_CASCADE_STONE_POWER_BOOST"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_mom_cascade_stone") then
        H.set_spell_adj(H.u(ctx), "cost", "", "", "", (-0.9), "=")
        return true
    end
    return false
    end

    COND["EOC_MOM_CASCADE_STONE_WEAR_OFF"] = function(ctx)
        return ("effect_mom_cascade_stone" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_MOM_CASCADE_STONE_WEAR_OFF"] = function(ctx)
    if "effect_mom_cascade_stone" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.lose_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active")
        return true
    end
    return false
    end

    COND["EOC_NETHER_ATTUNEMENT_BOOST"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_nether_attunement_power_surge")
    end

    EOC["EOC_NETHER_ATTUNEMENT_BOOST"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_nether_attunement_power_surge") then
        H.set_spell_adj(H.u(ctx), "caster_level", "BIOKINETIC", "", "", 3, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "CLAIRSENTIENT", "", "", 3, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "ELECTROKINETIC", "", "", 3, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "PHOTOKINETIC", "", "", 3, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "PYROKINETIC", "", "", 3, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "TELEKINETIC", "", "", 3, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "TELEPATH", "", "", 3, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "TELEPORTER", "", "", 3, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "VITAKINETIC", "", "", 3, "=")
        return true
    end
    return false
    end

    COND["EOC_NETHER_ATTUNEMENT_FEEDBACK_CHECK_CONCENTRATION"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "effect_nether_attunement_feedback")) and services.random.native_probability((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (250))) == true
    end

    EOC["EOC_NETHER_ATTUNEMENT_FEEDBACK_CHECK_CONCENTRATION"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_nether_attunement_feedback")) and services.random.native_probability((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (250)) then
        services.messages.add(ctx:expand_text(services.translate("As you concentrate on your powers, you feel a burning sensation in your veins!")), "bad")
        local _a16 = H.u(ctx)
        if _a16 then services.characters.adjust(_a16, { pain = math.floor((services.random.native_int(0, H.round_half_away(4)) + 1)) }) end
        return true
    end
    return false
    end

    eoc_nether_attunement_mutation_gainer = function(ctx)
    do local _ok = false; local _ids = {}; for _, s in ipairs({ "BADTEMPER", "INSOMNIA", "ANIMALDISCORD", "MOODSWINGS", "CHEMIMBALANCE", "SCHIZOPHRENIC", "JITTERY" }) do local g = H.safe_id("mutation", s); if g then table.insert(_ids, g) end end; if H.u(ctx) and #_ids > 0 then local r = services.progression.grant_random_missing(H.u(ctx), "mutation", _ids); _ok = (r.ok and r.value and r.value.granted ~= nil) end; 
    end
    return true
    end
    EOC["EOC_NETHER_ATTUNEMENT_MUTATION_GAINER"] = eoc_nether_attunement_mutation_gainer

    COND["EOC_NETHER_CONDUIT_VALUE_DECREASER"] = function(ctx)
        return H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") > 0
    end

    EOC["EOC_NETHER_CONDUIT_VALUE_DECREASER"] = function(ctx)
    if H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") > 0 then
        H.set_var("actor", H.u(ctx), ctx, "nether_conduit_repeated_channeling_value", (H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value")) - (1))
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "nether_conduit_repeated_channeling_value", 0)
        return false
    end
    end

    COND["EOC_NETHER_CONDUIT_VALUE_INCREASER_2"] = function(ctx)
        return H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") < 25
    end

    eoc_nether_conduit_value_increaser_2 = function(ctx)
    if H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") < 25 then
        H.set_var("actor", H.u(ctx), ctx, "nether_conduit_repeated_channeling_value", (H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value")) + (services.random.native_float(1, 2.4)))
        return true
    end
    return false
    end
    EOC["EOC_NETHER_CONDUIT_VALUE_INCREASER_2"] = eoc_nether_conduit_value_increaser_2

    COND["EOC_PERK_BURNING_BRIGHT_ATTUNEMENT_MAINTAINED"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_burning_bright") == 1) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") == 0)
    end

    EOC["EOC_PERK_BURNING_BRIGHT_ATTUNEMENT_MAINTAINED"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_burning_bright") == 1) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") == 0) then
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_BURNING_BRIGHT_RAISE_ATTUNEMENT"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_burning_bright") == 1
    end

    eoc_perk_burning_bright_raise_attunement = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_burning_bright") == 1 then
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away(6)) + 4); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end
    EOC["EOC_PERK_BURNING_BRIGHT_RAISE_ATTUNEMENT"] = eoc_perk_burning_bright_raise_attunement

    COND["EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF"] = function(ctx)
        return (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "PORTAL_PROOF") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PORTAL_PROOF")).value == true)) and (not (H.char_has_flag(H.u(ctx), "MAGICAL_MIND_PROTECTION"))) and (not ((H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")) and (H.char_spell_level(H.u(ctx), "telepathic_shield") >= (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 10) + (math.max(H.char_school_level(H.u(ctx), "BIOKINETIC"), H.char_school_level(H.u(ctx), "CLAIRSENTIENT"), H.char_school_level(H.u(ctx), "ELECTROKINETIC"), H.char_school_level(H.u(ctx), "PHOTOKINETIC"), H.char_school_level(H.u(ctx), "PYROKINETIC"), H.char_school_level(H.u(ctx), "TELEPATH"), H.char_school_level(H.u(ctx), "TELEKINETIC"), H.char_school_level(H.u(ctx), "TELEPORTER"), H.char_school_level(H.u(ctx), "VITAKINETIC")) / 3)) + (H.var_num(H.u(ctx), "awakening_countup") / 3)))))
    end

    EOC["EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF"] = function(ctx)
    if (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "PORTAL_PROOF") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PORTAL_PROOF")).value == true)) and (not (H.char_has_flag(H.u(ctx), "MAGICAL_MIND_PROTECTION"))) and (not ((H.has_effect(H.u(ctx), "effect_telepathic_psi_armor")) and (H.char_spell_level(H.u(ctx), "telepathic_shield") >= (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 10) + (math.max(H.char_school_level(H.u(ctx), "BIOKINETIC"), H.char_school_level(H.u(ctx), "CLAIRSENTIENT"), H.char_school_level(H.u(ctx), "ELECTROKINETIC"), H.char_school_level(H.u(ctx), "PHOTOKINETIC"), H.char_school_level(H.u(ctx), "PYROKINETIC"), H.char_school_level(H.u(ctx), "TELEPATH"), H.char_school_level(H.u(ctx), "TELEKINETIC"), H.char_school_level(H.u(ctx), "TELEPORTER"), H.char_school_level(H.u(ctx), "VITAKINETIC")) / 3)) + (H.var_num(H.u(ctx), "awakening_countup") / 3))))) then
        return true
    end
    return false
    end

    COND["EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_TORRENTIAL_maintenance"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1
    end

    eoc_psionics_gain_nether_attunement_torrential_maintenance = function(ctx)
    if H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1 then
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away(6)) + 1); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end
    EOC["EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_TORRENTIAL_maintenance"] = eoc_psionics_gain_nether_attunement_torrential_maintenance

    COND["EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES"] = function(ctx)
        return ((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15) or ((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15) and (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1) and services.random.native_probability((1), (4)))) == true
    end

    eoc_psionics_nether_attunement_consequences = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15) or ((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15) and (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1) and services.random.native_probability((1), (4))) then
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "EOC_DRAIN_EFFECT_CHECK_HEADACHE"); table.insert(_wts, math.max(0, 12))
            table.insert(_ids, "EOC_DRAIN_EFFECT_CHECK_EXTRA_ATTUNEMENT"); table.insert(_wts, math.max(0, 9))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_COLD_WIND"); table.insert(_wts, math.max(0, 6))
            table.insert(_ids, "EOC_DRAIN_EFFECT_CHECK_HEALTH_CHANGE"); table.insert(_wts, math.max(0, 6))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_VOMIT"); table.insert(_wts, math.max(0, 9))
            table.insert(_ids, "EOC_DRAIN_EFFECT_CHECK_NOSEBLEED"); table.insert(_wts, math.max(0, 12))
            table.insert(_ids, "EOC_DRAIN_EFFECT_CHECK_STAMINA_LOSS"); table.insert(_wts, math.max(0, 8))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_CLAIR_BLURRED_SIGHT"); table.insert(_wts, math.max(0, 6))
            table.insert(_ids, "EOC_DRAIN_EFFECT_CHECK_POWER_SURGE"); table.insert(_wts, math.max(0, 5))
            table.insert(_ids, "EOC_DRAIN_EFFECT_CHECK_SLEEPINESS"); table.insert(_wts, math.max(0, 5))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_ATTUNEMENT_RAISING_EFFECT"); table.insert(_wts, math.max(0, 9))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_WEARINESS_EXTRA_CALORIE_EFFECT"); table.insert(_wts, math.max(0, 7))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_FEEDBACK"); table.insert(_wts, math.max(0, 9))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_OBSERVED"); table.insert(_wts, math.max(0, 6))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_PYROKINETIC_FEVER"); table.insert(_wts, math.max(0, 7))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_TELEPORTATION_INCORPOREALITY"); table.insert(_wts, math.max(0, 4))
            table.insert(_ids, "EOC_DRAIN_EFFECT_CHECK_TELEPORT_LOCK"); table.insert(_wts, math.max(0, 5))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_BIOKIN_METABOLIC_INVERSION"); table.insert(_wts, math.max(0, 5))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_ELECTROKINETIC_POWER_DRAIN"); table.insert(_wts, math.max(0, 5))
            table.insert(_ids, "EOC_DRAIN_EFFECT_CHECK_WEAKNESS"); table.insert(_wts, math.max(0, 5))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_PYROKINETIC_FOG"); table.insert(_wts, math.max(0, 4))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_EXTRA_KCAL"); table.insert(_wts, math.max(0, 6))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_MINDSHOCK_STUN"); table.insert(_wts, math.max(0, 6))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_ATTENUATION"); table.insert(_wts, math.max(0, 8))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_BREATHING"); table.insert(_wts, math.max(0, 5))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_FORCE_WAVE"); table.insert(_wts, math.max(0, 5))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_TELEPORT_MISJUMP"); table.insert(_wts, math.max(0, 4))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_PHOTOKIN_EMP"); table.insert(_wts, math.max(0, 3))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_NETHER_LIGHTNING"); table.insert(_wts, math.max(0, 3))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_TEMPORARY_TEAR_IN_REALITY"); table.insert(_wts, math.max(0, 2))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_NO_PSIONICS"); table.insert(_wts, math.max(0, 3))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_SUMMON_HOUNDS"); table.insert(_wts, math.max(0, 2))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_MUTATION"); table.insert(_wts, math.max(0, 2))
            table.insert(_ids, "EOC_NETHER_EFFECT_CHECK_RIFT"); table.insert(_wts, math.max(0, 1))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return true
    end
    return false
    end
    EOC["EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES"] = eoc_psionics_nether_attunement_consequences

    COND["EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST_2"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1)
    end

    eoc_psionics_set_nether_attunement_boost_2 = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1) then
        do
            local switch_val = H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")
            if switch_val == 0 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 0.75)
            elseif switch_val == 15 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1)
            elseif switch_val == 35 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.04)
            elseif switch_val == 55 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.08)
            elseif switch_val == 75 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.13)
            elseif switch_val == 95 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.19)
            elseif switch_val == 115 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.26)
            elseif switch_val == 135 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.35)
            elseif switch_val == 155 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.45)
            elseif switch_val == 175 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.6)
            elseif switch_val == 195 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.8)
            elseif switch_val == 215 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 2.1)
            elseif switch_val == 235 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 3)
            elseif switch_val == 245 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 4)
            end
        end
        return true
    else
        do
            local switch_val = H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")
            if switch_val == 0 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1)
            elseif switch_val == 15 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.15)
            elseif switch_val == 35 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.3)
            elseif switch_val == 55 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.45)
            elseif switch_val == 75 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.6)
            elseif switch_val == 95 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.8)
            elseif switch_val == 115 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 2)
            elseif switch_val == 135 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 2.25)
            elseif switch_val == 155 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 2.6)
            elseif switch_val == 175 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 3)
            elseif switch_val == 195 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 3.5)
            elseif switch_val == 215 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 4)
            elseif switch_val == 235 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 4.8)
            elseif switch_val == 245 then
                H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 6.5)
            end
        end
        return false
    end
    end
    EOC["EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST_2"] = eoc_psionics_set_nether_attunement_boost_2

    COND["EOC_PSI_GAIN_NETHER_ATTUNEMENT_ACHIEVEMENT_FURTHER_CHECKS"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC", "PSYCHIC_KNACK" }) and (H.has_effect(H.u(ctx), "effect_disease_psionic_drain"))
    end

    eoc_psi_gain_nether_attunement_achievement_further_checks = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC", "PSYCHIC_KNACK" }) and (H.has_effect(H.u(ctx), "effect_disease_psionic_drain")) then
        if H.has_effect(H.u(ctx), "effect_disease_psionic_drain", nil, 4) then
            local _ach2 = H.safe_id("achievement", "mom_gain_rank_four_nether_attunement")
            if _ach2 then services.achievements.complete(_ach2) end
        end
        if H.has_effect(H.u(ctx), "effect_disease_psionic_drain", nil, 8) then
            local _ach3 = H.safe_id("achievement", "mom_gain_rank_eight_nether_attunement")
            if _ach3 then services.achievements.complete(_ach3) end
        end
        if H.has_effect(H.u(ctx), "effect_disease_psionic_drain", nil, 12) then
            local _ach4 = H.safe_id("achievement", "mom_gain_maximum_nether_attunement")
            if _ach4 then services.achievements.complete(_ach4) end
        end
        do local _t = math.max(1, 2); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PSI_GAIN_NETHER_ATTUNEMENT_ACHIEVEMENT_FURTHER_CHECKS", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_PSI_GAIN_NETHER_ATTUNEMENT_ACHIEVEMENT_FURTHER_CHECKS"] = eoc_psi_gain_nether_attunement_achievement_further_checks

    COND["EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_noetic_resilience")) or (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1)
    end

    EOC["EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_noetic_resilience")) or (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1) then
        services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, you feel a strange tingling sensation.")), "mixed")
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away((H.var_num(H.u(ctx), "latest_channeled_power_difficulty") / 2))) + services.random.native_int(0, H.round_half_away(H.char_vitamin(H.u(ctx), "vitamin_maintained_powers")))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, you feel a strange tingling sensation.")), "mixed")
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = ((services.random.native_int(0, H.round_half_away(H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) * H.var_num(H.u(ctx), "nether_attunement_power_scaling")) + services.random.native_int(0, H.round_half_away(H.char_vitamin(H.u(ctx), "vitamin_maintained_powers")))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return false
    end
    end

    COND["EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_noetic_resilience")) or (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1)
    end

    eoc_raise_attunement_below_threshold = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_noetic_resilience")) or (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1) then
        services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, you feel a strange tingling sensation.")), "mixed")
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away(1)) + (services.random.native_int(0, H.round_half_away(H.char_vitamin(H.u(ctx), "vitamin_maintained_powers"))) / 2)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, you feel a strange tingling sensation.")), "mixed")
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away(3)) + (services.random.native_int(0, H.round_half_away(H.char_vitamin(H.u(ctx), "vitamin_maintained_powers"))) / 2)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return false
    end
    end
    EOC["EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD"] = eoc_raise_attunement_below_threshold

    COND["EOC_SILENT_ONE_DETECT_PSIONIC_ACTIVITY"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    EOC["EOC_SILENT_ONE_DETECT_PSIONIC_ACTIVITY"] = function(ctx)
    if H.u(ctx) ~= nil then
        if (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1) or (H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") >= 1) then
            H.set_char_val_extra(H.npc(ctx), "anger", (services.random.native_int(0, H.round_half_away(5)) + 1), "+=")
            services.messages.add(ctx:expand_text(services.translate("The hairs rise on the back of your neck as you feel a sudden sense of menace.")), "bad")
        end
        if H.char_val_extra(H.npc(ctx), "anger") > 20 then
            H.eoc_loc_var(H.npc(ctx), ctx, "context", "loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
            do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "silent_one_polymorph_to_hostile", (cs and cs.kind == 'monster'), { target = H.get_tripoint_var("context", nil, ctx, "loc") }) end end
        end
        return true
    end
    return false
    end

    COND["EOC_SILENT_ONE_DETECT_PSIONIC_ACTIVITY_AGGRESSIVE"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    EOC["EOC_SILENT_ONE_DETECT_PSIONIC_ACTIVITY_AGGRESSIVE"] = function(ctx)
    if H.u(ctx) ~= nil then
        if (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1) or (H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") >= 1) then
            H.set_char_val_extra(H.npc(ctx), "anger", (services.random.native_int(0, H.round_half_away(10)) + 2), "+=")
            services.messages.add(ctx:expand_text(services.translate("A chill aura emanates from the silent one.")), "bad")
        else
            H.set_char_val_extra(H.npc(ctx), "anger", (services.random.native_int(0, H.round_half_away(25)) + 25), "-=")
        end
        return true
    end
    return false
    end

    COND["EOC_SILENT_ONE_DRAINING_POWER"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    EOC["EOC_SILENT_ONE_DRAINING_POWER"] = function(ctx)
    if H.u(ctx) ~= nil then
        do local _g = H.safe_id('morale', "morale_silent_one_drain"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -5, -200, { duration = services.time.duration_from_turns(86400), decay_start = services.time.duration_from_turns(43200) }) end end
        H.set_char_health(H.u(ctx), (services.random.native_int(0, H.round_half_away(10)) + 5), "-=")
        if H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1 then
            do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor((services.random.native_int(0, H.round_half_away(125)) + 250) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (services.random.native_int(0, H.round_half_away(125)) + 250); local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        else
            do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(125 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 125; local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        end
        do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(125 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 125; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        services.messages.add(ctx:expand_text(services.translate("You feel a sudden wave of fatigue!")), "bad")
        H.set_char_val_extra(H.npc(ctx), "anger", (services.random.native_int(0, H.round_half_away(5)) + 2), "-=")
        return true
    else
        H.set_char_val_extra(H.u(ctx), "anger", (services.random.native_int(0, H.round_half_away(5)) + 5), "-=")
        H.set_char_val_extra(H.u(ctx), "morale", (services.random.native_int(0, H.round_half_away(10)) + 10), "-=")
        H.eoc_add_effect(H.u(ctx), "effect_silent_one_monster_drain", 1800, nil, nil, nil)
        return false
    end
    end

    EOC["EOC_TRIFFID_CLEAR_DISCERN_WEAKNESS"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "discern_weakness_clear_intelligence", 1.15)
    H.set_var("actor", H.u(ctx), ctx, "discern_weakness_clear_power_level", 4)
    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_discern_weakness_scaling", 1.05)
    H.eoc_add_effect(H.u(ctx), "effect_clair_weak_point", services.random.native_float(((((H.var_num(H.u(ctx), "discern_weakness_clear_power_level") * 1.5) + 13.5) * H.var_num(H.u(ctx), "discern_weakness_clear_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_discern_weakness_scaling")), ((((H.var_num(H.u(ctx), "discern_weakness_clear_power_level") * 2.5) + 30) * H.var_num(H.u(ctx), "discern_weakness_clear_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_discern_weakness_scaling"))), nil, nil, nil)
    return true
    end

    COND["EOC_VITAKIN_HEALING_TRANCE_ONGOING_NETHER_ATTUNEMENT"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_vitakin_healing_trance")
    end

    EOC["EOC_VITAKIN_HEALING_TRANCE_ONGOING_NETHER_ATTUNEMENT"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_vitakin_healing_trance") then
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = services.random.native_int(0, H.round_half_away(4)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _t = math.max(1, H.rand_int(120 + (H.char_spell_level(H.u(ctx), "vita_healing_trance") * 2), 300 + (H.char_spell_level(H.u(ctx), "vita_healing_trance") * 5))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_VITAKIN_HEALING_TRANCE_ONGOING_NETHER_ATTUNEMENT", nil) end end
        return true
    end
    return false
    end

    COND["EOC_XE_RAISE_ATTUNEMENT_NETHER_SORCERY_INTERACTION"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_xe_nether_resonance_consequences")
    end

    eoc_xe_raise_attunement_nether_sorcery_interaction = function(ctx)
    if H.has_effect(H.u(ctx), "effect_xe_nether_resonance_consequences") then
        H.set_var("context", nil, ctx, "consequence_duration", (((ctx:get_number("difficulty") or 0) * 25) * services.random.native_float(0.66, 1.33)))
        if services.random.native_probability((ctx:get_number("consequence_duration") or 0), (1000)) then
            H.eoc_add_effect(H.u(ctx), "effect_xe_nether_resonance_consequences", (ctx:get_number("consequence_duration") or 0), nil, nil, nil)
        end
        return true
    end
    return false
    end
    EOC["EOC_XE_RAISE_ATTUNEMENT_NETHER_SORCERY_INTERACTION"] = eoc_xe_raise_attunement_nether_sorcery_interaction

    COND["EOC_MOM_CASCADE_STONE_CONSEQUENCES"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.has_effect(H.u(ctx), "effect_mom_cascade_stone"))
    end

    EOC["EOC_MOM_CASCADE_STONE_CONSEQUENCES"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.has_effect(H.u(ctx), "effect_mom_cascade_stone")) then
        if services.random.native_int(0, H.round_half_away(1)) >= 1 then
            H.set_char_health(H.u(ctx), 1, "-=")
        end
        if services.random.native_int(0, H.round_half_away(8)) >= 7 then
            do local _g, _a = H.safe_id('damage_type', "biological"), H.u(ctx); if _g and _a then services.creatures.damage(_a, _g, 1, { armor_penetration = 999 }) end end
        end
        return true
    end
    return false
    end

    COND["EOC_NETHER_ATTUNEMENT_FEEDBACK_CHECK"] = function(ctx)
        return (H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.has_effect(H.u(ctx), "effect_nether_attunement_feedback")) and services.random.native_probability((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (250))) == true
    end

    EOC["EOC_NETHER_ATTUNEMENT_FEEDBACK_CHECK"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.has_effect(H.u(ctx), "effect_nether_attunement_feedback")) and services.random.native_probability((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (250)) then
        services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, you feel a burning sensation in your veins!")), "bad")
        local _a15 = H.u(ctx)
        if _a15 then services.characters.adjust(_a15, { pain = math.floor((services.random.native_int(0, H.round_half_away(4)) + 1)) }) end
        return true
    end
    return false
    end

    COND["EOC_PERK_IN_THE_ZONE_ADD_EFFECT_TRIGGER"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (not (H.has_effect(H.u(ctx), "effect_perk_in_the_zone"))) and (H.char_has_trait(H.u(ctx), "perk_in_the_zone") == 1)
    end

    EOC["EOC_PERK_IN_THE_ZONE_ADD_EFFECT_TRIGGER"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (not (H.has_effect(H.u(ctx), "effect_perk_in_the_zone"))) and (H.char_has_trait(H.u(ctx), "perk_in_the_zone") == 1) then
        H.eoc_add_effect(H.u(ctx), "effect_perk_in_the_zone", 5, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_perk_in_the_zone_rate_limiter", 0, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_PERK_IN_THE_ZONE_REMOVE_EFFECT_TRIGGER"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_has_trait(H.u(ctx), "perk_in_the_zone") == 1) and (not (H.has_effect(H.u(ctx), "effect_perk_in_the_zone_rate_limiter"))) and (H.has_effect(H.u(ctx), "effect_perk_in_the_zone"))
    end

    EOC["EOC_PERK_IN_THE_ZONE_REMOVE_EFFECT_TRIGGER"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_has_trait(H.u(ctx), "perk_in_the_zone") == 1) and (not (H.has_effect(H.u(ctx), "effect_perk_in_the_zone_rate_limiter"))) and (H.has_effect(H.u(ctx), "effect_perk_in_the_zone")) then
        do local _eg = H.safe_id('effect', "effect_perk_in_the_zone"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_TORRENTIAL_active"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1)
    end

    EOC["EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_TORRENTIAL_active"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1) then
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = services.random.native_int(0, H.round_half_away((3 + (H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") / 5)))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["EOC_CONCENTRATION_IN_NETHER_AREAS_ATTUNEMENT"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)
    end

    EOC["EOC_CONCENTRATION_IN_NETHER_AREAS_ATTUNEMENT"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx) then
        do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away(2)) + 1); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    EOC["EOC_REALITY_TEAR_CHECKER"] = function(ctx)
    H.set_var("context", nil, ctx, "reality_tear_adjustment", 0)
    if H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx) then
        H.set_var("context", nil, ctx, "reality_tear_adjustment", (ctx:get_number("reality_tear_adjustment") or 0) + (20))
    end
    if H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx) then
        H.set_var("context", nil, ctx, "reality_tear_adjustment", (ctx:get_number("reality_tear_adjustment") or 0) + (10))
    end
    if H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) then
        H.set_var("context", nil, ctx, "reality_tear_adjustment", (ctx:get_number("reality_tear_adjustment") or 0) + (5))
    end
    services.messages.add(ctx:expand_text(services.translate("Your adjusted chance is <context_val:reality_tear_adjustment>.")), "debug")
    if services.random.native_probability(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 25) + (ctx:get_number("reality_tear_adjustment") or 0)), (100)) then
        H.eoc_cast_spell(H.u(ctx), "teleport_reality_tear_permanent", false, { targeted = true, min_level = math.floor(H.char_spell_level(H.u(ctx), "teleport_reality_tear")) })
    else
        H.eoc_cast_spell(H.u(ctx), "teleport_reality_tear_temporary", false, { targeted = true, min_level = math.floor(H.char_spell_level(H.u(ctx), "teleport_reality_tear")) })
    end
    return true
    end

    COND["EOC_NETHER_CONDUIT_VALUE_INCREASER"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx)
    end

    EOC["EOC_NETHER_CONDUIT_VALUE_INCREASER"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) then
        eoc_nether_conduit_value_increaser_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PERK_BURNING_BRIGHT_CHANNELING_FINISH_RAISE_ATTUNEMENT"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_burning_bright") == 1
    end

    EOC["EOC_PERK_BURNING_BRIGHT_CHANNELING_FINISH_RAISE_ATTUNEMENT"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_burning_bright") == 1 then
        eoc_perk_burning_bright_raise_attunement(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PSIONICS_NETHER_AREA_ATTENTION_CHECK"] = function(ctx)
        return (H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and services.random.native_probability((services.random.native_int(0, H.round_half_away((((1 + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) * 4) + (H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") * 12))))), (1000))) == true
    end

    eoc_psionics_nether_area_attention_check = function(ctx)
    if H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and services.random.native_probability((services.random.native_int(0, H.round_half_away((((1 + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) * 4) + (H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") * 12))))), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("The hairs stand up on the back of your neck.  You have a strong feeling that you're being watched.")), "bad")
        H.eoc_add_effect(H.u(ctx), "psi_nether_attention", 604800, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_observed_rate_limiter", ((3600 - (H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * services.random.native_float(10, 200))) - (H.creature_effect_intensity(H.u(ctx), "psi_nether_attention") * services.random.native_float(10, 200))), nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_PSIONICS_NETHER_AREA_ATTENTION_CHECK"] = eoc_psionics_nether_area_attention_check

    COND["EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") < 15
    end

    EOC["EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") < 15 then
        eoc_perk_burning_bright_raise_attunement(H.sub_ctx(ctx))
        eoc_psionics_gain_nether_attunement_torrential_maintenance(H.sub_ctx(ctx))
        H.run_eoc("EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD_CHECKER_MAINTENANCE", ctx, nil, nil, nil)
        return true
    else
        eoc_perk_burning_bright_raise_attunement(H.sub_ctx(ctx))
        eoc_psionics_gain_nether_attunement_torrential_maintenance(H.sub_ctx(ctx))
        H.run_eoc("EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD_CHECKER_MAINTENANCE", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_CONCENTRATION_CHECK_FOR_NETHER_ATTUNEMENT_BACKLASH"] = function(ctx)
        return ((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1) and services.random.native_probability((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * H._jm_concentration_nether_attunement_influences(ctx)), (2500))) == true
    end

    EOC["EOC_CONCENTRATION_CHECK_FOR_NETHER_ATTUNEMENT_BACKLASH"] = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15) and (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") >= 1) and services.random.native_probability((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * H._jm_concentration_nether_attunement_influences(ctx)), (2500)) then
        services.messages.add(ctx:expand_text(services.translate("Your concentration wavers for just a moment.")), "bad")
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_DRAIN_EFFECT_CHECK_EXTRA_ATTUNEMENT"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15
    end

    EOC["EOC_DRAIN_EFFECT_CHECK_EXTRA_ATTUNEMENT"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15 then
        if services.random.native_probability((((((H.clamp_num((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 75), 0, 75) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2) - 150), 0, 145)) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 3) - 225), 0, 75)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 20) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("You feel a strange tingling sensation.")), "mixed")
            do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (services.random.native_int(0, H.round_half_away(5)) + 2); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_DRAIN_EFFECT_CHECK_HEADACHE"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15
    end

    EOC["EOC_DRAIN_EFFECT_CHECK_HEADACHE"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15 then
        if services.random.native_probability((((H.clamp_num((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 60), 0, 100) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 160) * 2.5), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 5), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("Your head begins to throb.")), "bad")
            H.eoc_add_effect(H.u(ctx), "psionic_overload", (30 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_DRAIN_EFFECT_CHECK_HEALTH_CHANGE"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 25
    end

    EOC["EOC_DRAIN_EFFECT_CHECK_HEALTH_CHANGE"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 25 then
        if services.random.native_probability(((((H.clamp_num((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 70), 0, 50) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 120) * 2), 0, 310)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 15) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            if services.random.native_int(0, H.round_half_away(2)) >= 2 then
                H.set_char_health(H.u(ctx), (services.random.native_int(0, H.round_half_away(25)) + 5), "+=")
                services.messages.add(ctx:expand_text(services.translate("You feel filled with vigor.")), "good")
            else
                H.set_char_health(H.u(ctx), (services.random.native_int(0, H.round_half_away(25)) + 5), "-=")
                services.messages.add(ctx:expand_text(services.translate("You feel drained of vitality.")), "bad")
            end
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_DRAIN_EFFECT_CHECK_NOSEBLEED"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 25
    end

    EOC["EOC_DRAIN_EFFECT_CHECK_NOSEBLEED"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 25 then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 60) * 1.25), 0, 112.5) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 150) * 2.5), 0, 372.5)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 10) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("Blood drips from your nose.")), "bad")
            H.eoc_add_effect(H.u(ctx), "bleed", 300, "head", 1, nil)
            H.set_char_hp(H.u(ctx), "head", 1, "-=")
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_DRAIN_EFFECT_CHECK_POWER_SURGE"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 85) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1)
    end

    EOC["EOC_DRAIN_EFFECT_CHECK_POWER_SURGE"] = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 85) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1) then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 120) * 2), 0, 120) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 180) * 3.5), 0, 250)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 15) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("You feel a surge of strength!")), "good")
            H.eoc_add_effect(H.u(ctx), "effect_nether_attunement_power_surge", (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * services.random.native_float(1, 10)), nil, nil, nil)
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_DRAIN_EFFECT_CHECK_SLEEPINESS"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 70
    end

    EOC["EOC_DRAIN_EFFECT_CHECK_SLEEPINESS"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 70 then
        if services.random.native_probability((((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 1.5) - 125), 0, 75) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 175) * 4.5), 0, 225)) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 225) * 6.5), 0, 300)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 20) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("You feel a sudden wave of exhaustion and stifle a yawn.")), "bad")
            H.set_char_val_extra(H.u(ctx), "sleepiness", services.random.native_float(30, 90), "+=")
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_DRAIN_EFFECT_CHECK_STAMINA_LOSS"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 50
    end

    EOC["EOC_DRAIN_EFFECT_CHECK_STAMINA_LOSS"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 50 then
        if services.random.native_probability((((((H.clamp_num((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 100), 0, 60) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 160) * 2), 0, 80)) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 200) * 3), 0, 150)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 20) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("You feel a sudden wave of fatigue.")), "bad")
            H.set_char_val_extra(H.u(ctx), "stamina", services.random.native_float(3000, 9000), "-=")
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_DRAIN_EFFECT_CHECK_WEAKNESS"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 100
    end

    EOC["EOC_DRAIN_EFFECT_CHECK_WEAKNESS"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 100 then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 150) * 2), 0, 140) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 220) * 5), 0, 300)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 20) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("Your muscles tremble and weaken.")), "bad")
            H.eoc_add_effect(H.u(ctx), "effect_biokin_overload", (30 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_ATTENUATION"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 125) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_ATTENUATION"] = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 125) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1) then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 160) * 1.5), 0, 75) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 210) * 3.5), 0, 300)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 40) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("The flow of Netherum energy resists your control.")), "bad")
            H.eoc_add_effect(H.u(ctx), "effect_nether_attunement_attenuation", (30 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_ATTUNEMENT_RAISING_EFFECT"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 70
    end

    EOC["EOC_NETHER_EFFECT_CHECK_ATTUNEMENT_RAISING_EFFECT"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 70 then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 90) * 1.5), 0, 127.5) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 175) * 3), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 30) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("You feel a strange tingling sensation that does not go away.")), "mixed")
            H.eoc_add_effect(H.u(ctx), "effect_nether_attunement_raiser", (600 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_BREATHING"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 100
    end

    EOC["EOC_NETHER_EFFECT_CHECK_BREATHING"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 100 then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 150) * 1.5), 0, 105) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 220) * 4), 0, 300)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 30) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("You gasp and your breath gives out.")), "bad")
            H.eoc_add_effect(H.u(ctx), "effect_psi_reduced_breathing", (30 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_COLD_WIND"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15
    end

    EOC["EOC_NETHER_EFFECT_CHECK_COLD_WIND"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15 then
        if services.random.native_probability(((((H.clamp_num((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 50), 0, 80) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 130) * 2.5), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 30) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("The temperature suddenly drops!")), "bad")
            H.eoc_cast_spell(H.u(ctx), "nether_attunement_cold_chill", false, { hit_self = true })
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_EXTRA_KCAL"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 110
    end

    EOC["EOC_NETHER_EFFECT_CHECK_EXTRA_KCAL"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 110 then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 150) * 2), 0, 60) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 180) * 4), 0, 300)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 40) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, your stomach rumbles!")), "bad")
            H.eoc_add_effect(H.u(ctx), "effect_nether_attunement_extra_kcal", (7200 + services.random.native_int(0, H.round_half_away(86400))), nil, nil, nil)
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_FEEDBACK"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 100
    end

    EOC["EOC_NETHER_EFFECT_CHECK_FEEDBACK"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 100 then
        if services.random.native_probability((((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 135) * 1.5), 0, 60) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 175) * 2.5), 0, 87.5)) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 210) * 5), 0, 300)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 30) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("You feel a stabbing pain!")), "good")
            local _a12 = H.u(ctx)
            if _a12 then services.characters.adjust(_a12, { pain = math.floor((services.random.native_int(0, H.round_half_away(7)) + 3)) }) end
            H.eoc_add_effect(H.u(ctx), "effect_nether_attunement_feedback", (120 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_FORCE_WAVE"] = function(ctx)
        return ("TELEKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 125)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_FORCE_WAVE"] = function(ctx)
    if ("TELEKINETIC" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 125) then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 1.5) - 160), 0, 67.5) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 205) * 4.5), 0, 300)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 30) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("A soundless explosion hurls you off your feet.")), "bad")
            H.eoc_cast_spell(H.u(ctx), "nether_attunement_everyone_downed", false, { hit_self = true })
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_HALLUCINATIONS"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 125
    end

    EOC["EOC_NETHER_EFFECT_CHECK_HALLUCINATIONS"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 125 then
        if services.random.native_probability(((((H.clamp_num((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 160), 0, 50) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 210) * 3.5), 0, 160)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 10) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("You begin to feel a sudden sense of dread and paranoia!")), "bad")
            H.eoc_add_effect(H.u(ctx), "hallu", (90 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_MINDSHOCK_STUN"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 115) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_MINDSHOCK_STUN"] = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 115) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1) then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 150) * 2), 0, 60) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 180) * 3.5), 0, 300)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 30) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("Power floods into your mind, washing away all other thought!")), "bad")
            H.eoc_add_effect(H.u(ctx), "stunned", (2 + services.random.native_int(0, H.round_half_away((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 50)))), nil, nil, nil)
            H.eoc_add_effect(H.u(ctx), "psi_stunned", (2 + services.random.native_int(0, H.round_half_away((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 50)))), nil, nil, nil)
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_MUTATION"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 235
    end

    EOC["EOC_NETHER_EFFECT_CHECK_MUTATION"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 235 then
        if services.random.native_probability((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 235) * 2), 0, 30) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 30) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            eoc_nether_attunement_mutation_gainer(H.sub_ctx(ctx))
            services.messages.add(ctx:expand_text(services.translate("You feel an internal wrenching sensation.")), "bad")
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_NETHER_LIGHTNING"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 175) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_NETHER_LIGHTNING"] = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 175) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1) then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 200) * 2), 0, 50) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 225) * 4.5), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 30) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("Crackling energy erupts all around you!")), "bad")
            H.eoc_cast_spell(H.u(ctx), "nether_attunement_nether_lightning", false, nil)
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_NO_PSIONICS"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 150
    end

    EOC["EOC_NETHER_EFFECT_CHECK_NO_PSIONICS"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 150 then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 1.5) - 200), 0, 37.5) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 225) * 5), 0, 300)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 20) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("The flow of Nether energy is suddenly cut off!")), "bad")
            H.eoc_add_effect(H.u(ctx), "effect_psi_null_unbound", (180 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
            H.eoc_add_effect(H.u(ctx), "effect_psi_neutralized", 2, nil, nil, nil)
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_OBSERVED"] = function(ctx)
        return ((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 75) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1)) and (not (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1))
    end

    EOC["EOC_NETHER_EFFECT_CHECK_OBSERVED"] = function(ctx)
    if ((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 75) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1)) and (not (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1)) then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 130) * 1.5), 0, 90) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 190) * 3), 0, 250)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 20) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("You feel like you're being watched.")), "bad")
            H.set_var("context", nil, ctx, "duration", ((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * services.random.native_float(150, 600)) + 86400))
            if H.has_effect(H.u(ctx), "psi_nether_attention") then
                H.eoc_add_effect(H.u(ctx), "psi_nether_attention", ((ctx:get_number("duration") or 0) / 4), nil, nil, nil)
            else
                H.eoc_add_effect(H.u(ctx), "psi_nether_attention", (ctx:get_number("duration") or 0), nil, nil, nil)
            end
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_RIFT"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "psi_nether_attention")) or (H.has_effect(H.u(ctx), "effect_nether_attunement_raiser"))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 235)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_RIFT"] = function(ctx)
    if ((H.has_effect(H.u(ctx), "psi_nether_attention")) or (H.has_effect(H.u(ctx), "effect_nether_attunement_raiser"))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 235) then
        if services.random.native_probability((((H.clamp_num((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 235), 0, 15) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 20) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            do local _p, _g = (H.creature_snap(H.u(ctx)) or {}).position, H.safe_id('field', "fd_fatigue"); if _p and _g then services.gameplay.environment.add_field_area(_p, "fd_fatigue", { radius = 0, intensity = 3 }) end end
            services.messages.add(ctx:expand_text(services.translate("The air around you twists and warps in on itself.")), "bad")
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_TEMPORARY_TEAR_IN_REALITY"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 175) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_TEMPORARY_TEAR_IN_REALITY"] = function(ctx)
    if (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 175) or (H.char_has_trait(H.u(ctx), "PSI_TORRENTIAL_CHANNELING_active") == 1) then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 200) * 1), 0, 25) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 225) * 2), 0, 375)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 20) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            H.eoc_loc_var(H.u(ctx), ctx, "context", "loc", nil, nil, nil, { min_radius = 1, max_radius = 3 }, nil, false, true, {  }, {  })
            do local _p, _g = H.get_tripoint_var("context", nil, ctx, "loc"), H.safe_id('field', "fd_tear_in_reality_temporary"); if _p and _g then services.gameplay.environment.add_field_area(_p, "fd_tear_in_reality_temporary", { radius = 0, intensity = 3 }) end end
            services.messages.add(ctx:expand_text(services.translate("The nearby air cracks.")), "bad")
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_VOMIT"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 50
    end

    EOC["EOC_NETHER_EFFECT_CHECK_VOMIT"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 50 then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 80) * 1.25), 0, 87.5) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 150) * 2.5), 0, 300)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 20) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, your stomach churns!")), "bad")
            H.eoc_cast_spell(H.u(ctx), "nether_attunement_vomit", false, { hit_self = true })
        end
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES_CHECK_EXTENDED_2"] = function(ctx)
        return (services.random.native_probability((H.creature_effect_intensity(H.u(ctx), "effect_disease_psionic_drain")), (15))) == true
    end

    eoc_psionics_nether_attunement_consequences_check_extended_2 = function(ctx)
    if services.random.native_probability((H.creature_effect_intensity(H.u(ctx), "effect_disease_psionic_drain")), (15)) then
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES_CHECK_EXTENDED_2"] = eoc_psionics_nether_attunement_consequences_check_extended_2

    COND["EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "effect_noetic_resilience"))) and (not (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1))
    end

    EOC["EOC_PSIONICS_SET_NETHER_ATTUNEMENT_BOOST"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "effect_noetic_resilience"))) and (not (H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1)) then
        eoc_psionics_set_nether_attunement_boost_2(H.sub_ctx(ctx))
        return true
    else
        if H.has_effect(H.u(ctx), "effect_noetic_resilience") then
            H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.05)
        else
            do
                local switch_val = H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")
                if switch_val == 0 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 0.6)
                elseif switch_val == 15 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 0.75)
                elseif switch_val == 35 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 0.82)
                elseif switch_val == 55 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 0.9)
                elseif switch_val == 75 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 0.97)
                elseif switch_val == 95 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.04)
                elseif switch_val == 115 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.1)
                elseif switch_val == 135 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.18)
                elseif switch_val == 155 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.26)
                elseif switch_val == 175 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.35)
                elseif switch_val == 195 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.45)
                elseif switch_val == 215 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.6)
                elseif switch_val == 235 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 1.8)
                elseif switch_val == 245 then
                    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_power_scaling", 2)
                end
            end
        end
        return false
    end
    end

    COND["EOC_PSI_NETHER_ATTUNEMENT_PERIODIC_ADJUSTMENT"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC" }) and (not (H.has_effect(H.u(ctx), "effect_noetic_resilience")))
    end

    EOC["EOC_PSI_NETHER_ATTUNEMENT_PERIODIC_ADJUSTMENT"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "BIOKINETIC", "CLAIRSENTIENT", "ELECTROKINETIC", "PHOTOKINETIC", "PYROKINETIC", "TELEKINETIC", "TELEPATH", "TELEPORTER", "VITAKINETIC" }) and (not (H.has_effect(H.u(ctx), "effect_noetic_resilience"))) then
        eoc_psionics_set_nether_attunement_boost_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PSI_GAIN_NETHER_ATTUNEMENT_ACHIEVEMENT"] = function(ctx)
        return ("effect_disease_psionic_drain" == (H.var_str("context", nil, ctx, "effect", ""))) and ((H.char_snap(H.u(ctx)) or {}).avatar == true)
    end

    EOC["EOC_PSI_GAIN_NETHER_ATTUNEMENT_ACHIEVEMENT"] = function(ctx)
    if ("effect_disease_psionic_drain" == (H.var_str("context", nil, ctx, "effect", ""))) and ((H.char_snap(H.u(ctx)) or {}).avatar == true) then
        local _ach1 = H.safe_id("achievement", "mom_gain_any_nether_attunement")
        if _ach1 then services.achievements.complete(_ach1) end
        eoc_psi_gain_nether_attunement_achievement_further_checks(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD_CHECKER"] = function(ctx)
        return (services.random.native_probability((((H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) + H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value")) + (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") * 3)), (100))) == true
    end

    eoc_raise_attunement_above_threshold_checker = function(ctx)
    if services.random.native_probability((((H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) + H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value")) + (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") * 3)), (100)) then
        eoc_raise_attunement_below_threshold(H.sub_ctx(ctx))
        eoc_xe_raise_attunement_nether_sorcery_interaction(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_RAISE_ATTUNEMENT_ABOVE_THRESHOLD_CHECKER"] = eoc_raise_attunement_above_threshold_checker

    COND["EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD_CHECKER"] = function(ctx)
        return (services.random.native_probability((((H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) + (H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") / 3)) + (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") * 3)), (100))) == true
    end

    eoc_raise_attunement_below_threshold_checker = function(ctx)
    if services.random.native_probability((((H.var_num(H.u(ctx), "latest_channeled_power_difficulty") * H.var_num(H.u(ctx), "latest_channeled_power_difficulty")) + (H.var_num(H.u(ctx), "nether_conduit_repeated_channeling_value") / 3)) + (H.char_vitamin(H.u(ctx), "vitamin_maintained_powers") * 3)), (100)) then
        eoc_raise_attunement_below_threshold(H.sub_ctx(ctx))
        eoc_xe_raise_attunement_nether_sorcery_interaction(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_RAISE_ATTUNEMENT_BELOW_THRESHOLD_CHECKER"] = eoc_raise_attunement_below_threshold_checker

    COND["EOC_PSIONICS_NETHER_AREA_CHECK"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "effect_observed_rate_limiter"))) and H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx) or H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx))
    end

    EOC["EOC_PSIONICS_NETHER_AREA_CHECK"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "effect_observed_rate_limiter"))) and H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx) or H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)) then
        eoc_psionics_nether_area_attention_check(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES_CHECK_EXTENDED"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1
    end

    eoc_psionics_nether_attunement_consequences_check_extended = function(ctx)
    if H.char_has_trait(H.u(ctx), "PSI_EXTENDED_CHANNELING_active") == 1 then
        eoc_psionics_nether_attunement_consequences_check_extended_2(H.sub_ctx(ctx))
        return true
    else
        eoc_psionics_nether_attunement_consequences(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES_CHECK_EXTENDED"] = eoc_psionics_nether_attunement_consequences_check_extended

    COND["EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_SCALING_CHECK"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") < 15
    end

    eoc_psionics_gain_nether_attunement_scaling_check = function(ctx)
    if H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") < 15 then
        eoc_raise_attunement_below_threshold_checker(H.sub_ctx(ctx))
        return true
    else
        eoc_raise_attunement_above_threshold_checker(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_SCALING_CHECK"] = eoc_psionics_gain_nether_attunement_scaling_check

    COND["EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES_SETUP"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15)
    end

    EOC["EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES_SETUP"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 15) then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", (ctx:get_number("difficulty") or 0))
        eoc_psionics_nether_attunement_consequences_check_extended(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx)
    end

    EOC["EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) then
        if not (H.has_effect(H.u(ctx), "effect_no_nether_attunement_from_channel")) then
            H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", (ctx:get_number("difficulty") or 0))
            eoc_psionics_gain_nether_attunement_scaling_check(H.sub_ctx(ctx))
        end
        return true
    end
    return false
    end

end
