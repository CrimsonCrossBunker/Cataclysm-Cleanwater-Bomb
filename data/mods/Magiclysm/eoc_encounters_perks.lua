-- Domain EOC handlers: Magiclysm / eoc_encounters_perks
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_catoblepas_gaze_2
    local eoc_condition_check_elf_in_the_wild_on_omt_enter_2
    local eoc_fantasy_species_remove_threshold

    COND["EOC_BIOMANCY_IS_DISTURBING"] = function(ctx)
        return ("BIOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) and (H.chars_nearby(H.u(ctx), 30, "any") > 0)
    end

    EOC["EOC_BIOMANCY_IS_DISTURBING"] = function(ctx)
    if ("BIOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) and (H.chars_nearby(H.u(ctx), 30, "any") > 0) then
        H.eoc_add_effect(H.u(ctx), "effect_biomancer_disturbing", ((ctx:get_number("difficulty") or 0) * 8), nil, ((ctx:get_number("difficulty") or 0) * 1.5), nil)
        return true
    end
    return false
    end

    EOC["EOC_BIO_CAUSTIC_BLOOD_MUTATION"] = function(ctx)
    return true
    end

    EOC["EOC_BIO_CAUSTIC_BLOOD_MUTATION_REMOVE"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The faint burning sensation fades.")), "bad")
    H.lose_trait(H.u(ctx), "ACIDBLOOD")
    H.lose_trait(H.u(ctx), "ACIDPROOF")
    return true
    end

    EOC["EOC_BIO_EAT_TONS_OF_FOOD_MUTATION_REMOVER"] = function(ctx)
    return true
    end

    EOC["EOC_BIO_GET_MORE_BLOOD"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "blood") < 0 then
        H.adjust_vitamin(H.u(ctx), "blood", (300 + (H.char_spell_level(H.u(ctx), "biomancer_get_more_blood") * 150)), "+=")
    end
    if H.char_vitamin(H.u(ctx), "redcells") < 0 then
        H.adjust_vitamin(H.u(ctx), "redcells", (300 + (H.char_spell_level(H.u(ctx), "biomancer_get_more_blood") * 150)), "+=")
    end
    return true
    end

    COND["EOC_CATOBLEPAS_GAZE_2"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    eoc_catoblepas_gaze_2 = function(ctx)
    if H.u(ctx) ~= nil then
        H.eoc_add_effect(H.u(ctx), "effect_catoblepas_gaze", (services.random.native_int(0, H.round_half_away(10)) + 5), "head", (H.creature_effect_intensity(H.u(ctx), "effect_catoblepas_gaze", "head") + 1), nil)
        H.eoc_add_effect(H.u(ctx), "effect_catoblepas_gaze", (services.random.native_int(0, H.round_half_away(10)) + 5), "torso", (H.creature_effect_intensity(H.u(ctx), "effect_catoblepas_gaze", "torso") + 1), nil)
        H.eoc_add_effect(H.u(ctx), "effect_catoblepas_gaze", (services.random.native_int(0, H.round_half_away(10)) + 5), "arm_l", (H.creature_effect_intensity(H.u(ctx), "effect_catoblepas_gaze", "arm_l") + 1), nil)
        H.eoc_add_effect(H.u(ctx), "effect_catoblepas_gaze", (services.random.native_int(0, H.round_half_away(10)) + 5), "arm_r", (H.creature_effect_intensity(H.u(ctx), "effect_catoblepas_gaze", "arm_r") + 1), nil)
        H.eoc_add_effect(H.u(ctx), "effect_catoblepas_gaze", (services.random.native_int(0, H.round_half_away(10)) + 5), "leg_l", (H.creature_effect_intensity(H.u(ctx), "effect_catoblepas_gaze", "leg_l") + 1), nil)
        H.eoc_add_effect(H.u(ctx), "effect_catoblepas_gaze", (services.random.native_int(0, H.round_half_away(10)) + 5), "leg_r", (H.creature_effect_intensity(H.u(ctx), "effect_catoblepas_gaze", "leg_r") + 1), nil)
        return true
    else
        H.eoc_add_effect(H.u(ctx), "effect_catoblepas_gaze_monster", (services.random.native_int(0, H.round_half_away(10)) + 5), nil, (H.creature_effect_intensity(H.u(ctx), "effect_catoblepas_gaze_monster") + 1), nil)
        return false
    end
    end
    EOC["EOC_CATOBLEPAS_GAZE_2"] = eoc_catoblepas_gaze_2

    EOC["EOC_CLASSLESS_CLEAN_CLOTHING_AND_SELF"] = function(ctx)
    H.remove_effect(H.u(ctx), "bile_irritant", "ALL")
    H.remove_effect(H.u(ctx), "bile_stink", "ALL")
    H.remove_effect(H.u(ctx), "boomered", "ALL")
    H.remove_effect(H.u(ctx), "skunk_spray", "ALL")
    H.remove_effect(H.u(ctx), "wet", "ALL")
    H.remove_morale(H.u(ctx), "morale_bile")
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true }, {  } }, { "EOC_CLASSLESS_CLEAN_CLOTHING_AND_SELF_ITEMS" }, {  })
    return true
    end

    COND["EOC_CLASSLESS_CREATE_ORB_OF_LIGHT"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_classless_magic_light"))
    end

    EOC["EOC_CLASSLESS_CREATE_ORB_OF_LIGHT"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_classless_magic_light")) then
        H.eoc_add_effect(H.u(ctx), "effect_classless_magic_light", (((H.char_spell_level(H.u(ctx), "create_atomic_light") * 450) + 1000) * H._jm_summoning_proficiency_modifier(ctx)), nil, nil, nil)
        return true
    else
        H.remove_effect(H.u(ctx), "effect_classless_magic_light")
        return false
    end
    end

    COND["EOC_CLASSLESS_ETHEREAL_GRASP"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_CLASSLESS_ETHEREAL_GRASP"] = function(ctx)
    if ctx:has_speaker() then
        H.set_var("actor", H.u(ctx), ctx, "ethereal_grasp_affected_level", H.char_spell_level(H.npc(ctx), "ethereal_grasp"))
        H.set_var("actor", H.u(ctx), ctx, "evocation_spell_affected_proficiency", (((1 + ((((H.npc(ctx) and services.proficiencies.has_id_text(H.npc(ctx), "prof_magic_evocation_beginner").value) == true) and 1 or 0) * 0.1)) + ((((H.npc(ctx) and services.proficiencies.has_id_text(H.npc(ctx), "prof_magic_evocation_apprentice").value) == true) and 1 or 0) * 0.1)) + ((((H.npc(ctx) and services.proficiencies.has_id_text(H.npc(ctx), "prof_magic_evocation_master").value) == true) and 1 or 0) * 0.1)))
        H.eoc_add_effect(H.u(ctx), "effect_ethereal_grasp", (10 + (H.var_num(H.u(ctx), "ethereal_grasp_affected_level") * 2)), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_CLOAK_OF_ELVENKIND_TURN_OFF"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "FOREST_STEALTH") == 1) and ((not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) or (not (H.has_effect(H.u(ctx), "effect_elven_cloak_effect"))) or ((not (H.char_terrain_has_flag(H.u(ctx), "SHRUB"))) and (not (H.char_terrain_id(H.u(ctx)) == "t_tree_young")) and (not (H.char_terrain_id(H.u(ctx)) == "t_bamboo_tall")) and (not (H.char_terrain_id(H.u(ctx)) == "t_grass_long")) and (not (H.char_at_om_location(H.u(ctx), "forest"))) and (not (H.char_at_om_location(H.u(ctx), "forest_thick")))))
    end

    EOC["EOC_CLOAK_OF_ELVENKIND_TURN_OFF"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "FOREST_STEALTH") == 1) and ((not (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)) or (not (H.has_effect(H.u(ctx), "effect_elven_cloak_effect"))) or ((not (H.char_terrain_has_flag(H.u(ctx), "SHRUB"))) and (not (H.char_terrain_id(H.u(ctx)) == "t_tree_young")) and (not (H.char_terrain_id(H.u(ctx)) == "t_bamboo_tall")) and (not (H.char_terrain_id(H.u(ctx)) == "t_grass_long")) and (not (H.char_at_om_location(H.u(ctx), "forest"))) and (not (H.char_at_om_location(H.u(ctx), "forest_thick"))))) then
        H.lose_trait(H.u(ctx), "FOREST_STEALTH")
        return true
    end
    return false
    end

    COND["EOC_CLOAK_OF_ELVENKIND_TURN_ON"] = function(ctx)
        return ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (H.char_has_trait(H.u(ctx), "FOREST_STEALTH") == 1)) and (H.has_effect(H.u(ctx), "effect_elven_cloak_effect")) and ((H.char_terrain_has_flag(H.u(ctx), "SHRUB")) or (H.char_terrain_id(H.u(ctx)) == "t_tree_young") or (H.char_terrain_id(H.u(ctx)) == "t_bamboo_tall") or (H.char_terrain_id(H.u(ctx)) == "t_grass_long") or H.char_at_om_location(H.u(ctx), "forest") or H.char_at_om_location(H.u(ctx), "forest_thick"))) == true
    end

    EOC["EOC_CLOAK_OF_ELVENKIND_TURN_ON"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (H.char_has_trait(H.u(ctx), "FOREST_STEALTH") == 1)) and (H.has_effect(H.u(ctx), "effect_elven_cloak_effect")) and ((H.char_terrain_has_flag(H.u(ctx), "SHRUB")) or (H.char_terrain_id(H.u(ctx)) == "t_tree_young") or (H.char_terrain_id(H.u(ctx)) == "t_bamboo_tall") or (H.char_terrain_id(H.u(ctx)) == "t_grass_long") or H.char_at_om_location(H.u(ctx), "forest") or H.char_at_om_location(H.u(ctx), "forest_thick")) then
        H.grant_mutation(H.u(ctx), "FOREST_STEALTH")
        return true
    end
    return false
    end

    COND["EOC_CONDITION_CHECK_ELF_IN_THE_WILD_ON_OMT_ENTER_2"] = function(ctx)
        return (not (H.char_near_om_loc(H.u(ctx), "road", 3)))
    end

    eoc_condition_check_elf_in_the_wild_on_omt_enter_2 = function(ctx)
    if not (H.char_near_om_loc(H.u(ctx), "road", 3)) then
        H.set_var("actor", H.u(ctx), ctx, "magiclysm_elf_is_in_wilderness", 1)
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "magiclysm_elf_is_in_wilderness", 0)
        return false
    end
    end
    EOC["EOC_CONDITION_CHECK_ELF_IN_THE_WILD_ON_OMT_ENTER_2"] = eoc_condition_check_elf_in_the_wild_on_omt_enter_2

    COND["EOC_CONDITION_MAGICLYSM_ELF_WILDERNESS_EQUIVALENTS"] = function(ctx)
        return ((H.char_terrain_id(H.u(ctx)) == "t_barkfloor") or (H.char_terrain_id(H.u(ctx)) == "t_barkfloor_noroof") or (H.char_terrain_id(H.u(ctx)) == "t_heartwood_floor") or (H.char_terrain_id(H.u(ctx)) == "t_floor_primitive") or (H.char_terrain_id(H.u(ctx)) == "t_dirtfloor_thatchroof") or (H.char_terrain_id(H.u(ctx)) == "t_dirtfloor") or (H.char_terrain_id(H.u(ctx)) == "t_dirtfloor_no_roof") or H.char_on_furniture(H.u(ctx), "f_large_groundsheet") or H.char_on_furniture(H.u(ctx), "f_fema_groundsheet") or H.char_on_furniture(H.u(ctx), "f_center_groundsheet") or H.char_at_om_location(H.u(ctx), "park") or H.char_at_om_location(H.u(ctx), "park_5") or H.char_at_om_location(H.u(ctx), "park_7")) == true
    end

    EOC["EOC_CONDITION_MAGICLYSM_ELF_WILDERNESS_EQUIVALENTS"] = function(ctx)
    if (H.char_terrain_id(H.u(ctx)) == "t_barkfloor") or (H.char_terrain_id(H.u(ctx)) == "t_barkfloor_noroof") or (H.char_terrain_id(H.u(ctx)) == "t_heartwood_floor") or (H.char_terrain_id(H.u(ctx)) == "t_floor_primitive") or (H.char_terrain_id(H.u(ctx)) == "t_dirtfloor_thatchroof") or (H.char_terrain_id(H.u(ctx)) == "t_dirtfloor") or (H.char_terrain_id(H.u(ctx)) == "t_dirtfloor_no_roof") or H.char_on_furniture(H.u(ctx), "f_large_groundsheet") or H.char_on_furniture(H.u(ctx), "f_fema_groundsheet") or H.char_on_furniture(H.u(ctx), "f_center_groundsheet") or H.char_at_om_location(H.u(ctx), "park") or H.char_at_om_location(H.u(ctx), "park_5") or H.char_at_om_location(H.u(ctx), "park_7") then
        return true
    end
    return false
    end

    EOC["EOC_DEMON_POSSESSION_REMOVE"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Your body shrinks and warps as your size decreases!")), "bad")
    do
        local switch_val = H.var_num(H.u(ctx), "preshift_size")
        if switch_val == 1 then
            H.adjust_calories(H.u(ctx), 12, "/=", ((H.global_var_num("true")) ~= 0))
        elseif switch_val == 2 then
            H.adjust_calories(H.u(ctx), 6, "/=", ((H.global_var_num("true")) ~= 0))
        elseif switch_val == 3 then
            H.adjust_calories(H.u(ctx), 2, "/=", ((H.global_var_num("true")) ~= 0))
        elseif switch_val == 4 then
            H.adjust_calories(H.u(ctx), 1.5, "/=", ((H.global_var_num("true")) ~= 0))
        elseif switch_val == 5 then
        end
    end
    return true
    end

    EOC["EOC_DUST_REBORN_INITIAL"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "dust_reborn_teleport", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
    H.eoc_add_effect(H.u(ctx), "effect_dust_reborn", 2592000, nil, nil, nil)
    H.grant_mutation(H.u(ctx), "DUST_REBORN")
    services.messages.add(ctx:expand_text(services.translate("Part of your body and soul were divorced.")), "neutral")
    return true
    end

    eoc_fantasy_species_remove_threshold = function(ctx)
    H.lose_trait(H.u(ctx), "THRESH_SPECIES_ELF")
    H.lose_trait(H.u(ctx), "THRESH_SPECIES_DWARF")
    H.lose_trait(H.u(ctx), "THRESH_SPECIES_GOBLIN")
    H.lose_trait(H.u(ctx), "THRESH_SPECIES_LIZARDFOLK")
    H.lose_trait(H.u(ctx), "THRESH_SPECIES_RAVENFOLK")
    return true
    end
    EOC["EOC_FANTASY_SPECIES_REMOVE_THRESHOLD"] = eoc_fantasy_species_remove_threshold

    COND["EOC_FANTASY_SPECIES_TRANSFORM_PURIFIER"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "ELVEN_BUILD", "DWARVEN_BUILD", "GOBLIN_BUILD", "LIZARDFOLK_BUILD", "RAVENFOLK_BUILD" })
    end

    EOC["EOC_FANTASY_SPECIES_TRANSFORM_PURIFIER"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "ELVEN_BUILD", "DWARVEN_BUILD", "GOBLIN_BUILD", "LIZARDFOLK_BUILD", "RAVENFOLK_BUILD" }) then
        H.set_var("actor", H.u(ctx), ctx, "purifying_level", H.char_vitamin(H.u(ctx), "mutagen_human"))
        if H.char_has_trait(H.u(ctx), "ELVEN_BUILD") == 1 then
            H.adjust_vitamin(H.u(ctx), "mutagen_human", H.var_num(H.u(ctx), "purifying_level"), "-=")
            H.adjust_vitamin(H.u(ctx), "mutagen_species_elf", H.var_num(H.u(ctx), "purifying_level"), "+=")
        end
        if H.char_has_trait(H.u(ctx), "DWARVEN_BUILD") == 1 then
            H.adjust_vitamin(H.u(ctx), "mutagen_human", H.var_num(H.u(ctx), "purifying_level"), "-=")
            H.adjust_vitamin(H.u(ctx), "mutagen_species_dwarf", H.var_num(H.u(ctx), "purifying_level"), "+=")
        end
        if H.char_has_trait(H.u(ctx), "GOBLIN_BUILD") == 1 then
            H.adjust_vitamin(H.u(ctx), "mutagen_human", H.var_num(H.u(ctx), "purifying_level"), "-=")
            H.adjust_vitamin(H.u(ctx), "mutagen_species_goblin", H.var_num(H.u(ctx), "purifying_level"), "+=")
        end
        if H.char_has_trait(H.u(ctx), "LIZARDFOLK_BUILD") == 1 then
            H.adjust_vitamin(H.u(ctx), "mutagen_human", H.var_num(H.u(ctx), "purifying_level"), "-=")
            H.adjust_vitamin(H.u(ctx), "mutagen_species_lizardfolk", H.var_num(H.u(ctx), "purifying_level"), "+=")
        end
        if H.char_has_trait(H.u(ctx), "RAVENFOLK_BUILD") == 1 then
            H.adjust_vitamin(H.u(ctx), "mutagen_human", H.var_num(H.u(ctx), "purifying_level"), "-=")
            H.adjust_vitamin(H.u(ctx), "mutagen_species_ravenfolk", H.var_num(H.u(ctx), "purifying_level"), "+=")
        end
        return true
    end
    return false
    end

    EOC["EOC_FERAL_RADIATION_MAGE_MAGIC_FISSILE_IRRADIATES_YOU"] = function(ctx)
    H.set_char_val_extra(H.npc(ctx), "rad", (services.random.native_int(0, H.round_half_away(10)) + 10), "+=")
    if H.npc(ctx) then services.characters.emit(H.npc(ctx), "emit_rad_leak", 1) end
    return true
    end

    COND["EOC_GIANT_GROWTH_MUTATION_REMOVE"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "BIO_GIANT_GROWTH") == 1
    end

    EOC["EOC_GIANT_GROWTH_MUTATION_REMOVE"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "BIO_GIANT_GROWTH") == 1 then
        services.messages.add(ctx:expand_text(services.translate("Your body shrinks and warps as your size decreases!")), "bad")
        do
            local switch_val = H.var_num(H.u(ctx), "preshift_size")
            if switch_val == 1 then
                H.adjust_calories(H.u(ctx), 12, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 2 then
                H.adjust_calories(H.u(ctx), 6, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 3 then
                H.adjust_calories(H.u(ctx), 2, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 4 then
                H.adjust_calories(H.u(ctx), 1.5, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 5 then
            end
        end
        H.lose_trait(H.u(ctx), "BIO_GIANT_GROWTH")
        return true
    end
    return false
    end

    EOC["EOC_GIVE_COLD_AURA_OFF"] = function(ctx)
    return true
    end

    EOC["EOC_LASHING_TENTACLES_MUTATION"] = function(ctx)
    return true
    end

    EOC["EOC_LASHING_TENTACLES_MUTATION_REMOVE"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The tentacles recede back into your body.")), "bad")
    H.lose_trait(H.u(ctx), "BIO_LASHING_TENTACLES")
    return true
    end

    EOC["EOC_LOSE_CLOAK_OF_FROG_MUTATIONS"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("It wasn't easy being green.")), "mixed")
    H.lose_trait(H.u(ctx), "FRESHWATEROSMOSIS")
    H.lose_trait(H.u(ctx), "PHEROMONE_AMPHIBIAN")
    H.lose_trait(H.u(ctx), "AMPHIBIAN")
    return true
    end

    EOC["EOC_LOVES_SHINY_OBJECTS_FOLLOWUP_TRUE"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "shiny_count", (H.var_num(H.u(ctx), "shiny_count")) + (1))
    return true
    end

    COND["EOC_MAGICLYSM_MELEE_CHARACTER_REMOVE_INVISIBILITY_EFFECTS"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_shape_of_dust")) or (H.has_effect(H.u(ctx), "effect_technomancer_invisibility")) or (H.has_effect(H.u(ctx), "telepathic_ignorance_self"))
    end

    EOC["EOC_MAGICLYSM_MELEE_CHARACTER_REMOVE_INVISIBILITY_EFFECTS"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_shape_of_dust")) or (H.has_effect(H.u(ctx), "effect_technomancer_invisibility")) or (H.has_effect(H.u(ctx), "telepathic_ignorance_self")) then
        H.remove_effect(H.u(ctx), "effect_shape_of_dust")
        H.remove_effect(H.u(ctx), "effect_technomancer_invisibility")
        H.remove_effect(H.npc(ctx), "telepathic_ignorance")
        return true
    end
    return false
    end

    COND["EOC_MAGICLYSM_MELEE_MONSTER_REMOVE_INVISIBILITY_EFFECTS"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_shape_of_dust")) or (H.has_effect(H.u(ctx), "effect_technomancer_invisibility")) or (H.has_effect(H.u(ctx), "telepathic_ignorance_self"))
    end

    EOC["EOC_MAGICLYSM_MELEE_MONSTER_REMOVE_INVISIBILITY_EFFECTS"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_shape_of_dust")) or (H.has_effect(H.u(ctx), "effect_technomancer_invisibility")) or (H.has_effect(H.u(ctx), "telepathic_ignorance_self")) then
        H.remove_effect(H.u(ctx), "effect_shape_of_dust")
        H.remove_effect(H.u(ctx), "effect_technomancer_invisibility")
        H.remove_effect(H.npc(ctx), "telepathic_ignorance")
        return true
    end
    return false
    end

    COND["EOC_MAGICLYSM_ORB_OF_LIGHT_CLASSLESS_REMOVED_ON_DAMAGE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_classless_magic_light")
    end

    EOC["EOC_MAGICLYSM_ORB_OF_LIGHT_CLASSLESS_REMOVED_ON_DAMAGE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_classless_magic_light") then
        H.remove_effect(H.u(ctx), "effect_classless_magic_light")
        return true
    end
    return false
    end

    COND["EOC_MAGICLYSM_RAVENFOLK_HOARDER_UPDATE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "RAVENFOLK_BUILD") == 1) and (H.var_num(H.u(ctx), "has_ravenfolk_loves_gold_update") ~= 1)
    end

    EOC["EOC_MAGICLYSM_RAVENFOLK_HOARDER_UPDATE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "RAVENFOLK_BUILD") == 1) and (H.var_num(H.u(ctx), "has_ravenfolk_loves_gold_update") ~= 1) then
        H.grant_mutation(H.u(ctx), "LOVES_SHINY_OBJECTS")
        H.lose_trait(H.u(ctx), "HOARDER")
        H.set_var("actor", H.u(ctx), ctx, "has_ravenfolk_loves_gold_update", 1)
        services.messages.add(ctx:expand_text(services.translate("Your ravenfolk traits have been updated.")), "mixed")
        return true
    end
    return false
    end

    EOC["EOC_MAGICLYSM_SI_PRE_TELEPORT_LOCATION_CHECKING"] = function(ctx)
    if ((H.char_at_om_location(H.u(ctx), "open_air") or (H.char_near_om_loc(H.u(ctx), "sky_island_subcore", 1))) and ((H.creature_z(H.u(ctx))) == 6)) or ((H.char_near_om_loc(H.u(ctx), "sky_island_core", 1)) and ((H.creature_z(H.u(ctx))) == 7)) or (H.char_at_om_location(H.u(ctx), "open_air") and ((H.creature_z(H.u(ctx))) == 8)) or (H.char_at_om_location(H.u(ctx), "open_air") and ((H.creature_z(H.u(ctx))) == 9)) then
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "magiclysm_si_on_sky_island_location", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "started_teleport_on_island", 1)
    else
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "magiclysm_si_on_ground_location", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("actor", H.u(ctx), ctx, "started_teleport_on_island", 0)
    end
    return true
    end

    EOC["EOC_MAGICLYSM_SI_PRE_TELEPORT_POST_TELEPORT_FOLLOWUP"] = function(ctx)
    H.teleport_to_var(ctx, "global", nil, "OM_HQ_origin", { force = true })
    ccb.presentation.notice(ctx:expand_text(services.translate("With an internal twist, you're suddenly back on the island.")))
    H.remove_effect(H.u(ctx), "warpsickness")
    return true
    end

    COND["EOC_MAGICLYSM_WILL_O_THE_WISP_DRAINING_ATTACK"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    EOC["EOC_MAGICLYSM_WILL_O_THE_WISP_DRAINING_ATTACK"] = function(ctx)
    if H.u(ctx) ~= nil then
        H.set_var("context", nil, ctx, "attack_value", (100 + services.random.native_int(0, H.round_half_away(100))))
        H.adjust_calories(H.u(ctx), (ctx:get_number("attack_value") or 0), "-=", false)
        H.adjust_calories(H.u(ctx), (ctx:get_number("attack_value") or 0), "+=", ((H.global_var_num("true")) ~= 0))
        return true
    else
        H.eoc_add_effect(H.u(ctx), "effect_will_o_wisp_draining_monsters", H.rand_int(7200, 360000), nil, nil, nil)
        return false
    end
    end

    COND["EOC_NO_CASTING_FOR_EMPTY"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "MAGIC_EMPTY") == 1
    end

    EOC["EOC_NO_CASTING_FOR_EMPTY"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "MAGIC_EMPTY") == 1 then
        H.set_spell_adj(H.u(ctx), "difficulty", "", "", "magiclysm", 999, "=")
        H.set_spell_adj(H.u(ctx), "cost", "", "", "magiclysm", 999, "=")
        return true
    end
    return false
    end

    COND["EOC_PUT_ON_WILDSHAPE_CLOAK_BEAR"] = function(ctx)
        return ("wildshape_cloak_bear" == (H.var_str("context", nil, ctx, "itype", ""))) and (not (H.char_has_flag(H.u(ctx), "TEMPORARY_SHAPESHIFT")))
    end

    EOC["EOC_PUT_ON_WILDSHAPE_CLOAK_BEAR"] = function(ctx)
    if ("wildshape_cloak_bear" == (H.var_str("context", nil, ctx, "itype", ""))) and (not (H.char_has_flag(H.u(ctx), "TEMPORARY_SHAPESHIFT"))) then
        H.set_var("actor", H.u(ctx), ctx, "preshift_size", H.char_val_extra(H.u(ctx), "size"))
        do
            local switch_val = H.var_num(H.u(ctx), "preshift_size")
            if switch_val == 1 then
                H.adjust_calories(H.u(ctx), 12, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 2 then
                H.adjust_calories(H.u(ctx), 6, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 3 then
                H.adjust_calories(H.u(ctx), 2, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 4 then
                H.adjust_calories(H.u(ctx), 1.5, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 5 then
            end
        end
        return true
    end
    return false
    end

    COND["EOC_PUT_ON_WILDSHAPE_CLOAK_BEAR_REMOVE"] = function(ctx)
        return ("wildshape_cloak_bear" == (H.var_str("context", nil, ctx, "itype", "")))
    end

    EOC["EOC_PUT_ON_WILDSHAPE_CLOAK_BEAR_REMOVE"] = function(ctx)
    if "wildshape_cloak_bear" == (H.var_str("context", nil, ctx, "itype", "")) then
        do
            local switch_val = H.var_num(H.u(ctx), "preshift_size")
            if switch_val == 1 then
                H.adjust_calories(H.u(ctx), 12, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 2 then
                H.adjust_calories(H.u(ctx), 6, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 3 then
                H.adjust_calories(H.u(ctx), 2, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 4 then
                H.adjust_calories(H.u(ctx), 1.5, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 5 then
            end
        end
        return true
    end
    return false
    end

    COND["EOC_PUT_ON_WILDSHAPE_CLOAK_DEER"] = function(ctx)
        return ("wildshape_cloak_deer" == (H.var_str("context", nil, ctx, "itype", ""))) and (not (H.char_has_flag(H.u(ctx), "TEMPORARY_SHAPESHIFT")))
    end

    EOC["EOC_PUT_ON_WILDSHAPE_CLOAK_DEER"] = function(ctx)
    if ("wildshape_cloak_deer" == (H.var_str("context", nil, ctx, "itype", ""))) and (not (H.char_has_flag(H.u(ctx), "TEMPORARY_SHAPESHIFT"))) then
        H.set_var("actor", H.u(ctx), ctx, "preshift_size", H.char_val_extra(H.u(ctx), "size"))
        do
            local switch_val = H.var_num(H.u(ctx), "preshift_size")
            if switch_val == 1 then
                H.adjust_calories(H.u(ctx), 4, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 2 then
                H.adjust_calories(H.u(ctx), 2, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 3 then
            elseif switch_val == 4 then
                H.adjust_calories(H.u(ctx), 1.5, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 5 then
                H.adjust_calories(H.u(ctx), 3, "*=", ((H.global_var_num("true")) ~= 0))
            end
        end
        return true
    end
    return false
    end

    COND["EOC_PUT_ON_WILDSHAPE_CLOAK_DEER_FOLLOWUP"] = function(ctx)
        return ("wildshape_cloak_deer" == (H.var_str("context", nil, ctx, "itype", "")))
    end

    EOC["EOC_PUT_ON_WILDSHAPE_CLOAK_DEER_FOLLOWUP"] = function(ctx)
    if "wildshape_cloak_deer" == (H.var_str("context", nil, ctx, "itype", "")) then
        do
            local switch_val = H.var_num(H.u(ctx), "preshift_size")
            if switch_val == 1 then
                H.adjust_calories(H.u(ctx), 4, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 2 then
                H.adjust_calories(H.u(ctx), 2, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 3 then
            elseif switch_val == 4 then
                H.adjust_calories(H.u(ctx), 1.5, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 5 then
                H.adjust_calories(H.u(ctx), 3, "/=", ((H.global_var_num("true")) ~= 0))
            end
        end
        return true
    end
    return false
    end

    COND["EOC_PUT_ON_WILDSHAPE_CLOAK_FISH"] = function(ctx)
        return ("wildshape_cloak_fish" == (H.var_str("context", nil, ctx, "itype", ""))) and (not (H.char_has_flag(H.u(ctx), "TEMPORARY_SHAPESHIFT")))
    end

    EOC["EOC_PUT_ON_WILDSHAPE_CLOAK_FISH"] = function(ctx)
    if ("wildshape_cloak_fish" == (H.var_str("context", nil, ctx, "itype", ""))) and (not (H.char_has_flag(H.u(ctx), "TEMPORARY_SHAPESHIFT"))) then
        H.set_var("actor", H.u(ctx), ctx, "preshift_size", H.char_val_extra(H.u(ctx), "size"))
        do
            local switch_val = H.var_num(H.u(ctx), "preshift_size")
            if switch_val == 1 then
            elseif switch_val == 2 then
                H.adjust_calories(H.u(ctx), 2, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 3 then
                H.adjust_calories(H.u(ctx), 4, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 4 then
                H.adjust_calories(H.u(ctx), 6, "/=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 5 then
                H.adjust_calories(H.u(ctx), 10, "/=", ((H.global_var_num("true")) ~= 0))
            end
        end
        return true
    end
    return false
    end

    COND["EOC_PUT_ON_WILDSHAPE_CLOAK_FISH_REMOVE"] = function(ctx)
        return ("wildshape_cloak_fish" == (H.var_str("context", nil, ctx, "itype", "")))
    end

    EOC["EOC_PUT_ON_WILDSHAPE_CLOAK_FISH_REMOVE"] = function(ctx)
    if "wildshape_cloak_fish" == (H.var_str("context", nil, ctx, "itype", "")) then
        do
            local switch_val = H.var_num(H.u(ctx), "preshift_size")
            if switch_val == 1 then
            elseif switch_val == 2 then
                H.adjust_calories(H.u(ctx), 2, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 3 then
                H.adjust_calories(H.u(ctx), 4, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 4 then
                H.adjust_calories(H.u(ctx), 6, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 5 then
                H.adjust_calories(H.u(ctx), 10, "*=", ((H.global_var_num("true")) ~= 0))
            end
        end
        return true
    end
    return false
    end

    EOC["EOC_ROCK_TROLL_TURN_TO_STONE"] = function(ctx)
    H.transform_pos_radius(H.creature_pos(H.npc(ctx)), 0, "ter_rock_troll_death")
    return true
    end

    COND["EOC_RUST_MONSTER_DETECT_METAL"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    EOC["EOC_RUST_MONSTER_DETECT_METAL"] = function(ctx)
    if H.u(ctx) ~= nil then
        H.eoc_loc_var(H.npc(ctx), ctx, "context", "loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true } }, { "EOC_RUST_MONSTER_DETECT_METAL_TRUE" }, {  })
        return true
    end
    return false
    end

    EOC["EOC_RUST_MONSTER_DETECT_METAL_TRUE"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "rust_monster_polymorph_to_hostile", false, { target = H.get_tripoint_var("context", nil, ctx, "loc") })
    H.eoc_cast_spell(H.u(ctx), "rust_monster_increase_aggression", false, { target = H.get_tripoint_var("context", nil, ctx, "loc") })
    return true
    end

    EOC["EOC_RUST_MONSTER_INCREASE_AGGRESSION"] = function(ctx)
    H.set_char_val_extra(H.u(ctx), "anger", 50, "=")
    return true
    end

    EOC["EOC_RUST_MONSTER_RUSTING_FALSE"] = function(ctx)
    H.set_char_val_extra(H.u(ctx), "anger", 0, "=")
    return true
    end

    EOC["EOC_RUST_MONSTER_RUSTING_TRUE"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Your <npc_name> rusts away to dust!")), "bad")
    H.kill_creature(H.npc(ctx))
    return true
    end

    EOC["EOC_SHAPESHIFTING_ARMOR_CHECK_RETURN_ARMOR_TO_NORMAL"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { flags = { "SHAPESHIFTED_ARMOR" } } }, { "EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM_REMOVE_FLAGS" }, {  })
    return true
    end

    EOC["EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true } }, { "EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM_APPLY_FLAGS" }, {  })
    return true
    end

    EOC["EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM_APPLY_FLAGS"] = function(ctx)
    if (not (H.char_has_flag(H.npc(ctx), "SEMITANGIBLE"))) and (not (H.char_has_flag(H.npc(ctx), "UNRESTRICTED"))) and (not (H.char_has_flag(H.npc(ctx), "INTEGRATED"))) then
        H.set_item_flag(H.npc(ctx), "SHAPESHIFTED_ARMOR", true)
        H.set_item_flag(H.npc(ctx), "SEMITANGIBLE", true)
        H.set_item_flag(H.npc(ctx), "UNRESTRICTED", true)
        H.set_item_flag(H.npc(ctx), "INTANGIBLE_ARMOR", true)
        H.set_item_flag(H.npc(ctx), "UNBREAKABLE", true)
    end
    return true
    end

    EOC["EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM_REMOVE_FLAGS"] = function(ctx)
    H.set_item_flag(H.npc(ctx), "SEMITANGIBLE", false)
    H.set_item_flag(H.npc(ctx), "INTANGIBLE_ARMOR", false)
    H.set_item_flag(H.npc(ctx), "UNRESTRICTED", false)
    H.set_item_flag(H.npc(ctx), "SHAPESHIFTED_ARMOR", false)
    H.set_item_flag(H.npc(ctx), "UNBREAKABLE", false)
    return true
    end

    COND["EOC_SOUL_AFTERBURNER"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "soul_burn"))
    end

    EOC["EOC_SOUL_AFTERBURNER"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "soul_burn")) then
        services.messages.add(ctx:expand_text(services.translate("You gain a sudden burst of speed!")), "good")
        H.eoc_cast_spell(H.u(ctx), "soul_afterburner_real", false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Burning your soul before it healed only resulted in some damage to your body.")), "bad")
        H.eoc_cast_spell(H.u(ctx), "soul_afterburner_cooldown_backlash", false, nil)
        return false
    end
    end

    COND["EOC_STARE1"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "MAGICAL_MIND_PROTECTION") or (H.u(ctx) ~= nil and H.safe_id('json_flag', "MAGICAL_MIND_PROTECTION") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "MAGICAL_MIND_PROTECTION")).value == true)
    end

    EOC["EOC_STARE1"] = function(ctx)
    if H.char_has_flag(H.u(ctx), "MAGICAL_MIND_PROTECTION") or (H.u(ctx) ~= nil and H.safe_id('json_flag', "MAGICAL_MIND_PROTECTION") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "MAGICAL_MIND_PROTECTION")).value == true) then
        services.messages.add(ctx:expand_text(services.translate("You sense <npc_name> trying to enter your mind, but your magic protects you!")), "warning")
        return true
    else
        H.run_eoc("EOC_STARE2", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_THAUMIC_ZOMBIES_INCREASE_DIFFICULTY"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_thaumic_zombie_magical_disruption")
    end

    EOC["EOC_THAUMIC_ZOMBIES_INCREASE_DIFFICULTY"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_thaumic_zombie_magical_disruption") then
        H.set_spell_adj(H.u(ctx), "difficulty", "", "", "magiclysm", 2, "=")
        H.set_spell_adj(H.u(ctx), "cost", "", "", "magiclysm", 0.25, "=")
        return true
    end
    return false
    end

    COND["SUN_MAGE_BUFF"] = function(ctx)
        return ((not services.gameplay.environment.is_night()) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.char_has_trait(H.u(ctx), "SUN_MAGE") == 1)) or H.char_has_items(H.u(ctx), "pocket_sun", 1, 0)
    end

    EOC["SUN_MAGE_BUFF"] = function(ctx)
    if ((not services.gameplay.environment.is_night()) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.char_has_trait(H.u(ctx), "SUN_MAGE") == 1)) or H.char_has_items(H.u(ctx), "pocket_sun", 1, 0) then
        H.eoc_add_effect(H.u(ctx), "sun_mage_buff", 600, nil, 1, nil)
        return true
    end
    return false
    end

    COND["EOC_CATOBLEPAS_GAZE"] = function(ctx)
        return (not (H.char_has_flag(H.u(ctx), "BLIND"))) and (not (H.has_effect(H.u(ctx), "BLIND"))) and (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "BLIND") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "BLIND")).value == true))
    end

    EOC["EOC_CATOBLEPAS_GAZE"] = function(ctx)
    if (not (H.char_has_flag(H.u(ctx), "BLIND"))) and (not (H.has_effect(H.u(ctx), "BLIND"))) and (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "BLIND") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "BLIND")).value == true)) then
        eoc_catoblepas_gaze_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_CONDITION_CHECK_ELF_IN_THE_WILD_ON_OMT_ENTER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "ELVEN_NEED_FOR_WILDERNESS") == 1
    end

    EOC["EOC_CONDITION_CHECK_ELF_IN_THE_WILD_ON_OMT_ENTER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "ELVEN_NEED_FOR_WILDERNESS") == 1 then
        eoc_condition_check_elf_in_the_wild_on_omt_enter_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_DEMON_POSSESSION"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "HUGE") == 1)) and (not (H.char_has_trait(H.u(ctx), "HUGE_OK") == 1))
    end

    EOC["EOC_DEMON_POSSESSION"] = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "HUGE") == 1)) and (not (H.char_has_trait(H.u(ctx), "HUGE_OK") == 1)) then
        services.messages.add(ctx:expand_text(services.translate("Your body swells and warps as your size increases!")), "good")
        H.set_var("actor", H.u(ctx), ctx, "preshift_size", H.char_val_extra(H.u(ctx), "size"))
        do
            local switch_val = H.var_num(H.u(ctx), "preshift_size")
            if switch_val == 1 then
                H.adjust_calories(H.u(ctx), 12, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 2 then
                H.adjust_calories(H.u(ctx), 6, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 3 then
                H.adjust_calories(H.u(ctx), 2, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 4 then
                H.adjust_calories(H.u(ctx), 1.5, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 5 then
            end
        end
        H.eoc_cast_spell(H.u(ctx), "demonic_possession_real", false, nil)
        H.schedule_eoc(math.floor(((H.char_spell_level(H.u(ctx), "demonic_possession") * 309) + 3600)), "eoc:EOC_DEMON_POSSESSION_REMOVE")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Your body fills with demonic power!")), "good")
        H.eoc_cast_spell(H.u(ctx), "demonic_possession_real", false, nil)
        H.schedule_eoc(math.floor(((H.char_spell_level(H.u(ctx), "demonic_possession") * 309) + 3600)), "eoc:EOC_DEMON_POSSESSION_REMOVE")
        return false
    end
    end

    COND["EOC_FANTASY_SPECIES_REMOVE_THRESHOLD_GAME_START"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "ELVEN_BUILD", "DWARVEN_BUILD", "GOBLIN_BUILD", "LIZARDFOLK_BUILD", "RAVENFOLK_BUILD" })
    end

    EOC["EOC_FANTASY_SPECIES_REMOVE_THRESHOLD_GAME_START"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "ELVEN_BUILD", "DWARVEN_BUILD", "GOBLIN_BUILD", "LIZARDFOLK_BUILD", "RAVENFOLK_BUILD" }) then
        eoc_fantasy_species_remove_threshold(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_FANTASY_SPECIES_REMOVE_THRESHOLD_RECURRENCE"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "ELVEN_BUILD", "DWARVEN_BUILD", "GOBLIN_BUILD", "LIZARDFOLK_BUILD", "RAVENFOLK_BUILD" })
    end

    EOC["EOC_FANTASY_SPECIES_REMOVE_THRESHOLD_RECURRENCE"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "ELVEN_BUILD", "DWARVEN_BUILD", "GOBLIN_BUILD", "LIZARDFOLK_BUILD", "RAVENFOLK_BUILD" }) then
        eoc_fantasy_species_remove_threshold(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_GIANT_GROWTH_MUTATION"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "HUGE") == 1)) and (not (H.char_has_trait(H.u(ctx), "HUGE_OK") == 1)) and (not (H.char_has_trait(H.u(ctx), "BIO_GIANT_GROWTH") == 1))
    end

    EOC["EOC_GIANT_GROWTH_MUTATION"] = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "HUGE") == 1)) and (not (H.char_has_trait(H.u(ctx), "HUGE_OK") == 1)) and (not (H.char_has_trait(H.u(ctx), "BIO_GIANT_GROWTH") == 1)) then
        services.messages.add(ctx:expand_text(services.translate("Your body swells and warps as your size increases!")), "good")
        H.set_var("actor", H.u(ctx), ctx, "preshift_size", H.char_val_extra(H.u(ctx), "size"))
        do
            local switch_val = H.var_num(H.u(ctx), "preshift_size")
            if switch_val == 1 then
                H.adjust_calories(H.u(ctx), 12, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 2 then
                H.adjust_calories(H.u(ctx), 6, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 3 then
                H.adjust_calories(H.u(ctx), 2, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 4 then
                H.adjust_calories(H.u(ctx), 1.5, "*=", ((H.global_var_num("true")) ~= 0))
            elseif switch_val == 5 then
            end
        end
        H.grant_mutation(H.u(ctx), "BIO_GIANT_GROWTH")
        H.schedule_eoc(math.floor((((H.char_spell_level(H.u(ctx), "biomancer_giant_growth") * 40) + 300) * H._jm_transformation_proficiency_modifier(ctx))), "eoc:EOC_GIANT_GROWTH_MUTATION_REMOVE")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You are already enormous--the spell cannot make you any larger!")), "neutral")
        return false
    end
    end

    COND["EOC_GAIN_CLOAK_OF_FROG_MUTATIONS"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "THRESH_BATRACHIAN") == 1)
    end

    EOC["EOC_GAIN_CLOAK_OF_FROG_MUTATIONS"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "THRESH_BATRACHIAN") == 1) then
        H.grant_mutation(H.u(ctx), "FRESHWATEROSMOSIS")
        H.grant_mutation(H.u(ctx), "PHEROMONE_AMPHIBIAN")
        H.grant_mutation(H.u(ctx), "AMPHIBIAN")
        H.schedule_eoc(H.rand_int(((H.char_spell_level(H.u(ctx), "stormshaper_cloak_of_frog") * 3750) + 15000) * H._jm_transformation_proficiency_modifier(ctx), ((H.char_spell_level(H.u(ctx), "stormshaper_cloak_of_frog") * 3750) + 15000) * H._jm_transformation_proficiency_modifier(ctx)), "eoc:EOC_LOSE_CLOAK_OF_FROG_MUTATIONS")
        return true
    else
        return false
    end
    end

    COND["EOC_MAGICLYSM_SI_POST_TELEPORT_FOLLOWUP"] = function(ctx)
        return ((H.var_num(H.u(ctx), "started_teleport_on_island") == 0) and (((H.char_at_om_location(H.u(ctx), "open_air") or (H.char_near_om_loc(H.u(ctx), "sky_island_subcore", 1))) and ((H.creature_z(H.u(ctx))) == 6)) or ((H.char_near_om_loc(H.u(ctx), "sky_island_core", 1)) and ((H.creature_z(H.u(ctx))) == 7)) or (H.char_at_om_location(H.u(ctx), "open_air") and ((H.creature_z(H.u(ctx))) == 8)) or (H.char_at_om_location(H.u(ctx), "open_air") and ((H.creature_z(H.u(ctx))) == 9)))) == true
    end

    EOC["EOC_MAGICLYSM_SI_POST_TELEPORT_FOLLOWUP"] = function(ctx)
    if (H.var_num(H.u(ctx), "started_teleport_on_island") == 0) and (((H.char_at_om_location(H.u(ctx), "open_air") or (H.char_near_om_loc(H.u(ctx), "sky_island_subcore", 1))) and ((H.creature_z(H.u(ctx))) == 6)) or ((H.char_near_om_loc(H.u(ctx), "sky_island_core", 1)) and ((H.creature_z(H.u(ctx))) == 7)) or (H.char_at_om_location(H.u(ctx), "open_air") and ((H.creature_z(H.u(ctx))) == 8)) or (H.char_at_om_location(H.u(ctx), "open_air") and ((H.creature_z(H.u(ctx))) == 9))) then
        if H.char_has_trait(H.u(ctx), "awayfromhome") == 1 then
            H.teleport_to_var(ctx, "actor", H.u(ctx), "magiclysm_si_on_ground_location", { force = true })
            ccb.presentation.notice(ctx:expand_text(services.translate("You briefly see the familiar sights of the floating island before you feel a wrenching sensation and you're suddenly back on the surface.  Whatever powers have put you in this situation must not be happy with you trying to circumvent the rules.")))
            H.set_var("global", nil, ctx, "timeawayfromhome", (H.global_var_num("timeawayfromhome")) + (1))
        end
        return true
    else
        if (H.var_num(H.u(ctx), "started_teleport_on_island") == 1) and (not (((H.char_at_om_location(H.u(ctx), "open_air") or (H.char_near_om_loc(H.u(ctx), "sky_island_subcore", 1))) and ((H.creature_z(H.u(ctx))) == 6)) or ((H.char_near_om_loc(H.u(ctx), "sky_island_core", 1)) and ((H.creature_z(H.u(ctx))) == 7)) or (H.char_at_om_location(H.u(ctx), "open_air") and ((H.creature_z(H.u(ctx))) == 8)) or (H.char_at_om_location(H.u(ctx), "open_air") and ((H.creature_z(H.u(ctx))) == 9)))) then
            ccb.presentation.notice(ctx:expand_text(services.translate("As you come out of the darkness and the cold and see the surface, you feel a sudden wrenching sensation.  Pain washes over your entire body as your vision goes red, and the air burns as you take in a ragged breath.  The powers behind your situation are not happy at your attempt to circumvent their rules.")))
            H.eoc_add_effect(H.u(ctx), "warpsickness", -1, nil, 3, nil)
            H.schedule_eoc(math.floor((180 * ((H.global_var_num("bonuspulses") > 0) and (H.global_var_num("bonuspulses") * 60) or (1)))), "eoc:EOC_MAGICLYSM_SI_PRE_TELEPORT_POST_TELEPORT_FOLLOWUP")
        end
        return false
    end
    end

    EOC["EOC_RUST_MONSTER_RUSTING"] = function(ctx)
    H.eoc_run_inv_eocs(H.npc(ctx), ctx, "random", nil, { { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true } }, { "EOC_RUST_MONSTER_RUSTING_TRUE" }, { "EOC_RUST_MONSTER_RUSTING_FALSE" })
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
        H.run_eoc("EOC_STARE1", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_MAGICLYSM_SI_PRE_TELEPORT_POWER_CHECKING"] = function(ctx)
        return (("translocate_self" == (H.var_str("context", nil, ctx, "spell", ""))) or ("magus_word_of_recall" == (H.var_str("context", nil, ctx, "spell", ""))))
    end

    EOC["EOC_MAGICLYSM_SI_PRE_TELEPORT_POWER_CHECKING"] = function(ctx)
    if ("translocate_self" == (H.var_str("context", nil, ctx, "spell", ""))) or ("magus_word_of_recall" == (H.var_str("context", nil, ctx, "spell", ""))) then
        H.schedule_eoc(1, "eoc:EOC_MAGICLYSM_SI_POST_TELEPORT_FOLLOWUP")
        return true
    end
    return false
    end

end
