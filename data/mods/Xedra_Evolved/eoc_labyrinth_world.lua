-- Domain EOC handlers: Xedra_Evolved / eoc_labyrinth_world
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_anathema_check_for_later
    local eoc_anathema_check_for_start
    local eoc_xe_randenc
    local eoc_xe_cause_ominous_fog_weather_warning

    COND["EOC_ACTIVATE_ANATHEMA"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "BLOOD_DRINKER") == 1) and (H.global_var_num("Anathema_Activated") < 1)
    end

    EOC["EOC_ACTIVATE_ANATHEMA"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "BLOOD_DRINKER") == 1) and (H.global_var_num("Anathema_Activated") < 1) then
        H.set_var("global", nil, ctx, "Anathema_Ready", 1)
        H.set_var("global", nil, ctx, "Anathema_Activated", 1)
        return true
    end
    return false
    end

    COND["EOC_ANATHEMA_CHECK_FOR_LATER"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "effect_anathema_final_form"))) and (H.char_hp(H.u(ctx), "ALL", false) < 100)
    end

    eoc_anathema_check_for_later = function(ctx)
    if (not (H.has_effect(H.u(ctx), "effect_anathema_final_form"))) and (H.char_hp(H.u(ctx), "ALL", false) < 100) then
        H.eoc_cast_spell(H.u(ctx), "VAMPIRE_ANATHEMA_FINAL_FORM", false, nil)
        services.messages.add(ctx:expand_text(services.translate("The vampiric anathema accelerates to the point your eyes struggle to follow and heal their wounds as shadows surround their body!")), "bad")
        return true
    end
    return false
    end
    EOC["EOC_ANATHEMA_CHECK_FOR_LATER"] = eoc_anathema_check_for_later

    COND["EOC_ANATHEMA_CHECK_FOR_START"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "effect_anathema_battle_started"))) and (H.char_hp(H.u(ctx), "ALL", false) < 200)
    end

    eoc_anathema_check_for_start = function(ctx)
    if (not (H.has_effect(H.u(ctx), "effect_anathema_battle_started"))) and (H.char_hp(H.u(ctx), "ALL", false) < 200) then
        H.eoc_cast_spell(H.u(ctx), "VAMPIRE_ANATHEMA_STARTS_BATTLE", false, nil)
        services.messages.add(ctx:expand_text(services.translate("The vampiric anathema's movements are much quicker now!")), "bad")
        return true
    end
    return false
    end
    EOC["EOC_ANATHEMA_CHECK_FOR_START"] = eoc_anathema_check_for_start

    COND["EOC_ANATHEMA_WITHDRAWS_FOR_NOW"] = function(ctx)
        return ((H.mons_nearby(H.u(ctx), { "mon_vampire_anathema" }, 60, nil) > 0) and (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_1", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_2ndfloor_1", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_3rdfloor_1", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_roof_1", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_parking", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_basement", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_steeple", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_steeple_roof", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_SW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_SE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_SW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_SE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_SW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_SE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_SW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_SE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "synagogue", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "synagogue_roof", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "synagogue_upper_roof", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river_bank", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_center", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_ne", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_nw", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_se", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_sw", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_shore", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_surface", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_shore", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_bed", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_water_cube", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 3) end)()) or (not services.gameplay.environment.is_night()) or (H.mons_nearby(H.u(ctx), { "mon_vampire_anathema" }, 55, nil) == 0))) == true
    end

    EOC["EOC_ANATHEMA_WITHDRAWS_FOR_NOW"] = function(ctx)
    if (H.mons_nearby(H.u(ctx), { "mon_vampire_anathema" }, 60, nil) > 0) and (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_1", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_2ndfloor_1", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_3rdfloor_1", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_roof_1", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_parking", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_basement", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_steeple", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_steeple_roof", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_SW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_SE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_SW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_SE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_SW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_SE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_NW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_NE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_SW", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_SE", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "synagogue", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "synagogue_roof", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "synagogue_upper_roof", 5) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river_bank", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_center", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_ne", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_nw", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_se", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_sw", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_shore", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_surface", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_shore", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_bed", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_water_cube", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 3) end)()) or (not services.gameplay.environment.is_night()) or (H.mons_nearby(H.u(ctx), { "mon_vampire_anathema" }, 55, nil) == 0)) then
        H.set_var("global", nil, ctx, "Anathema_Ready", 1)
        H.eoc_add_effect(H.u(ctx), "blind_no_msg", 0, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("The Anathema vanishes in a fine mist")), "good")
        H.eoc_loc_var(H.u(ctx), ctx, "global", "Vampire_Anathema", nil, nil, { kind = "monster", id = H.safe_id("monster", "mon_vampire_anathema") }, { target_min_radius = 0, target_max_radius = 60 }, nil, false, true, {  }, {  })
        do local _vp = H.get_tripoint_var("global", nil, ctx, "Vampire_Anathema"); local _m = nil; if _vp then local _mr = services.monsters.nearby(_vp, 0, { H.safe_id("monster", "mon_vampire_anathema") }); _m = _mr.ok and _mr.value and _mr.value[1] or nil end; H.run_eoc("EOC_BANISH_TARGET_MONSTER", ctx, nil, nil, _m) end
        services.messages.add(ctx:expand_text(services.translate("…but they will come back.")), "bad")
        return true
    end
    return false
    end

    COND["EOC_BOOK_LIES_NIGHTMARES"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "xedra_knowing_lies") >= 500
    end

    EOC["EOC_BOOK_LIES_NIGHTMARES"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "xedra_knowing_lies") >= 500 then
        services.messages.add((services.snippets.native_random("nightmares_book_lies") or ''), "bad")
        H.set_var("global", nil, ctx, "morale_book_lies", ((-3) * H.char_skill(H.u(ctx), "deduction")))
        do local _g = H.safe_id('morale', "morale_book_lies"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(H.global_var_num("morale_book_lies")), math.floor(H.global_var_num("morale_book_lies")), { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(900) }) end end
        return true
    end
    return false
    end

    COND["EOC_DEVIL_TAIL_CONTINUE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "devil_tail") == 1) and (H.char_mana(H.u(ctx), "current") >= 100)
    end

    EOC["EOC_DEVIL_TAIL_CONTINUE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "devil_tail") == 1) and (H.char_mana(H.u(ctx), "current") >= 100) then
        local _a98 = H.u(ctx)
        if _a98 then services.spells.set_mana_raw(_a98, math.floor((H.char_mana(_a98, "current")) - (100))) end
        services.messages.add(ctx:expand_text(services.translate("Your devilish tail stretches and twists playfully.")), "good")
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "spell_devil_tail") + 1) * 900))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_DEVIL_TAIL_CONTINUE", nil) end end
        do local _a, _sp = H.u(ctx), "spell_devil_tail"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = ((((function() local _g = H.safe_id('spell', "spell_devil_tail"); return (_g and services.spells.experience_for_level(_g, math.floor((H.char_spell_level(H.u(ctx), "spell_devil_tail") + 1)))) or 0 end)()) - ((function() local _g = H.safe_id('spell', "spell_devil_tail"); return (_g and services.spells.experience_for_level(_g, math.floor(H.char_spell_level(H.u(ctx), "spell_devil_tail")))) or 0 end)())) / H._jm_spell_train_factor(ctx, 100)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        return true
    else
        H.lose_trait(H.u(ctx), "devil_tail")
        services.messages.add(ctx:expand_text(services.translate("Your devil tail fades away.")), "neutral")
        return false
    end
    end

    COND["EOC_ETHEREAL_WINGS_CONTINUE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "ethereal_wings") == 1) and (H.char_mana(H.u(ctx), "current") >= 200)
    end

    EOC["EOC_ETHEREAL_WINGS_CONTINUE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "ethereal_wings") == 1) and (H.char_mana(H.u(ctx), "current") >= 200) then
        local _a96 = H.u(ctx)
        if _a96 then services.spells.set_mana_raw(_a96, math.floor((H.char_mana(_a96, "current")) - (200))) end
        services.messages.add(ctx:expand_text(services.translate("The wings behind you grow slightly more transparent, but they quickly revert back to normal.")), "good")
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "spell_ethereal_wings") + 1) * 500))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ETHEREAL_WINGS_CONTINUE", nil) end end
        do local _a, _sp = H.u(ctx), "spell_ethereal_wings"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = ((((function() local _g = H.safe_id('spell', "spell_ethereal_wings"); return (_g and services.spells.experience_for_level(_g, math.floor((H.char_spell_level(H.u(ctx), "spell_ethereal_wings") + 1)))) or 0 end)()) - ((function() local _g = H.safe_id('spell', "spell_ethereal_wings"); return (_g and services.spells.experience_for_level(_g, math.floor(H.char_spell_level(H.u(ctx), "spell_ethereal_wings")))) or 0 end)())) / H._jm_spell_train_factor(ctx, 200)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        return true
    else
        H.lose_trait(H.u(ctx), "ethereal_wings")
        services.messages.add(ctx:expand_text(services.translate("The wings behind you fade out of existence.")), "neutral")
        return false
    end
    end

    COND["EOC_KARMA_ARMS_CONTINUE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "karma_arms") == 1) and (H.char_mana(H.u(ctx), "current") >= 200)
    end

    EOC["EOC_KARMA_ARMS_CONTINUE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "karma_arms") == 1) and (H.char_mana(H.u(ctx), "current") >= 200) then
        local _a97 = H.u(ctx)
        if _a97 then services.spells.set_mana_raw(_a97, math.floor((H.char_mana(_a97, "current")) - (200))) end
        services.messages.add(ctx:expand_text(services.translate("The floating arms behind you slightly flicker, but they soon resume their steady glow.")), "good")
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "spell_karma_arms") + 1) * 500))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_KARMA_ARMS_CONTINUE", nil) end end
        do local _a, _sp = H.u(ctx), "spell_karma_arms"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = ((((function() local _g = H.safe_id('spell', "spell_karma_arms"); return (_g and services.spells.experience_for_level(_g, math.floor((H.char_spell_level(H.u(ctx), "spell_karma_arms") + 1)))) or 0 end)()) - ((function() local _g = H.safe_id('spell', "spell_karma_arms"); return (_g and services.spells.experience_for_level(_g, math.floor(H.char_spell_level(H.u(ctx), "spell_karma_arms")))) or 0 end)())) / H._jm_spell_train_factor(ctx, 200)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        return true
    else
        H.lose_trait(H.u(ctx), "karma_arms")
        services.messages.add(ctx:expand_text(services.translate("The cyan arms grow dim and finally disappear.")), "neutral")
        return false
    end
    end

    COND["EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF"] = function(ctx)
        return (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "PORTAL_PROOF") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PORTAL_PROOF")).value == true)) and (not (H.char_has_flag(H.u(ctx), "MAGICAL_MIND_PROTECTION")))
    end

    EOC["EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF"] = function(ctx)
    if (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "PORTAL_PROOF") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "PORTAL_PROOF")).value == true)) and (not (H.char_has_flag(H.u(ctx), "MAGICAL_MIND_PROTECTION"))) then
        return true
    end
    return false
    end

    COND["EOC_STALKER_EYES_CONTINUE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "stalker_eyes") == 1) and (H.char_mana(H.u(ctx), "current") >= 200)
    end

    EOC["EOC_STALKER_EYES_CONTINUE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "stalker_eyes") == 1) and (H.char_mana(H.u(ctx), "current") >= 200) then
        local _a99 = H.u(ctx)
        if _a99 then services.spells.set_mana_raw(_a99, math.floor((H.char_mana(_a99, "current")) - (200))) end
        services.messages.add(ctx:expand_text(services.translate("Your sight darkens for a second, but it quickly turns back.")), "good")
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "spell_stalker_eyes") + 1) * 1300))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_STALKER_EYES_CONTINUE", nil) end end
        do local _a, _sp = H.u(ctx), "spell_stalker_eyes"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = ((((function() local _g = H.safe_id('spell', "spell_stalker_eyes"); return (_g and services.spells.experience_for_level(_g, math.floor((H.char_spell_level(H.u(ctx), "spell_stalker_eyes") + 1)))) or 0 end)()) - ((function() local _g = H.safe_id('spell', "spell_stalker_eyes"); return (_g and services.spells.experience_for_level(_g, math.floor(H.char_spell_level(H.u(ctx), "spell_stalker_eyes")))) or 0 end)())) / H._jm_spell_train_factor(ctx, 200)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        return true
    else
        H.lose_trait(H.u(ctx), "stalker_eyes")
        services.messages.add(ctx:expand_text(services.translate("The great new world visible to your eyes disappears.")), "neutral")
        return false
    end
    end

    EOC["EOC_THORNHOUND_DEATH"] = function(ctx)
    do local _p, _g = (H.creature_snap(H.npc(ctx)) or {}).position, H.safe_id('terrain_furniture_transform', "ter_arvore_summoned_brambles"); if _p and _g then services.world.transform_radius(_p, 2, _g, nil) end end
    return true
    end

    COND["EOC_XE_GETTING_HIT_WHILE_USING_ETHEREAL_WINGS"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "ethereal_wings") == 1
    end

    EOC["EOC_XE_GETTING_HIT_WHILE_USING_ETHEREAL_WINGS"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "ethereal_wings") == 1 then
        if not (services.random.native_probability((math.min(H.char_spell_level(H.u(ctx), "spell_ethereal_wings"), 40)), (50))) then
            H.lose_trait(H.u(ctx), "ethereal_wings")
            services.messages.add(ctx:expand_text(services.translate("The wings behind you fade out of existence!")), "bad")
        else
            services.messages.add(ctx:expand_text(services.translate("Your ethereal wings flicker out of existence for just a moment.")), "mixed")
        end
        return true
    end
    return false
    end

    COND["EOC_XE_GETTING_HIT_WHILE_USING_NETHER_SORCERY_WIND_DODGE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_xe_nether_sorcery_wind_dodge_shell")
    end

    EOC["EOC_XE_GETTING_HIT_WHILE_USING_NETHER_SORCERY_WIND_DODGE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_xe_nether_sorcery_wind_dodge_shell") then
        if services.random.native_probability((1), (4)) then
            do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_flying_polyp") or H.safe_id('monster_group', "mon_flying_polyp"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, max_radius = 3, lifespan = { minimum = services.time.duration_from_turns(2592000), maximum = services.time.duration_from_turns(5184000) } }); 
                if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("You hear a tuneless piping sound!")), 'warning') end
            end end
        end
        return true
    end
    return false
    end

    EOC["EOC_XE_KRECK_DEATH"] = function(ctx)
    H.eoc_loc_var(H.npc(ctx), ctx, "context", "death_loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
    if services.random.native_int(0, H.round_half_away(10)) >= 9 then
        do local _p = H.get_tripoint_var("context", nil, ctx, "death_loc"); local _g = H.safe_id('item', "kreck_loot_star_stone"); if _p and _g then services.world.spawn_item(_p, _g, 1) end end
    end
    if H.npc(ctx) then services.characters.emit(H.npc(ctx), "emit_kreck_death_stones", 1) end
    return true
    end

    COND["EOC_XE_NETHER_SORCERY_REQUIRES_UNLOCK_SETUP"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "XE_NETHER_SORCERY") == 1)
    end

    EOC["EOC_XE_NETHER_SORCERY_REQUIRES_UNLOCK_SETUP"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "XE_NETHER_SORCERY") == 1) then
        do local _g = H.safe_id('mutation', "XE_NO_NETHER_SORCERY"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["EOC_XE_NETHER_SORCERY_RESONANCE_CONSEQUENCES"] = function(ctx)
        return (services.gameplay.mods.is_loaded("mindovermatter") and ("XE_NETHER_SORCERY" == (H.var_str("context", nil, ctx, "school", "")))) == true
    end

    EOC["EOC_XE_NETHER_SORCERY_RESONANCE_CONSEQUENCES"] = function(ctx)
    if services.gameplay.mods.is_loaded("mindovermatter") and ("XE_NETHER_SORCERY" == (H.var_str("context", nil, ctx, "school", ""))) then
        H.set_var("context", nil, ctx, "consequence_duration", (((ctx:get_number("difficulty") or 0) * 25) * services.random.native_float(0.66, 1.33)))
        H.eoc_add_effect(H.u(ctx), "effect_xe_nether_resonance_consequences", (ctx:get_number("consequence_duration") or 0), nil, nil, nil)
        if services.random.native_probability((ctx:get_number("difficulty") or 0), (400)) then
            H.eoc_add_effect(H.u(ctx), "attention", (((ctx:get_number("difficulty") or 0) * 250) * services.random.native_float(0.66, 1.33)), nil, nil, nil)
        end
        if services.random.native_probability((ctx:get_number("difficulty") or 0), (1000)) then
            H.eoc_add_effect(H.u(ctx), "taint", (((ctx:get_number("difficulty") or 0) * 250) * services.random.native_float(0.66, 1.33)), nil, nil, nil)
        end
        if H.test_eoc("EOC_CONDITION_SPELLCASTING_FINISH_TRAIT_AND_SCHOOL_LIST", ctx) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") ~= 0) and services.random.native_probability((ctx:get_number("consequence_duration") or 0), (1000)) then
            do local _a, _v = H.u(ctx), "vitamin_psionic_drain"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (((ctx:get_number("difficulty") or 0) / 10) * services.random.native_float(0.66, 1.33)); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        end
        return true
    end
    return false
    end

    EOC["EOC_XE_NETHER_SORCERY_SUMMON_KRECK_PACK"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Call the hounds")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "summoning_loc") and 1 or 0)) then
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_xe_kreck_summoned") or H.safe_id('monster_group', "mon_xe_kreck_summoned"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(((H.char_spell_level(H.u(ctx), "xe_nether_sorcery_summon_kreck_pack") * 0.6) + 3)), max_radius = 3, lifespan = services.time.duration_from_turns(math.floor(((H.char_spell_level(H.u(ctx), "xe_nether_sorcery_summon_kreck_pack") * 680) + 6800))) }); 
            if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("With a baying sound, otherworldly shapes appear!")), 'warning') end
        end end
    else
        services.messages.add(ctx:expand_text(services.translate("Canceled.")), "neutral")
    end
    if ((((services.random.native_int(0, H.round_half_away(H.char_skill(H.u(ctx), "deduction"))) + services.random.native_int(0, H.round_half_away(H.char_spell_level(H.u(ctx), "xe_nether_sorcery_summon_kreck_pack")))) + services.random.native_int(0, H.round_half_away(8))) + services.random.native_int(0, H.round_half_away(8))) + (H.creature_effect_intensity(H.u(ctx), "effect_xe_nether_resonance_consequences") / 500)) > 11 then
        H.eoc_cast_spell(H.u(ctx), "xe_nether_sorcery_summoning_successful_control", false, { target = H.get_tripoint_var("context", nil, ctx, "summoning_loc") })
    else
        services.messages.add(ctx:expand_text(services.translate("The things you called up resist your attempt to control them!")), "bad")
    end
    return true
    end

    COND["EOC_XE_NETHER_SORCERY_WEARINESS_COST"] = function(ctx)
        return ("XE_NETHER_SORCERY" == (H.var_str("context", nil, ctx, "school", "")))
    end

    EOC["EOC_XE_NETHER_SORCERY_WEARINESS_COST"] = function(ctx)
    if "XE_NETHER_SORCERY" == (H.var_str("context", nil, ctx, "school", "")) then
        H.set_var("actor", H.u(ctx), ctx, "spell_weariness_cost", 0)
        H.set_var("actor", H.u(ctx), ctx, "spell_weariness_cost", ((6 * ((ctx:get_number("difficulty") or 0) * 0.4)) * math.max(((30 - H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", ""))) / 30), 0.5)))
        if (ctx:get_number("success") or 0) ~= H.global_var_num("false") then
            do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(H.var_num(H.u(ctx), "spell_weariness_cost") + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = H.var_num(H.u(ctx), "spell_weariness_cost"); local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
            do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(H.var_num(H.u(ctx), "spell_weariness_cost") + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = H.var_num(H.u(ctx), "spell_weariness_cost"); local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        else
            do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor((H.var_num(H.u(ctx), "spell_weariness_cost") / 2) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (H.var_num(H.u(ctx), "spell_weariness_cost") / 2); local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
            do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor((H.var_num(H.u(ctx), "spell_weariness_cost") / 2) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (H.var_num(H.u(ctx), "spell_weariness_cost") / 2); local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        end
        return true
    end
    return false
    end

    COND["EOC_XE_REMOVE_OMINOUS_FOG_WEATHER"] = function(ctx)
        return H.global_var_num("xe_weather_ominous_fog_active") == 1
    end

    EOC["EOC_XE_REMOVE_OMINOUS_FOG_WEATHER"] = function(ctx)
    if H.global_var_num("xe_weather_ominous_fog_active") == 1 then
        H.set_var("global", nil, ctx, "xe_weather_ominous_fog_active", 0)
        services.weather.request_update()
        if (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm"))) then
            services.messages.add(ctx:expand_text(services.translate("As quickly as it appeared, the strange fog blows away on the wind.  Things are back to normal, for now.")), "info")
        end
        return true
    end
    return false
    end

    COND["EOC_XE_RandEnc"] = function(ctx)
        return ((H.var_exists('context', nil, ctx, "map_update") and H.var_exists('context', nil, ctx, "omt") and H.var_exists('context', nil, ctx, "map_removal") and H.var_exists('context', nil, ctx, "chance") and H.var_exists('context', nil, ctx, "days_till_spawn")) and services.random.native_probability(1, (ctx:get_number("chance") or 0)) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), H.var_str("context", nil, ctx, "omt", ""), 30) end)()) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= (ctx:get_number("days_till_spawn") or 0)) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_xe_RandEnc"), 1) >= 86400) and (ctx:evaluate_conditional("random_enc_condition") == true)) == true
    end

    eoc_xe_randenc = function(ctx)
    if (H.var_exists('context', nil, ctx, "map_update") and H.var_exists('context', nil, ctx, "omt") and H.var_exists('context', nil, ctx, "map_removal") and H.var_exists('context', nil, ctx, "chance") and H.var_exists('context', nil, ctx, "days_till_spawn")) and services.random.native_probability(1, (ctx:get_number("chance") or 0)) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), H.var_str("context", nil, ctx, "omt", ""), 30) end)()) and ((services.time.calendar().now.turns_since_cataclysm / 86400) >= (ctx:get_number("days_till_spawn") or 0)) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_xe_RandEnc"), 1) >= 86400) and (ctx:evaluate_conditional("random_enc_condition") == true) then
        services.messages.add(ctx:expand_text(services.translate("Xedra Evolved random encounter has met its conditions.")), "debug")
        H.eoc_loc_var(H.u(ctx), ctx, "global", "XE_randenc_loc", { terrain = H.var_str("context", nil, ctx, "omt", "") }, { z = 0, search_range = 30, min_distance = 3, random = true }, nil, nil, nil, false, true, {  }, {  })
        do local _p = H.get_tripoint_var("global", nil, ctx, "XE_randenc_loc"); if _p then local _omt = _p:project_to('omt'); local _om = H.var_str("context", nil, ctx, "omt", ""); local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ H.var_str("context", nil, ctx, "map_update", "") }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("actor", H.u(ctx), ctx, "timer_xe_RandEnc", services.turn())
        H.set_var("global", nil, ctx, "XE_RandEnc", 1)
        H.copy_var("context", nil, "omt", "global", nil, "XE_random_encounter_omt", ctx)
        H.copy_var("context", nil, "map_removal", "global", nil, "XE_random_encounter_map_remove", ctx)
        if ctx:evaluate_conditional("XE_random_enc_trigger_message_condition") == true then
            services.messages.add(ctx:expand_text(services.translate("<global_val:XE_RandEnc_Trigger_Message>")), "info")
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Xedra Evolved random encounter has not met its conditions.")), "debug")
        return false
    end
    end
    EOC["EOC_XE_RandEnc"] = eoc_xe_randenc

    EOC["EOC_XE_SHOGGOTH_DEATH"] = function(ctx)
    H.eoc_loc_var(H.npc(ctx), ctx, "context", "death_loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
    if H.npc(ctx) then services.characters.emit(H.npc(ctx), "emit_shoggoth_dissolution", 1) end
    return true
    end

    EOC["EOC_XE_TROLL_HITS_YOU_WITH_GIANT_CLUB"] = function(ctx)
    do
        local switch_val = H.char_val_extra(H.npc(ctx), "size")
        if switch_val == 1 then
            H.eoc_add_effect(H.npc(ctx), "downed", H.rand_int(2, 5), nil, nil, nil)
            H.eoc_add_effect(H.npc(ctx), "stunned", H.rand_int(2, 5), nil, nil, nil)
        elseif switch_val == 2 then
            H.eoc_add_effect(H.npc(ctx), "downed", H.rand_int(2, 4), nil, nil, nil)
            if services.random.native_int(0, H.round_half_away(4)) >= 1 then
                H.eoc_add_effect(H.npc(ctx), "stunned", H.rand_int(1, 4), nil, nil, nil)
            end
        elseif switch_val == 3 then
            if services.random.native_int(0, H.round_half_away(2)) >= 1 then
                H.eoc_add_effect(H.npc(ctx), "downed", H.rand_int(1, 4), nil, nil, nil)
            end
            if services.random.native_int(0, H.round_half_away(4)) >= 2 then
                H.eoc_add_effect(H.npc(ctx), "stunned", H.rand_int(1, 3), nil, nil, nil)
            end
        elseif switch_val == 4 then
            if services.random.native_int(0, H.round_half_away(2)) >= 2 then
                H.eoc_add_effect(H.npc(ctx), "downed", H.rand_int(1, 3), nil, nil, nil)
            end
            if services.random.native_int(0, H.round_half_away(4)) >= 3 then
                H.eoc_add_effect(H.npc(ctx), "stunned", H.rand_int(1, 2), nil, nil, nil)
            end
        elseif switch_val == 5 then
            if services.random.native_int(0, H.round_half_away(4)) >= 4 then
                H.eoc_add_effect(H.npc(ctx), "stunned", H.rand_int(1, 2), nil, nil, nil)
            end
        end
    end
    return true
    end

    COND["EOC_Xedra_Evolved_RandEnc_remove"] = function(ctx)
        return (H.time_since(H.var_num_opt(H.u(ctx), "timer_xe_RandEnc"), 1) > 7200) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), H.var_str("global", nil, ctx, "XE_random_encounter_omt", ""), 2) end)())) and (H.global_var_num("XE_RandEnc") == 1)
    end

    EOC["EOC_Xedra_Evolved_RandEnc_remove"] = function(ctx)
    if (H.time_since(H.var_num_opt(H.u(ctx), "timer_xe_RandEnc"), 1) > 7200) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), H.var_str("global", nil, ctx, "XE_random_encounter_omt", ""), 2) end)())) and (H.global_var_num("XE_RandEnc") == 1) then
        services.messages.add(ctx:expand_text(services.translate("Current random encounter is being removed.")), "debug")
        do local _p = H.get_tripoint_var("global", nil, ctx, "XE_randenc_loc"); if _p then local _omt = _p:project_to('omt'); local _om = H.var_str("global", nil, ctx, "XE_random_encounter_omt", ""); local _sp = nil; if _om and _om ~= '' then local opts = _sp and { special = H.safe_id('overmap_special', _sp) } or nil; _omt = services.overmap.find_target(_omt, _om, opts) end; if _omt then local _tr = services.overmap.tile_token(_omt); local _dl = nil; if _tr.ok and _tr.value then for _, _uid in ipairs({ H.var_str("global", nil, ctx, "XE_random_encounter_map_remove", "") }) do local _ug = H.safe_id('update_mapgen', _uid); if _ug then local _ur = services.mapgen.update_token(_ug); if _ur.ok and _ur.value then if _dl then services.mapgen.schedule_update(_tr.value, _ur.value, services.time.duration_from_turns(math.max(1, math.floor(_dl)))) else services.mapgen.run_update(_tr.value, _ur.value) end end end end end end end end
        H.set_var("global", nil, ctx, "XE_RandEnc", 0)
        return true
    end
    return false
    end

    EOC["EOC_YUGG_DEATH"] = function(ctx)
    H.eoc_loc_var(H.npc(ctx), ctx, "context", "death_loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
    do
        local switch_val = services.random.native_int(0, H.round_half_away(4))
        if switch_val == 0 then
            do local _p = H.get_tripoint_var("context", nil, ctx, "death_loc"); local _g = H.safe_id('item', "black_glass_shard"); if _p and _g then services.world.spawn_item(_p, _g, math.floor(services.random.native_int(750, 2250))) end end
            if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
                services.messages.add(ctx:expand_text(services.translate("As it stops moving, the creature quickly begins to darken and turn translucent, shattering like glass soon after.")), "info")
            end
        elseif switch_val == 1 then
            do local _p = H.get_tripoint_var("context", nil, ctx, "death_loc"); local _g = H.safe_id('item', "corpse_yugg_rubber"); if _p and _g then services.world.spawn_item(_p, _g, 1) end end
            if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
                services.messages.add(ctx:expand_text(services.translate("As it stops moving, the creature's skin turns darker and it falls limp like a pool noodle.")), "info")
            end
        elseif switch_val == 2 then
            do local _p = H.get_tripoint_var("context", nil, ctx, "death_loc"); local _g = H.safe_id('item', "corpse_yugg_mutflesh"); if _p and _g then services.world.spawn_item(_p, _g, 1) end end
            if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
                services.messages.add(ctx:expand_text(services.translate("As it stops moving, the creature seems to lose all detail and falls limply on the ground with a wet thud.")), "info")
            end
        elseif switch_val == 3 then
            do local _p = H.get_tripoint_var("context", nil, ctx, "death_loc"); local _g = H.safe_id('item', "corpse_yugg_jade"); if _p and _g then services.world.spawn_item(_p, _g, 1) end end
            do local _p = H.get_tripoint_var("context", nil, ctx, "death_loc"); local _g = H.safe_id('item', "corpse_yugg_jade_fragments"); if _p and _g then services.world.spawn_item(_p, _g, math.floor(services.random.native_int(1, 4))) end end
            if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
                services.messages.add(ctx:expand_text(services.translate("As it stops moving, the creature seems to stiffen as it skins seems to harden and take a form not dissimilar to stone.")), "info")
            end
        elseif switch_val == 4 then
            if H.npc(ctx) then services.characters.emit(H.npc(ctx), "emit_fog_plume", 1) end
            if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
                services.messages.add(ctx:expand_text(services.translate("As it falls to the ground, strands of fog seem to tear away from the corpse.  The giant worm dissolves in the air in front of your eyes.")), "info")
            end
        end
    end
    return true
    end

    COND["EOC_discover_jotunn"] = function(ctx)
        return (H.mons_nearby(H.u(ctx), { "mon_exodii_quad_jotunn" }, 60, nil) >= 1) and (not (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_exodii_seen_jotunn") and 1 or 0))))
    end

    EOC["EOC_discover_jotunn"] = function(ctx)
    if (H.mons_nearby(H.u(ctx), { "mon_exodii_quad_jotunn" }, 60, nil) >= 1) and (not (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "dialogue_exodii_seen_jotunn") and 1 or 0)))) then
        H.set_var("actor", H.u(ctx), ctx, "dialogue_exodii_seen_jotunn", "yes")
        return true
    end
    return false
    end

    COND["xe_book_lies_carried"] = function(ctx)
        return H.char_has_items(H.u(ctx), "book_deduction_lies", 1, 0)
    end

    EOC["xe_book_lies_carried"] = function(ctx)
    if H.char_has_items(H.u(ctx), "book_deduction_lies", 1, 0) then
        H.set_var("global", nil, ctx, "morale_book_lies", ((-3) * H.char_skill(H.u(ctx), "deduction")))
        do local _g = H.safe_id('morale', "morale_book_lies"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(H.global_var_num("morale_book_lies")), math.floor(H.global_var_num("morale_book_lies")), { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(900) }) end end
        services.messages.add((services.snippets.native_random("XE_BOOK_LIES_CARRIED") or ''), "neutral")
        return true
    end
    return false
    end

    COND["xe_book_lies_carried_no_tick_down"] = function(ctx)
        return H.char_has_items(H.u(ctx), "book_deduction_lies", 1, 0)
    end

    EOC["xe_book_lies_carried_no_tick_down"] = function(ctx)
    if H.char_has_items(H.u(ctx), "book_deduction_lies", 1, 0) then
        do local _a, _v = H.u(ctx), "xedra_knowing_lies"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["xe_day_messages"] = function(ctx)
        return (services.random.native_probability(1, (6)) and (not services.gameplay.environment.is_night()) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and ((services.weather.current().weather and services.weather.current().weather.value) == "clear") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) == true
    end

    EOC["xe_day_messages"] = function(ctx)
    if services.random.native_probability(1, (6)) and (not services.gameplay.environment.is_night()) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and ((services.weather.current().weather and services.weather.current().weather.value) == "clear") and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        services.messages.add((services.snippets.native_random("XE_DAY_MESSAGES_1") or ''), "neutral")
        return true
    end
    return false
    end

    COND["xe_night_messages"] = function(ctx)
        return (services.random.native_probability(1, (6)) and (not (not services.gameplay.environment.is_night())) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) == true
    end

    EOC["xe_night_messages"] = function(ctx)
    if services.random.native_probability(1, (6)) and (not (not services.gameplay.environment.is_night())) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        if ((services.weather.current().weather and services.weather.current().weather.value) == "clear") or ((services.weather.current().weather and services.weather.current().weather.value) == "sunny") then
            services.messages.add((services.snippets.native_random("XE_NIGHT_MESSAGES_CLEAR_1") or ''), "neutral")
        else
            services.messages.add((services.snippets.native_random("XE_NIGHT_MESSAGES_CLOUDY_1") or ''), "neutral")
        end
        return true
    end
    return false
    end

    COND["xe_scraggy-boo_messages"] = function(ctx)
        return H.char_has_items(H.u(ctx), "book_teens_deduction", 1, 0)
    end

    EOC["xe_scraggy-boo_messages"] = function(ctx)
    if H.char_has_items(H.u(ctx), "book_teens_deduction", 1, 0) then
        services.messages.add((services.snippets.native_random("XE_SCRAGGY-BOO_MESSAGES_1") or ''), "neutral")
        return true
    end
    return false
    end

    EOC["EOC_ANATHEMA_BUFF_ON_HIT"] = function(ctx)
    eoc_anathema_check_for_start(H.sub_ctx(ctx))
    eoc_anathema_check_for_later(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_DEVIL_TAIL_INITIATE"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "devil_tail") == 1)
    end

    EOC["EOC_DEVIL_TAIL_INITIATE"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "devil_tail") == 1) then
        services.messages.add(ctx:expand_text(services.translate("You feel like your spine stretched enormously.")), "good")
        do local _g = H.safe_id('mutation', "devil_tail"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "spell_devil_tail") + 1) * 900))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_DEVIL_TAIL_CONTINUE", nil) end end
        return true
    else
        H.lose_trait(H.u(ctx), "devil_tail")
        services.messages.add(ctx:expand_text(services.translate("Your devil tail fades away.")), "neutral")
        return false
    end
    end

    COND["EOC_ETHEREAL_WINGS_INITIATE"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "ethereal_wings") == 1)
    end

    EOC["EOC_ETHEREAL_WINGS_INITIATE"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "ethereal_wings") == 1) then
        services.messages.add(ctx:expand_text(services.translate("<color_white>Ethereal</color> wings grow from your back.")), "good")
        do local _g = H.safe_id('mutation', "ethereal_wings"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "spell_ethereal_wings") + 1) * 500))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ETHEREAL_WINGS_CONTINUE", nil) end end
        return true
    else
        H.lose_trait(H.u(ctx), "ethereal_wings")
        services.messages.add(ctx:expand_text(services.translate("The wings behind you fade out of existence.")), "neutral")
        return false
    end
    end

    COND["EOC_KARMA_ARMS_INITIATE"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "karma_arms") == 1)
    end

    EOC["EOC_KARMA_ARMS_INITIATE"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "karma_arms") == 1) then
        services.messages.add(ctx:expand_text(services.translate("Ethereal, transparent arms appear behind your shoulders and <color_cyan>glow</color>.")), "good")
        do local _g = H.safe_id('mutation', "karma_arms"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "spell_karma_arms") + 1) * 500))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_KARMA_ARMS_CONTINUE", nil) end end
        return true
    else
        H.set_char_hp(H.u(ctx), "karma_arm_up_r", 150, "+=")
        H.set_char_hp(H.u(ctx), "karma_arm_up_l", 150, "+=")
        H.set_char_hp(H.u(ctx), "karma_arm_lw_r", 150, "+=")
        H.set_char_hp(H.u(ctx), "karma_arm_lw_l", 150, "+=")
        do local _eg = H.safe_id('effect', "bleed"); local _bp = ("karma_arm_up_r" ~= nil) and H.safe_id('body_part', "karma_arm_up_r") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "bleed"); local _bp = ("karma_arm_up_l" ~= nil) and H.safe_id('body_part', "karma_arm_up_l") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "bleed"); local _bp = ("karma_arm_lw_r" ~= nil) and H.safe_id('body_part', "karma_arm_lw_r") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "bleed"); local _bp = ("karma_arm_lw_l" ~= nil) and H.safe_id('body_part', "karma_arm_lw_l") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "infected"); local _bp = ("karma_arm_up_r" ~= nil) and H.safe_id('body_part', "karma_arm_up_r") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "infected"); local _bp = ("karma_arm_up_l" ~= nil) and H.safe_id('body_part', "karma_arm_up_l") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "infected"); local _bp = ("karma_arm_lw_r" ~= nil) and H.safe_id('body_part', "karma_arm_lw_r") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "infected"); local _bp = ("karma_arm_lw_l" ~= nil) and H.safe_id('body_part', "karma_arm_lw_l") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "bite"); local _bp = ("karma_arm_up_r" ~= nil) and H.safe_id('body_part', "karma_arm_up_r") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "bite"); local _bp = ("karma_arm_up_l" ~= nil) and H.safe_id('body_part', "karma_arm_up_l") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "bite"); local _bp = ("karma_arm_lw_r" ~= nil) and H.safe_id('body_part', "karma_arm_lw_r") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "bite"); local _bp = ("karma_arm_lw_l" ~= nil) and H.safe_id('body_part', "karma_arm_lw_l") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.lose_trait(H.u(ctx), "karma_arms")
        services.messages.add(ctx:expand_text(services.translate("The cyan arms grow dim and finally disappear.")), "neutral")
        return false
    end
    end

    COND["EOC_STALKER_EYES_INITIATE"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "stalker_eyes") == 1)
    end

    EOC["EOC_STALKER_EYES_INITIATE"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "stalker_eyes") == 1) then
        services.messages.add(ctx:expand_text(services.translate("Your vision grows dark for a moment, but a second later a whole new world is revealed under your eyes.")), "good")
        do local _g = H.safe_id('mutation', "stalker_eyes"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _t = math.max(1, math.floor(((H.char_spell_level(H.u(ctx), "spell_stalker_eyes") + 1) * 1300))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_STALKER_EYES_CONTINUE", nil) end end
        return true
    else
        H.lose_trait(H.u(ctx), "stalker_eyes")
        services.messages.add(ctx:expand_text(services.translate("The great new world visible to your eyes disappears.")), "neutral")
        return false
    end
    end

    COND["EOC_XE_CAUSE_OMINOUS_FOG_WEATHER"] = function(ctx)
        return not (((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm"))
    end

    EOC["EOC_XE_CAUSE_OMINOUS_FOG_WEATHER"] = function(ctx)
    if not (((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm")) then
        H.set_var("global", nil, ctx, "xe_weather_ominous_fog_active", 1)
        services.weather.request_update()
        if (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
            services.messages.add(ctx:expand_text(services.translate("The fog shrouds everything, muffling sounds and making it almost impossible to distinguish anything in the distance.  You have a bad feeling about this.")), "info")
        end
        do local _t = math.max(1, H.rand_int(43200, 259200)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_XE_REMOVE_OMINOUS_FOG_WEATHER", nil) end end
        return true
    end
    return false
    end

    COND["EOC_RandEnc_March_Lord_Hunting_Party"] = function(ctx)
        return H.global_var_num("XE_RandEnc") == 0
    end

    EOC["EOC_RandEnc_March_Lord_Hunting_Party"] = function(ctx)
    if H.global_var_num("XE_RandEnc") == 0 then
        ctx:set_conditional("random_enc_condition", ((not services.gameplay.environment.is_night()) and (services.gameplay.environment.dimension() == "default") and ((services.weather.current().weather and services.weather.current().weather.value) == "fog") and (0 == 1)))
        services.messages.add(ctx:expand_text(services.translate("Xedra Evolved March Lord hunt encounter has triggered!")), "debug")
        H.set_var("global", nil, ctx, "XE_RandEnc_Trigger_Message", services.translate("You hear a low horn-call somewhere out in the fog."))
        ctx:set_conditional("XE_random_enc_trigger_message_condition", (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0))
        eoc_xe_randenc(H.sub_ctx(ctx, { ["omt"] = "field", ["map_update"] = "nest_RandEnc_March_Lord_Hunting_Party", ["map_removal"] = "nest_RandEnc_March_Lord_Hunting_Party_remove", ["chance"] = 15, ["days_till_spawn"] = 0 }))
        return true
    end
    return false
    end

    COND["EOC_RandEnc_Roadstop_Jotunn"] = function(ctx)
        return H.global_var_num("XE_RandEnc") == 0
    end

    EOC["EOC_RandEnc_Roadstop_Jotunn"] = function(ctx)
    if H.global_var_num("XE_RandEnc") == 0 then
        ctx:set_conditional("random_enc_condition", ((services.gameplay.environment.dimension() == "default") and (not (services.time_snapshot().season_id == string.lower("winter")))))
        services.messages.add(ctx:expand_text(services.translate("Xedra Evolved Jotunn/Zebra encounter has triggered!")), "debug")
        H.set_var("global", nil, ctx, "XE_RandEnc_Trigger_Message", services.translate("You hear a sustained burst of gunfire somewhere in the distance."))
        ctx:set_conditional("XE_random_enc_trigger_message_condition", (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0))
        eoc_xe_randenc(H.sub_ctx(ctx, { ["omt"] = "s_gas_rural", ["map_update"] = "nest_RandEnc_ruralgas_jotunn", ["map_removal"] = "nest_RandEnc_jotunn_remove", ["chance"] = 10, ["days_till_spawn"] = 7 }))
        return true
    end
    return false
    end

    COND["EOC_RandEnc_XE_Wraiths_On_Dark_Nights"] = function(ctx)
        return H.global_var_num("XE_RandEnc") == 0
    end

    EOC["EOC_RandEnc_XE_Wraiths_On_Dark_Nights"] = function(ctx)
    if H.global_var_num("XE_RandEnc") == 0 then
        ctx:set_conditional("random_enc_condition", ((not (not services.gameplay.environment.is_night())) and ((H.moon_phase() == 0) or (H.moon_phase() == 1) or (H.moon_phase() == 7)) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "weather_light_drizzle")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "weather_drizzle")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "weather_rain")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "weather_rainstorm")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "weather_thunder")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "weather_lightning")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_light_drizzle")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_drizzle")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rain")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rainstorm")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_thunder")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_lightning"))))
        services.messages.add(ctx:expand_text(services.translate("Xedra Evolved wraiths encounter has triggered!")), "debug")
        H.set_var("global", nil, ctx, "XE_RandEnc_Trigger_Message", services.translate("A shadow seems to pass over the remnants of the moon."))
        ctx:set_conditional("XE_random_enc_trigger_message_condition", ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and ((H.moon_phase() == 1) or (H.moon_phase() == 7)) and (((services.weather.current().weather and services.weather.current().weather.value) == "sunny") or ((services.weather.current().weather and services.weather.current().weather.value) == "clear"))))
        do
            local switch_val = services.random.native_int(0, H.round_half_away(2))
            if switch_val == 0 then
                eoc_xe_randenc(H.sub_ctx(ctx, { ["omt"] = "field", ["map_update"] = "nest_RandEnc_XE_Wraiths_On_Dark_Nights", ["map_removal"] = "nest_RandEnc_XE_Wraiths_On_Dark_Nights_remove", ["chance"] = 15, ["days_till_spawn"] = 0 }))
            elseif switch_val == 1 then
                eoc_xe_randenc(H.sub_ctx(ctx, { ["omt"] = "forest", ["map_update"] = "nest_RandEnc_XE_Wraiths_On_Dark_Nights", ["map_removal"] = "nest_RandEnc_XE_Wraiths_On_Dark_Nights_remove", ["chance"] = 20, ["days_till_spawn"] = 0 }))
            elseif switch_val == 2 then
                eoc_xe_randenc(H.sub_ctx(ctx, { ["omt"] = "forest_water", ["map_update"] = "nest_RandEnc_XE_Wraiths_On_Dark_Nights", ["map_removal"] = "nest_RandEnc_XE_Wraiths_On_Dark_Nights_remove", ["chance"] = 20, ["days_till_spawn"] = 0 }))
            end
        end
        return true
    end
    return false
    end

    COND["EOC_XE_CAUSE_OMINOUS_FOG_WEATHER_WARNING"] = function(ctx)
        return not (((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm"))
    end

    eoc_xe_cause_ominous_fog_weather_warning = function(ctx)
    if not (((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "early_portal_storm")) then
        do local _t = math.max(1, H.rand_int(120, 300)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_XE_CAUSE_OMINOUS_FOG_WEATHER", nil) end end
        if (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
            ccb.presentation.notice(ctx:expand_text(services.translate("Out of nowhere, a thick fog begins to rise, blanketing the distance in an obscuring white shroud.")))
        end
        return true
    end
    return false
    end
    EOC["EOC_XE_CAUSE_OMINOUS_FOG_WEATHER_WARNING"] = eoc_xe_cause_ominous_fog_weather_warning

    COND["EOC_XE_OMINOUS_FOG_WEATHER"] = function(ctx)
        return ((H.global_var_num("xe_weather_ominous_fog_scenario") ~= 1) and (services.gameplay.environment.dimension() == "default") and services.random.native_probability((1), (5))) == true
    end

    EOC["EOC_XE_OMINOUS_FOG_WEATHER"] = function(ctx)
    if (H.global_var_num("xe_weather_ominous_fog_scenario") ~= 1) and (services.gameplay.environment.dimension() == "default") and services.random.native_probability((1), (5)) then
        eoc_xe_cause_ominous_fog_weather_warning(H.sub_ctx(ctx))
        return true
    end
    return false
    end

end
