-- Domain EOC handlers: Xedra_Evolved / eoc_changeling_courts
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_changeling_spring_healing_increase_while_outside_apply_effect
    local eoc_changeling_spring_remove_fatigue_and_sleep_deprivation_initiate_removal
    local eoc_full_morale_neutralization
    local eoc_xe_iron_intolerance_wearing_iron_followup
    local eoc_xe_iron_intolerance_wearing_steel_followup

    COND["EOC_ARVORE_SEED_BEARER_SWITCH_EFFECTS_WINTER"] = function(ctx)
        return services.time_snapshot().season_id == string.lower("winter")
    end

    EOC["EOC_ARVORE_SEED_BEARER_SWITCH_EFFECTS_WINTER"] = function(ctx)
    if services.time_snapshot().season_id == string.lower("winter") then
        H.schedule_eoc(86400, "eoc:EOC_ARVORE_SEED_BEARER_SWITCH_EFFECTS_WINTER")
        return true
    else
        H.eoc_add_effect(H.u(ctx), "effect_arvore_seedbearer_available", -1, nil, nil, nil)
        return false
    end
    end

    COND["EOC_CHANGELING_AUTUMN_CHANGE_WEATHER_DENSE_FOG_REMOVE"] = function(ctx)
        return H.global_var_num("magic_weather_dense_fog") == 1
    end

    EOC["EOC_CHANGELING_AUTUMN_CHANGE_WEATHER_DENSE_FOG_REMOVE"] = function(ctx)
    if H.global_var_num("magic_weather_dense_fog") == 1 then
        if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
            services.messages.add(ctx:expand_text(services.translate("The thick fog begins to disperse.")), "neutral")
        end
        H.remove_effect(H.u(ctx), "effect_controlling_weather_fog")
        H.schedule_eoc(H.rand_int(15, 45), "eoc:EOC_CALL_NEXT_WEATHER")
        H.set_var("global", nil, ctx, "magic_weather_dense_fog", 0)
        return true
    end
    return false
    end

    COND["EOC_CHANGELING_AUTUMN_FREEZE_IN_PLACE_CANCEL"] = function(ctx)
        return ("effect_changeling_autumn_freeze_in_place_self" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_CHANGELING_AUTUMN_FREEZE_IN_PLACE_CANCEL"] = function(ctx)
    if "effect_changeling_autumn_freeze_in_place_self" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.eoc_cast_spell(H.u(ctx), "changeling_autumn_freeze_in_place_remover", false, nil)
        return true
    end
    return false
    end

    COND["EOC_CHANGELING_AUTUMN_SCARE_ANIMALS"] = function(ctx)
        return (not (H.u(ctx) ~= nil)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ROBOT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ROBOT")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ROBOT_FLYING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ROBOT_FLYING")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "NETHER")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "NETHER_BURROWING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "NETHER_BURROWING")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "FERAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FERAL")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "RENFIELD") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "RENFIELD")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "HORROR") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "HORROR")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ABERRATION") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ABERRATION")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "NIGHTMARE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "NIGHTMARE")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "MIGO")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "SLIME") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SLIME")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "PLANT")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "FUNGUS") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FUNGUS")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "CYBORG") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "CYBORG")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "CHANGELING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "CHANGELING")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ARVORE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ARVORE")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "HOMULLUS") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "HOMULLUS")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "IERDE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "IERDE")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "SALAMANDER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SALAMANDER")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "SYLPH") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SYLPH")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "UNDINE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "UNDINE")).value == true)))
    end

    EOC["EOC_CHANGELING_AUTUMN_SCARE_ANIMALS"] = function(ctx)
    if (not (H.u(ctx) ~= nil)) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ROBOT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ROBOT")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ROBOT_FLYING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ROBOT_FLYING")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "NETHER")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "NETHER_BURROWING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "NETHER_BURROWING")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "FERAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FERAL")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "VAMPIRE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "VAMPIRE")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "RENFIELD") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "RENFIELD")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "HORROR") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "HORROR")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ABERRATION") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ABERRATION")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "NIGHTMARE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "NIGHTMARE")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "MIGO")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "SLIME") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SLIME")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "PLANT")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "FUNGUS") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FUNGUS")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "CYBORG") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "CYBORG")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "CHANGELING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "CHANGELING")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ARVORE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ARVORE")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "HOMULLUS") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "HOMULLUS")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "IERDE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "IERDE")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "SALAMANDER") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SALAMANDER")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "SYLPH") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SYLPH")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "UNDINE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "UNDINE")).value == true))) then
        if not (H.has_effect(H.u(ctx), "effect_changeling_autumn_scare_animals")) then
            H.set_char_val_extra(H.u(ctx), "morale", ((((25 + ((H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 2) + (H.char_skill(H.u(ctx), "gramarye") * 4))) * H.global_var_num("global_what_is_the_season")) == 1) and (0.5) or (1)), "-=")
            H.eoc_add_effect(H.u(ctx), "effect_changeling_autumn_scare_animals", 300, nil, nil, nil)
        end
        return true
    end
    return false
    end

    EOC["EOC_CHANGELING_AUTUMN_TIME_FELLS_MIGHTY_WARRIOR"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", (((25.19 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 2.84)) + (H.char_skill(H.u(ctx), "gramarye") * 4.25)) * ((H.global_var_num("global_what_is_the_season") == 3) and (3) or (1))))
    H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", (((50.69 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 6.18)) + (H.char_skill(H.u(ctx), "gramarye") * 11.14)) * ((H.global_var_num("global_what_is_the_season") == 3) and (3) or (1))))
    if H.u(ctx) ~= nil then
        H.remove_effect(H.u(ctx), "effect_changeling_autumn_wither_with_time_character")
        H.eoc_add_effect(H.u(ctx), "effect_changeling_autumn_wither_with_time_character", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
    else
        H.remove_effect(H.u(ctx), "effect_changeling_autumn_wither_with_time_monster")
        H.eoc_add_effect(H.u(ctx), "effect_changeling_autumn_wither_with_time_monster", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
    end
    return true
    end

    EOC["EOC_CHANGELING_AUTUMN_TOUCH_OF_FRAILTY"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", (((5.62 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 1.85)) + (H.char_skill(H.u(ctx), "gramarye") * 2.53)) * ((H.global_var_num("global_what_is_the_season") == 3) and (3) or (1))))
    H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", (((12.35 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 3.85)) + (H.char_skill(H.u(ctx), "gramarye") * 4.98)) * ((H.global_var_num("global_what_is_the_season") == 3) and (3) or (1))))
    if H.u(ctx) ~= nil then
        H.remove_effect(H.u(ctx), "effect_changeling_autumn_touch_of_frailty_character")
        H.eoc_add_effect(H.u(ctx), "effect_changeling_autumn_touch_of_frailty_character", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
    else
        H.remove_effect(H.u(ctx), "effect_changeling_autumn_touch_of_frailty_monster")
        H.eoc_add_effect(H.u(ctx), "effect_changeling_autumn_touch_of_frailty_monster", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
    end
    return true
    end

    EOC["EOC_CHANGELING_GLOBAL_SET_SEASON_FOR_JMATH"] = function(ctx)
    if services.time_snapshot().season_id == string.lower("spring") then
        H.set_var("global", nil, ctx, "global_what_is_the_season", 1)
    end
    if services.time_snapshot().season_id == string.lower("summer") then
        H.set_var("global", nil, ctx, "global_what_is_the_season", 2)
    end
    if services.time_snapshot().season_id == string.lower("autumn") then
        H.set_var("global", nil, ctx, "global_what_is_the_season", 3)
    end
    if services.time_snapshot().season_id == string.lower("winter") then
        H.set_var("global", nil, ctx, "global_what_is_the_season", 4)
    end
    return true
    end

    COND["EOC_CHANGELING_NOBLE_MOVEMENT_BUFFS"] = function(ctx)
        return (H.char_snap(H.u(ctx)) or {}).npc == true
    end

    EOC["EOC_CHANGELING_NOBLE_MOVEMENT_BUFFS"] = function(ctx)
    if (H.char_snap(H.u(ctx)) or {}).npc == true then
        H.set_var("actor", H.u(ctx), ctx, "glamoured_changeling_noble_traits", H.char_sum_traits_cat(H.npc(ctx), "FAIR_FOLK_NOBLE", "ALL"))
        H.set_var("actor", H.u(ctx), ctx, "glamoured_deduction_movement_buff", H.char_skill(H.npc(ctx), "gramarye"))
        H.eoc_add_effect(H.u(ctx), "effect_changeling_noble_movement_buffs_ally", services.random.native_float((((H.var_num(H.u(ctx), "glamoured_changeling_noble_traits") * 5.5) + (H.var_num(H.u(ctx), "glamoured_deduction_movement_buff") * 39)) + 225), (((H.var_num(H.u(ctx), "glamoured_changeling_noble_traits") * 12.3) + (H.var_num(H.u(ctx), "glamoured_deduction_movement_buff") * 89)) + 691)), nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Your stretch your limbs and bounce on your heels.")), "neutral")
        H.eoc_add_effect(H.u(ctx), "effect_changeling_noble_movement_buffs", services.random.native_float((((H.char_sum_traits_cat(H.u(ctx), "FAIR_FOLK_NOBLE", "ALL") * 5.5) + (H.char_skill(H.u(ctx), "gramarye") * 39)) + 225), (((H.char_sum_traits_cat(H.u(ctx), "FAIR_FOLK_NOBLE", "ALL") * 12.3) + (H.char_skill(H.u(ctx), "gramarye") * 89)) + 691)), nil, nil, nil)
        return false
    end
    end

    EOC["EOC_CHANGELING_NOBLE_RIGHT_OF_PASSAGE_deactivate_future"] = function(ctx)
    H.deactivate_mutation(H.u(ctx), "CHANGELING_NOBLE_RIGHT_OF_PASSAGE")
    return true
    end

    EOC["EOC_CHANGELING_NO_CASTING_OTHER_GLAMOURS_CHECKER"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_changeling_using_glamour_removes_checker", -1, nil, nil, nil)
    return true
    end

    eoc_changeling_spring_healing_increase_while_outside_apply_effect = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_changeling_spring_healing_increase_while_outside", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
    if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
        services.messages.add(ctx:expand_text(services.translate("You feel a warm sensation spread over your entire body.")), "good")
    end
    return true
    end
    EOC["EOC_CHANGELING_SPRING_HEALING_INCREASE_WHILE_OUTSIDE_APPLY_EFFECT"] = eoc_changeling_spring_healing_increase_while_outside_apply_effect

    COND["EOC_CHANGELING_SPRING_MINOR_RESTORE_STAMINA_AND_PAIN"] = function(ctx)
        return ((H.char_terrain_has_flag(H.u(ctx), "PLOWABLE")) or (H.char_terrain_id(H.u(ctx)) == "t_forestfloor")) == true
    end

    EOC["EOC_CHANGELING_SPRING_MINOR_RESTORE_STAMINA_AND_PAIN"] = function(ctx)
    if (H.char_terrain_has_flag(H.u(ctx), "PLOWABLE")) or (H.char_terrain_id(H.u(ctx)) == "t_forestfloor") then
        local _a84 = H.u(ctx)
        if _a84 then services.characters.adjust(_a84, { pain = math.floor(-(services.random.native_int(0, H.round_half_away(2)) + 1)) }) end
        H.set_char_val_extra(H.u(ctx), "stamina", (1000 + ((H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 30) - (H.char_skill(H.u(ctx), "gramarye") * 25))), "+=")
        H.transform_pos_radius(H.creature_pos(H.u(ctx)), 0, "ter_changeling_spring_verdant_vitality")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You need to be standing on vegetation to drawn on its vitality.")), "bad")
        return false
    end
    end

    eoc_changeling_spring_remove_fatigue_and_sleep_deprivation_initiate_removal = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) >= 1 then
        H.set_char_val_extra(H.u(ctx), "sleepiness", ((50 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 12)) * services.random.native_float(0.5, 1.5)), "-=")
        services.messages.add(ctx:expand_text(services.translate("Your tiredness just seems to fall away.")), "good")
    end
    if H.char_val_extra(H.u(ctx), "sleep_deprivation") >= 1 then
        H.set_char_val_extra(H.u(ctx), "sleep_deprivation", ((100 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 24)) * services.random.native_float(0.5, 1.5)), "-=")
    end
    if (((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) < 0 then
        H.set_char_val_extra(H.u(ctx), "sleepiness", 0, "=")
    end
    if H.char_val_extra(H.u(ctx), "sleep_deprivation") < 0 then
        H.set_char_val_extra(H.u(ctx), "sleep_deprivation", 0, "=")
    end
    return true
    end
    EOC["EOC_CHANGELING_SPRING_REMOVE_FATIGUE_AND_SLEEP_DEPRIVATION_INITIATE_REMOVAL"] = eoc_changeling_spring_remove_fatigue_and_sleep_deprivation_initiate_removal

    EOC["EOC_CHANGELING_SPRING_SUMMON_FLOWER_WARRIORS"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", ((30.51 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 5.1)) + (H.char_skill(H.u(ctx), "gramarye") * 9.52)))
    H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", ((75.12 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 12.04)) + (H.char_skill(H.u(ctx), "gramarye") * 21.85)))
    services.messages.add(ctx:expand_text(services.translate("Select foliage.")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "changeling_spring_summon_flower_warriors_location") and 1 or 0)) then
        if (H.pos_terrain_has_flag(H.get_tripoint_var("context", nil, ctx, "changeling_spring_summon_flower_warriors_location"), "PLOWABLE")) or (H.pos_terrain_has_flag(H.get_tripoint_var("context", nil, ctx, "changeling_spring_summon_flower_warriors_location"), "TREE")) or (H.pos_terrain_has_flag(H.get_tripoint_var("context", nil, ctx, "changeling_spring_summon_flower_warriors_location"), "SHRUB")) or (H.pos_terrain_has_flag(H.get_tripoint_var("context", nil, ctx, "changeling_spring_summon_flower_warriors_location"), "YOUNG")) then
            do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_fetch_daffodil_warrior_player") or H.safe_id('monster_group', "mon_fetch_daffodil_warrior_player"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(math.min(((1 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 0.1)) + (H.char_skill(H.u(ctx), "gramarye") * 0.3)), 16)), min_radius = 1, max_radius = 4, lifespan = services.time.duration_from_turns(math.floor((services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")) * ((H.global_var_num("global_what_is_the_season") == 3) and (0.6) or (1))))) }); 
                if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("The foliage grows and sprouts in a flash and a daffodil warrior steps forth.")), 'warning') end
            end end
        else
            services.messages.add(ctx:expand_text(services.translate("You must spin the daffodil warriors out of greenery.")), "bad")
        end
    else
        services.messages.add(ctx:expand_text(services.translate("Canceled")), "neutral")
    end
    return true
    end

    COND["EOC_CHANGELING_SPRING_SUMMON_RAIN_SHOWER"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15))
    end

    EOC["EOC_CHANGELING_SPRING_SUMMON_RAIN_SHOWER"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15)) then
        if H.var_num(H.u(ctx), "weather_change_limit") == 3 then
            services.messages.add(ctx:expand_text(services.translate("You unweave the glamour controlling the weather.")), "good")
            H.set_var("actor", H.u(ctx), ctx, "weather_change_limit", 0)
            H.remove_effect(H.u(ctx), "effect_controlling_weather")
            H.remove_effect(H.u(ctx), "effect_controlling_weather_lightningstorm")
        else
            H.remove_effect(H.u(ctx), "effect_controlling_weather")
            services.messages.add(ctx:expand_text(services.translate("You spin some glamour into the skies.")), "good")
            H.set_var("actor", H.u(ctx), ctx, "weather_change_limit", 3)
            H.set_var("actor", H.u(ctx), ctx, "weather_stage_up_lower_bound", (45 / H._jm_selkie_has_weather_mastery(ctx)))
            H.set_var("actor", H.u(ctx), ctx, "weather_stage_up_upper_bound", (150 / H._jm_selkie_has_weather_mastery(ctx)))
            H.eoc_add_effect(H.u(ctx), "effect_controlling_weather_rains", 21600, nil, nil, nil)
            H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", (((556.53 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 146.77)) + (H.char_skill(H.u(ctx), "gramarye") * 267.49)) * H._jm_selkie_has_weather_mastery(ctx)))
            H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", (((1256.5 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 205.48)) + (H.char_skill(H.u(ctx), "gramarye") * 687.4)) * H._jm_selkie_has_weather_mastery(ctx)))
            H.eoc_add_effect(H.u(ctx), "effect_controlling_weather", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
            H.schedule_eoc(H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound")), "eoc:EOC_WEATHER_CONTROL_INITIATE")
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be outside and the temperature must be above freezing to call the rains.")), "bad")
        return false
    end
    end

    COND["EOC_CHANGELING_SUMMER_ABSORB_STRENGTH_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_changeling_summer_absorb_strength"))
    end

    EOC["EOC_CHANGELING_SUMMER_ABSORB_STRENGTH_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_changeling_summer_absorb_strength")) then
        if (not (H.u(ctx) ~= nil and (H.safe_id('species', "ROBOT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ROBOT")).value == true))) and (not (H.u(ctx) ~= nil and (H.safe_id('species', "ROBOT_FLYING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ROBOT_FLYING")).value == true))) then
            H.set_var("actor", H.u(ctx), ctx, "changeling_gramarye_tracker", H.char_skill(H.npc(ctx), "gramarye"))
            H.set_var("actor", H.u(ctx), ctx, "changeling_summer_glamour_tracker", H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER"))
            H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", ((80.64 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 13.51)) + (H.char_skill(H.npc(ctx), "gramarye") * 45.08)))
            H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", ((140.85 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 30.12)) + (H.char_skill(H.npc(ctx), "gramarye") * 99.81)))
            H.eoc_add_effect(H.u(ctx), "effect_changeling_summer_absorb_strength", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
            H.eoc_add_effect(H.npc(ctx), "effect_changeling_summer_absorb_strength_self", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
        else
            services.messages.add(ctx:expand_text(services.translate("You touch the machine but nothing happens.  What strength it possesses is not amenable to removal.")), "bad")
        end
        return true
    end
    return false
    end

    EOC["EOC_CHANGELING_SUMMER_COMBAT_PROWESS_POWERFUL_BUFF_END"] = function(ctx)
    H.remove_item(H.u(ctx), "integrated_riastrad_item")
    H.adjust_calories(H.u(ctx), (((500 * H.global_var_num("global_what_is_the_season")) == 4) and (2) or (1)), "-=", false)
    H.adjust_calories(H.u(ctx), (((500 * H.global_var_num("global_what_is_the_season")) == 4) and (2) or (1)), "+=", ((H.global_var_num("true")) ~= 0))
    return true
    end

    COND["EOC_CHANGELING_SUMMER_CREATE_THUNDERSTORM_END"] = function(ctx)
        return H.global_var_num("magic_weather_lightning") == 1
    end

    EOC["EOC_CHANGELING_SUMMER_CREATE_THUNDERSTORM_END"] = function(ctx)
    if H.global_var_num("magic_weather_lightning") == 1 then
        H.set_var("actor", H.u(ctx), ctx, "weather_change_limit", 0)
        H.remove_effect(H.u(ctx), "effect_controlling_weather")
        H.remove_effect(H.u(ctx), "effect_controlling_weather_lightningstorm")
        return true
    end
    return false
    end

    COND["EOC_CHANGELING_SUMMER_CREATE_THUNDERSTORM_INITIATE"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15))
    end

    EOC["EOC_CHANGELING_SUMMER_CREATE_THUNDERSTORM_INITIATE"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15)) then
        if H.var_num(H.u(ctx), "weather_change_limit") == 6 then
            services.messages.add(ctx:expand_text(services.translate("You have already enchanted the weather.  Now you must wait until it runs its course.")), "mixed")
        else
            H.remove_effect(H.u(ctx), "effect_controlling_weather")
            H.set_var("actor", H.u(ctx), ctx, "weather_change_limit", 6)
            H.set_var("actor", H.u(ctx), ctx, "weather_stage_up_lower_bound", (60 / H._jm_selkie_has_weather_mastery(ctx)))
            H.set_var("actor", H.u(ctx), ctx, "weather_stage_up_upper_bound", (180 / H._jm_selkie_has_weather_mastery(ctx)))
            H.eoc_add_effect(H.u(ctx), "effect_controlling_weather_lightningstorm", 21600, nil, nil, nil)
            H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", (((428.1 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 112.9)) + (H.char_skill(H.u(ctx), "gramarye") * 205.76)) * H._jm_selkie_has_weather_mastery(ctx)))
            H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", (((897.5 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 249.16)) + (H.char_skill(H.u(ctx), "gramarye") * 491.07)) * H._jm_selkie_has_weather_mastery(ctx)))
            H.eoc_add_effect(H.u(ctx), "effect_controlling_weather", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
            H.schedule_eoc(H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound")), "eoc:EOC_WEATHER_CONTROL_INITIATE")
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be outside and the temperature must be above freezing to summon a thunderstorm.")), "bad")
        return false
    end
    end

    COND["EOC_CHANGELING_SUMMER_GAIN_STAY_AWAKE_IN_SUNLIGHT_EFFECT"] = function(ctx)
        return ("effect_changeling_summer_stay_awake_in_sunlight" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_CHANGELING_SUMMER_GAIN_STAY_AWAKE_IN_SUNLIGHT_EFFECT"] = function(ctx)
    if "effect_changeling_summer_stay_awake_in_sunlight" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.set_char_val_extra(H.u(ctx), "sleep_deprivation", ((H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * (-20)) + (H.char_skill(H.u(ctx), "gramarye") * (-45))), "+=")
        return true
    end
    return false
    end

    COND["EOC_CHANGELING_SUMMER_LIGHT_FIRE_INITIATE"] = function(ctx)
        return not (services.time_snapshot().season_id == string.lower("winter"))
    end

    EOC["EOC_CHANGELING_SUMMER_LIGHT_FIRE_INITIATE"] = function(ctx)
    if not (services.time_snapshot().season_id == string.lower("winter")) then
        H.run_eoc("EOC_HEDGE_LIGHT_FIRE", ctx, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("You gesture and summon up a burst of fiery heat.")), "neutral")
        return true
    else
        if services.random.native_probability((50 + H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER")), (100)) then
            H.run_eoc("EOC_HEDGE_LIGHT_FIRE", ctx, nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("You gesture and summon up a burst of fiery heat.")), "neutral")
        else
            services.messages.add(ctx:expand_text(services.translate("You gesture but nothing happens.")), "bad")
        end
        return false
    end
    end

    COND["EOC_CHANGELING_SUMMER_LIGHT_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_changeling_summer_light_spell"))
    end

    EOC["EOC_CHANGELING_SUMMER_LIGHT_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_changeling_summer_light_spell")) then
        H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", (((256.97 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 67.91)) + (H.char_skill(H.u(ctx), "gramarye") * 162.5)) * ((H.global_var_num("global_what_is_the_season") == 4) and (0.6) or (1))))
        H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", (((615.27 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 165.31)) + (H.char_skill(H.u(ctx), "gramarye") * 486.15)) * ((H.global_var_num("global_what_is_the_season") == 4) and (0.4) or (1))))
        H.eoc_add_effect(H.u(ctx), "effect_changeling_summer_light", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("A flickering red-orange wisp of light kindles near your shoulder.")), "neutral")
        return true
    else
        H.remove_effect(H.u(ctx), "effect_changeling_summer_light")
        return false
    end
    end

    EOC["EOC_CHANGELING_SUMMER_POWERFUL_SUNLIGHT_AURA_EFFECTS"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "blind")) then
        H.eoc_add_effect(H.u(ctx), "blind", 60, nil, nil, nil)
    end
    if H.char_has_flag(H.u(ctx), "SUNDEATH") then
        H.set_char_val_extra(H.u(ctx), "morale", 200, "-=")
        H.eoc_cast_spell(H.u(ctx), "changeling_summer_powerful_sunlight_spell_sundeath_self_damage", false, { hit_self = true })
        services.messages.add(ctx:expand_text(services.translate("The <u_name> is seared by the brilliant light!")), "neutral")
    end
    return true
    end

    EOC["EOC_CHANGELING_SUMMER_POWERFUL_SUNLIGHT_INITIATE"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", ((5.95 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 1.52)) + (H.char_skill(H.u(ctx), "gramarye") * 2.51)))
    H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", ((15.2 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 3.82)) + (H.char_skill(H.u(ctx), "gramarye") * 6.01)))
    H.eoc_add_effect(H.u(ctx), "effect_changeling_summer_powerful_sunlight", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
    services.messages.add(ctx:expand_text(services.translate("You blaze with brilliant light.")), "good")
    H.eoc_cast_spell(H.u(ctx), "changeling_summer_powerful_sunlight_spell_aura_effects", false, nil)
    return true
    end

    EOC["EOC_CHANGELING_SUMMER_PROTECT_FROM_HOT_WEATHER"] = function(ctx)
    H.set_var("context", nil, ctx, "spell_low_duration", ((766.28 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 144.96)) + (H.char_skill(H.npc(ctx), "gramarye") * 295.21)))
    H.set_var("context", nil, ctx, "spell_high_duration", ((1694.85 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 455.08)) + (H.char_skill(H.npc(ctx), "gramarye") * 1168.05)))
    H.set_var("actor", H.u(ctx), ctx, "summer_spell_count", H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER"))
    H.set_var("actor", H.u(ctx), ctx, "gramarye_for_spells", H.char_skill(H.npc(ctx), "gramarye"))
    H.eoc_add_effect(H.u(ctx), "effect_changeling_summer_protect_from_hot_weather", services.random.native_float((ctx:get_number("spell_low_duration") or 0), (ctx:get_number("spell_high_duration") or 0)), nil, nil, nil)
    return true
    end

    COND["EOC_CHANGELING_SUMMER_RING_OF_FLAMES_CHECK_MOVEMENT"] = function(ctx)
        return ((not (H.has_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames_limiter"))) and (H.has_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames")) and (H.char_in_field(H.u(ctx), "fd_fire"))) == true
    end

    EOC["EOC_CHANGELING_SUMMER_RING_OF_FLAMES_CHECK_MOVEMENT"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames_limiter"))) and (H.has_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames")) and (H.char_in_field(H.u(ctx), "fd_fire")) then
        H.remove_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames")
        return true
    end
    return false
    end

    COND["EOC_CHANGELING_SUMMER_RING_OF_FLAMES_CONTINUOUS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames")
    end

    EOC["EOC_CHANGELING_SUMMER_RING_OF_FLAMES_CONTINUOUS"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames") then
        H.eoc_loc_var(H.u(ctx), ctx, "context", "changeling_near_fire", nil, nil, { kind = "field", id = H.safe_id("field", "fd_fire") }, { target_max_radius = 5 }, nil, false, true, {  }, {  })
        if H.pos_in_field(H.get_tripoint_var("context", nil, ctx, "changeling_near_fire"), "fd_fire") then
            H.eoc_add_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames", 11, nil, nil, nil)
        else
            H.remove_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames")
            H.transform_pos_radius(H.creature_pos(H.u(ctx)), 10, "ter_changeling_summer_remove_ring_fire")
        end
        H.schedule_eoc(10, "eoc:EOC_CHANGELING_SUMMER_RING_OF_FLAMES_CONTINUOUS")
        return true
    end
    return false
    end

    COND["EOC_CHANGELING_SUMMER_RING_OF_FLAMES_KILL_TARGET_MONSTER"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_CHANGELING_SUMMER_RING_OF_FLAMES_KILL_TARGET_MONSTER"] = function(ctx)
    if H.npc(ctx) ~= nil then
        if (H.has_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames")) or (H.has_effect(H.npc(ctx), "effect_changeling_summer_ring_of_flames_enemy")) then
            H.transform_pos_radius(H.creature_pos(H.u(ctx)), 12, "ter_changeling_summer_remove_ring_fire")
            H.remove_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames")
            services.messages.add(ctx:expand_text(services.translate("As your enemy collapses, the ring of flames gutters and dies.")), "mixed")
        end
        return true
    end
    return false
    end

    COND["EOC_CHANGELING_SUMMER_RING_OF_FLAMES_KILL_TARGET_NPC"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_CHANGELING_SUMMER_RING_OF_FLAMES_KILL_TARGET_NPC"] = function(ctx)
    if H.npc(ctx) ~= nil then
        if (H.has_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames")) or (H.has_effect(H.npc(ctx), "effect_changeling_summer_ring_of_flames_enemy")) then
            H.transform_pos_radius(H.creature_pos(H.u(ctx)), 12, "ter_changeling_summer_remove_ring_fire")
            H.remove_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames")
            services.messages.add(ctx:expand_text(services.translate("As your enemy collapses, the ring of flames gutters and dies.")), "mixed")
        end
        return true
    end
    return false
    end

    COND["EOC_CHANGELING_SUMMER_RUN_FOR_LONG_PERIODS_CONTINUANCE"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_changeling_summer_run_for_long_periods")) and ("run" == (H.var_str("context", nil, ctx, "movement_mode", "")))
    end

    EOC["EOC_CHANGELING_SUMMER_RUN_FOR_LONG_PERIODS_CONTINUANCE"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_changeling_summer_run_for_long_periods")) and ("run" == (H.var_str("context", nil, ctx, "movement_mode", ""))) then
        if H.char_effect_dur(H.u(ctx), "effect_changeling_summer_run_for_long_periods", "") < 2 then
            H.eoc_add_effect(H.u(ctx), "effect_changeling_summer_run_for_long_periods", 2, nil, nil, nil)
        else
            H.eoc_add_effect(H.u(ctx), "effect_changeling_summer_run_for_long_periods", 1, nil, nil, nil)
        end
        return true
    else
        H.remove_effect(H.u(ctx), "effect_changeling_summer_run_for_long_periods")
        return false
    end
    end

    EOC["EOC_CHANGELING_SUMMER_SUN_GLASSES_INITIATE"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", ((580.52 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 109.82)) + (H.char_skill(H.u(ctx), "gramarye") * 223.65)))
    H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", ((1185.21 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 318.25)) + (H.char_skill(H.u(ctx), "gramarye") * 816.82)))
    H.eoc_add_effect(H.u(ctx), "effect_changeling_summer_sun_glasses", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
    H.eoc_spawn_item(H.u(ctx), "changeling_summer_sunglasses", 1, false, true, nil)
    services.messages.add(ctx:expand_text(services.translate("The intensity of nearby light grows muted.")), "neutral")
    return true
    end

    COND["EOC_CHANGELING_SUMMER_SUN_GLASSES_REMOVER"] = function(ctx)
        return ("effect_changeling_summer_sun_glasses" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_CHANGELING_SUMMER_SUN_GLASSES_REMOVER"] = function(ctx)
    if "effect_changeling_summer_sun_glasses" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.remove_item(H.u(ctx), "changeling_summer_sunglasses")
        return true
    end
    return false
    end

    COND["EOC_CHANGELING_WINTER_FEIGN_DEATH_LIMITER_ON_LOSS"] = function(ctx)
        return ("effect_changeling_winter_feign_death" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_CHANGELING_WINTER_FEIGN_DEATH_LIMITER_ON_LOSS"] = function(ctx)
    if "effect_changeling_winter_feign_death" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.eoc_add_effect(H.u(ctx), "effect_changeling_winter_feign_death_limiter", 60, nil, nil, nil)
        H.remove_effect(H.u(ctx), "effect_changeling_using_glamour_removes_checker")
        return true
    end
    return false
    end

    COND["EOC_CHANGELING_WINTER_FEIGN_DEATH_LOST_ON_ACTIVITY"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_changeling_winter_feign_death")) and (("ACT_LOCKPICK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REPAIR_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MEND_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_REPAIR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_RELOAD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIRSTAID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MILK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HACKSAW" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BOLTCUTTING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAIRCUT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_EBOOKSAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TIDY_UP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_DECONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_FOLD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_UNFOLD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BIKERACK_UNRACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BIKERACK_RACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_DIS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_TREES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MINE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GENERIC_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISASSEMBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FARM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HARVEST" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIELD_DRESS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SKIN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_QUARTER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISSECT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_LONGSALVAGE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BUILD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKAXE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAND_CRANK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKUP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_AUTODRIVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FERTILIZE_PLOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOVE_LOOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_UNLOAD_LOOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_INSERT_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_START_FIRE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_OPEN_GATE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FILL_LIQUID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHEARING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HOTWIRE_CAR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_AIM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_ATM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_START_ENGINES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_OXYTORCH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TOOLMOD_ADD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CLEAR_RUBBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WASH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PRYING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_LOGS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_JACKHAMMER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHURN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PLANT_SEED" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WEAR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKUP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WIELD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BINDER_COPY_RECIPE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DATA_HANDLING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FURNITURE_MOVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TENT_PLACE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TENT_DECONSTRUCT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REEL_CABLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SALINE_INFUSE" == (H.var_str("context", nil, ctx, "activity", ""))))
    end

    EOC["EOC_CHANGELING_WINTER_FEIGN_DEATH_LOST_ON_ACTIVITY"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_changeling_winter_feign_death")) and (("ACT_LOCKPICK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REPAIR_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MEND_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_REPAIR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_RELOAD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIRSTAID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MILK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HACKSAW" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BOLTCUTTING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAIRCUT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_EBOOKSAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TIDY_UP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_DECONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_FOLD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_UNFOLD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BIKERACK_UNRACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BIKERACK_RACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_DIS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_TREES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MINE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GENERIC_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISASSEMBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FARM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HARVEST" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIELD_DRESS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SKIN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_QUARTER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISSECT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_LONGSALVAGE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BUILD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKAXE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAND_CRANK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKUP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_AUTODRIVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FERTILIZE_PLOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOVE_LOOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_UNLOAD_LOOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_INSERT_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_START_FIRE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_OPEN_GATE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FILL_LIQUID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHEARING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HOTWIRE_CAR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_AIM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_ATM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_START_ENGINES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_OXYTORCH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TOOLMOD_ADD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CLEAR_RUBBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WASH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PRYING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_LOGS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_JACKHAMMER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHURN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PLANT_SEED" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WEAR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKUP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WIELD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BINDER_COPY_RECIPE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DATA_HANDLING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FURNITURE_MOVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TENT_PLACE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TENT_DECONSTRUCT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REEL_CABLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SALINE_INFUSE" == (H.var_str("context", nil, ctx, "activity", "")))) then
        H.remove_effect(H.u(ctx), "effect_changeling_winter_feign_death")
        return true
    end
    return false
    end

    EOC["EOC_CHANGELING_WINTER_FREEZE_TARGET_IN_PLACE"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", ((2.51 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_WINTER") * 2.45)) + (H.char_skill(H.npc(ctx), "gramarye") * 3.5)))
    H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", ((6.52 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_WINTER") * 5.55)) + (H.char_skill(H.npc(ctx), "gramarye") * 7.91)))
    if (H.u(ctx) ~= nil) or (H.creature_volume(H.u(ctx)) >= (60 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_WINTER") * 5000))) then
        if services.time_snapshot().season_id == string.lower("winter") then
            if services.time_snapshot().season_id == string.lower("summer") then
                H.remove_effect(H.u(ctx), "effect_changeling_winter_freeze_target_in_place_during_winter")
                H.eoc_add_effect(H.u(ctx), "effect_changeling_winter_freeze_target_in_place_during_winter", services.random.native_float((((H.var_num(H.u(ctx), "spell_low_duration") * H.global_var_num("global_what_is_the_season")) == 2) and (0.6) or (1)), (((H.var_num(H.u(ctx), "spell_high_duration") * H.global_var_num("global_what_is_the_season")) == 2) and (0.4) or (1))), nil, nil, nil)
            else
                H.remove_effect(H.u(ctx), "effect_changeling_winter_freeze_target_in_place_during_winter")
                H.eoc_add_effect(H.u(ctx), "effect_changeling_winter_freeze_target_in_place_during_winter", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
            end
        else
            if services.time_snapshot().season_id == string.lower("summer") then
                H.remove_effect(H.u(ctx), "effect_changeling_winter_freeze_target_in_place_not_winter")
                H.eoc_add_effect(H.u(ctx), "effect_changeling_winter_freeze_target_in_place_not_winter", services.random.native_float((((H.var_num(H.u(ctx), "spell_low_duration") * H.global_var_num("global_what_is_the_season")) == 2) and (0.6) or (1)), (((H.var_num(H.u(ctx), "spell_high_duration") * H.global_var_num("global_what_is_the_season")) == 2) and (0.4) or (1))), nil, nil, nil)
            else
                H.remove_effect(H.u(ctx), "effect_changeling_winter_freeze_target_in_place_not_winter")
                H.eoc_add_effect(H.u(ctx), "effect_changeling_winter_freeze_target_in_place_not_winter", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
            end
        end
    else
        services.messages.add(ctx:expand_text(services.translate("The target easily shatters the ice!")), "bad")
    end
    return true
    end

    EOC["EOC_CHANGELING_WINTER_HAIL_ATTACK"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Select target.")), "neutral")
    if H.truthy((H.var_exists("context", nil, ctx, "changeling_winter_hail_attack_location") and 1 or 0)) then
        if H.pos_is_outside(H.get_tripoint_var("context", nil, ctx, "changeling_winter_hail_attack_location")) then
            H.eoc_cast_spell(H.u(ctx), "changeling_winter_hail_attack_spell_bash_damage", false, { target = H.get_tripoint_var("context", nil, ctx, "changeling_winter_hail_attack_location") })
            H.eoc_cast_spell(H.u(ctx), "changeling_winter_hail_attack_spell_cold_damage", false, { target = H.get_tripoint_var("context", nil, ctx, "changeling_winter_hail_attack_location") })
            if not (services.time_snapshot().season_id == string.lower("summer")) then
                H.eoc_cast_spell(H.u(ctx), "changeling_winter_hail_attack_spell_ice_fields", false, { target = H.get_tripoint_var("context", nil, ctx, "changeling_winter_hail_attack_location") })
            end
            services.messages.add(ctx:expand_text(services.translate("Ice and hail fall from the sky!")), "neutral")
        else
            services.messages.add(ctx:expand_text(services.translate("The Tears of the Cailleach must fall outdoors.")), "bad")
        end
    else
        services.messages.add(ctx:expand_text(services.translate("Canceled")), "neutral")
    end
    return true
    end

    EOC["EOC_CHANGELING_WINTER_PURE_AREA_DARKNESS"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("All light dies away.")), "neutral")
    services.weather.override_light(0, services.time.duration_from_turns(H.rand_int(((39.85 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_WINTER") * 16.78)) + (H.char_skill(H.u(ctx), "gramarye") * 49.85)) * ((H.global_var_num("global_what_is_the_season") == 2) and (0.3) or (1)), ((133.47 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_WINTER") * 68.15)) + (H.char_skill(H.u(ctx), "gramarye") * 120.85)) * ((H.global_var_num("global_what_is_the_season") == 2) and (0.2) or (1)))), "")
    return true
    end

    EOC["EOC_CHANGELING_WINTER_STOP_BLEEDING"] = function(ctx)
    do
        local _arr = { "arm_l", "arm_r", "leg_l", "leg_r", "torso", "head" }
        for _, _v in ipairs(_arr) do
            H.set_var("context", nil, ctx, "id", _v)
            if H.creature_effect_intensity(H.u(ctx), "bleed", H.var_str("context", nil, ctx, "id", "")) >= 1 then
                H.set_var("context", nil, ctx, "bleed_intensity", H.creature_effect_intensity(H.u(ctx), "bleed", H.var_str("context", nil, ctx, "id", "")))
                H.damage_creature(H.u(ctx), "cold", math.max(1, ((ctx:get_number("bleed_intensity") or 0) / 10)), H.var_str("context", nil, ctx, "id", ""))
                do local _eg = H.safe_id('effect', "bleed"); local _bp = (H.var_str("context", nil, ctx, "id", "") ~= nil) and H.safe_id('body_part', H.var_str("context", nil, ctx, "id", "")) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
            end
        end
    end
    H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", (((18.12 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_WINTER") * 5.82)) + (H.char_skill(H.u(ctx), "gramarye") * 15.46)) * ((H.global_var_num("global_what_is_the_season") == 2) and (0.4) or (1))))
    H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", (((35.21 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_WINTER") * 13.46)) + (H.char_skill(H.u(ctx), "gramarye") * 36.46)) * ((H.global_var_num("global_what_is_the_season") == 2) and (0.4) or (1))))
    H.eoc_add_effect(H.u(ctx), "effect_changeling_winter_stop_bleeding", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
    return true
    end

    COND["EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "ARVORE", "IERDE", "HOMULLUS", "SALAMANDER", "SYLPH", "UNDINE", "CHANGELING_MAGIC" })
    end

    EOC["EOC_CONDITION_XE_YOU_ARE_FAIR_FOLK"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "ARVORE", "IERDE", "HOMULLUS", "SALAMANDER", "SYLPH", "UNDINE", "CHANGELING_MAGIC" }) then
        return true
    end
    return false
    end

    eoc_full_morale_neutralization = function(ctx)
    H.remove_morale(H.u(ctx), "morale_bile")
    H.remove_morale(H.u(ctx), "morale_food_good")
    H.remove_morale(H.u(ctx), "morale_food_hot")
    H.remove_morale(H.u(ctx), "morale_chat")
    H.remove_morale(H.u(ctx), "morale_chat_uncaring")
    H.remove_morale(H.u(ctx), "morale_ate_with_table")
    H.remove_morale(H.u(ctx), "morale_ate_without_table")
    H.remove_morale(H.u(ctx), "morale_music")
    H.remove_morale(H.u(ctx), "morale_honey")
    H.remove_morale(H.u(ctx), "morale_game")
    H.remove_morale(H.u(ctx), "morale_marloss")
    H.remove_morale(H.u(ctx), "morale_mutagen")
    H.remove_morale(H.u(ctx), "morale_feeling_good")
    H.remove_morale(H.u(ctx), "morale_support")
    H.remove_morale(H.u(ctx), "morale_photos")
    H.remove_morale(H.u(ctx), "morale_craving_nicotine")
    H.remove_morale(H.u(ctx), "morale_craving_caffeine")
    H.remove_morale(H.u(ctx), "morale_craving_alcohol")
    H.remove_morale(H.u(ctx), "morale_craving_opiate")
    H.remove_morale(H.u(ctx), "morale_craving_speed")
    H.remove_morale(H.u(ctx), "morale_craving_cocaine")
    H.remove_morale(H.u(ctx), "morale_craving_crack")
    H.remove_morale(H.u(ctx), "morale_craving_mutagen")
    H.remove_morale(H.u(ctx), "morale_craving_diazepam")
    H.remove_morale(H.u(ctx), "morale_craving_marloss")
    H.remove_morale(H.u(ctx), "morale_food_bad")
    H.remove_morale(H.u(ctx), "morale_cannibal")
    H.remove_morale(H.u(ctx), "morale_demicannibal")
    H.remove_morale(H.u(ctx), "morale_vegetarian")
    H.remove_morale(H.u(ctx), "morale_antiveggy")
    H.remove_morale(H.u(ctx), "morale_meatarian")
    H.remove_morale(H.u(ctx), "morale_antimeat")
    H.remove_morale(H.u(ctx), "morale_antifruit")
    H.remove_morale(H.u(ctx), "morale_lactose")
    H.remove_morale(H.u(ctx), "morale_antijunk")
    H.remove_morale(H.u(ctx), "morale_antiwheat")
    H.remove_morale(H.u(ctx), "morale_sweettooth")
    H.remove_morale(H.u(ctx), "morale_no_digest")
    H.remove_morale(H.u(ctx), "morale_wet")
    H.remove_morale(H.u(ctx), "morale_dried_off")
    H.remove_morale(H.u(ctx), "morale_cold")
    H.remove_morale(H.u(ctx), "morale_hot")
    H.remove_morale(H.u(ctx), "morale_feeling_bad")
    H.remove_morale(H.u(ctx), "morale_bad_protein_bar")
    H.remove_morale(H.u(ctx), "morale_killed_innocent")
    H.remove_morale(H.u(ctx), "morale_killed_friend")
    H.remove_morale(H.u(ctx), "morale_killed_monster")
    H.remove_morale(H.u(ctx), "morale_mutilate_corpse")
    H.remove_morale(H.u(ctx), "morale_mutagen_elf")
    H.remove_morale(H.u(ctx), "morale_mutagen_chimera")
    H.remove_morale(H.u(ctx), "morale_mutagen_mutation")
    H.remove_morale(H.u(ctx), "morale_moodswing")
    H.remove_morale(H.u(ctx), "morale_book")
    H.remove_morale(H.u(ctx), "morale_comfy")
    H.remove_morale(H.u(ctx), "morale_scream")
    H.remove_morale(H.u(ctx), "morale_perm_masochist")
    H.remove_morale(H.u(ctx), "morale_perm_radiophile")
    H.remove_morale(H.u(ctx), "morale_perm_noface")
    H.remove_morale(H.u(ctx), "morale_perm_fpmode_on")
    H.remove_morale(H.u(ctx), "morale_perm_hoarder")
    H.remove_morale(H.u(ctx), "morale_perm_fancy")
    H.remove_morale(H.u(ctx), "morale_perm_optimist")
    H.remove_morale(H.u(ctx), "morale_perm_badtemper")
    H.remove_morale(H.u(ctx), "morale_perm_numb")
    H.remove_morale(H.u(ctx), "morale_perm_constrained")
    H.remove_morale(H.u(ctx), "morale_perm_nomad")
    H.remove_morale(H.u(ctx), "morale_game_found_kitten")
    H.remove_morale(H.u(ctx), "morale_haircut")
    H.remove_morale(H.u(ctx), "morale_shave")
    H.remove_morale(H.u(ctx), "morale_vomited")
    H.remove_morale(H.u(ctx), "morale_play_with_pet")
    H.remove_morale(H.u(ctx), "morale_pyromania_startfire")
    H.remove_morale(H.u(ctx), "morale_pyromania_nearfire")
    H.remove_morale(H.u(ctx), "morale_pyromania_nofire")
    H.remove_morale(H.u(ctx), "morale_perm_filthy")
    H.remove_morale(H.u(ctx), "morale_butcher")
    H.remove_morale(H.u(ctx), "morale_gravedigger")
    H.remove_morale(H.u(ctx), "morale_funeral")
    H.remove_morale(H.u(ctx), "morale_tree_communion")
    H.remove_morale(H.u(ctx), "morale_accomplishment")
    H.remove_morale(H.u(ctx), "morale_failure")
    H.remove_morale(H.u(ctx), "morale_nightmare")
    H.remove_morale(H.u(ctx), "morale_migo_bio_tech")
    H.remove_morale(H.u(ctx), "morale_impossible_shape")
    H.remove_morale(H.u(ctx), "morale_afs_drugs")
    H.remove_morale(H.u(ctx), "morale_social")
    H.remove_morale(H.u(ctx), "morale_asocial")
    H.remove_morale(H.u(ctx), "morale_sunrise")
    H.remove_morale(H.u(ctx), "morale_sunset")
    H.remove_morale(H.u(ctx), "morale_ate_dross")
    H.remove_morale(H.u(ctx), "morale_drank_blood")
    H.remove_morale(H.u(ctx), "morale_craving_lotus_blossom")
    H.remove_morale(H.u(ctx), "morale_forest_unity")
    H.remove_morale(H.u(ctx), "morale_broke_fae_ban")
    H.remove_morale(H.u(ctx), "morale_homullus_self_deception")
    H.remove_morale(H.u(ctx), "morale_ierde_meditation")
    H.remove_morale(H.u(ctx), "morale_boring_fruit")
    H.remove_morale(H.u(ctx), "morale_vw_no_fun")
    return true
    end
    EOC["EOC_FULL_MORALE_NEUTRALIZATION"] = eoc_full_morale_neutralization

    COND["EOC_NOBLE_GOBLIN_FRUIT"] = function(ctx)
        return (H.species_nearby(H.u(ctx), { "CHANGELING" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "ARVORE" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "IERDE" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "HOMULLUS" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "SALAMANDER" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "SYLPH" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "UNDINE" }, 30, nil) >= 1) or (H.chars_nearby(H.u(ctx), 30, "any") >= 1)
    end

    EOC["EOC_NOBLE_GOBLIN_FRUIT"] = function(ctx)
    if (H.species_nearby(H.u(ctx), { "CHANGELING" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "ARVORE" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "IERDE" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "HOMULLUS" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "SALAMANDER" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "SYLPH" }, 30, nil) >= 1) or (H.species_nearby(H.u(ctx), { "UNDINE" }, 30, nil) >= 1) or (H.chars_nearby(H.u(ctx), 30, "any") >= 1) then
        H.eoc_spawn_item(H.u(ctx), "spell_spawned_goblin_fruit_noble", 1, true, false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be near humans or Fae to call forth a goblin fruit.")), "bad")
        return false
    end
    end

    COND["EOC_SELKIE_CHANGE_WEATHER_RAINSTORM_NOT_WINTER"] = function(ctx)
        return (H.var_num(H.u(ctx), "weather_change_limit") <= 3) and (not (H.has_effect(H.u(ctx), "effect_controlling_weather_rainstorm")))
    end

    EOC["EOC_SELKIE_CHANGE_WEATHER_RAINSTORM_NOT_WINTER"] = function(ctx)
    if (H.var_num(H.u(ctx), "weather_change_limit") <= 3) and (not (H.has_effect(H.u(ctx), "effect_controlling_weather_rainstorm"))) then
        H.run_eoc("EOC_SELKIE_CHANGE_WEATHER_RAINSTORM_INITIATE", ctx, nil, nil, nil)
        return true
    else
        if H.has_effect(H.u(ctx), "effect_controlling_weather_rainstorm") then
            H.set_var("actor", H.u(ctx), ctx, "weather_change_limit", 0)
            H.remove_effect(H.u(ctx), "effect_controlling_weather")
        else
            H.run_eoc("EOC_SELKIE_CHANGE_WEATHER_RAINSTORM_INITIATE", ctx, nil, nil, nil)
        end
        return false
    end
    end

    COND["EOC_SELKIE_CHANGE_WEATHER_RAINS_NOT_WINTER"] = function(ctx)
        return (H.var_num(H.u(ctx), "weather_change_limit") <= 2) and (not (H.has_effect(H.u(ctx), "effect_controlling_weather_rains")))
    end

    EOC["EOC_SELKIE_CHANGE_WEATHER_RAINS_NOT_WINTER"] = function(ctx)
    if (H.var_num(H.u(ctx), "weather_change_limit") <= 2) and (not (H.has_effect(H.u(ctx), "effect_controlling_weather_rains"))) then
        H.run_eoc("EOC_SELKIE_CHANGE_WEATHER_RAINS_INITIATE", ctx, nil, nil, nil)
        return true
    else
        if H.has_effect(H.u(ctx), "effect_controlling_weather_rains") then
            H.set_var("actor", H.u(ctx), ctx, "weather_change_limit", 0)
            H.remove_effect(H.u(ctx), "effect_controlling_weather")
        else
            H.run_eoc("EOC_SELKIE_CHANGE_WEATHER_RAINS_INITIATE", ctx, nil, nil, nil)
        end
        return false
    end
    end

    EOC["EOC_XE_CHANGELING_SET_YRAX_ATTENTION_VARIABLE"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "general_yrax_u_met_apeirohedra", "yes")
    return true
    end

    EOC["EOC_XE_IRON_INTOLERANCE_WEARING_IRON_RESULT_FALSE"] = function(ctx)
    H.remove_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_iron_tier_1")
    H.remove_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_iron_tier_2")
    H.remove_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_iron_tier_3")
    H.remove_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_iron_tier_4")
    return true
    end

    EOC["EOC_XE_IRON_INTOLERANCE_WEARING_IRON_RESULT_TRUE"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "HOMULLUS") == 1) and (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1)) or (H.char_has_any_trait(H.u(ctx), { "UNKNOWING_CHANGELING_NOBLE", "FAIR_FOLK_COMMONER_SELECTOR", "UNKNOWING_CHANGELING_COMMONER_BROWNIE", "UNKNOWING_CHANGELING_COMMONER_POOKA", "UNKNOWING_CHANGELING_COMMONER_SELKIE", "UNKNOWING_CHANGELING_COMMONER_TROW" }) and (not (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1))) then
        H.eoc_add_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_iron_tier_1", -1, nil, nil, nil)
    end
    if ((H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1) and (not (H.char_has_any_trait(H.u(ctx), { "ARVORE", "SYLPH", "UNDINE", "IERDE", "SALAMANDER" })))) or (H.char_has_any_trait(H.u(ctx), { "IERDE", "SALAMANDER" }) and (not (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1))) then
        H.eoc_add_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_iron_tier_2", -1, nil, nil, nil)
    end
    if (H.char_has_any_trait(H.u(ctx), { "UNKNOWING_CHANGELING_NOBLE", "FAIR_FOLK_COMMONER_SELECTOR", "UNKNOWING_CHANGELING_COMMONER_BROWNIE", "UNKNOWING_CHANGELING_COMMONER_POOKA", "UNKNOWING_CHANGELING_COMMONER_SELKIE", "UNKNOWING_CHANGELING_COMMONER_TROW" }) and (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1)) or (H.char_has_any_trait(H.u(ctx), { "ARVORE", "SYLPH", "UNDINE" }) and (not (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1))) or (H.char_has_any_trait(H.u(ctx), { "IERDE", "SALAMANDER" }) and (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1)) then
        H.eoc_add_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_iron_tier_3", -1, nil, nil, nil)
    end
    if H.char_has_any_trait(H.u(ctx), { "ARVORE", "SYLPH", "UNDINE" }) and (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1) then
        H.eoc_add_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_iron_tier_4", -1, nil, nil, nil)
    end
    return true
    end

    EOC["EOC_XE_IRON_INTOLERANCE_WEARING_STEEL_RESULT_FALSE"] = function(ctx)
    H.remove_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_steel_tier_1")
    H.remove_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_steel_tier_2")
    H.remove_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_steel_tier_3")
    H.remove_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_steel_tier_4")
    return true
    end

    EOC["EOC_XE_IRON_INTOLERANCE_WEARING_STEEL_RESULT_TRUE"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "HOMULLUS") == 1) and (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1)) or (H.char_has_any_trait(H.u(ctx), { "UNKNOWING_CHANGELING_NOBLE", "FAIR_FOLK_COMMONER_SELECTOR", "UNKNOWING_CHANGELING_COMMONER_BROWNIE", "UNKNOWING_CHANGELING_COMMONER_POOKA", "UNKNOWING_CHANGELING_COMMONER_SELKIE", "UNKNOWING_CHANGELING_COMMONER_TROW" }) and (not (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1))) then
        H.eoc_add_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_steel_tier_1", -1, nil, nil, nil)
    end
    if ((H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1) and (not (H.char_has_any_trait(H.u(ctx), { "ARVORE", "SYLPH", "UNDINE", "IERDE", "SALAMANDER" })))) or (H.char_has_any_trait(H.u(ctx), { "IERDE", "SALAMANDER" }) and (not (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1))) or (H.char_has_any_trait(H.u(ctx), { "UNKNOWING_CHANGELING_NOBLE", "FAIR_FOLK_COMMONER_SELECTOR", "UNKNOWING_CHANGELING_COMMONER_BROWNIE", "UNKNOWING_CHANGELING_COMMONER_POOKA", "UNKNOWING_CHANGELING_COMMONER_SELKIE", "UNKNOWING_CHANGELING_COMMONER_TROW" }) and (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1)) then
        H.eoc_add_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_steel_tier_2", -1, nil, nil, nil)
    end
    if (H.char_has_any_trait(H.u(ctx), { "ARVORE", "SYLPH", "UNDINE" }) and (not (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1))) or (H.char_has_any_trait(H.u(ctx), { "IERDE", "SALAMANDER" }) and (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1)) then
        H.eoc_add_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_steel_tier_3", -1, nil, nil, nil)
    end
    if H.char_has_any_trait(H.u(ctx), { "ARVORE", "SYLPH", "UNDINE" }) and (H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1) then
        H.eoc_add_effect(H.u(ctx), "effect_xe_iron_intolerance_wearing_steel_tier_4", -1, nil, nil, nil)
    end
    return true
    end

    COND["EOC_CHANGELING_AUTUMN_CHANGE_WEATHER_DENSE_FOG"] = function(ctx)
        return H.global_var_num("magic_weather_dense_fog") ~= 1
    end

    EOC["EOC_CHANGELING_AUTUMN_CHANGE_WEATHER_DENSE_FOG"] = function(ctx)
    if H.global_var_num("magic_weather_dense_fog") ~= 1 then
        services.messages.add(ctx:expand_text(services.translate("A thick fog begins to rise.")), "neutral")
        H.set_var("global", nil, ctx, "magic_weather_dense_fog", 1)
        H.eoc_add_effect(H.u(ctx), "effect_controlling_weather_fog", 21600, nil, nil, nil)
        H.schedule_eoc(H.rand_int(15, 45), "eoc:EOC_CALL_NEXT_WEATHER")
        H.schedule_eoc(H.rand_int(((458.12 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 79.52)) + (H.char_skill(H.u(ctx), "gramarye") * 153.71)) * ((H.global_var_num("global_what_is_the_season") == 1) and (0.6) or (1)), ((915.27 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 216.85)) + (H.char_skill(H.u(ctx), "gramarye") * 398.52)) * ((H.global_var_num("global_what_is_the_season") == 1) and (0.4) or (1))), "eoc:EOC_CHANGELING_AUTUMN_CHANGE_WEATHER_DENSE_FOG_REMOVE")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You release your command over the fog and it begins to disperse.")), "neutral")
        H.set_var("global", nil, ctx, "magic_weather_dense_fog", 0)
        H.remove_effect(H.u(ctx), "effect_controlling_weather_fog")
        H.schedule_eoc(H.rand_int(15, 45), "eoc:EOC_CALL_NEXT_WEATHER")
        return false
    end
    end

    COND["EOC_NOBLE_ATTACKS_SOMEONE_WHILE_RIGHT_OF_PASSAGE_MELEE_MONSTER"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "CHANGELING_NOBLE_RIGHT_OF_PASSAGE_MECHANICS") == 1) and ((H.npc(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PLANT")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MIGO")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "CHANGELING") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CHANGELING")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "ARVORE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ARVORE")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "IERDE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "IERDE")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "HOMULLUS") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "HOMULLUS")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "SALAMANDER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SALAMANDER")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "SYLPH") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SYLPH")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "UNDINE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "UNDINE")).value == true)))
    end

    EOC["EOC_NOBLE_ATTACKS_SOMEONE_WHILE_RIGHT_OF_PASSAGE_MELEE_MONSTER"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "CHANGELING_NOBLE_RIGHT_OF_PASSAGE_MECHANICS") == 1) and ((H.npc(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PLANT")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MIGO")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "CHANGELING") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CHANGELING")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "ARVORE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ARVORE")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "IERDE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "IERDE")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "HOMULLUS") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "HOMULLUS")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "SALAMANDER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SALAMANDER")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "SYLPH") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SYLPH")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "UNDINE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "UNDINE")).value == true))) then
        H.eoc_add_effect(H.u(ctx), "effect_changeling_noble_broken_right_of_passage", 3600, nil, nil, nil)
        H.schedule_eoc(0, "eoc:EOC_CHANGELING_NOBLE_RIGHT_OF_PASSAGE_deactivate_future")
        return true
    end
    return false
    end

    COND["EOC_NOBLE_ATTACKS_SOMEONE_WHILE_RIGHT_OF_PASSAGE_RANGED_MONSTER"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "CHANGELING_NOBLE_RIGHT_OF_PASSAGE_MECHANICS") == 1) and ((H.npc(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PLANT")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MIGO")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "CHANGELING") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CHANGELING")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "ARVORE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ARVORE")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "IERDE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "IERDE")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "HOMULLUS") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "HOMULLUS")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "SALAMANDER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SALAMANDER")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "SYLPH") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SYLPH")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "UNDINE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "UNDINE")).value == true)))
    end

    EOC["EOC_NOBLE_ATTACKS_SOMEONE_WHILE_RIGHT_OF_PASSAGE_RANGED_MONSTER"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "CHANGELING_NOBLE_RIGHT_OF_PASSAGE_MECHANICS") == 1) and ((H.npc(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PLANT")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MIGO")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "CHANGELING") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CHANGELING")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "ARVORE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ARVORE")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "IERDE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "IERDE")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "HOMULLUS") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "HOMULLUS")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "SALAMANDER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SALAMANDER")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "SYLPH") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SYLPH")).value == true)) or (H.npc(ctx) ~= nil and (H.safe_id('species', "UNDINE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "UNDINE")).value == true))) then
        H.eoc_add_effect(H.u(ctx), "effect_changeling_noble_broken_right_of_passage", 3600, nil, nil, nil)
        H.schedule_eoc(0, "eoc:EOC_CHANGELING_NOBLE_RIGHT_OF_PASSAGE_deactivate_future")
        return true
    end
    return false
    end

    EOC["EOC_CHANGELING_AUTUMN_FREEZE_IN_PLACE"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_changeling_autumn_freeze_in_place_target", -1, nil, nil, nil)
    H.eoc_add_effect(H.npc(ctx), "effect_changeling_autumn_freeze_in_place_self", -1, nil, nil, nil)
    H.schedule_eoc(0, "eoc:EOC_CHANGELING_NO_CASTING_OTHER_GLAMOURS_CHECKER")
    return true
    end

    EOC["EOC_CHANGELING_SUMMER_RUN_FOR_LONG_PERIODS"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_changeling_summer_run_for_long_periods", 2, nil, nil, nil)
    H.schedule_eoc(1, "eoc:EOC_CHANGELING_NO_CASTING_OTHER_GLAMOURS_CHECKER")
    return true
    end

    EOC["EOC_CHANGELING_WINTER_FEIGN_DEATH"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_changeling_winter_feign_death", -1, nil, nil, nil)
    if not (H.has_effect(H.u(ctx), "effect_changeling_winter_feign_death_limiter")) then
        services.messages.add(ctx:expand_text(services.translate("You collapse to the ground as your chest ceases its movements.")), "neutral")
        H.schedule_eoc(1, "eoc:EOC_CHANGELING_NO_CASTING_OTHER_GLAMOURS_CHECKER")
    else
        services.messages.add(ctx:expand_text(services.translate("You collapse to the ground, but nothing seems fooled!")), "bad")
        H.remove_effect(H.u(ctx), "effect_changeling_using_glamour_removes_checker")
    end
    return true
    end

    COND["EOC_CHANGELING_SPRING_HEALING_INCREASE_WHILE_OUTSIDE_INITIATE"] = function(ctx)
        return (H.char_snap(H.u(ctx)) or {}).avatar == true
    end

    EOC["EOC_CHANGELING_SPRING_HEALING_INCREASE_WHILE_OUTSIDE_INITIATE"] = function(ctx)
    if (H.char_snap(H.u(ctx)) or {}).avatar == true then
        H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", ((846.12 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 129.52)) + (H.char_skill(H.u(ctx), "gramarye") * 185.42)))
        H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", ((1685.24 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 348.15)) + (H.char_skill(H.u(ctx), "gramarye") * 498.51)))
        eoc_changeling_spring_healing_increase_while_outside_apply_effect(H.sub_ctx(ctx))
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "spring_magic_spell_count", H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING"))
        H.set_var("actor", H.u(ctx), ctx, "spring_magic_deduction_level", H.char_skill(H.npc(ctx), "gramarye"))
        H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", ((846.12 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 129.52)) + (H.char_skill(H.npc(ctx), "gramarye") * 185.42)))
        H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", ((1685.24 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 348.15)) + (H.char_skill(H.npc(ctx), "gramarye") * 498.51)))
        eoc_changeling_spring_healing_increase_while_outside_apply_effect(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_CHANGELING_SPRING_REMOVE_FATIGUE_AND_SLEEP_DEPRIVATION_INITIATE"] = function(ctx)
        return not (services.time_snapshot().season_id == string.lower("autumn"))
    end

    EOC["EOC_CHANGELING_SPRING_REMOVE_FATIGUE_AND_SLEEP_DEPRIVATION_INITIATE"] = function(ctx)
    if not (services.time_snapshot().season_id == string.lower("autumn")) then
        eoc_changeling_spring_remove_fatigue_and_sleep_deprivation_initiate_removal(H.sub_ctx(ctx))
        return true
    else
        if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not services.gameplay.environment.is_night()) then
            eoc_changeling_spring_remove_fatigue_and_sleep_deprivation_initiate_removal(H.sub_ctx(ctx))
        else
            services.messages.add(ctx:expand_text(services.translate("During the autumn, you must be outdoors and in sunlight to shed your tiredness")), "bad")
        end
        return false
    end
    end

    EOC["EOC_CHANGELING_SUMMER_COMBAT_PROWESS_POWERFUL_BUFF_INITIATE"] = function(ctx)
    H.set_var("context", nil, ctx, "spell_low_duration", ((38.45 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 6.05)) + (H.char_skill(H.u(ctx), "gramarye") * 12.85)))
    H.set_var("context", nil, ctx, "spell_high_duration", ((153.15 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 14.05)) + (H.char_skill(H.u(ctx), "gramarye") * 23.54)))
    H.set_var("context", nil, ctx, "buff_duration", services.random.native_float((ctx:get_number("spell_low_duration") or 0), (ctx:get_number("spell_high_duration") or 0)))
    H.eoc_add_effect(H.u(ctx), "effect_changeling_summer_combat_prowess_powerful_buff", (ctx:get_number("buff_duration") or 0), nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_changeling_summer_combat_prowess_powerful_buff", (ctx:get_number("buff_duration") or 0), nil, nil, nil)
    H.eoc_spawn_item(H.u(ctx), "integrated_riastrad_item", 1, false, true, nil)
    H.schedule_eoc(math.floor((ctx:get_number("buff_duration") or 0)), "eoc:EOC_CHANGELING_SUMMER_COMBAT_PROWESS_POWERFUL_BUFF_END")
    return true
    end

    COND["EOC_CHANGELING_SUMMER_RING_OF_FLAMES_INITIATE"] = function(ctx)
        return not (H.has_effect(H.npc(ctx), "effect_changeling_summer_ring_of_flames"))
    end

    EOC["EOC_CHANGELING_SUMMER_RING_OF_FLAMES_INITIATE"] = function(ctx)
    if not (H.has_effect(H.npc(ctx), "effect_changeling_summer_ring_of_flames")) then
        H.eoc_add_effect(H.npc(ctx), "effect_changeling_summer_ring_of_flames_limiter", 1, nil, nil, nil)
        H.eoc_add_effect(H.npc(ctx), "effect_changeling_summer_ring_of_flames", 11, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames_enemy", 600, nil, nil, nil)
        if H.global_var_num("global_what_is_the_season") == 2 then
            if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((H.char_snap(H.npc(ctx)) or {}).creature or {}).outside == true) then
                H.creature_cast_spell(H.npc(ctx), "changeling_summer_ring_of_flames_actual_flames_summer_spell", { hit_self = true })
                H.transform_pos_radius(H.creature_pos(H.npc(ctx)), 5, "ter_changeling_summer_remove_ring_fire")
            end
        else
            if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((H.char_snap(H.npc(ctx)) or {}).creature or {}).outside == true) then
                H.creature_cast_spell(H.npc(ctx), "changeling_summer_ring_of_flames_actual_flames_non_summer_spell", { hit_self = true })
                H.transform_pos_radius(H.creature_pos(H.npc(ctx)), 5, "ter_changeling_summer_remove_ring_fire")
            end
        end
        if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((H.char_snap(H.npc(ctx)) or {}).creature or {}).outside == true) then
            services.messages.add(ctx:expand_text(services.translate("A ring of flames springs up around you!")), "neutral")
        else
            services.messages.add(ctx:expand_text(services.translate("You must be outside to call up the ring of champions.")), "bad")
        end
        H.schedule_eoc(10, "eoc:EOC_CHANGELING_SUMMER_RING_OF_FLAMES_CONTINUOUS")
        return true
    else
        H.remove_effect(H.npc(ctx), "effect_changeling_summer_ring_of_flames")
        H.remove_effect(H.u(ctx), "effect_changeling_summer_ring_of_flames_enemy")
        H.transform_pos_radius(H.creature_pos(H.npc(ctx)), 12, "ter_changeling_summer_remove_ring_fire")
        return false
    end
    end

    COND["EOC_CHANGELING_WINTER_NEUTRALIZE_MORALE_CONTINUANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_changeling_winter_neutralize_morale")
    end

    EOC["EOC_CHANGELING_WINTER_NEUTRALIZE_MORALE_CONTINUANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_changeling_winter_neutralize_morale") then
        eoc_full_morale_neutralization(H.sub_ctx(ctx))
        H.schedule_eoc(60, "eoc:EOC_CHANGELING_WINTER_NEUTRALIZE_MORALE_CONTINUANCE")
        return true
    end
    return false
    end

    eoc_xe_iron_intolerance_wearing_iron_followup = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true }, { wielded_only = true } }, { "EOC_XE_IRON_INTOLERANCE_WEARING_IRON_RESULT_TRUE" }, { "EOC_XE_IRON_INTOLERANCE_WEARING_IRON_RESULT_FALSE" })
    return true
    end
    EOC["EOC_XE_IRON_INTOLERANCE_WEARING_IRON_FOLLOWUP"] = eoc_xe_iron_intolerance_wearing_iron_followup

    eoc_xe_iron_intolerance_wearing_steel_followup = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true } }, { "EOC_XE_IRON_INTOLERANCE_WEARING_STEEL_RESULT_TRUE" }, { "EOC_XE_IRON_INTOLERANCE_WEARING_STEEL_RESULT_FALSE" })
    return true
    end
    EOC["EOC_XE_IRON_INTOLERANCE_WEARING_STEEL_FOLLOWUP"] = eoc_xe_iron_intolerance_wearing_steel_followup

    EOC["EOC_CHANGELING_WINTER_NEUTRALIZE_MORALE"] = function(ctx)
    eoc_full_morale_neutralization(H.sub_ctx(ctx))
    if not (services.time_snapshot().season_id == string.lower("summer")) then
        H.set_var("actor", H.u(ctx), ctx, "spell_low_duration", ((29.12 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_WINTER") * 15.82)) + (H.char_skill(H.u(ctx), "gramarye") * 31.84)))
        H.set_var("actor", H.u(ctx), ctx, "spell_high_duration", ((69.52 + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_WINTER") * 41.85)) + (H.char_skill(H.u(ctx), "gramarye") * 90.52)))
        H.eoc_add_effect(H.u(ctx), "effect_changeling_winter_neutralize_morale", services.random.native_float(H.var_num(H.u(ctx), "spell_low_duration"), H.var_num(H.u(ctx), "spell_high_duration")), nil, nil, nil)
        H.schedule_eoc(60, "eoc:EOC_CHANGELING_WINTER_NEUTRALIZE_MORALE_CONTINUANCE")
    end
    return true
    end

    COND["EOC_XE_IRON_INTOLERANCE_UNWEARING_IRON_OR_STEEL"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "UNKNOWING_CHANGELING_NOBLE", "FAIR_FOLK_COMMONER_SELECTOR", "UNKNOWING_CHANGELING_COMMONER_BROWNIE", "UNKNOWING_CHANGELING_COMMONER_POOKA", "UNKNOWING_CHANGELING_COMMONER_SELKIE", "UNKNOWING_CHANGELING_COMMONER_TROW", "ARVORE", "SYLPH", "UNDINE", "IERDE", "SALAMANDER", "HOMULLUS", "IRON_ALLERGY" })
    end

    EOC["EOC_XE_IRON_INTOLERANCE_UNWEARING_IRON_OR_STEEL"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "UNKNOWING_CHANGELING_NOBLE", "FAIR_FOLK_COMMONER_SELECTOR", "UNKNOWING_CHANGELING_COMMONER_BROWNIE", "UNKNOWING_CHANGELING_COMMONER_POOKA", "UNKNOWING_CHANGELING_COMMONER_SELKIE", "UNKNOWING_CHANGELING_COMMONER_TROW", "ARVORE", "SYLPH", "UNDINE", "IERDE", "SALAMANDER", "HOMULLUS", "IRON_ALLERGY" }) then
        H.schedule_eoc(1, "eoc:EOC_XE_IRON_INTOLERANCE_WEARING_IRON_FOLLOWUP")
        H.schedule_eoc(1, "eoc:EOC_XE_IRON_INTOLERANCE_WEARING_STEEL_FOLLOWUP")
        return true
    end
    return false
    end

    COND["EOC_XE_IRON_INTOLERANCE_WEARING_IRON_OR_STEEL"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "UNKNOWING_CHANGELING_NOBLE", "FAIR_FOLK_COMMONER_SELECTOR", "UNKNOWING_CHANGELING_COMMONER_BROWNIE", "UNKNOWING_CHANGELING_COMMONER_POOKA", "UNKNOWING_CHANGELING_COMMONER_SELKIE", "UNKNOWING_CHANGELING_COMMONER_TROW", "ARVORE", "SYLPH", "UNDINE", "IERDE", "SALAMANDER", "HOMULLUS", "IRON_ALLERGY" }) and (not (H.has_effect(H.u(ctx), "effect_changeling_winter_cut_off_fey_nature")))
    end

    EOC["EOC_XE_IRON_INTOLERANCE_WEARING_IRON_OR_STEEL"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "UNKNOWING_CHANGELING_NOBLE", "FAIR_FOLK_COMMONER_SELECTOR", "UNKNOWING_CHANGELING_COMMONER_BROWNIE", "UNKNOWING_CHANGELING_COMMONER_POOKA", "UNKNOWING_CHANGELING_COMMONER_SELKIE", "UNKNOWING_CHANGELING_COMMONER_TROW", "ARVORE", "SYLPH", "UNDINE", "IERDE", "SALAMANDER", "HOMULLUS", "IRON_ALLERGY" }) and (not (H.has_effect(H.u(ctx), "effect_changeling_winter_cut_off_fey_nature"))) then
        eoc_xe_iron_intolerance_wearing_iron_followup(H.sub_ctx(ctx))
        eoc_xe_iron_intolerance_wearing_steel_followup(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_XE_IRON_INTOLERANCE_WIELDING_IRON_OR_STEEL"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "UNKNOWING_CHANGELING_NOBLE", "FAIR_FOLK_COMMONER_SELECTOR", "UNKNOWING_CHANGELING_COMMONER_BROWNIE", "UNKNOWING_CHANGELING_COMMONER_POOKA", "UNKNOWING_CHANGELING_COMMONER_SELKIE", "UNKNOWING_CHANGELING_COMMONER_TROW", "ARVORE", "SYLPH", "UNDINE", "IERDE", "SALAMANDER", "HOMULLUS", "IRON_ALLERGY" }) and (not (H.has_effect(H.u(ctx), "effect_changeling_winter_cut_off_fey_nature")))
    end

    EOC["EOC_XE_IRON_INTOLERANCE_WIELDING_IRON_OR_STEEL"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "UNKNOWING_CHANGELING_NOBLE", "FAIR_FOLK_COMMONER_SELECTOR", "UNKNOWING_CHANGELING_COMMONER_BROWNIE", "UNKNOWING_CHANGELING_COMMONER_POOKA", "UNKNOWING_CHANGELING_COMMONER_SELKIE", "UNKNOWING_CHANGELING_COMMONER_TROW", "ARVORE", "SYLPH", "UNDINE", "IERDE", "SALAMANDER", "HOMULLUS", "IRON_ALLERGY" }) and (not (H.has_effect(H.u(ctx), "effect_changeling_winter_cut_off_fey_nature"))) then
        eoc_xe_iron_intolerance_wearing_iron_followup(H.sub_ctx(ctx))
        eoc_xe_iron_intolerance_wearing_steel_followup(H.sub_ctx(ctx))
        return true
    end
    return false
    end

end
