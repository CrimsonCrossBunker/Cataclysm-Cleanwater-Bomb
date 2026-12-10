-- Domain EOC handlers: Xedra_Evolved / eoc_xedra_conditions
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_condition_check_arvore_is_in_forest_on_omt_enter_2
    local eoc_condition_check_homullus_in_civilization_on_omt_enter_2
    local eoc_condition_check_undine_near_water_on_omt_enter_2
    local eoc_holy_burn_check_remove
    local eoc_vast_water_check_remove
    local eoc_destiny_goblin_removal
    local eoc_destiny_goblin_spider
    local eoc_eggsac_remove_survivable_or_fatal
    local eoc_eggsac_survivable_or_fatal
    local eoc_manifest_destiny_goblin_complete
    local eoc_manifest_destiny_spider_complete
    local eoc_holy_burn_check_2
    local eoc_vast_water_burn_check_2

    EOC["DECREASE_BERSERKER"] = function(ctx)
    H.set_var("global", nil, ctx, "BERSERKER", math.max(0, (H.global_var_num("BERSERKER") - 1)))
    return true
    end

    COND["EOC_CONDITION_CHECK_ARVORE_IN_THE_FOREST"] = function(ctx)
        return H.var_num(H.u(ctx), "arvore_is_in_forest") == 1
    end

    EOC["EOC_CONDITION_CHECK_ARVORE_IN_THE_FOREST"] = function(ctx)
    if H.var_num(H.u(ctx), "arvore_is_in_forest") == 1 then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_CHECK_ARVORE_IN_THE_WILD"] = function(ctx)
        return H.var_num(H.u(ctx), "arvore_is_in_wilderness") == 1
    end

    EOC["EOC_CONDITION_CHECK_ARVORE_IN_THE_WILD"] = function(ctx)
    if H.var_num(H.u(ctx), "arvore_is_in_wilderness") == 1 then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_CHECK_ARVORE_IS_IN_FOREST_ON_OMT_ENTER_2"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "forest") or H.char_at_om_location(H.u(ctx), "forest_thick") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_NW") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_NE") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_SW") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_SE") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z0_nw", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z0_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z1_nw", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z1_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z2_nw", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z2_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z3_06", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z3_11", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z4_06", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z4_11", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z5_06", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z5_11", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z6_nw", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z6_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z6_n2", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z6_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z7_nw", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z7_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_crown_06", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_crown_11", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_crown_top_01", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_crown_top_04", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_roots", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_roots_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_roots_nw", 2) end)())) == true
    end

    eoc_condition_check_arvore_is_in_forest_on_omt_enter_2 = function(ctx)
    if H.char_at_om_location(H.u(ctx), "forest") or H.char_at_om_location(H.u(ctx), "forest_thick") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_NW") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_NE") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_SW") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_SE") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z0_nw", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z0_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z1_nw", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z1_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z2_nw", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z2_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z3_06", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z3_11", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z4_06", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z4_11", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z5_06", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z5_11", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z6_nw", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z6_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z6_n2", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z6_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z7_nw", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_z7_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_crown_06", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_crown_11", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_crown_top_01", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_crown_top_04", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_roots", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_roots_se", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "great_tree_roots_nw", 2) end)()) then
        H.set_var("actor", H.u(ctx), ctx, "arvore_is_in_forest", 1)
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "arvore_is_in_forest", 0)
        return false
    end
    end
    EOC["EOC_CONDITION_CHECK_ARVORE_IS_IN_FOREST_ON_OMT_ENTER_2"] = eoc_condition_check_arvore_is_in_forest_on_omt_enter_2

    COND["EOC_CONDITION_CHECK_ARVORE_ON_NATURAL_TERRAIN"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SHRUB"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SHRUB") end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "YOUNG"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "YOUNG") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_barkfloor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_barkfloor_noroof" end)())) == true
    end

    EOC["EOC_CONDITION_CHECK_ARVORE_ON_NATURAL_TERRAIN"] = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SHRUB"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SHRUB") end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "YOUNG"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "YOUNG") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_barkfloor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_barkfloor_noroof" end)()) then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_CHECK_HOMULLUS_IN_CIVILIZATION_ON_OMT_ENTER_2"] = function(ctx)
        return (H.test_eoc("EOC_CONDITION_HOMULLUS_NEAR_FACTION", ctx) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "FACTION_CAMP_ANY", 2) end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "check_loc"); return p ~= nil and services.overmap.is_in_city(p) == true end)())) == true
    end

    eoc_condition_check_homullus_in_civilization_on_omt_enter_2 = function(ctx)
    if H.test_eoc("EOC_CONDITION_HOMULLUS_NEAR_FACTION", ctx) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "FACTION_CAMP_ANY", 2) end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "check_loc"); return p ~= nil and services.overmap.is_in_city(p) == true end)()) then
        H.set_var("actor", H.u(ctx), ctx, "homullus_is_in_civilization", 1)
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "homullus_is_in_civilization", 0)
        return false
    end
    end
    EOC["EOC_CONDITION_CHECK_HOMULLUS_IN_CIVILIZATION_ON_OMT_ENTER_2"] = eoc_condition_check_homullus_in_civilization_on_omt_enter_2

    COND["EOC_CONDITION_CHECK_HOMULLUS_NEAR_FACTION_ON_OMT_ENTER"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HOMULLUS") == 1) and H.test_eoc("EOC_CONDITION_HOMULLUS_NEAR_FACTION", ctx)
    end

    EOC["EOC_CONDITION_CHECK_HOMULLUS_NEAR_FACTION_ON_OMT_ENTER"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HOMULLUS") == 1) and H.test_eoc("EOC_CONDITION_HOMULLUS_NEAR_FACTION", ctx) then
        H.set_var("actor", H.u(ctx), ctx, "homullus_is_near_faction", 1)
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "homullus_is_near_faction", 0)
        return false
    end
    end

    COND["EOC_CONDITION_CHECK_IERDE_ON_NATURAL_EARTH_OR_UNDERGROUND"] = function(ctx)
        return ((((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-1)) or ((((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor_no_roof" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)())))) == true
    end

    EOC["EOC_CONDITION_CHECK_IERDE_ON_NATURAL_EARTH_OR_UNDERGROUND"] = function(ctx)
    if (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-1)) or ((((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor_no_roof" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)()))) then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_CHECK_UNDINE_IN_WATER"] = function(ctx)
        return ((H.u(ctx) ~= nil and services.characters.is_underwater(H.u(ctx)).value == true) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_dp" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_sh" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_dp" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_dp_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_dp_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_dp_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_hot" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_murky" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_sh_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_dp_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_sh_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_sh" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_moving_dp" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_moving_dp_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_sh_murky_underground" end)())) == true
    end

    EOC["EOC_CONDITION_CHECK_UNDINE_IN_WATER"] = function(ctx)
    if (H.u(ctx) ~= nil and services.characters.is_underwater(H.u(ctx)).value == true) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_dp" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_sh" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_dp" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_dp_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_dp_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_dp_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_hot" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_murky" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_sh_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_dp_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_sh_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_sh" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_moving_dp" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_moving_dp_underground" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_sh_murky_underground" end)()) then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_CHECK_UNDINE_NEAR_WATER_ON_OMT_ENTER_2"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river_bank", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_center", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_ne", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_nw", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_se", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_sw", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_shore", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_shore", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_bed", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_water_cube", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pond_field", 1) end)()) or H.char_at_om_location(H.u(ctx), "fishing_pond_0_0") or H.char_at_om_location(H.u(ctx), "fishing_pond_1_0") or H.char_at_om_location(H.u(ctx), "fishing_pond_0_1") or H.char_at_om_location(H.u(ctx), "fishing_pond_1_1") or H.char_at_om_location(H.u(ctx), "forest_water") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_NW") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_NE") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_SW") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_SE")) == true
    end

    eoc_condition_check_undine_near_water_on_omt_enter_2 = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river_bank", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_center", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_ne", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_nw", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_se", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_sw", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_shore", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_shore", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_bed", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_water_cube", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pond_field", 1) end)()) or H.char_at_om_location(H.u(ctx), "fishing_pond_0_0") or H.char_at_om_location(H.u(ctx), "fishing_pond_1_0") or H.char_at_om_location(H.u(ctx), "fishing_pond_0_1") or H.char_at_om_location(H.u(ctx), "fishing_pond_1_1") or H.char_at_om_location(H.u(ctx), "forest_water") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_NW") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_NE") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_SW") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_SE") then
        H.set_var("actor", H.u(ctx), ctx, "undine_is_connected_to_waters", 1)
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "undine_is_connected_to_waters", 0)
        return false
    end
    end
    EOC["EOC_CONDITION_CHECK_UNDINE_NEAR_WATER_ON_OMT_ENTER_2"] = eoc_condition_check_undine_near_water_on_omt_enter_2

    COND["EOC_CONDITION_SKY_ISLAND_ON_THE_ISLAND"] = function(ctx)
        return 1 == 0
    end

    EOC["EOC_CONDITION_SKY_ISLAND_ON_THE_ISLAND"] = function(ctx)
    if 1 == 0 then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_XE_SUNRISE_MORALE_OVERRIDES"] = function(ctx)
        return not (H.char_has_any_trait(H.u(ctx), { "VAMPIRE", "LILIN_TRAITS", "DHAMPIR_WEAKNESS_SUN_SENSITIVITY", "CHANGELING_COURT_WINTER" }))
    end

    EOC["EOC_CONDITION_XE_SUNRISE_MORALE_OVERRIDES"] = function(ctx)
    if not (H.char_has_any_trait(H.u(ctx), { "VAMPIRE", "LILIN_TRAITS", "DHAMPIR_WEAKNESS_SUN_SENSITIVITY", "CHANGELING_COURT_WINTER" })) then
        services.messages.add(ctx:expand_text(services.translate("You are ineligible for sunrises.")), "debug")
        return true
    end
    return false
    end

    COND["EOC_CONDITION_XE_SUNSET_MORALE_OVERRIDES"] = function(ctx)
        return not (H.char_has_any_trait(H.u(ctx), { "VAMPIRE", "LILIN_TRAITS" }))
    end

    EOC["EOC_CONDITION_XE_SUNSET_MORALE_OVERRIDES"] = function(ctx)
    if not (H.char_has_any_trait(H.u(ctx), { "VAMPIRE", "LILIN_TRAITS" })) then
        services.messages.add(ctx:expand_text(services.translate("You are ineligible for sunrises.")), "debug")
        return true
    end
    return false
    end

    COND["EOC_GRACKEN_CONVERT_RADS_TO_CALORIES"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "RADIOTROPHIC") == 1
    end

    EOC["EOC_GRACKEN_CONVERT_RADS_TO_CALORIES"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "RADIOTROPHIC") == 1 then
        if (((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 100 then
            do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(3 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 3; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
            H.set_char_val_extra(H.u(ctx), "rad", 1, "-=")
        end
        if ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) < 100) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) > 0) then
            do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(2 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 2; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
            H.set_char_val_extra(H.u(ctx), "rad", 1, "-=")
        end
        return true
    end
    return false
    end

    COND["EOC_HOLY_BURN_CHECK_REMOVE"] = function(ctx)
        return (H.creature_effect_intensity(H.u(ctx), "effect_holy_place_burn", "arm_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_holy_place_burn", "arm_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_holy_place_burn", "leg_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_holy_place_burn", "leg_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_holy_place_burn", "torso") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_holy_place_burn", "head") >= 1)
    end

    eoc_holy_burn_check_remove = function(ctx)
    if (H.creature_effect_intensity(H.u(ctx), "effect_holy_place_burn", "arm_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_holy_place_burn", "arm_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_holy_place_burn", "leg_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_holy_place_burn", "leg_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_holy_place_burn", "torso") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_holy_place_burn", "head") >= 1) then
        do local _eg = H.safe_id('effect', "effect_holy_place_burn"); local _bp = ("arm_l" ~= nil) and H.safe_id('body_part', "arm_l") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_holy_place_burn"); local _bp = ("arm_r" ~= nil) and H.safe_id('body_part', "arm_r") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_holy_place_burn"); local _bp = ("leg_l" ~= nil) and H.safe_id('body_part', "leg_l") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_holy_place_burn"); local _bp = ("leg_r" ~= nil) and H.safe_id('body_part', "leg_r") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_holy_place_burn"); local _bp = ("torso" ~= nil) and H.safe_id('body_part', "torso") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_holy_place_burn"); local _bp = ("head" ~= nil) and H.safe_id('body_part', "head") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("You are now far enough from the holy place.  You no longer feel like you're burning up.")), "good")
        return true
    end
    return false
    end
    EOC["EOC_HOLY_BURN_CHECK_REMOVE"] = eoc_holy_burn_check_remove

    COND["EOC_HOMULLUS_IN_CIVILIZATION_CHECKER_CONDITION"] = function(ctx)
        return H.var_num(H.u(ctx), "homullus_is_in_civilization") == 1
    end

    EOC["EOC_HOMULLUS_IN_CIVILIZATION_CHECKER_CONDITION"] = function(ctx)
    if H.var_num(H.u(ctx), "homullus_is_in_civilization") == 1 then
        return true
    end
    return false
    end

    EOC["EOC_HUNTER_DOCTOR_GIVE_CURE"] = function(ctx)
    H.eoc_spawn_item(H.u(ctx), "blood_treatment", 3, false, false, "bottle_plastic")
    return true
    end

    COND["EOC_MENTOR_VANISH"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "MENTOR_PEACE") == 1
    end

    EOC["EOC_MENTOR_VANISH"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "MENTOR_PEACE") == 1 then
        if H.u(ctx) then services.characters.die(H.u(ctx), { remove_corpse = true, suppress_message = true }) end
        services.messages.add(ctx:expand_text(services.translate("%1$s vanishes in a fine mist.")), "neutral")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You're not a mentor, so you're not supposed to see this.  Please open a GitHub bug report.")), "popup")
        return false
    end
    end

    EOC["EOC_MIGRATE_SPELL"] = function(ctx)
    local _a47 = H.u(ctx)
    local _sn48 = "summon_battery_gun"
    local _sg49 = (_sn48 ~= "") and H.safe_id("spell", _sn48) or nil
    if _a47 and _sg49 then services.spells.set_level(_a47, _sg49, -1) end
    local _a50 = H.u(ctx)
    local _sn51 = "summon_ray_gun"
    local _sg52 = (_sn51 ~= "") and H.safe_id("spell", _sn51) or nil
    if _a50 and _sg52 then services.spells.set_level(_a50, _sg52, -1) end
    local _a53 = H.u(ctx)
    local _sn54 = "summon_death_ray"
    local _sg55 = (_sn54 ~= "") and H.safe_id("spell", _sn54) or nil
    if _a53 and _sg55 then services.spells.set_level(_a53, _sg55, -1) end
    local _a56 = H.u(ctx)
    local _sn57 = "summon_mace_magic"
    local _sg58 = (_sn57 ~= "") and H.safe_id("spell", _sn57) or nil
    if _a56 and _sg58 then services.spells.set_level(_a56, _sg58, -1) end
    local _a59 = H.u(ctx)
    local _sn60 = "summon_bio_launcher"
    local _sg61 = (_sn60 ~= "") and H.safe_id("spell", _sn60) or nil
    if _a59 and _sg61 then services.spells.set_level(_a59, _sg61, -1) end
    local _a62 = H.u(ctx)
    local _sn63 = "summon_bio_warhead"
    local _sg64 = (_sn63 ~= "") and H.safe_id("spell", _sn63) or nil
    if _a62 and _sg64 then services.spells.set_level(_a62, _sg64, -1) end
    local _a65 = H.u(ctx)
    local _sn66 = "summon_rip_ticket"
    local _sg67 = (_sn66 ~= "") and H.safe_id("spell", _sn66) or nil
    if _a65 and _sg67 then services.spells.set_level(_a65, _sg67, -1) end
    local _a68 = H.u(ctx)
    local _sn69 = "summon_helmet_inventor"
    local _sg70 = (_sn69 ~= "") and H.safe_id("spell", _sn69) or nil
    if _a68 and _sg70 then services.spells.set_level(_a68, _sg70, -1) end
    local _a71 = H.u(ctx)
    local _sn72 = "summon_ion_gun"
    local _sg73 = (_sn72 ~= "") and H.safe_id("spell", _sn72) or nil
    if _a71 and _sg73 then services.spells.set_level(_a71, _sg73, -1) end
    local _a74 = H.u(ctx)
    local _sn75 = "spark_of_inspiration"
    local _sg76 = (_sn75 ~= "") and H.safe_id("spell", _sn75) or nil
    if _a74 and _sg76 then services.spells.set_level(_a74, _sg76, -1) end
    local _a77 = H.u(ctx)
    local _sn78 = "research_dreamdross"
    local _sg79 = (_sn78 ~= "") and H.safe_id("spell", _sn78) or nil
    if _a77 and _sg79 then services.spells.set_level(_a77, _sg79, -1) end
    local _a80 = H.u(ctx)
    local _sn81 = "forge_dreamdross"
    local _sg82 = (_sn81 ~= "") and H.safe_id("spell", _sn81) or nil
    if _a80 and _sg82 then services.spells.set_level(_a80, _sg82, -1) end
    return true
    end

    COND["EOC_NO_FUN_CHECK"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_NO_FUN") == 1) and (not (H.has_effect(H.u(ctx), "effect_drank_blood_recently")))
    end

    EOC["EOC_NO_FUN_CHECK"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_NO_FUN") == 1) and (not (H.has_effect(H.u(ctx), "effect_drank_blood_recently"))) then
        do local _g = H.safe_id('morale', "morale_vw_no_fun"); if H.u(ctx) and _g then services.morale.remove(H.u(ctx), _g) end end
        H.set_var("actor", H.u(ctx), ctx, "morale_vw_no_fun", (15 + H.char_val_extra(H.u(ctx), "morale")))
        do local _g = H.safe_id('morale', "morale_vw_no_fun"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor((H.var_num(H.u(ctx), "morale_vw_no_fun") * (-1))), math.floor((H.var_num(H.u(ctx), "morale_vw_no_fun") * (-1))), { duration = services.time.duration_from_turns(3600), decay_start = services.time.duration_from_turns(3600) }) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_ABSIT_INVIDIA_SALT"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_absit_invidia") == 1
    end

    EOC["EOC_PERK_ABSIT_INVIDIA_SALT"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_absit_invidia") == 1 then
        do local _eg = H.safe_id('effect', "effect_evil_eye"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("You toss the salt over your shoulder and mutter under your breath the words that you remember from your childhood.")), "mixed")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You toss the salt over your shoulder.  Hey, any luck you can get, right?")), "mixed")
        return false
    end
    end

    EOC["EOC_PERK_GRACKEN_FRIENDSHIP_AGGRESSION_ADJUSTMENT"] = function(ctx)
    H.set_char_val_extra(H.u(ctx), "anger", 9, "+=")
    return true
    end

    EOC["EOC_RETURN_SUMMONS"] = function(ctx)
    H.eoc_loc_var(H.npc(ctx), ctx, "context", "pos_nearby", nil, nil, nil, { min_radius = 1, max_radius = 7, passable_only = true }, nil, false, true, {  }, {  })
    H.teleport_to_var(ctx, "context", nil, "pos_nearby")
    return true
    end

    COND["EOC_SALAMANDER_NEAR_FIRE_CHECK_SPELLBOOK"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "SALAMANDER") == 1
    end

    EOC["EOC_SALAMANDER_NEAR_FIRE_CHECK_SPELLBOOK"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "SALAMANDER") == 1 then
        H.run_eoc("EOC_SALAMANDER_NEAR_FIRE_CHECK", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_VAST_WATER_CHECK_REMOVE"] = function(ctx)
        return (H.creature_effect_intensity(H.u(ctx), "effect_vast_water_burn", "arm_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_vast_water_burn", "arm_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_vast_water_burn", "leg_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_vast_water_burn", "leg_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_vast_water_burn", "torso") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_vast_water_burn", "head") >= 1)
    end

    eoc_vast_water_check_remove = function(ctx)
    if (H.creature_effect_intensity(H.u(ctx), "effect_vast_water_burn", "arm_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_vast_water_burn", "arm_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_vast_water_burn", "leg_l") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_vast_water_burn", "leg_r") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_vast_water_burn", "torso") >= 1) or (H.creature_effect_intensity(H.u(ctx), "effect_vast_water_burn", "head") >= 1) then
        do local _eg = H.safe_id('effect', "effect_vast_water_burn"); local _bp = ("arm_l" ~= nil) and H.safe_id('body_part', "arm_l") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_vast_water_burn"); local _bp = ("arm_r" ~= nil) and H.safe_id('body_part', "arm_r") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_vast_water_burn"); local _bp = ("leg_l" ~= nil) and H.safe_id('body_part', "leg_l") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_vast_water_burn"); local _bp = ("leg_r" ~= nil) and H.safe_id('body_part', "leg_r") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_vast_water_burn"); local _bp = ("torso" ~= nil) and H.safe_id('body_part', "torso") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_vast_water_burn"); local _bp = ("head" ~= nil) and H.safe_id('body_part', "head") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("You are now far enough from the vast water.  You no longer feel like you're melting.")), "good")
        return true
    end
    return false
    end
    EOC["EOC_VAST_WATER_CHECK_REMOVE"] = eoc_vast_water_check_remove

    COND["EOC_WAKE_UP_FROM_SLEEP_SHIELD"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_sleep_shield")
    end

    EOC["EOC_WAKE_UP_FROM_SLEEP_SHIELD"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_sleep_shield") then
        do local _eg = H.safe_id('effect', "effect_sleep_shield"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.teleport_to_var(ctx, "actor", H.u(ctx), "SLEEP_SHIELD_location", { force = true })
        return true
    end
    return false
    end

    COND["EOC_WANTS_TO_TALK"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).npc == true) and ("effect_wants_to_talk" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_WANTS_TO_TALK"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).npc == true) and ("effect_wants_to_talk" == (H.var_str("context", nil, ctx, "effect", ""))) then
        do local _eg = H.safe_id('effect', "effect_wants_to_talk"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        if not (H.char_has_trait(H.u(ctx), "FINAL_DISCUSSION") == 1) then
            do local _g = H.safe_id('mutation', "FINAL_DISCUSSION"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            if H.npc(ctx) then services.npcs.request_talk(H.npc(ctx)) end
        else
            do local _eg = H.safe_id('effect', "effect_wants_to_talk"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
            services.messages.add(ctx:expand_text(services.translate("You cannot lead this person to talk to you anymore.")), "neutral")
        end
        return true
    end
    return false
    end

    EOC["EOC_WINCH_INITIAL"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "winch_teleport", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
    services.messages.add(ctx:expand_text(services.translate("You draw coordinates in a constructed beam.")), "good")
    return true
    end

    COND["EOC_XEDRA_CHRONOMANCER_STABLE_TIMELOOP_GAIN_EFFECT"] = function(ctx)
        return ("effect_xedra_chronomancer_stable_timeloop" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_XEDRA_CHRONOMANCER_STABLE_TIMELOOP_GAIN_EFFECT"] = function(ctx)
    if "effect_xedra_chronomancer_stable_timeloop" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.run_eoc("EOC_XEDRA_TIME_SAVE_VARIABLES_DYNAMIC", ctx, { ["xedra_chronomancer_prefix"] = "stable_timeloop" }, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_XEDRA_CHRONOMANCER_STABLE_TIMELOOP_LOSE_EFFECT"] = function(ctx)
        return ("effect_xedra_chronomancer_stable_timeloop" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_XEDRA_CHRONOMANCER_STABLE_TIMELOOP_LOSE_EFFECT"] = function(ctx)
    if "effect_xedra_chronomancer_stable_timeloop" == (H.var_str("context", nil, ctx, "effect", "")) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Time rewinds!")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Time rewinds!")))
        H.run_eoc("EOC_XEDRA_TIME_LOAD_VARIABLES_DYNAMIC", ctx, { ["xedra_chronomancer_prefix"] = "stable_timeloop" }, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_XE_GOT_A_SPELL_LVL"] = function(ctx)
        return (services.random.native_probability(1, (16)) and (services.time.calendar().now.turns_since_cataclysm > 2)) == true
    end

    EOC["EOC_XE_GOT_A_SPELL_LVL"] = function(ctx)
    if services.random.native_probability(1, (16)) and (services.time.calendar().now.turns_since_cataclysm > 2) then
        if (H.char_has_trait(H.u(ctx), "EATER") == 1) and ("EATER" == (H.var_str("context", nil, ctx, "school", ""))) then
            H.set_var("global", nil, ctx, "xe_eater_leveling", (H.global_var_num("xe_eater_leveling")) + (1))
            services.messages.add(ctx:expand_text(services.translate("Got a new level for eater, xe_eater_leveling: <global_val:xe_eater_leveling>")), "debug")
        end
        if (H.char_has_trait(H.u(ctx), "DREAMER") == 1) and ("DREAMER" == (H.var_str("context", nil, ctx, "school", ""))) then
            H.set_var("global", nil, ctx, "xe_dreamer_leveling", (H.global_var_num("xe_dreamer_leveling")) + (1))
            services.messages.add(ctx:expand_text(services.translate("Got a new level for dreamer, xe_dreamer_leveling: <global_val:xe_dreamer_leveling>")), "debug")
        end
        return true
    end
    return false
    end

    EOC["EOC_XE_MAGIC_POTENTIAL_CONDUCTS"] = function(ctx)
    if (H.char_hp(H.u(ctx), "ALL", false) / 6) == (H.char_hp(H.u(ctx), "torso", true) / 2) then
        H.set_var("global", nil, ctx, "magic_potential", (H.global_var_num("magic_potential")) + (1))
        services.messages.add(ctx:expand_text(services.translate("Got magic potential from wounds, magic_potential: <global_val:magic_potential>")), "debug")
    end
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) > 250 then
        H.set_var("global", nil, ctx, "magic_potential", (H.global_var_num("magic_potential")) + (1))
        services.messages.add(ctx:expand_text(services.translate("Got magic potential from pain, magic_potential: <global_val:magic_potential>")), "debug")
    end
    if H.char_val_extra(H.u(ctx), "morale") < (-100) then
        H.set_var("global", nil, ctx, "magic_potential", (H.global_var_num("magic_potential")) + (1))
        services.messages.add(ctx:expand_text(services.translate("Got magic potential from depression, magic_potential: <global_val:magic_potential>")), "debug")
    end
    if (H.var_num(H.u(ctx), "counter_portal_storm_counter") > 0) and (H.global_var_num("magic_potential_from_ps") == 0) then
        H.set_var("global", nil, ctx, "magic_potential", (H.global_var_num("magic_potential")) + (1))
        H.set_var("global", nil, ctx, "magic_potential_from_ps", 1)
        services.messages.add(ctx:expand_text(services.translate("Got magic potential from witnessing the portal storm, magic_potential: <global_val:magic_potential>")), "debug")
    end
    if H.has_effect(H.u(ctx), "taint") then
        H.set_var("global", nil, ctx, "magic_potential", (H.global_var_num("magic_potential")) + (1))
        services.messages.add(ctx:expand_text(services.translate("Got magic potential from tainted mind, magic_potential: <global_val:magic_potential>")), "debug")
    end
    return true
    end

    EOC["EOC_XE_SI_PRE_TELEPORT_LOCATION_CHECKING"] = function(ctx)
    if ((H.char_at_om_location(H.u(ctx), "open_air") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_subcore", 1) end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 6)) or (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_core", 1) end)()) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 7)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 8)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 9)) then
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "XE_si_on_sky_island_location", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "started_teleport_on_island", 1)
    else
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "XE_si_on_ground_location", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "started_teleport_on_island", 0)
    end
    return true
    end

    EOC["EOC_XE_SI_PRE_TELEPORT_POST_TELEPORT_FOLLOWUP"] = function(ctx)
    H.teleport_to_var(ctx, "global", nil, "OM_HQ_origin", { force = true })
    ccb.presentation.notice(ctx:expand_text(services.translate("With an internal twist, you're suddenly back on the island.")))
    do local _eg = H.safe_id('effect', "warpsickness"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end

    COND["destiny_goblin_removal"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "THRESH_TROGLOBITE") == 1
    end

    eoc_destiny_goblin_removal = function(ctx)
    if H.char_has_trait(H.u(ctx), "THRESH_TROGLOBITE") == 1 then
        H.lose_trait(H.u(ctx), "MANIFESTED_DESTINY_GOBLIN")
        return true
    end
    return false
    end
    EOC["destiny_goblin_removal"] = eoc_destiny_goblin_removal

    COND["destiny_goblin_spider"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "THRESH_SPIDER") == 1
    end

    eoc_destiny_goblin_spider = function(ctx)
    if H.char_has_trait(H.u(ctx), "THRESH_SPIDER") == 1 then
        H.lose_trait(H.u(ctx), "MANIFESTED_DESTINY_SPIDER")
        return true
    end
    return false
    end
    EOC["destiny_goblin_spider"] = eoc_destiny_goblin_spider

    COND["eoc_eggsac_remove_survivable_or_fatal"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "EGGSAC_SURVIVABLE") == 1
    end

    eoc_eggsac_remove_survivable_or_fatal = function(ctx)
    if H.char_has_trait(H.u(ctx), "EGGSAC_SURVIVABLE") == 1 then
        do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "spider_emergence_weak", (cs and cs.kind == 'monster'), nil) end end
        H.lose_trait(H.u(ctx), "EGGSAC_SURVIVABLE")
        services.messages.add(ctx:expand_text(services.translate("Spiders erupt from your body!")), "bad")
        return true
    else
        do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "spider_emergence_strong", (cs and cs.kind == 'monster'), nil) end end
        H.lose_trait(H.u(ctx), "EGGSAC_FATAL")
        services.messages.add(ctx:expand_text(services.translate("Spiders erupt from your body!")), "bad")
        return false
    end
    end
    EOC["eoc_eggsac_remove_survivable_or_fatal"] = eoc_eggsac_remove_survivable_or_fatal

    COND["eoc_eggsac_survivable_or_fatal"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "EGGSAC_SURVIVABLE") == 1
    end

    eoc_eggsac_survivable_or_fatal = function(ctx)
    if H.char_has_trait(H.u(ctx), "EGGSAC_SURVIVABLE") == 1 then
        do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "spider_emergence_weak", (cs and cs.kind == 'monster'), nil) end end
        services.messages.add(ctx:expand_text(services.translate("Spiders erupt from your body!")), "bad")
        return true
    else
        do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "spider_emergence_strong", (cs and cs.kind == 'monster'), nil) end end
        services.messages.add(ctx:expand_text(services.translate("Spiders erupt from your body!")), "bad")
        return false
    end
    end
    EOC["eoc_eggsac_survivable_or_fatal"] = eoc_eggsac_survivable_or_fatal

    COND["eoc_poppy_intensity_changed"] = function(ctx)
        return (H.has_effect(H.u(ctx), "opiate_eff")) and (H.has_effect(H.u(ctx), "consumed_minoan_orchid"))
    end

    EOC["eoc_poppy_intensity_changed"] = function(ctx)
    if (H.has_effect(H.u(ctx), "opiate_eff")) and (H.has_effect(H.u(ctx), "consumed_minoan_orchid")) then
        H.eoc_add_effect(H.u(ctx), "minoan_orchid_effect", -1, nil, H.creature_effect_intensity(H.u(ctx), "opiate_eff"), nil)
        return true
    end
    return false
    end

    COND["magic_weather_lightning"] = function(ctx)
        return (((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_lightning") and services.random.native_probability(1, (600)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0)) == true
    end

    EOC["magic_weather_lightning"] = function(ctx)
    if ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_lightning") and services.random.native_probability(1, (600)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0) then
        services.messages.add(ctx:expand_text(services.translate("A flash of lightning illuminates your surroundings!")), "neutral")
        services.sound.play_if_audible("thunder_near", "environment", 80)
        services.weather.activate_lightning()
        services.weather.override_light(100, services.time.duration_from_turns(1), "")
        return true
    end
    return false
    end

    COND["magic_weather_thunder"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_thunder") or ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_lightning")) and services.random.native_probability(1, (50)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0)) == true
    end

    EOC["magic_weather_thunder"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_thunder") or ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_lightning")) and services.random.native_probability(1, (50)) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 0) then
        services.messages.add(ctx:expand_text(services.translate("You hear a distant rumble of thunder.")), "neutral")
        services.sound.play_from_outdoors("thunder_far", "environment", 80)
        return true
    end
    return false
    end

    COND["manifest_destiny_goblin_complete"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "THRESH_TROGLOBITE") == 1
    end

    eoc_manifest_destiny_goblin_complete = function(ctx)
    if H.char_has_trait(H.u(ctx), "THRESH_TROGLOBITE") == 1 then
        H.lose_trait(H.u(ctx), "MANIFEST_DESTINY_GOBLIN")
        do local _g = H.safe_id('mutation', "MANIFESTED_DESTINY_GOBLIN"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end
    EOC["manifest_destiny_goblin_complete"] = eoc_manifest_destiny_goblin_complete

    COND["manifest_destiny_spider_complete"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "THRESH_SPIDER") == 1
    end

    eoc_manifest_destiny_spider_complete = function(ctx)
    if H.char_has_trait(H.u(ctx), "THRESH_SPIDER") == 1 then
        H.lose_trait(H.u(ctx), "MANIFEST_DESTINY_SPIDER")
        do local _g = H.safe_id('mutation', "MANIFESTED_DESTINY_SPIDER"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end
    EOC["manifest_destiny_spider_complete"] = eoc_manifest_destiny_spider_complete

    EOC["xe_test_remove_category"] = function(ctx)
    do local _g = H.safe_id('mutation_category', "URSINE"); if H.u(ctx) and _g then services.mutations.remove_category(H.u(ctx), _g) end end
    return true
    end

    COND["EOC_CONDITION_CHECK_ARVORE_IS_IN_FOREST_ON_OMT_ENTER"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "ARVORE", "FALSE_ARVORE_HATRED", "FAE_ENMITY", "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT" })
    end

    EOC["EOC_CONDITION_CHECK_ARVORE_IS_IN_FOREST_ON_OMT_ENTER"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "ARVORE", "FALSE_ARVORE_HATRED", "FAE_ENMITY", "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT" }) then
        eoc_condition_check_arvore_is_in_forest_on_omt_enter_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_CONDITION_CHECK_HOMULLUS_IN_CIVILIZATION_ON_OMT_ENTER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "HOMULLUS") == 1
    end

    EOC["EOC_CONDITION_CHECK_HOMULLUS_IN_CIVILIZATION_ON_OMT_ENTER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "HOMULLUS") == 1 then
        H.eoc_loc_var(H.u(ctx), ctx, "context", "check_loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
        eoc_condition_check_homullus_in_civilization_on_omt_enter_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_CONDITION_CHECK_UNDINE_NEAR_WATER_ON_OMT_ENTER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "UNDINE") == 1
    end

    EOC["EOC_CONDITION_CHECK_UNDINE_NEAR_WATER_ON_OMT_ENTER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "UNDINE") == 1 then
        eoc_condition_check_undine_near_water_on_omt_enter_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_HOLY_BURN_CHECK_2"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_2ndfloor_1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_3rdfloor_1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_roof_1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_parking", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_basement", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_steeple", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_steeple_roof", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_SW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_SE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_SW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_SE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_SW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_SE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_SW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_SE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "synagogue", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "synagogue_roof", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "synagogue_upper_roof", 1) end)())) == true
    end

    eoc_holy_burn_check_2 = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_2ndfloor_1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_3rdfloor_1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "church_roof_1", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_parking", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_basement", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_steeple", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "rural_church_steeple_roof", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_7_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_6_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_5_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_4_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_SW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_3_SE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_SW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_2_SE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_SW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_1_SE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_NW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_NE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_SW", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cathedral_b_SE", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "synagogue", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "synagogue_roof", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "synagogue_upper_roof", 1) end)()) then
        H.eoc_add_effect(H.u(ctx), "effect_holy_place_burn", 100, "arm_l", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_holy_place_burn", 100, "arm_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_holy_place_burn", 100, "leg_l", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_holy_place_burn", 100, "leg_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_holy_place_burn", 100, "torso", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_holy_place_burn", 100, "head", nil, nil)
        services.messages.add(ctx:expand_text(services.translate("You are too close to a holy place!  You must flee its proximity immediately or you will die!")), "bad")
        return true
    else
        eoc_holy_burn_check_remove(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_HOLY_BURN_CHECK_2"] = eoc_holy_burn_check_2

    COND["EOC_VAST_WATER_BURN_CHECK_2"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river_bank", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_center", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_ne", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_nw", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_se", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_sw", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_shore", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_shore", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_bed", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_water_cube", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 1) end)())) == true
    end

    eoc_vast_water_burn_check_2 = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river_bank", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_center", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_ne", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_nw", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_se", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_sw", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_shore", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_shore", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_bed", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_water_cube", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 1) end)()) then
        H.eoc_add_effect(H.u(ctx), "effect_vast_water_burn", 100, "arm_l", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vast_water_burn", 100, "arm_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vast_water_burn", 100, "leg_l", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vast_water_burn", 100, "leg_r", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vast_water_burn", 100, "torso", nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_vast_water_burn", 100, "head", nil, nil)
        services.messages.add(ctx:expand_text(services.translate("You are too close to a vast body of water!  You must flee its proximity immediately or you will die!")), "bad")
        return true
    else
        eoc_vast_water_check_remove(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_VAST_WATER_BURN_CHECK_2"] = eoc_vast_water_burn_check_2

    COND["EOC_XE_SI_POST_TELEPORT_FOLLOWUP"] = function(ctx)
        return ((H.var_num(H.u(ctx), "started_teleport_on_island") == 0) and (((H.char_at_om_location(H.u(ctx), "open_air") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_subcore", 1) end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 6)) or (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_core", 1) end)()) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 7)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 8)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 9)))) == true
    end

    EOC["EOC_XE_SI_POST_TELEPORT_FOLLOWUP"] = function(ctx)
    if (H.var_num(H.u(ctx), "started_teleport_on_island") == 0) and (((H.char_at_om_location(H.u(ctx), "open_air") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_subcore", 1) end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 6)) or (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_core", 1) end)()) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 7)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 8)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 9))) then
        if H.char_has_trait(H.u(ctx), "awayfromhome") == 1 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "XE_si_on_ground_location", { force = true })
            ccb.presentation.notice(ctx:expand_text(services.translate("You briefly see the familiar sights of the floating island before you feel a wrenching sensation and you're suddenly back on the surface.  Whatever powers have put you in this situation must not be happy with you trying to circumvent the rules.")))
            H.set_var("global", nil, ctx, "timeawayfromhome", (H.global_var_num("timeawayfromhome")) + (1))
        end
        return true
    else
        if (H.var_num(H.u(ctx), "started_teleport_on_island") == 1) and (not (((H.char_at_om_location(H.u(ctx), "open_air") or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_subcore", 1) end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 6)) or (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "sky_island_core", 1) end)()) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 7)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 8)) or (H.char_at_om_location(H.u(ctx), "open_air") and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 9)))) then
            ccb.presentation.notice(ctx:expand_text(services.translate("As you come out of the darkness and the cold and see the surface, you feel a sudden wrenching sensation.  Pain washes over your entire body as your vision goes red, and the air burns as you take in a ragged breath.  The powers behind your situation are not happy at your attempt to circumvent their rules.")))
            H.eoc_add_effect(H.u(ctx), "warpsickness", -1, nil, 3, nil)
            do local _t = math.max(1, math.floor((180 * ((H.global_var_num("bonuspulses") > 0) and (H.global_var_num("bonuspulses") * 60) or (1))))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_XE_SI_PRE_TELEPORT_POST_TELEPORT_FOLLOWUP", nil) end end
        end
        return false
    end
    end

    COND["manifested_destiny_goblin"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "MANIFESTED_DESTINY_GOBLIN") == 1
    end

    EOC["manifested_destiny_goblin"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "MANIFESTED_DESTINY_GOBLIN") == 1 then
        do local _a, _v = H.u(ctx), "mutagen_troglobite"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (1750 + services.random.native_int(0, H.round_half_away(100))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (1750 + services.random.native_int(0, H.round_half_away(100))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        eoc_destiny_goblin_removal(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["manifested_destiny_spider"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "MANIFESTED_DESTINY_SPIDER") == 1
    end

    EOC["manifested_destiny_spider"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "MANIFESTED_DESTINY_SPIDER") == 1 then
        do local _a, _v = H.u(ctx), "mutagen_spider"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (1750 + services.random.native_int(0, H.round_half_away(100))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (1750 + services.random.native_int(0, H.round_half_away(100))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        eoc_destiny_goblin_spider(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["eggsac_remove"] = function(ctx)
    eoc_eggsac_remove_survivable_or_fatal(H.sub_ctx(ctx))
    return true
    end

    EOC["eggsac_mantain"] = function(ctx)
    eoc_eggsac_survivable_or_fatal(H.sub_ctx(ctx))
    return true
    end

    COND["manifest_destiny_goblin"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "MANIFEST_DESTINY_GOBLIN") == 1
    end

    EOC["manifest_destiny_goblin"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "MANIFEST_DESTINY_GOBLIN") == 1 then
        do local _a, _v = H.u(ctx), "mutagen_troglobite"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (750 + services.random.native_int(0, H.round_half_away(100))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (750 + services.random.native_int(0, H.round_half_away(100))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        eoc_manifest_destiny_goblin_complete(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["manifest_destiny_spider"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "MANIFEST_DESTINY_SPIDER") == 1
    end

    EOC["manifest_destiny_spider"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "MANIFEST_DESTINY_SPIDER") == 1 then
        do local _a, _v = H.u(ctx), "mutagen_spider"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (750 + services.random.native_int(0, H.round_half_away(100))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (750 + services.random.native_int(0, H.round_half_away(100))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        eoc_manifest_destiny_spider_complete(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_HOLY_BURN_CHECK"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_HOLY_BURN") == 1
    end

    EOC["EOC_HOLY_BURN_CHECK"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_HOLY_BURN") == 1 then
        eoc_holy_burn_check_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_VAST_WATER_BURN_CHECK"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_VAST_WATER_BURN") == 1
    end

    EOC["EOC_VAST_WATER_BURN_CHECK"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "VAMPIRE_WEAKNESS_VAST_WATER_BURN") == 1 then
        eoc_vast_water_burn_check_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_WINCH_TELEPORT"] = function(ctx)
    H.teleport_to_var(ctx, "actor", H.u(ctx), "winch_teleport")
    do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_XE_SI_POST_TELEPORT_FOLLOWUP", nil) end end
    return true
    end

    COND["EOC_XE_SI_PRE_TELEPORT_POWER_CHECKING"] = function(ctx)
        return (("xedra_chronomancer_revert_location" == (H.var_str("context", nil, ctx, "spell", ""))) or ("sylph_wind_translocation_spell" == (H.var_str("context", nil, ctx, "spell", ""))) or ("homullus_road_translocate_spell" == (H.var_str("context", nil, ctx, "spell", ""))) or ("arvore_forest_translocate" == (H.var_str("context", nil, ctx, "spell", ""))) or ("ierde_tunnel_translocation_spell" == (H.var_str("context", nil, ctx, "spell", ""))) or ("changeling_teleport_home_spell" == (H.var_str("context", nil, ctx, "spell", ""))))
    end

    EOC["EOC_XE_SI_PRE_TELEPORT_POWER_CHECKING"] = function(ctx)
    if ("xedra_chronomancer_revert_location" == (H.var_str("context", nil, ctx, "spell", ""))) or ("sylph_wind_translocation_spell" == (H.var_str("context", nil, ctx, "spell", ""))) or ("homullus_road_translocate_spell" == (H.var_str("context", nil, ctx, "spell", ""))) or ("arvore_forest_translocate" == (H.var_str("context", nil, ctx, "spell", ""))) or ("ierde_tunnel_translocation_spell" == (H.var_str("context", nil, ctx, "spell", ""))) or ("changeling_teleport_home_spell" == (H.var_str("context", nil, ctx, "spell", ""))) then
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_XE_SI_POST_TELEPORT_FOLLOWUP", nil) end end
        return true
    end
    return false
    end

end
