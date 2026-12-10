-- Domain EOC handlers: Xedra_Evolved / eoc_changeling_folk
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_arvore_damage_zombies_heal_living_2
    local eoc_arvore_lose_pact_of_green_if_attacking_triffid_2
    local eoc_arvore_overgrowth_2
    local eoc_attempt_horse_familiar_fail_message
    local eoc_boann_retaliation_non_player_real
    local eoc_boann_retaliation_real
    local eoc_brownie_indoor_blink
    local eoc_faewild_addiction_snippet_type
    local eoc_faewild_ennui
    local eoc_feed_horse_familiar_fail_message
    local eoc_perennial_rebirth_heal
    local eoc_perennial_rebirth_initial
    local eoc_hydrating_gout_symptoms_high
    local eoc_hydrating_gout_symptoms_lethal
    local eoc_hydrating_gout_symptoms_low
    local eoc_hydrating_gout_symptoms_medium
    local eoc_boann_retaliation_non_player
    local eoc_perennial_rebirth_start
    local eoc_perennial_rebirth_initial_check_2

    EOC["EOC_ARVORE_BRIARS_SELECTOR_ARC"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "arvore_summon_briars_arc", false, { targeted = true })
    return true
    end

    EOC["EOC_ARVORE_BRIARS_SELECTOR_LINE"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "arvore_summon_briars_line", false, { targeted = true })
    return true
    end

    COND["EOC_ARVORE_DAMAGE_ZOMBIES_HEAL_LIVING_2"] = function(ctx)
        return ((H.char_snap(H.npc(ctx)) or {}).creature or {}).outside == true
    end

    eoc_arvore_damage_zombies_heal_living_2 = function(ctx)
    if ((H.char_snap(H.npc(ctx)) or {}).creature or {}).outside == true then
        if (H.char_snap(H.u(ctx)) or {}).npc == true then
            H.set_char_hp(H.u(ctx), "arm_l", (services.random.native_float((H.char_spell_count(H.npc(ctx), "ARVORE") * 0.75), (H.char_spell_count(H.npc(ctx), "ARVORE") * 2.5)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0))), "+=")
            H.set_char_hp(H.u(ctx), "arm_r", (services.random.native_float((H.char_spell_count(H.npc(ctx), "ARVORE") * 0.75), (H.char_spell_count(H.npc(ctx), "ARVORE") * 2.5)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0))), "+=")
            H.set_char_hp(H.u(ctx), "leg_l", (services.random.native_float((H.char_spell_count(H.npc(ctx), "ARVORE") * 0.75), (H.char_spell_count(H.npc(ctx), "ARVORE") * 2.5)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0))), "+=")
            H.set_char_hp(H.u(ctx), "leg_r", (services.random.native_float((H.char_spell_count(H.npc(ctx), "ARVORE") * 0.75), (H.char_spell_count(H.npc(ctx), "ARVORE") * 2.5)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0))), "+=")
            H.set_char_hp(H.u(ctx), "torso", (services.random.native_float((H.char_spell_count(H.npc(ctx), "ARVORE") * 0.75), (H.char_spell_count(H.npc(ctx), "ARVORE") * 2.5)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0))), "+=")
            H.set_char_hp(H.u(ctx), "head", (services.random.native_float((H.char_spell_count(H.npc(ctx), "ARVORE") * 0.75), (H.char_spell_count(H.npc(ctx), "ARVORE") * 2.5)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0))), "+=")
        else
            if (H.u(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "PLANT")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "ARVORE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ARVORE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "FERAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FERAL")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "SPIDER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SPIDER")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "CENTIPEDE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "CENTIPEDE")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "WORM") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "WORM")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "INSECT_FLYING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "INSECT_FLYING")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "INSECT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "INSECT")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "MOLLUSK") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "MOLLUSK")).value == true)) or ((H.u(ctx) ~= nil and (H.safe_id('species', "MAMMAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "MAMMAL")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "BIRD") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "BIRD")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "FISH") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FISH")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "AMPHIBIAN") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "AMPHIBIAN")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "REPTILE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "REPTILE")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) or ((H.u(ctx) ~= nil and (H.safe_id('species', "HUMAN") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "HUMAN")).value == true)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)))) then
                H.set_char_hp(H.u(ctx), "ALL", (((H.char_spell_count(H.npc(ctx), "ARVORE") * services.random.native_float(12, 22)) + services.random.native_float(50, 120)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0))), "=")
            else
                do local _g, _a = H.safe_id('damage_type', "biological"), H.u(ctx); if _g and _a then services.creatures.damage(_a, _g, (((H.char_spell_count(H.npc(ctx), "ARVORE") * services.random.native_float(12, 22)) + services.random.native_float(50, 120)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0))), nil) end end
            end
        end
        return true
    end
    return false
    end
    EOC["EOC_ARVORE_DAMAGE_ZOMBIES_HEAL_LIVING_2"] = eoc_arvore_damage_zombies_heal_living_2

    COND["EOC_ARVORE_LOSE_PACT_OF_GREEN_IF_ATTACKING_TRIFFID_2"] = function(ctx)
        return (H.char_has_trait(H.npc(ctx), "ARVORE_TRIFFID_NEUTRALITY") == 1) and (not (H.char_has_trait(H.npc(ctx), "effect_arvore_attacked_a_triffid") == 1))
    end

    eoc_arvore_lose_pact_of_green_if_attacking_triffid_2 = function(ctx)
    if (H.char_has_trait(H.npc(ctx), "ARVORE_TRIFFID_NEUTRALITY") == 1) and (not (H.char_has_trait(H.npc(ctx), "effect_arvore_attacked_a_triffid") == 1)) then
        H.eoc_add_effect(H.npc(ctx), "effect_arvore_attacked_a_triffid", (10800 + services.random.native_int(0, H.round_half_away(43200))), nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_ARVORE_LOSE_PACT_OF_GREEN_IF_ATTACKING_TRIFFID_2"] = eoc_arvore_lose_pact_of_green_if_attacking_triffid_2

    COND["EOC_ARVORE_OVERGROWTH_2"] = function(ctx)
        return ((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 0
    end

    eoc_arvore_overgrowth_2 = function(ctx)
    if ((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 0 then
        do local _p, _g = (H.creature_snap(H.u(ctx)) or {}).position, H.safe_id('terrain_furniture_transform', "ter_arvore_overgrowth"); if _p and _g then services.world.transform_radius(_p, math.floor((((((H.char_spell_count(H.u(ctx), "ARVORE") / 2) + H.char_skill(H.u(ctx), "gramarye")) * services.random.native_float(0.8, 1.2)) + services.random.native_float(1.5, 4)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0)))), _g, nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be on the surface and not on a building's upper stories to cast Overgrowth!")), "bad")
        return false
    end
    end
    EOC["EOC_ARVORE_OVERGROWTH_2"] = eoc_arvore_overgrowth_2

    EOC["EOC_ARVORE_SUMMON_FLORAL_BOAT_ACTION"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "arvore_summon_floral_boat_real", false, { targeted = true })
    services.messages.add(ctx:expand_text(services.translate("You need a nearby tree to transform it into the viridescent vessel.")), "bad")
    return true
    end

    EOC["EOC_ARVORE_SUMMON_FLORAL_BOAT_CHECK"] = function(ctx)
    do local _o = (H.char_snap(H.u(ctx)) or {}).creature.position; if _o then local _pg = services.world.points_nearby(_o, { max_radius = 1 }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "arvore_floral_boat_tree", _p); if (function() local p = H.get_tripoint_var("context", nil, ctx, "arvore_floral_boat_tree"); local fg = H.safe_id('json_flag', "TREE"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "TREE") end)() then for _, _eid in ipairs({ "EOC_ARVORE_SUMMON_FLORAL_BOAT_ACTION" }) do H.run_eoc(_eid, ctx) end; if true then break end end end end end
    do local _p, _g = H.get_tripoint_var("context", nil, ctx, "arvore_floral_boat_tree"), H.safe_id('terrain_furniture_transform', "ter_arvore_tree_to_grass"); if _p and _g then services.world.transform_radius(_p, 0, _g, nil) end end
    return true
    end

    COND["EOC_ARVORE_SUN_FOODS_ON_KCAL"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "ARVORE_SUN_FOODS") == 1) and (not services.gameplay.environment.is_night()) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)
    end

    EOC["EOC_ARVORE_SUN_FOODS_ON_KCAL"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "ARVORE_SUN_FOODS") == 1) and (not services.gameplay.environment.is_night()) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        if ((((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0) <= 179999) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0) >= 75000) then
            do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(7 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 7; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        else
            if (((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0) <= 74999 then
                do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(12 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 12; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
            end
        end
        return true
    end
    return false
    end

    EOC["EOC_ARVORE_TREE_FORM_IMMOBILE"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_arvore_tree_immobility", 86400, nil, 50000, nil)
    return true
    end

    COND["EOC_ARVORE_TREE_REDUCE_THIRST"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "ARVORE_TREE_FORM_TRAITS") == 1
    end

    EOC["EOC_ARVORE_TREE_REDUCE_THIRST"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "ARVORE_TREE_FORM_TRAITS") == 1 then
        if (((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0) >= (-50) then
            H.set_char_val_extra(H.u(ctx), "thirst", 1, "-=")
        end
        return true
    end
    return false
    end

    EOC["EOC_ARVORE_TREE_SINGING"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Select nearby tree")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "arvore_treesung_location") and 1 or 0)) then
        do local _g = H.safe_id('activity', "ACT_ARVORE_TREESINGING"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 2700))) end end
    end
    return true
    end

    COND["EOC_ARVORE_TREE_SINGING_LEARN_RECIPES"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "ARVORE") == 1) and (H.char_spell_level(H.u(ctx), "arvore_tree_singing_spell") >= 1) and ((not (H.char_know_recipe(H.u(ctx), "create_chair_wood_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_wardrobe_wood_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_table_wood_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_bedframe_wood_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_verdant_helm"))) or (not (H.char_know_recipe(H.u(ctx), "create_verdant_cuirass"))) or (not (H.char_know_recipe(H.u(ctx), "create_verdant_gauntlets"))) or (not (H.char_know_recipe(H.u(ctx), "create_verdant_leg_guards"))) or (not (H.char_know_recipe(H.u(ctx), "create_verdant_boots"))) or (not (H.char_know_recipe(H.u(ctx), "create_verdant_cloak"))) or (not (H.char_know_recipe(H.u(ctx), "create_shortbow_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_greatbow_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_arrow_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_spear_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_pike_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_mace_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_q_staff_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_naginata_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_baselard_treesung")))) and (((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-1))) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "forest", 2) end)()) and (not (H.char_at_om_location(H.u(ctx), "field")))) or ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-1))) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "forest_thick", 2) end)()) and (not (H.char_at_om_location(H.u(ctx), "field")))) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_barkfloor" end)()) or H.test_eoc("EOC_CONDITION_CHECK_ARVORE_IN_THE_FOREST", ctx))) == true
    end

    EOC["EOC_ARVORE_TREE_SINGING_LEARN_RECIPES"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "ARVORE") == 1) and (H.char_spell_level(H.u(ctx), "arvore_tree_singing_spell") >= 1) and ((not (H.char_know_recipe(H.u(ctx), "create_chair_wood_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_wardrobe_wood_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_table_wood_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_bedframe_wood_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_verdant_helm"))) or (not (H.char_know_recipe(H.u(ctx), "create_verdant_cuirass"))) or (not (H.char_know_recipe(H.u(ctx), "create_verdant_gauntlets"))) or (not (H.char_know_recipe(H.u(ctx), "create_verdant_leg_guards"))) or (not (H.char_know_recipe(H.u(ctx), "create_verdant_boots"))) or (not (H.char_know_recipe(H.u(ctx), "create_verdant_cloak"))) or (not (H.char_know_recipe(H.u(ctx), "create_shortbow_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_greatbow_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_arrow_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_spear_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_pike_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_mace_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_q_staff_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_naginata_treesung"))) or (not (H.char_know_recipe(H.u(ctx), "create_baselard_treesung")))) and (((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-1))) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "forest", 2) end)()) and (not (H.char_at_om_location(H.u(ctx), "field")))) or ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-1))) and ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "forest_thick", 2) end)()) and (not (H.char_at_om_location(H.u(ctx), "field")))) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_barkfloor" end)()) or H.test_eoc("EOC_CONDITION_CHECK_ARVORE_IN_THE_FOREST", ctx)) then
        do local _ok = false; local _ids = {}; for _, s in ipairs({ "create_chair_wood_treesung", "create_wardrobe_wood_treesung", "create_table_wood_treesung", "create_bedframe_wood_treesung", "create_verdant_helm", "create_verdant_cuirass", "create_verdant_gauntlets", "create_verdant_leg_guards", "create_verdant_boots", "create_verdant_cloak", "create_shortbow_treesung", "create_greatbow_treesung", "create_arrow_treesung", "create_spear_treesung", "create_pike_treesung", "create_mace_treesung", "create_q_staff_treesung", "create_naginata_treesung", "create_baselard_treesung" }) do local g = H.safe_id("recipe", s); if g then table.insert(_ids, g) end end; if H.u(ctx) and #_ids > 0 then local r = services.progression.grant_random_missing(H.u(ctx), "recipe", _ids); _ok = (r.ok and r.value and r.value.granted ~= nil) end; 
        end
        services.messages.add(ctx:expand_text(services.translate("The trees whisper their knowledge of a recipe to you")), "good")
        return true
    end
    return false
    end

    COND["EOC_ARVORE_VERDANT_IMPRISONMENT"] = function(ctx)
        return not ((H.char_snap(H.u(ctx)) or {}).npc == true)
    end

    EOC["EOC_ARVORE_VERDANT_IMPRISONMENT"] = function(ctx)
    if not ((H.char_snap(H.u(ctx)) or {}).npc == true) then
        H.set_var("actor", H.u(ctx), ctx, "arvore_turn_into_tree_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
        H.set_var("actor", H.u(ctx), ctx, "arvore_turn_into_tree_spell_count", H.char_spell_count(H.npc(ctx), "ARVORE"))
        H.set_var("actor", H.u(ctx), ctx, "arvore_turn_into_tree_gramarye_level", H.char_skill(H.npc(ctx), "gramarye"))
        H.eoc_loc_var(H.u(ctx), ctx, "global", "arvore_tree_transform_target", nil, nil, nil, nil, { dx = 0, dy = 0, dz = 0 }, false, true, {  }, {  })
        H.eoc_cast_spell(H.u(ctx), "arvore_turn_into_tree_banish", false, { message = ctx:expand_text(services.translate("")) })
        H.run_eoc("EOC_NONE", ctx, nil, nil, nil)
        return true
    else
        H.set_var("context", nil, ctx, "damage_lower_bound", (((25 + (H.char_spell_count(H.npc(ctx), "ARVORE") * 2.6)) + (H.char_skill(H.npc(ctx), "gramarye") * 3.4)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0))))
        H.set_var("context", nil, ctx, "damage_upper_bound", (((25 + (H.char_spell_count(H.npc(ctx), "ARVORE") * 5.6)) + (H.char_skill(H.npc(ctx), "gramarye") * 7.1)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0))))
        H.set_var("actor", H.u(ctx), ctx, "arvore_turn_into_tree_damage", services.random.native_float((ctx:get_number("damage_lower_bound") or 0), (ctx:get_number("damage_upper_bound") or 0)))
        H.set_var("actor", H.u(ctx), ctx, "health_comparison", ((((((H.char_hp(H.u(ctx), "arm_l", false) + H.char_hp(H.u(ctx), "arm_r", false)) + H.char_hp(H.u(ctx), "leg_l", false)) + H.char_hp(H.u(ctx), "leg_r", false)) + H.char_hp(H.u(ctx), "torso", false)) + H.char_hp(H.u(ctx), "head", false)) / 3))
        H.eoc_loc_var(H.u(ctx), ctx, "global", "arvore_tree_transform_target", nil, nil, nil, nil, { dx = 0, dy = 0, dz = 0 }, false, true, {  }, {  })
        if H.var_num(H.u(ctx), "arvore_turn_into_tree_damage") > H.var_num(H.u(ctx), "health_comparison") then
            if H.u(ctx) then services.characters.die(H.u(ctx)) end
            H.eoc_map_run_item_eocs(H.u(ctx), ctx, "all", nil, 0, 0, nil, nil, { "EOC_ARVORE_VERDANT_IMPRISONMENT_DELETE_NPC_ITEMS" })
            H.run_eoc("EOC_NONE", ctx, nil, nil, nil)
        end
        return false
    end
    end

    EOC["EOC_ARVORE_VERDANT_IMPRISONMENT_DELETE_NPC_ITEMS"] = function(ctx)
    do local t = H.npc(ctx); if t then local cs = H.creature_snap(t); if cs and cs.kind == 'monster' then services.monsters.die(t) else services.characters.die(t) end end end
    return true
    end

    EOC["EOC_ARVORE_VERDANT_IMPRISONMENT_SUCCESS"] = function(ctx)
    do local _p, _g = H.get_tripoint_var("global", nil, ctx, "arvore_tree_transform_target"), H.safe_id('terrain_furniture_transform', "ter_arvore_verdant_tree_transform"); if _p and _g then services.world.transform_radius(_p, 0, _g, nil) end end
    return true
    end

    EOC["EOC_ARVORE_WALK_WILDS_TELEPORT_ACTION"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Select tree to step to.")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "arvore_walk_wilds_location") and 1 or 0)) then
        if ((function() local p = H.get_tripoint_var("context", nil, ctx, "arvore_walk_wilds_location"); local fg = H.safe_id('json_flag', "TREE"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "TREE") end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "arvore_walk_wilds_location"); local fg = H.safe_id('json_flag', "YOUNG"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "YOUNG") end)()) then
            H.teleport_to_var(ctx, "context", nil, "arvore_walk_wilds_location", { force = true })
            services.messages.add(ctx:expand_text(services.translate("You step into the tree and step out of another one nearby.")), "neutral")
        else
            services.messages.add(ctx:expand_text(services.translate("You must select a tree to step to.")), "neutral")
        end
    else
        services.messages.add(ctx:expand_text(services.translate("Canceled")), "neutral")
    end
    services.messages.add(ctx:expand_text(services.translate("You need to be standing next to a tree to traverse the wilds.")), "bad")
    return true
    end

    EOC["EOC_ARVORE_WALK_WILDS_TELEPORT_CHECK"] = function(ctx)
    do local _o = (H.char_snap(H.u(ctx)) or {}).creature.position; if _o then local _pg = services.world.points_nearby(_o, { max_radius = 1 }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "arvore_walk_wilds_origin", _p); if (function() local p = H.get_tripoint_var("context", nil, ctx, "arvore_walk_wilds_origin"); local fg = H.safe_id('json_flag', "TREE"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "TREE") end)() then for _, _eid in ipairs({ "EOC_ARVORE_WALK_WILDS_TELEPORT_ACTION" }) do H.run_eoc(_eid, ctx) end; if true then break end end end end end
    return true
    end

    eoc_attempt_horse_familiar_fail_message = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You lack the excess blood needed, you must be engorged or even tick-like before you can attempt this.")), "bad")
    return true
    end
    EOC["EOC_ATTEMPT_HORSE_FAMILIAR_FAIL_MESSAGE"] = eoc_attempt_horse_familiar_fail_message

    COND["EOC_BOANN_RETALIATION_NON_PLAYER_REAL"] = function(ctx)
        return H.u(ctx) ~= nil and services.characters.is_alive(H.u(ctx)).value == true
    end

    eoc_boann_retaliation_non_player_real = function(ctx)
    if H.u(ctx) ~= nil and services.characters.is_alive(H.u(ctx)).value == true then
        H.eoc_cast_spell(H.u(ctx), "boann_banish_monsters_check", false, nil)
        H.eoc_cast_spell(H.u(ctx), "boann_heal", false, nil)
        H.eoc_add_effect(H.u(ctx), "effect_goblin_fruit_nobleed", 2, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "panacea", 2, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "cureall", 2, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("Boann waves her hands as her opponent strikes her, and they vanish in a swirl of multicolored lights.")), "neutral")
        return true
    end
    return false
    end
    EOC["EOC_BOANN_RETALIATION_NON_PLAYER_REAL"] = eoc_boann_retaliation_non_player_real

    COND["EOC_BOANN_RETALIATION_NON_PLAYER_TARGETING"] = function(ctx)
        return H.has_effect(H.u(ctx), "boann_retaliation_mark")
    end

    EOC["EOC_BOANN_RETALIATION_NON_PLAYER_TARGETING"] = function(ctx)
    if H.has_effect(H.u(ctx), "boann_retaliation_mark") then
        H.eoc_cast_spell(H.u(ctx), "boann_banish_monsters", false, nil)
        return true
    end
    return false
    end

    COND["EOC_BOANN_RETALIATION_REAL"] = function(ctx)
        return (H.u(ctx) ~= nil and services.characters.is_alive(H.u(ctx)).value == true) and ((H.char_snap(H.npc(ctx)) or {}).avatar == true)
    end

    eoc_boann_retaliation_real = function(ctx)
    if (H.u(ctx) ~= nil and services.characters.is_alive(H.u(ctx)).value == true) and ((H.char_snap(H.npc(ctx)) or {}).avatar == true) then
        H.eoc_loc_var(H.npc(ctx), ctx, "context", "Boann_teleport", { terrain = "forest", match = "CONTAINS" }, { z = 0, search_range = 1200, min_distance = 250, random = true }, nil, nil, nil, false, true, {  }, {  })
        ccb.presentation.notice(ctx:expand_text(services.translate("Boann waves her hands as you strike her, and you are enveloped by a swirl of multicolored lights.")))
        H.eoc_cast_spell(H.u(ctx), "boann_heal", false, nil)
        do local _eg = H.safe_id('effect', "hit_by_player"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "effect_goblin_fruit_nobleed", 2, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "panacea", 2, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "cureall", 2, nil, nil, nil)
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_wild_huntsman") or H.safe_id('monster_group', "mon_wild_huntsman"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor((4 + services.random.native_int(0, H.round_half_away(2)))), min_radius = 2, max_radius = 7 }); 
        end end
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_wild_hunt_hound") or H.safe_id('monster_group', "mon_wild_hunt_hound"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor((8 + services.random.native_int(0, H.round_half_away(4)))), min_radius = 4, max_radius = 10 }); 
        end end
        if H.npc(ctx) then H.teleport_to_var(ctx, "context", nil, "Boann_teleport", { force = true }, H.npc(ctx)) end
        return true
    end
    return false
    end
    EOC["EOC_BOANN_RETALIATION_REAL"] = eoc_boann_retaliation_real

    COND["EOC_BROWNIE_GOBLIN_FRUIT"] = function(ctx)
        return (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) and (H.mons_nearby(H.u(ctx), {  }, 8, nil) == 0) and (H.chars_nearby(H.u(ctx), 8, "any") == 0)
    end

    EOC["EOC_BROWNIE_GOBLIN_FRUIT"] = function(ctx)
    if (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) and (H.mons_nearby(H.u(ctx), {  }, 8, nil) == 0) and (H.chars_nearby(H.u(ctx), 8, "any") == 0) then
        H.eoc_spawn_item(H.u(ctx), "spell_spawned_goblin_fruit_brownie", 1, true, false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be inside and unobserved to call forth a goblin fruit.")), "bad")
        return false
    end
    end

    COND["EOC_BROWNIE_HOME_TELEPORT_ACTUAL_TELEPORT"] = function(ctx)
        return ((not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) and (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_white_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_lab_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_red_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_green_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_gray_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_mdoor_lab_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_mdoor_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_bar_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_lab_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_green_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_gray_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_red_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_white_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_gray_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_green_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_red_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_lab_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_metal_lab_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_metal_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_white_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_secretdoor_concrete_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_secretdoor_metal_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_screen_door_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_metal_bulkhead_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_frosted_lab_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_frosted_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_laminated_door_glass_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rdoor_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_ballistic_door_glass_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_metal_corrugated_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_reinforced_door_glass_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_reinforced_door_glass_lab_o" end)()))) == true
    end

    EOC["EOC_BROWNIE_HOME_TELEPORT_ACTUAL_TELEPORT"] = function(ctx)
    if (not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) and (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_white_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_lab_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_red_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_green_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_gray_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_mdoor_lab_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_mdoor_frame" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_bar_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_lab_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_green_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_gray_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_red_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_white_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_gray_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_green_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_red_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_lab_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_metal_lab_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_metal_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_white_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_secretdoor_concrete_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_secretdoor_metal_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_screen_door_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_metal_bulkhead_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_frosted_lab_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_glass_frosted_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_laminated_door_glass_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rdoor_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_ballistic_door_glass_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_door_metal_corrugated_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_reinforced_door_glass_o" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_reinforced_door_glass_lab_o" end)())) then
        H.set_var("global", nil, ctx, "brownie_home_teleport", 0)
        do local _cs = H.creature_snap(H.u(ctx)); if _cs then local _mr = services.monsters.nearby(_cs.position, 45, nil); for _, _m in ipairs((_mr.ok and _mr.value) or {}) do for _, _eid in ipairs({ "EOC_BROWNIE_HOME_TELEPORT_SIGHT_CHECK_MONSTER" }) do H.run_eoc(_eid, ctx, nil, _m, ctx.u) end end end end
        do local _r = services.npcs.loaded(); for _, _n in ipairs((_r and _r.items) or {}) do for _, _eid in ipairs({ "EOC_BROWNIE_HOME_TELEPORT_SIGHT_CHECK_NPC" }) do H.run_eoc(_eid, ctx, nil, _n.handle or _n, ctx.u) end end end
        if H.global_var_num("brownie_home_teleport") == 0 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "brownie_home_teleport_loc")
            services.messages.add(ctx:expand_text(services.translate("You slip through the door and head straight home.")), "good")
        else
            services.messages.add(ctx:expand_text(services.translate("You must be unobserved to hurry home!")), "bad")
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be in a doorway to hurry home.")), "bad")
        return false
    end
    end

    EOC["EOC_BROWNIE_HOME_TELEPORT_SIGHT_CHECK_MONSTER"] = function(ctx)
    H.set_var("global", nil, ctx, "brownie_home_teleport", 1)
    return true
    end

    EOC["EOC_BROWNIE_HOME_TELEPORT_SIGHT_CHECK_NPC"] = function(ctx)
    H.set_var("global", nil, ctx, "brownie_home_teleport", 1)
    return true
    end

    COND["EOC_BROWNIE_INDOOR_BLINK"] = function(ctx)
        return not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)
    end

    eoc_brownie_indoor_blink = function(ctx)
    if not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        H.eoc_loc_var(H.u(ctx), ctx, "context", "brownie_teleport", nil, nil, nil, { min_radius = 5, max_radius = 10, passable_only = true }, nil, false, true, { "EOC_BROWNIE_INDOOR_BLINK_SUCCESS" }, {  })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be indoors to slip through the cracks.")), "bad")
        return false
    end
    end
    EOC["EOC_BROWNIE_INDOOR_BLINK"] = eoc_brownie_indoor_blink

    COND["EOC_CALL_DAFFODIL"] = function(ctx)
        return H.has_effect(H.u(ctx), "called_daffodil")
    end

    EOC["EOC_CALL_DAFFODIL"] = function(ctx)
    if H.has_effect(H.u(ctx), "called_daffodil") then
        services.messages.add(ctx:expand_text(services.translate("You can't call more daffodil yet.")), "bad")
        return true
    else
        H.eoc_add_effect(H.u(ctx), "called_daffodil", 86400, nil, nil, nil)
        H.eoc_cast_spell(H.u(ctx), "call_daffodil_real", false, nil)
        return false
    end
    end

    COND["EOC_CHECKING_THE_BLACK_HORSE"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "effect_fed_the_black_horse"))) and (H.char_has_trait(H.u(ctx), "DHAMPIR_BLACKEN_SOUL_ARION") == 1)
    end

    EOC["EOC_CHECKING_THE_BLACK_HORSE"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "effect_fed_the_black_horse"))) and (H.char_has_trait(H.u(ctx), "DHAMPIR_BLACKEN_SOUL_ARION") == 1) then
        ccb.presentation.notice(ctx:expand_text(services.translate("You didn't feed your horse and now the world with pay the price.  And maybe you will as well.")))
        H.eoc_cast_spell(H.u(ctx), "dhampir_horse_blood_hungry_polymorph_spell", false, nil)
        return true
    end
    return false
    end

    COND["EOC_DREAMS_OR_NIGHTMARES_GRACKEN_AND_FAE"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "GRACKEN") == 1
    end

    EOC["EOC_DREAMS_OR_NIGHTMARES_GRACKEN_AND_FAE"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "GRACKEN") == 1 then
        services.messages.add((services.snippets.native_random("gracken_wake_up") or ''), "neutral")
        return true
    else
        if (H.var_num(H.u(ctx), "changeling_advancement_dreams_counter") >= 1) and (H.char_has_trait(H.u(ctx), "VAMPIRE") == 1) then
            services.messages.add((services.snippets.native_random("vampire_infected_fae_wake_up") or ''), "bad")
        else
            services.messages.add((services.snippets.native_random("fae_wake_up") or ''), "neutral")
        end
        return false
    end
    end

    COND["EOC_FAEWILD_ADDICTION_SNIPPET_TYPE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "sleep"))
    end

    eoc_faewild_addiction_snippet_type = function(ctx)
    if not (H.has_effect(H.u(ctx), "sleep")) then
        services.messages.add((services.snippets.native_random("faewild_addiction") or ''), "warning")
        return true
    else
        services.messages.add((services.snippets.native_random("faewild_addiction_dream") or ''), "warning")
        return false
    end
    end
    EOC["EOC_FAEWILD_ADDICTION_SNIPPET_TYPE"] = eoc_faewild_addiction_snippet_type

    eoc_faewild_ennui = function(ctx)
    do
        local switch_val = H.char_val_extra(H.u(ctx), "morale")
        if switch_val == 15 then
            do local _g = H.safe_id('morale', "morale_craving_faewild"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -15, 25, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        elseif switch_val == 25 then
            do local _g = H.safe_id('morale', "morale_craving_faewild"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -25, -25, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        elseif switch_val == 50 then
            do local _g = H.safe_id('morale', "morale_craving_faewild"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -50, -50, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        elseif switch_val == 75 then
            do local _g = H.safe_id('morale', "morale_craving_faewild"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -75, -75, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        elseif switch_val == 100 then
            do local _g = H.safe_id('morale', "morale_craving_faewild"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -100, -100, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        end
    end
    H.eoc_add_effect(H.u(ctx), "faewild", 5400, nil, nil, nil)
    return true
    end
    EOC["EOC_FAEWILD_ENNUI"] = eoc_faewild_ennui

    COND["EOC_FAE_GRAMARYE_SKILL_EXP"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "CHANGELING_MAGIC", "ARVORE", "IERDE", "HOMULLUS", "SALAMANDER", "UNDINE", "SYLPH", "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT" }) and (("CHANGELING_MAGIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("CHANGELING_SEASONAL_MAGIC_SPRING" == (H.var_str("context", nil, ctx, "school", ""))) or ("CHANGELING_SEASONAL_MAGIC_SUMMER" == (H.var_str("context", nil, ctx, "school", ""))) or ("CHANGELING_SEASONAL_MAGIC_AUTUMN" == (H.var_str("context", nil, ctx, "school", ""))) or ("CHANGELING_SEASONAL_MAGIC_WINTER" == (H.var_str("context", nil, ctx, "school", ""))) or ("ARVORE" == (H.var_str("context", nil, ctx, "school", ""))) or ("SALAMANDER" == (H.var_str("context", nil, ctx, "school", ""))))
    end

    EOC["EOC_FAE_GRAMARYE_SKILL_EXP"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "CHANGELING_MAGIC", "ARVORE", "IERDE", "HOMULLUS", "SALAMANDER", "UNDINE", "SYLPH", "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT" }) and (("CHANGELING_MAGIC" == (H.var_str("context", nil, ctx, "school", ""))) or ("CHANGELING_SEASONAL_MAGIC_SPRING" == (H.var_str("context", nil, ctx, "school", ""))) or ("CHANGELING_SEASONAL_MAGIC_SUMMER" == (H.var_str("context", nil, ctx, "school", ""))) or ("CHANGELING_SEASONAL_MAGIC_AUTUMN" == (H.var_str("context", nil, ctx, "school", ""))) or ("CHANGELING_SEASONAL_MAGIC_WINTER" == (H.var_str("context", nil, ctx, "school", ""))) or ("ARVORE" == (H.var_str("context", nil, ctx, "school", ""))) or ("SALAMANDER" == (H.var_str("context", nil, ctx, "school", "")))) then
        local _a33 = H.u(ctx)
        local _sg34 = H.safe_id("skill", "gramarye")
        if _a33 and _sg34 then services.skills.set(_a33, _sg34, { exercise_raw = math.floor((H.char_skill_exp(_a33, "gramarye", true)) + ((250 * (ctx:get_number("difficulty") or 0)) * (services.gameplay.options.get_number("SKILL_TRAINING_SPEED") or 0))) }) end
        return true
    end
    return false
    end

    eoc_feed_horse_familiar_fail_message = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You lack the excess blood needed.")), "bad")
    return true
    end
    EOC["EOC_FEED_HORSE_FAMILIAR_FAIL_MESSAGE"] = eoc_feed_horse_familiar_fail_message

    EOC["EOC_GROWING_WOOD_BRANCHES"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "arvore_growing_wood_walls_branch", false, { targeted = true })
    return true
    end

    EOC["EOC_GROWING_WOOD_DOORS"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "arvore_growing_wood_walls_door", false, { targeted = true })
    return true
    end

    EOC["EOC_GROWING_WOOD_FLOORS"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "arvore_growing_wood_walls_floor", false, { targeted = true })
    return true
    end

    EOC["EOC_GROWING_WOOD_WALLS"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "arvore_growing_wood_walls_wall", false, { targeted = true })
    return true
    end

    EOC["EOC_GROWING_WOOD_WALLS_WALL"] = function(ctx)
    do local _p, _g = H.get_tripoint_var("context", nil, ctx, "spell_location"), H.safe_id('terrain_furniture_transform', "ter_arvore_wood_wall"); if _p and _g then services.world.transform_radius(_p, 0, _g, nil) end end
    do local tp = H.get_tripoint_var("context", nil, ctx, "spell_location"); if tp then local nt = services.coords.tripoint_abs_ms((tp.x or 0) + 0 * 1, (tp.y or 0) + 0 * 1, (tp.z or 0) + 1); H.set_var("context", nil, ctx, "spell_location", nt) end end
    do local _p, _g = H.get_tripoint_var("context", nil, ctx, "spell_location"), H.safe_id('terrain_furniture_transform', "ter_arvore_wood_wall_top"); if _p and _g then services.world.transform_radius(_p, 0, _g, nil) end end
    return true
    end

    EOC["EOC_LOSE_COMMUNE_OAKS"] = function(ctx)
    H.lose_trait(H.u(ctx), "TREE_COMMUNION")
    return true
    end

    COND["EOC_PERENNIAL_REBIRTH_FINALIZE"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "ARVORE_PERENNIAL_REBIRTH_CASTED") == 1
    end

    EOC["EOC_PERENNIAL_REBIRTH_FINALIZE"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "ARVORE_PERENNIAL_REBIRTH_CASTED") == 1 then
        H.teleport_to_var(ctx, "actor", H.u(ctx), "arvore_perennial_rebirth_teleport")
        H.lose_trait(H.u(ctx), "ARVORE_PERENNIAL_REBIRTH_CASTED")
        H.eoc_add_effect(H.u(ctx), "arvore_perennial_rebirth_cooldown", 2419200, nil, nil, nil)
        local _a30 = H.u(ctx)
        if _a30 then services.characters.adjust(_a30, { pain = math.floor((0) - (H.char_pain(_a30))) }) end
        do local _a = H.u(ctx); if _a then if "=" == '=' then services.needs.set_calories(_a, math.floor(65000 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 65000; local _d = ("=" == '+=') and _nxt or (("=" == '-=') and -_nxt or (("=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        H.set_char_val_extra(H.u(ctx), "thirst", 0, "=")
        do
            local _arr = {}; local _pg = services.registry.list("vitamin", { limit = 5000 }); if _pg and _pg.items then for _, e in ipairs(_pg.items) do table.insert(_arr, e.id and e.id.value or tostring(e)) end end
            for _, _v in ipairs(_arr) do
                H.set_var("context", nil, ctx, "id", _v)
                do local _a, _v = H.u(ctx), H.var_str("context", nil, ctx, "id", ""); local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
            end
        end
        return true
    end
    return false
    end

    eoc_perennial_rebirth_heal = function(ctx)
    H.set_char_hp(H.u(ctx), "ALL", 999, "=")
    H.set_char_hp(H.u(ctx), "ALL_MAJOR", 45, "=")
    do local _a = H.u(ctx); if _a then if "=" == '=' then services.needs.set_calories(_a, math.floor(70000 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 70000; local _d = ("=" == '+=') and _nxt or (("=" == '-=') and -_nxt or (("=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
    H.set_char_val_extra(H.u(ctx), "thirst", 0, "=")
    do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "bad_food"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    do local _a, _v = H.u(ctx), "instability"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
    local _a29 = H.u(ctx)
    if _a29 then services.characters.adjust(_a29, { pain = math.floor((0) - (H.char_pain(_a29))) }) end
    H.set_char_val_extra(H.u(ctx), "rad", 0, "=")
    do local _eg = H.safe_id('effect', "corroding"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "onfire"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "dazed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "stunned"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "venom_blind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "formication"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "blisters"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "frostbite"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "frostbite_recovery"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "wet"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "slimed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "migo_atmosphere"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "fetid_goop"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "sap"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "nausea"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "bleed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end
    EOC["EOC_PERENNIAL_REBIRTH_HEAL"] = eoc_perennial_rebirth_heal

    eoc_perennial_rebirth_initial = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "arvore_perennial_rebirth_teleport", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
    do local _g = H.safe_id('mutation', "ARVORE_PERENNIAL_REBIRTH_CASTED"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    services.messages.add(ctx:expand_text(services.translate("You bind your soul to the abundance of nature around you.")), "good")
    return true
    end
    EOC["EOC_PERENNIAL_REBIRTH_INITIAL"] = eoc_perennial_rebirth_initial

    COND["EOC_POOKA_GOBLIN_FRUIT"] = function(ctx)
        return (H.species_nearby(H.u(ctx), { "MAMMAL" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "AMPHIBIAN" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "BIRD" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "REPTILE" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "FISH" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "KRAKEN" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "INSECT" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "CENTIPEDE" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "INSECT_FLYING" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "SPIDER" }, 30, nil) >= 1)
    end

    EOC["EOC_POOKA_GOBLIN_FRUIT"] = function(ctx)
    if (H.species_nearby(H.u(ctx), { "MAMMAL" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "AMPHIBIAN" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "BIRD" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "REPTILE" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "FISH" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "KRAKEN" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "INSECT" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "CENTIPEDE" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "INSECT_FLYING" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "SPIDER" }, 30, nil) >= 1) then
        H.eoc_spawn_item(H.u(ctx), "spell_spawned_goblin_fruit_pooka", 1, true, false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be near an animal to call forth a goblin fruit.")), "bad")
        return false
    end
    end

    EOC["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_BAT"] = function(ctx)
    do local _g = H.safe_id('mutation', "POOKA_SHAPESHIFT_FULL_BAT"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    EOC["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_BEAR"] = function(ctx)
    do local _g = H.safe_id('mutation', "POOKA_SHAPESHIFT_FULL_BEAR"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    EOC["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_COUGAR"] = function(ctx)
    do local _g = H.safe_id('mutation', "POOKA_SHAPESHIFT_FULL_COUGAR"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    EOC["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_DEER"] = function(ctx)
    do local _g = H.safe_id('mutation', "POOKA_SHAPESHIFT_FULL_DEER"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    EOC["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_RAVEN"] = function(ctx)
    do local _g = H.safe_id('mutation', "POOKA_SHAPESHIFT_FULL_RAVEN"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    EOC["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_WOLF"] = function(ctx)
    do local _g = H.safe_id('mutation', "POOKA_SHAPESHIFT_FULL_WOLF"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    COND["EOC_SELKIE_CHANGE_WEATHER_DENSE_FOG_REMOVE"] = function(ctx)
        return H.global_var_num("magic_weather_dense_fog") == 1
    end

    EOC["EOC_SELKIE_CHANGE_WEATHER_DENSE_FOG_REMOVE"] = function(ctx)
    if H.global_var_num("magic_weather_dense_fog") == 1 then
        services.messages.add(ctx:expand_text(services.translate("The thick fog begins to disperse.")), "neutral")
        do local _eg = H.safe_id('effect', "effect_controlling_weather_fog"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _t = math.max(1, H.rand_int(15, 45)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CALL_NEXT_WEATHER", nil) end end
        H.set_var("global", nil, ctx, "magic_weather_dense_fog", 0)
        return true
    end
    return false
    end

    COND["EOC_SELKIE_CHANGE_WEATHER_LIGHTNINGSTORM_END"] = function(ctx)
        return H.global_var_num("magic_weather_lightning") == 1
    end

    EOC["EOC_SELKIE_CHANGE_WEATHER_LIGHTNINGSTORM_END"] = function(ctx)
    if H.global_var_num("magic_weather_lightning") == 1 then
        H.set_var("actor", H.u(ctx), ctx, "weather_change_limit", 0)
        do local _eg = H.safe_id('effect', "effect_controlling_weather"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_controlling_weather_lightningstorm"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_SELKIE_CHANGE_WEATHER_RAINS"] = function(ctx)
        return H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15)
    end

    EOC["EOC_SELKIE_CHANGE_WEATHER_RAINS"] = function(ctx)
    if H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15) then
        H.run_eoc("EOC_SELKIE_CHANGE_WEATHER_RAINS_NOT_WINTER", ctx, nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The weather is too cold for you to control it.")), "bad")
        return false
    end
    end

    COND["EOC_SELKIE_CHANGE_WEATHER_RAINSTORM"] = function(ctx)
        return H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15)
    end

    EOC["EOC_SELKIE_CHANGE_WEATHER_RAINSTORM"] = function(ctx)
    if H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15) then
        H.run_eoc("EOC_SELKIE_CHANGE_WEATHER_RAINSTORM_NOT_WINTER", ctx, nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The weather is too cold for you to control it.")), "bad")
        return false
    end
    end

    COND["EOC_SELKIE_CHANGE_WEATHER_RAINSTORM_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_controlling_weather_lightningstorm"))
    end

    EOC["EOC_SELKIE_CHANGE_WEATHER_RAINSTORM_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_controlling_weather_lightningstorm")) then
        do local _eg = H.safe_id('effect', "effect_controlling_weather"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.set_var("actor", H.u(ctx), ctx, "weather_change_limit", 4)
        H.set_var("actor", H.u(ctx), ctx, "weather_stage_up_lower_bound", 60)
        H.set_var("actor", H.u(ctx), ctx, "weather_stage_up_upper_bound", 180)
        H.eoc_add_effect(H.u(ctx), "effect_controlling_weather_rainstorm", 21600, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_controlling_weather", services.random.native_float(((((H.char_sum_traits_cat(H.u(ctx), "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 17.15) + (H.char_skill(H.u(ctx), "gramarye") * 60.43)) + 355.43) * H._jm_selkie_has_weather_mastery(ctx)), ((H.char_sum_traits_cat(H.u(ctx), "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 42.26) + (((H.char_skill(H.u(ctx), "gramarye") * 179.81) + 1233.79) * H._jm_selkie_has_weather_mastery(ctx)))), nil, nil, nil)
        do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_INITIATE", nil) end end
        return true
    end
    return false
    end

    COND["EOC_SELKIE_CHANGE_WEATHER_RAINS_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_controlling_weather_lightningstorm"))
    end

    EOC["EOC_SELKIE_CHANGE_WEATHER_RAINS_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_controlling_weather_lightningstorm")) then
        do local _eg = H.safe_id('effect', "effect_controlling_weather"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.set_var("actor", H.u(ctx), ctx, "weather_change_limit", 3)
        H.set_var("actor", H.u(ctx), ctx, "weather_stage_up_lower_bound", 60)
        H.set_var("actor", H.u(ctx), ctx, "weather_stage_up_upper_bound", 180)
        H.eoc_add_effect(H.u(ctx), "effect_controlling_weather_rains", 21600, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_controlling_weather", services.random.native_float(((((H.char_sum_traits_cat(H.u(ctx), "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 17.15) + (H.char_skill(H.u(ctx), "gramarye") * 60.43)) + 355.43) * H._jm_selkie_has_weather_mastery(ctx)), ((H.char_sum_traits_cat(H.u(ctx), "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 42.26) + (((H.char_skill(H.u(ctx), "gramarye") * 179.81) + 1233.79) * H._jm_selkie_has_weather_mastery(ctx)))), nil, nil, nil)
        do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_INITIATE", nil) end end
        return true
    end
    return false
    end

    COND["EOC_SELKIE_FOG_CLOAK"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_selkie_fog_cloak"))
    end

    EOC["EOC_SELKIE_FOG_CLOAK"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_selkie_fog_cloak")) then
        H.eoc_add_effect(H.u(ctx), "effect_selkie_fog_cloak", services.random.native_float((((H.char_sum_traits_cat(H.u(ctx), "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 5.6) + (H.char_skill(H.u(ctx), "gramarye") * 51.2)) + 135.4), (((H.char_sum_traits_cat(H.u(ctx), "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 13.8) + (H.char_skill(H.u(ctx), "gramarye") * 123.05)) + 498.5)), nil, nil, nil)
        return true
    else
        do local _eg = H.safe_id('effect', "effect_selkie_fog_cloak"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return false
    end
    end

    COND["EOC_SELKIE_GOBLIN_FRUIT"] = function(ctx)
        return (((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_light_drizzle") or ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_drizzle") or ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rain") or ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rainstorm") or ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_thunder") or ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_lightning") or ((services.weather.current().weather and services.weather.current().weather.value) == "weather_light_drizzle") or ((services.weather.current().weather and services.weather.current().weather.value) == "weather_drizzle") or ((services.weather.current().weather and services.weather.current().weather.value) == "weather_rain") or ((services.weather.current().weather and services.weather.current().weather.value) == "weather_rainstorm") or ((services.weather.current().weather and services.weather.current().weather.value) == "weather_thunder") or ((services.weather.current().weather and services.weather.current().weather.value) == "weather_lightning"))) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river_bank", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_center", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_ne", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_nw", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_se", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_sw", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_shore", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_shore", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_bed", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_water_cube", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pond_field", 1) end)()) or H.char_at_om_location(H.u(ctx), "fishing_pond_0_0") or H.char_at_om_location(H.u(ctx), "fishing_pond_1_0") or H.char_at_om_location(H.u(ctx), "fishing_pond_0_1") or H.char_at_om_location(H.u(ctx), "fishing_pond_1_1") or H.char_at_om_location(H.u(ctx), "forest_water") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_NW") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_NE") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_SW") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_SE")) == true
    end

    EOC["EOC_SELKIE_GOBLIN_FRUIT"] = function(ctx)
    if ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_light_drizzle") or ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_drizzle") or ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rain") or ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rainstorm") or ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_thunder") or ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_lightning") or ((services.weather.current().weather and services.weather.current().weather.value) == "weather_light_drizzle") or ((services.weather.current().weather and services.weather.current().weather.value) == "weather_drizzle") or ((services.weather.current().weather and services.weather.current().weather.value) == "weather_rain") or ((services.weather.current().weather and services.weather.current().weather.value) == "weather_rainstorm") or ((services.weather.current().weather and services.weather.current().weather.value) == "weather_thunder") or ((services.weather.current().weather and services.weather.current().weather.value) == "weather_lightning"))) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river_bank", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "generic_river", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_center", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_ne", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_nw", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_se", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "river_c_not_sw", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_shore", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lake_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_shore", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_bed", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_water_cube", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ocean_surface", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "pond_field", 1) end)()) or H.char_at_om_location(H.u(ctx), "fishing_pond_0_0") or H.char_at_om_location(H.u(ctx), "fishing_pond_1_0") or H.char_at_om_location(H.u(ctx), "fishing_pond_0_1") or H.char_at_om_location(H.u(ctx), "fishing_pond_1_1") or H.char_at_om_location(H.u(ctx), "forest_water") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_NW") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_NE") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_SW") or H.char_at_om_location(H.u(ctx), "undine_genius_loci_SE") then
        H.eoc_spawn_item(H.u(ctx), "spell_spawned_goblin_fruit_selkie", 1, true, false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be near water or under the rain to call forth a goblin fruit.")), "bad")
        return false
    end
    end

    COND["EOC_TROW_END_MINING"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "TROW_WHILE_MINING_NO_EATING_OR_SLEEP") == 1) and (("ACT_MULTIPLE_MINE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKAXE" == (H.var_str("context", nil, ctx, "activity", ""))))
    end

    EOC["EOC_TROW_END_MINING"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TROW_WHILE_MINING_NO_EATING_OR_SLEEP") == 1) and (("ACT_MULTIPLE_MINE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKAXE" == (H.var_str("context", nil, ctx, "activity", "")))) then
        do local _eg = H.safe_id('effect', "effect_trow_no_eating_or_sleep"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_TROW_GOBLIN_FRUIT"] = function(ctx)
        return (not (not services.gameplay.environment.is_night())) or (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-1))
    end

    EOC["EOC_TROW_GOBLIN_FRUIT"] = function(ctx)
    if (not (not services.gameplay.environment.is_night())) or (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-1)) then
        H.eoc_spawn_item(H.u(ctx), "spell_spawned_goblin_fruit_trow", 1, true, false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be under the ground or at night to call forth a goblin fruit.")), "bad")
        return false
    end
    end

    COND["EOC_TROW_START_MINING"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "TROW_WHILE_MINING_NO_EATING_OR_SLEEP") == 1) and (("ACT_MULTIPLE_MINE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKAXE" == (H.var_str("context", nil, ctx, "activity", ""))))
    end

    EOC["EOC_TROW_START_MINING"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TROW_WHILE_MINING_NO_EATING_OR_SLEEP") == 1) and (("ACT_MULTIPLE_MINE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKAXE" == (H.var_str("context", nil, ctx, "activity", "")))) then
        H.set_var("actor", H.u(ctx), ctx, "calories_pre_mining", (((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0))
        H.eoc_add_effect(H.u(ctx), "effect_trow_no_eating_or_sleep", -1, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_TROW_WHILE_MINING"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_trow_no_eating_or_sleep")
    end

    EOC["EOC_TROW_WHILE_MINING"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_trow_no_eating_or_sleep") then
        do local _a = H.u(ctx); if _a then if "=" == '=' then services.needs.set_calories(_a, math.floor(H.var_num(H.u(ctx), "calories_pre_mining") + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = H.var_num(H.u(ctx), "calories_pre_mining"); local _d = ("=" == '+=') and _nxt or (("=" == '-=') and -_nxt or (("=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        return true
    end
    return false
    end

    COND["EOC_XE_BROWNIE_IN_YOUR_FACTION_BASE"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).avatar == true) and H.char_at_om_location(H.u(ctx), "FACTION_CAMP_ANY") and services.random.native_probability((1), (25)) and (not (H.has_effect(H.u(ctx), "sleep"))) and (not (H.char_has_trait(H.u(ctx), "FAE_ENMITY") == 1)) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "xe_brownie_in_faction_event_has_run", ""))))) == true
    end

    EOC["EOC_XE_BROWNIE_IN_YOUR_FACTION_BASE"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).avatar == true) and H.char_at_om_location(H.u(ctx), "FACTION_CAMP_ANY") and services.random.native_probability((1), (25)) and (not (H.has_effect(H.u(ctx), "sleep"))) and (not (H.char_has_trait(H.u(ctx), "FAE_ENMITY") == 1)) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "xe_brownie_in_faction_event_has_run", "")))) then
        H.eoc_loc_var(H.u(ctx), ctx, "context", "brownie_spawn_location", nil, nil, nil, { min_radius = 5, max_radius = 10, passable_only = true }, nil, false, true, { "EOC_XE_BROWNIE_IN_YOUR_FACTION_BASE_SUCCESS" }, {  })
        return true
    end
    return false
    end

    COND["EOC_XE_BROWNIE_IN_YOUR_FACTION_BASE_SUCCESS"] = function(ctx)
        return not ((function() local p = H.get_tripoint_var("context", nil, ctx, "brownie_spawn_location"); return p ~= nil and services.gameplay.environment.is_outside(p) == true end)())
    end

    EOC["EOC_XE_BROWNIE_IN_YOUR_FACTION_BASE_SUCCESS"] = function(ctx)
    if not ((function() local p = H.get_tripoint_var("context", nil, ctx, "brownie_spawn_location"); return p ~= nil and services.gameplay.environment.is_outside(p) == true end)()) then
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_xe_strange_event_brownie") or H.safe_id('monster_group', "mon_xe_strange_event_brownie"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 1, indoor_only = true, lifespan = services.time.duration_from_turns(150) }); 
            if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("A wizened, hairy creature suddenly appears out of thin air!")), 'warning') end
        end end
        return true
    end
    return false
    end

    COND["EOC_XE_STRANGE_EVENT_BROWNIE_CONVERSATION"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "UNKNOWING_CHANGELING_NOBLE", "UNKNOWING_CHANGELING_COMMONER_BROWNIE" })
    end

    EOC["EOC_XE_STRANGE_EVENT_BROWNIE_CONVERSATION"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "UNKNOWING_CHANGELING_NOBLE", "UNKNOWING_CHANGELING_COMMONER_BROWNIE" }) then
        if H.npc(ctx) then services.npcs.open_dialogue(H.npc(ctx), H.u(ctx)) end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The strange creature sees you and starts before spinning around and vanishing into thin air.")), "mixed")
        do local _g = H.safe_id('mutation', "XE_FACTION_CAMP_BROWNIE_BLESSING"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local t = H.npc(ctx); if t then local cs = H.creature_snap(t); if cs and cs.kind == 'monster' then services.monsters.die(t, { remove_corpse = true, suppress_message = true }) else services.characters.die(t, { remove_corpse = true, suppress_message = true }) end end end
        return false
    end
    end

    COND["HYDRATING_GOUT_SYMPTOMS_HIGH"] = function(ctx)
        return (services.random.native_probability((1), (math.max(1, (110 + (((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0))))) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0) < (-60))) == true
    end

    eoc_hydrating_gout_symptoms_high = function(ctx)
    if services.random.native_probability((1), (math.max(1, (110 + (((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0))))) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0) < (-60)) then
        H.eoc_add_effect(H.u(ctx), "stunned", 1, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["HYDRATING_GOUT_SYMPTOMS_HIGH"] = eoc_hydrating_gout_symptoms_high

    COND["HYDRATING_GOUT_SYMPTOMS_LETHAL"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0) <= (-100)
    end

    eoc_hydrating_gout_symptoms_lethal = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0) <= (-100) then
        H.set_char_hp(H.u(ctx), "torso", 1, "-=")
        return true
    end
    return false
    end
    EOC["HYDRATING_GOUT_SYMPTOMS_LETHAL"] = eoc_hydrating_gout_symptoms_lethal

    COND["HYDRATING_GOUT_SYMPTOMS_LOW"] = function(ctx)
        return (services.random.native_probability((1), (math.max(1, (35 + (((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0))))) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0) <= 0)) == true
    end

    eoc_hydrating_gout_symptoms_low = function(ctx)
    if services.random.native_probability((1), (math.max(1, (35 + (((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0))))) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0) <= 0) then
        H.eoc_add_effect(H.u(ctx), "shakes", 60, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["HYDRATING_GOUT_SYMPTOMS_LOW"] = eoc_hydrating_gout_symptoms_low

    COND["HYDRATING_GOUT_SYMPTOMS_MEDIUM"] = function(ctx)
        return (services.random.native_probability((1), (math.max(1, (50 + (((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0))))) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0) < (-20))) == true
    end

    eoc_hydrating_gout_symptoms_medium = function(ctx)
    if services.random.native_probability((1), (math.max(1, (50 + (((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0))))) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0) < (-20)) then
        local _a8 = H.u(ctx)
        if _a8 then services.characters.adjust(_a8, { pain = 1 }) end
        return true
    end
    return false
    end
    EOC["HYDRATING_GOUT_SYMPTOMS_MEDIUM"] = eoc_hydrating_gout_symptoms_medium

    COND["HYDRATING_GOUT_SYMPTOMS_START"] = function(ctx)
        return H.has_effect(H.u(ctx), "xe_hydrating_gout_incubation")
    end

    EOC["HYDRATING_GOUT_SYMPTOMS_START"] = function(ctx)
    if H.has_effect(H.u(ctx), "xe_hydrating_gout_incubation") then
        H.eoc_add_effect(H.u(ctx), "xe_hydrating_gout", (8400 + services.random.native_int(0, H.round_half_away(8400))), nil, nil, nil)
        do local _eg = H.safe_id('effect', "xe_hydrating_gout_incubation"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["faeblood_hallu_hard"] = function(ctx)
        return H.has_effect(H.u(ctx), "drank_fae_blood_hallucination", nil, 4)
    end

    EOC["faeblood_hallu_hard"] = function(ctx)
    if H.has_effect(H.u(ctx), "drank_fae_blood_hallucination", nil, 4) then
        H.eoc_add_effect(H.u(ctx), "hallu", 1800, nil, 1, nil)
        H.eoc_add_effect(H.u(ctx), "visuals", 1800, nil, 1, nil)
        return true
    end
    return false
    end

    COND["faeblood_hallu_light"] = function(ctx)
        return H.has_effect(H.u(ctx), "drank_fae_blood_hallucination", nil, 3)
    end

    EOC["faeblood_hallu_light"] = function(ctx)
    if H.has_effect(H.u(ctx), "drank_fae_blood_hallucination", nil, 3) then
        H.eoc_add_effect(H.u(ctx), "hallu", 1800, nil, 1, nil)
        return true
    end
    return false
    end

    EOC["EOC_ARVORE_BRIARS_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_ARVORE_BRIARS_SELECTOR_ARC"] == nil or E.cond["EOC_ARVORE_BRIARS_SELECTOR_ARC"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Thorny Arc")), description = ctx:expand_text(services.translate("Summon a spray of brambles to entrap an enemy.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_ARVORE_BRIARS_SELECTOR_ARC" end end
        do local _en = (E.cond["EOC_ARVORE_BRIARS_SELECTOR_LINE"] == nil or E.cond["EOC_ARVORE_BRIARS_SELECTOR_LINE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Wall of Brambles")), description = ctx:expand_text(services.translate("Summon a wall of thorns to fortify a location.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_ARVORE_BRIARS_SELECTOR_LINE" end end
        do local _en = (E.cond["EOC_NONE"] == nil or E.cond["EOC_NONE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Do nothing")), description = ctx:expand_text(services.translate("Do nothing.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_NONE" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_ARVORE_DAMAGE_ZOMBIES_HEAL_LIVING"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_ARVORE_DAMAGE_ZOMBIES_HEAL_LIVING"] = function(ctx)
    if ctx:has_speaker() then
        services.messages.add(ctx:expand_text(services.translate("Nature's power roars forth in an explosion of vital energy!")), "good")
        eoc_arvore_damage_zombies_heal_living_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_ARVORE_LOSE_PACT_OF_GREEN_IF_ATTACKING_TRIFFID"] = function(ctx)
        return (H.u(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "PLANT")).value == true)) and (H.npc(ctx) ~= nil)
    end

    EOC["EOC_ARVORE_LOSE_PACT_OF_GREEN_IF_ATTACKING_TRIFFID"] = function(ctx)
    if (H.u(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "PLANT")).value == true)) and (H.npc(ctx) ~= nil) then
        eoc_arvore_lose_pact_of_green_if_attacking_triffid_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_ARVORE_OVERGROWTH"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true
    end

    EOC["EOC_ARVORE_OVERGROWTH"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
        eoc_arvore_overgrowth_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be outside to cast Overgrowth!")), "bad")
        return false
    end
    end

    COND["EOC_ATTEMPT_HORSE_FAMILIAR"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "human_blood_vitamin") >= 2400
    end

    EOC["EOC_ATTEMPT_HORSE_FAMILIAR"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "human_blood_vitamin") >= 2400 then
        H.eoc_cast_spell(H.u(ctx), "dhampir_horse_familiar_spell", false, nil)
        do local _a, _v = H.u(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2000; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        services.messages.add(ctx:expand_text(services.translate("You feed your blood and will into this once docile horse, transforming it into a familiar worthy of a hunter of monsters and men.")), "info")
        return true
    else
        eoc_attempt_horse_familiar_fail_message(H.sub_ctx(ctx))
        return false
    end
    end

    eoc_boann_retaliation_non_player = function(ctx)
    eoc_boann_retaliation_non_player_real(H.sub_ctx(ctx, nil, "u", services.characters.avatar()))
    return true
    end
    EOC["EOC_BOANN_RETALIATION_NON_PLAYER"] = eoc_boann_retaliation_non_player

    COND["EOC_BROWNIE_INDOOR_BLINK_SUCCESS"] = function(ctx)
        return not ((function() local p = H.get_tripoint_var("context", nil, ctx, "brownie_teleport"); return p ~= nil and services.gameplay.environment.is_outside(p) == true end)())
    end

    EOC["EOC_BROWNIE_INDOOR_BLINK_SUCCESS"] = function(ctx)
    if not ((function() local p = H.get_tripoint_var("context", nil, ctx, "brownie_teleport"); return p ~= nil and services.gameplay.environment.is_outside(p) == true end)()) then
        H.teleport_to_var(ctx, "context", nil, "brownie_teleport")
        services.messages.add(ctx:expand_text(services.translate("You carefully slip through the cracks.")), "good")
        return true
    else
        eoc_brownie_indoor_blink(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_FEEDING_THE_BLACK_HORSE"] = function(ctx)
        return (H.mons_nearby(H.u(ctx), { "mon_beneficial_polymorph_arion" }, 1000, nil) > 0) and (H.char_has_trait(H.u(ctx), "DHAMPIR_BLACKEN_SOUL_ARION") == 1)
    end

    EOC["EOC_FEEDING_THE_BLACK_HORSE"] = function(ctx)
    if (H.mons_nearby(H.u(ctx), { "mon_beneficial_polymorph_arion" }, 1000, nil) > 0) and (H.char_has_trait(H.u(ctx), "DHAMPIR_BLACKEN_SOUL_ARION") == 1) then
        ccb.presentation.notice(ctx:expand_text(services.translate("It's time to feed the beast that was your horse before it goes feral with hunger.")))
        H.eoc_add_effect(H.u(ctx), "effect_feed_the_black_horse", 259200, nil, nil, nil)
        do local _t = math.max(1, 345600); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CHECKING_THE_BLACK_HORSE", nil) end end
        return true
    end
    return false
    end

    COND["EOC_FAEWILD_ADDICTION"] = function(ctx)
        return services.random.native_int(0, H.round_half_away(800)) <= H._jm_addiction_rational(ctx, 800, 20, H.char_addiction(H.u(ctx), "faewild", "intensity"))
    end

    EOC["EOC_FAEWILD_ADDICTION"] = function(ctx)
    if services.random.native_int(0, H.round_half_away(800)) <= H._jm_addiction_rational(ctx, 800, 20, H.char_addiction(H.u(ctx), "faewild", "intensity")) then
        eoc_faewild_addiction_snippet_type(H.sub_ctx(ctx))
        eoc_faewild_ennui(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_FEED_HORSE_FAMILIAR"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "human_blood_vitamin") >= 1800
    end

    EOC["EOC_FEED_HORSE_FAMILIAR"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "human_blood_vitamin") >= 1800 then
        H.eoc_cast_spell(H.u(ctx), "dhampir_horse_familiar_spell", false, nil)
        do local _a, _v = H.u(ctx), "human_blood_vitamin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        services.messages.add(ctx:expand_text(services.translate("You feed your blood to this monstrous nightmare horse and it swallows the blood like an addict with their vice of choice after a forced avoidance.")), "info")
        return true
    else
        eoc_feed_horse_familiar_fail_message(H.sub_ctx(ctx))
        return false
    end
    end

    EOC["EOC_GROWING_WOOD_WALLS_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_GROWING_WOOD_WALLS"] == nil or E.cond["EOC_GROWING_WOOD_WALLS"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Grow Wooden Wall")), description = ctx:expand_text(services.translate("Grow a wall of solid wood from the earth, grow or remove bark from a wall, or turn one of your wooden floors into a bark wall.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_GROWING_WOOD_WALLS" end end
        do local _en = (E.cond["EOC_GROWING_WOOD_FLOORS"] == nil or E.cond["EOC_GROWING_WOOD_FLOORS"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Grow Wooden Floor")), description = ctx:expand_text(services.translate("Grow a floor of bark from the earth, roof over a bark floor, or turn one of your wooden walls into a bark floor.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_GROWING_WOOD_FLOORS" end end
        do local _en = (E.cond["EOC_GROWING_WOOD_DOORS"] == nil or E.cond["EOC_GROWING_WOOD_DOORS"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Grow Wooden Door")), description = ctx:expand_text(services.translate("Grow a bramble door from a wooden wall or return the wall to solid wood.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_GROWING_WOOD_DOORS" end end
        do local _en = (E.cond["EOC_GROWING_WOOD_BRANCHES"] == nil or E.cond["EOC_GROWING_WOOD_BRANCHES"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("Grow Leafy Branch")), description = ctx:expand_text(services.translate("Grow a leafy branch.  It won't provide shelter but it helps it feel like home.")), enabled = _en, hotkey = "4" }); _targets[tostring(4)] = "EOC_GROWING_WOOD_BRANCHES" end end
        do local _en = (E.cond["EOC_NONE"] == nil or E.cond["EOC_NONE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(5), label = ctx:expand_text(services.translate("Do nothing")), description = ctx:expand_text(services.translate("Do nothing.")), enabled = _en, hotkey = "5" }); _targets[tostring(5)] = "EOC_NONE" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_GAIN_COMMUNE_OAKS"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "TREE_COMMUNION") == 1)
    end

    EOC["EOC_GAIN_COMMUNE_OAKS"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "TREE_COMMUNION") == 1) then
        services.messages.add(ctx:expand_text(services.translate("The trees whisper their secrets to you.  [Check mutations to activate]")), "good")
        do local _g = H.safe_id('mutation', "TREE_COMMUNION"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _t = math.max(1, H.rand_int(60, 60)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_LOSE_COMMUNE_OAKS", nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You are already in tune with the rhythms of the forest.  Further magic cannot deepen your bond.")), "good")
        return false
    end
    end

    eoc_perennial_rebirth_start = function(ctx)
    H.eoc_add_effect(H.u(ctx), "incorporeal", 1, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "downed", 1, nil, nil, nil)
    eoc_perennial_rebirth_heal(H.sub_ctx(ctx))
    H.eoc_spawn_item(H.u(ctx), "corpse_painful", 1, false, false, nil)
    do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_PERENNIAL_REBIRTH_FINALIZE", nil) end end
    return true
    end
    EOC["EOC_PERENNIAL_REBIRTH_START"] = eoc_perennial_rebirth_start

    COND["EOC_PERENNIAL_REBIRTH_INITIAL_CHECK_2"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "forest_thick") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_NW") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_NE") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_SW") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_SE")) == true
    end

    eoc_perennial_rebirth_initial_check_2 = function(ctx)
    if H.char_at_om_location(H.u(ctx), "forest_thick") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_NW") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_NE") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_SW") or H.char_at_om_location(H.u(ctx), "arvore_genius_loci_SE") then
        eoc_perennial_rebirth_initial(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You need to be in the heart of the forest or at an attuned elemental altar to successfully bind your soul.")), "bad")
        return false
    end
    end
    EOC["EOC_PERENNIAL_REBIRTH_INITIAL_CHECK_2"] = eoc_perennial_rebirth_initial_check_2

    COND["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT"] = function(ctx)
        return ("POOKA_SHAPESHIFT_FULL_SELECTOR" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT"] = function(ctx)
    if "POOKA_SHAPESHIFT_FULL_SELECTOR" == (H.var_str("context", nil, ctx, "trait", "")) then
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_BAT"] == nil or E.cond["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_BAT"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Bat")), description = ctx:expand_text(services.translate("You will be able to assume the form of a bat.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_BAT" end end
            do local _en = (E.cond["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_RAVEN"] == nil or E.cond["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_RAVEN"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Raven")), description = ctx:expand_text(services.translate("You will be able to assume the form of a raven.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_RAVEN" end end
            do local _en = (E.cond["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_BEAR"] == nil or E.cond["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_BEAR"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Bear")), description = ctx:expand_text(services.translate("You will be able to assume the form of a bear.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_BEAR" end end
            do local _en = (E.cond["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_DEER"] == nil or E.cond["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_DEER"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("Deer")), description = ctx:expand_text(services.translate("You will be able to assume the form of a deer.")), enabled = _en, hotkey = "4" }); _targets[tostring(4)] = "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_DEER" end end
            do local _en = (E.cond["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_WOLF"] == nil or E.cond["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_WOLF"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(5), label = ctx:expand_text(services.translate("Wolf")), description = ctx:expand_text(services.translate("You will be able to assume the form of a wolf.")), enabled = _en, hotkey = "5" }); _targets[tostring(5)] = "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_WOLF" end end
            do local _en = (E.cond["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_COUGAR"] == nil or E.cond["EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_COUGAR"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(6), label = ctx:expand_text(services.translate("Cougar")), description = ctx:expand_text(services.translate("You will be able to assume the form of a cougar.")), enabled = _en, hotkey = "6" }); _targets[tostring(6)] = "EOC_POOKIE_GAIN_PINNACLE_OF_FORMS_TRAIT_COUGAR" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("What form will you be able to assume?")), allow_cancel = false })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_SELKIE_CHANGE_WEATHER_DENSE_FOG"] = function(ctx)
        return H.global_var_num("magic_weather_dense_fog") ~= 1
    end

    EOC["EOC_SELKIE_CHANGE_WEATHER_DENSE_FOG"] = function(ctx)
    if H.global_var_num("magic_weather_dense_fog") ~= 1 then
        services.messages.add(ctx:expand_text(services.translate("A thick fog begins to rise.")), "neutral")
        H.set_var("global", nil, ctx, "magic_weather_dense_fog", 1)
        H.eoc_add_effect(H.u(ctx), "effect_controlling_weather_fog", 21600, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(15, 45)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CALL_NEXT_WEATHER", nil) end end
        do local _t = math.max(1, H.rand_int((((H.char_sum_traits_cat(H.u(ctx), "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 9.8) + (H.char_skill(H.u(ctx), "gramarye") * 34.53)) + 203.1) * H._jm_selkie_has_weather_mastery(ctx), (((H.char_sum_traits_cat(H.u(ctx), "FAIR_FOLK_COMMONER_SELKIE", "ALL") * 24.15) + (H.char_skill(H.u(ctx), "gramarye") * 102.75)) + 747.75) * H._jm_selkie_has_weather_mastery(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_SELKIE_CHANGE_WEATHER_DENSE_FOG_REMOVE", nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You release your command over the fog and it begins to disperse.")), "neutral")
        H.set_var("global", nil, ctx, "magic_weather_dense_fog", 0)
        do local _eg = H.safe_id('effect', "effect_controlling_weather_fog"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _t = math.max(1, H.rand_int(15, 45)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CALL_NEXT_WEATHER", nil) end end
        return false
    end
    end

    COND["EOC_SELKIE_CHANGE_WEATHER_LIGHTNINGSTORM"] = function(ctx)
        return ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rainstorm") or ((services.weather.current().weather and services.weather.current().weather.value) == "rainstorm")
    end

    EOC["EOC_SELKIE_CHANGE_WEATHER_LIGHTNINGSTORM"] = function(ctx)
    if ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rainstorm") or ((services.weather.current().weather and services.weather.current().weather.value) == "rainstorm") then
        H.set_var("actor", H.u(ctx), ctx, "weather_change_limit", 6)
        H.set_var("global", nil, ctx, "magic_weather_rainstorm", 0)
        H.set_var("global", nil, ctx, "magic_weather_lightning", 1)
        H.eoc_add_effect(H.u(ctx), "effect_controlling_weather_lightningstorm", 21600, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_controlling_weather", 1800, nil, nil, nil)
        H.run_eoc("EOC_CALL_NEXT_WEATHER", ctx, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("The sky explodes in a frenzy of lightning!")), "mixed")
        do local _t = math.max(1, H.rand_int(600, 1800)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_SELKIE_CHANGE_WEATHER_LIGHTNINGSTORM_END", nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You need a heavy rainstorm to agitate it into lightning.")), "bad")
        return false
    end
    end

    COND["HYDRATING_GOUT_SYMPTOMS"] = function(ctx)
        return H.has_effect(H.u(ctx), "xe_hydrating_gout")
    end

    EOC["HYDRATING_GOUT_SYMPTOMS"] = function(ctx)
    if H.has_effect(H.u(ctx), "xe_hydrating_gout") then
        H.set_char_val_extra(H.u(ctx), "thirst", 1, "-=")
        eoc_hydrating_gout_symptoms_low(H.sub_ctx(ctx))
        eoc_hydrating_gout_symptoms_medium(H.sub_ctx(ctx))
        eoc_hydrating_gout_symptoms_high(H.sub_ctx(ctx))
        eoc_hydrating_gout_symptoms_lethal(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["HYDRATING_GOUT_SYMPTOMS_INCUBATION"] = function(ctx)
        return ("xe_hydrating_gout_incubation" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["HYDRATING_GOUT_SYMPTOMS_INCUBATION"] = function(ctx)
    if "xe_hydrating_gout_incubation" == (H.var_str("context", nil, ctx, "effect", "")) then
        do local _t = math.max(1, H.rand_int(3600, 7200)); if services.characters then ccb.tasks.after(_t, "eoc:HYDRATING_GOUT_SYMPTOMS_START", nil) end end
        return true
    end
    return false
    end

    COND["EOC_BOANN_RETALIATION"] = function(ctx)
        return H.has_effect(H.u(ctx), "hit_by_player")
    end

    EOC["EOC_BOANN_RETALIATION"] = function(ctx)
    if H.has_effect(H.u(ctx), "hit_by_player") then
        eoc_boann_retaliation_real(H.sub_ctx(ctx, nil, "u", services.characters.avatar()))
        return true
    else
        eoc_boann_retaliation_non_player(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PERENNIAL_REBIRTH"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "ARVORE_PERENNIAL_REBIRTH_CASTED") == 1
    end

    EOC["EOC_PERENNIAL_REBIRTH"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "ARVORE_PERENNIAL_REBIRTH_CASTED") == 1 then
        ccb.presentation.notice(ctx:expand_text(services.translate("As your body dies, your fae spirit flies free and, drawn to the pull of the heart of the forest, rebirths itself from the bounty of nature.")))
        eoc_perennial_rebirth_start(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_PERENNIAL_REBIRTH_INITIAL_CHECK"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "arvore_perennial_rebirth_cooldown"))
    end

    EOC["EOC_PERENNIAL_REBIRTH_INITIAL_CHECK"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "arvore_perennial_rebirth_cooldown")) then
        eoc_perennial_rebirth_initial_check_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Your soul is still attaching itself to your new body.  You need to give it time before attempting to bind it to the forest again.")), "bad")
        return false
    end
    end

end
