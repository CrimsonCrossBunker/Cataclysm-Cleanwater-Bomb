-- Domain EOC handlers: Xedra_Evolved / eoc_paraclesians
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_call_next_weather
    local eoc_homullus_death_door_kill_target
    local eoc_homullus_doll_form_anger_relations_regain
    local eoc_ierde_reveal_map_item_01
    local eoc_ierde_reveal_map_item_02
    local eoc_ierde_reveal_map_item_03
    local eoc_ierde_reveal_map_item_04
    local eoc_ierde_reveal_map_item_05
    local eoc_ierde_reveal_map_item_06
    local eoc_salamander_near_fire_check_3
    local eoc_salamander_reborn_in_flames_cooldown
    local eoc_successful_roll_remainder_gossamer_recipe
    local eoc_weather_control_flurries_to_nothing
    local eoc_weather_control_light_drizzle_to_nothing
    local eoc_weather_control_snowing_to_snowstorm
    local eoc_weather_control_thunderstorm_to_lightningstorm
    local eoc_homullus_doll_form_anger_relations_lose
    local eoc_homullus_doll_form_movement_counter_zero_checker_2
    local eoc_homullus_doll_form_movement_resetter
    local eoc_salamander_near_fire_check_2
    local eoc_weather_control_snowing_to_flurries
    local eoc_weather_control_drizzle_to_light_drizzle
    local eoc_weather_control_flurries_to_snowing
    local eoc_weather_control_rainstorm_to_thunderstorm
    local eoc_salamander_near_fire_check
    local eoc_weather_control_snowstorm_to_snowing
    local eoc_weather_control_rain_to_drizzle
    local eoc_weather_control_below_freezing_initiate
    local eoc_weather_control_rain_to_rainstorm
    local eoc_weather_control_below_freezing_downgrade
    local eoc_weather_control_rainstorm_to_rain
    local eoc_weather_control_below_freezing
    local eoc_weather_control_drizzle_to_rain
    local eoc_weather_control_thunderstorm_to_rainstorm
    local eoc_weather_control_light_drizzle_to_drizzle
    local eoc_weather_control_lightningstorm_to_thunderstorm
    local eoc_weather_control_above_freezing_initiate
    local eoc_weather_control_above_freezing_downgrade
    local eoc_weather_control_above_freezing

    EOC["EOC_APPLY_PARACLESIAN_DODGE_BONUS"] = function(ctx)
    H.set_var("context", nil, ctx, "duration_lower_bound", (((204.85 + (H.char_spell_count(H.u(ctx), "ARVORE") * 67.12)) + (H.char_skill(H.u(ctx), "gramarye") * 97.85)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).perception or 0))))
    H.set_var("context", nil, ctx, "duration_upper_bound", (((398.55 + (H.char_spell_count(H.u(ctx), "ARVORE") * 102.35)) + (H.char_skill(H.u(ctx), "gramarye") * 218.53)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).perception or 0))))
    H.set_var("context", nil, ctx, "duration", services.random.native_float((ctx:get_number("duration_lower_bound") or 0), (ctx:get_number("duration_upper_bound") or 0)))
    do
        local switch_val = H.char_spell_count(H.u(ctx), "ARVORE")
        if switch_val == 0 then
            H.eoc_add_effect(H.u(ctx), "effect_paraclesian_dodge_bonus_1", (ctx:get_number("duration") or 0), nil, nil, nil)
        elseif switch_val == 15 then
            H.eoc_add_effect(H.u(ctx), "effect_paraclesian_dodge_bonus_2", (ctx:get_number("duration") or 0), nil, nil, nil)
        elseif switch_val == 25 then
            H.eoc_add_effect(H.u(ctx), "effect_paraclesian_dodge_bonus_3", (ctx:get_number("duration") or 0), nil, nil, nil)
        end
    end
    return true
    end

    eoc_call_next_weather = function(ctx)
    services.weather.request_update()
    return true
    end
    EOC["EOC_CALL_NEXT_WEATHER"] = eoc_call_next_weather

    EOC["EOC_COMMUNE_WITH_NATURE"] = function(ctx)
    H.set_var("context", nil, ctx, "duration_lower_bound", ((((228.45 + (H.char_spell_count(H.u(ctx), "ARVORE") * 25.48)) + (H.char_skill(H.u(ctx), "gramarye") * 81.65)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).perception or 0))) * H._jm_paraclesian_post_threshold_doubler(ctx, 1)))
    H.set_var("context", nil, ctx, "duration_upper_bound", ((((492.85 + (H.char_spell_count(H.u(ctx), "ARVORE") * 59.42)) + (H.char_skill(H.u(ctx), "gramarye") * 149.53)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).perception or 0))) * H._jm_paraclesian_post_threshold_doubler(ctx, 1)))
    H.set_var("context", nil, ctx, "duration", services.random.native_float((ctx:get_number("duration_lower_bound") or 0), (ctx:get_number("duration_upper_bound") or 0)))
    H.eoc_add_effect(H.u(ctx), "natures_commune", (ctx:get_number("duration") or 0), nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_forest_unity"); if H.u(ctx) and _g then services.morale.remove(H.u(ctx), _g) end end
    do local _g = H.safe_id('morale', "morale_forest_unity"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor((((5 + (H.char_spell_count(H.u(ctx), "ARVORE") / 3)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).perception or 0))) * H._jm_paraclesian_post_threshold_doubler(ctx, 1))), 40, { duration = services.time.duration_from_turns(math.floor((ctx:get_number("duration") or 0))), decay_start = services.time.duration_from_turns(math.floor(((ctx:get_number("duration") or 0) / 2))) }) end end
    return true
    end

    EOC["EOC_COMPLETED_ROLL_REMAINDER_ELEMENTAL_RECIPE"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("These are all the ways you can alter these elements now.")), "neutral")
    return true
    end

    COND["EOC_CONDITION_HOMULLUS_NEAR_FACTION"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 6) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "isolated_road_field_0", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "horse_farm_isherwood_9", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "farm_isherwood_2", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "dairy_farm_isherwood_SW", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ranch_camp_41", 6) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_5", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "robofachq_surface_entrance", 4) end)())) == true
    end

    EOC["EOC_CONDITION_HOMULLUS_NEAR_FACTION"] = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_13", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "evac_center_18", 6) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "isolated_road_field_0", 2) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "horse_farm_isherwood_9", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "farm_isherwood_2", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "dairy_farm_isherwood_SW", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "lumbermill_0_0_ocu", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "ranch_camp_41", 6) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "godco_5", 3) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "smallscrapyard_ocu", 1) end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "robofachq_surface_entrance", 4) end)()) then
        return true
    end
    return false
    end

    COND["EOC_CONDITION_UNDINE_CLOSE_TO_OR_IN_WATER"] = function(ctx)
        return (H.var_num(H.u(ctx), "undine_is_connected_to_waters") == 1) or H.test_eoc("EOC_CONDITION_CHECK_UNDINE_IN_WATER", ctx)
    end

    EOC["EOC_CONDITION_UNDINE_CLOSE_TO_OR_IN_WATER"] = function(ctx)
    if (H.var_num(H.u(ctx), "undine_is_connected_to_waters") == 1) or H.test_eoc("EOC_CONDITION_CHECK_UNDINE_IN_WATER", ctx) then
        return true
    end
    return false
    end

    COND["EOC_HOMULLUS_ALL_ROADS_TRANSLOCATE_CHECK"] = function(ctx)
        return ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and H.char_at_om_location(H.u(ctx), "road") and ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "ROAD"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "ROAD") end)())) == true
    end

    EOC["EOC_HOMULLUS_ALL_ROADS_TRANSLOCATE_CHECK"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and H.char_at_om_location(H.u(ctx), "road") and ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "ROAD"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "ROAD") end)()) then
        H.eoc_cast_spell(H.u(ctx), "paraclesian_translocate", false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be standing on a road to cast this spell.")), "mixed")
        return false
    end
    end

    COND["EOC_HOMULLUS_CUT_OFF_FURTHER_HOMULLUS_MUTATIONS_2"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "HOMULLUS_NO_DOLL_MUTATIONS") == 1
    end

    EOC["EOC_HOMULLUS_CUT_OFF_FURTHER_HOMULLUS_MUTATIONS_2"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "HOMULLUS_NO_DOLL_MUTATIONS") == 1 then
        do local _a, _v = H.u(ctx), "mutagen_dollkin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    eoc_homullus_death_door_kill_target = function(ctx)
    do local _a = H.npc(ctx); if _a then local cs = H.creature_snap(_a); H.eoc_cast_spell(_a, "xedra_self_banish", (cs and cs.kind == 'monster'), nil) end end
    return true
    end
    EOC["EOC_HOMULLUS_DEATH_DOOR_KILL_TARGET"] = eoc_homullus_death_door_kill_target

    COND["EOC_HOMULLUS_DOLL_FORM_ANGER_RELATIONS_REGAIN"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS_ATTACKER") == 1) and (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_TRAITS") == 1)
    end

    eoc_homullus_doll_form_anger_relations_regain = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS_ATTACKER") == 1) and (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_TRAITS") == 1) then
        H.lose_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS_ATTACKER")
        do local _g = H.safe_id('mutation', "HOMULLUS_DOLL_FORM_ANGER_RELATIONS"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    else
        H.lose_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS_ATTACKER")
        return false
    end
    end
    EOC["EOC_HOMULLUS_DOLL_FORM_ANGER_RELATIONS_REGAIN"] = eoc_homullus_doll_form_anger_relations_regain

    COND["EOC_HOMULLUS_DOLL_FORM_MOVEMENT_INCREASING"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_TRAITS") == 1) and (H.var_num(H.u(ctx), "doll_form_movement") <= 1000)
    end

    EOC["EOC_HOMULLUS_DOLL_FORM_MOVEMENT_INCREASING"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_TRAITS") == 1) and (H.var_num(H.u(ctx), "doll_form_movement") <= 1000) then
        H.set_var("actor", H.u(ctx), ctx, "doll_form_movement", (H.var_num(H.u(ctx), "doll_form_movement")) + (services.random.native_int(0, H.round_half_away(10)) + 2))
        return true
    end
    return false
    end

    COND["EOC_HOMULLUS_DREAMWALKER_GAIN_DREAMDROSS"] = function(ctx)
        return (((H.char_has_trait(H.u(ctx), "HOMULLUS_DREAMWALKER") == 1) or (H.char_has_trait(H.u(ctx), "CHANGELING_NOBLE_DREAMWALKER") == 1)) and services.random.native_probability(((1 + H.char_has_trait(H.u(ctx), "THRESH_HOMULLUS")) + H.char_has_trait(H.u(ctx), "THRESH_FAIR_FOLK_NOBLE")), (10)) and (H.chars_nearby(H.u(ctx), 30, "any") > 0)) == true
    end

    EOC["EOC_HOMULLUS_DREAMWALKER_GAIN_DREAMDROSS"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "HOMULLUS_DREAMWALKER") == 1) or (H.char_has_trait(H.u(ctx), "CHANGELING_NOBLE_DREAMWALKER") == 1)) and services.random.native_probability(((1 + H.char_has_trait(H.u(ctx), "THRESH_HOMULLUS")) + H.char_has_trait(H.u(ctx), "THRESH_FAIR_FOLK_NOBLE")), (10)) and (H.chars_nearby(H.u(ctx), 30, "any") > 0) then
        services.messages.add(ctx:expand_text(services.translate("As you awaken from the remnants of another's dreams, you find scraps of dreamdross next to you.")), "neutral")
        H.eoc_spawn_item(H.u(ctx), "scrap_dreamdross", services.random.native_float(1, 4), false, false, nil)
        return true
    end
    return false
    end

    COND["EOC_HOMULLUS_GAIN_BIONIC_POWER_IN_CITIES"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "HOMULLUS_GAIN_BIONIC_POWER", "HOMULLUS_GAIN_BIONIC_POWER_AND_MANA" })
    end

    EOC["EOC_HOMULLUS_GAIN_BIONIC_POWER_IN_CITIES"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "HOMULLUS_GAIN_BIONIC_POWER", "HOMULLUS_GAIN_BIONIC_POWER_AND_MANA" }) then
        H.set_bionic_power(H.u(ctx), (1000000 + (1000000 * H.char_has_trait(H.u(ctx), "THRESH_HOMULLUS"))), "+=")
        return true
    end
    return false
    end

    COND["EOC_HOMULLUS_GOBLIN_FRUIT"] = function(ctx)
        return H.test_eoc("EOC_HOMULLUS_IN_CIVILIZATION_CHECKER_CONDITION", ctx)
    end

    EOC["EOC_HOMULLUS_GOBLIN_FRUIT"] = function(ctx)
    if H.test_eoc("EOC_HOMULLUS_IN_CIVILIZATION_CHECKER_CONDITION", ctx) then
        H.eoc_spawn_item(H.u(ctx), "spell_spawned_goblin_fruit_homullus", 1, true, false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be in the remnants of civilization to call forth a goblin fruit.")), "bad")
        return false
    end
    end

    COND["EOC_HOMULLUS_INVISIBLE_TO_HUMANS"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).npc == true) or ((H.u(ctx) ~= nil and (H.safe_id('species', "FERAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FERAL")).value == true)) or ((not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true))) and (H.u(ctx) ~= nil and (H.safe_id('species', "HUMAN") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "HUMAN")).value == true))))
    end

    EOC["EOC_HOMULLUS_INVISIBLE_TO_HUMANS"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).npc == true) or ((H.u(ctx) ~= nil and (H.safe_id('species', "FERAL") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "FERAL")).value == true)) or ((not (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true))) and (H.u(ctx) ~= nil and (H.safe_id('species', "HUMAN") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "HUMAN")).value == true)))) then
        H.eoc_add_effect(H.u(ctx), "telepathic_ignorance", ((6000 + (H.char_spell_level(H.u(ctx), "homullus_invisible_to_humans_spell") * 3000)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0))), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_HOMULLUS_RUNNING_GIVE_STAMINA"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HOMULLUS_THE_HUNTER2") == 1) and ("run" == (H.var_str("context", nil, ctx, "movement_mode", "")))
    end

    EOC["EOC_HOMULLUS_RUNNING_GIVE_STAMINA"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HOMULLUS_THE_HUNTER2") == 1) and ("run" == (H.var_str("context", nil, ctx, "movement_mode", ""))) then
        H.set_char_val_extra(H.u(ctx), "stamina", services.random.native_float(40, 65), "+=")
        return true
    end
    return false
    end

    EOC["EOC_HOMULLUS_SELF_DECEPTION"] = function(ctx)
    do local _g = H.safe_id('morale', "morale_homullus_self_deception"); if H.u(ctx) and _g then services.morale.remove(H.u(ctx), _g) end end
    do local _g = H.safe_id('morale', "morale_homullus_self_deception"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(((5 + H.char_spell_level(H.u(ctx), "homullus_self_deception_spell")) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).perception or 0)))), 40, { duration = services.time.duration_from_turns(math.floor(((3600 + (H.char_spell_level(H.u(ctx), "homullus_self_deception_spell") * 900)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).perception or 0))))), decay_start = services.time.duration_from_turns(math.floor((((3600 + (H.char_spell_level(H.u(ctx), "homullus_self_deception_spell") * 900)) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).perception or 0))) / 2))) }) end end
    return true
    end

    COND["EOC_IERDE_BODY_OF_ADAMANT_LIMB_HEALER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "IERDE_NO_BROKEN_BONES") == 1
    end

    EOC["EOC_IERDE_BODY_OF_ADAMANT_LIMB_HEALER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "IERDE_NO_BROKEN_BONES") == 1 then
        if H.char_hp(H.u(ctx), "arm_r", false) == 0 then
            H.set_char_hp(H.u(ctx), "arm_r", 1, "+=")
        end
        if H.char_hp(H.u(ctx), "arm_l", false) == 0 then
            H.set_char_hp(H.u(ctx), "arm_l", 1, "+=")
        end
        if H.char_hp(H.u(ctx), "leg_r", false) == 0 then
            H.set_char_hp(H.u(ctx), "leg_r", 1, "+=")
        end
        if H.char_hp(H.u(ctx), "leg_l", false) == 0 then
            H.set_char_hp(H.u(ctx), "leg_l", 1, "+=")
        end
        return true
    end
    return false
    end

    COND["EOC_IERDE_DETECT_NEARBY_MONSTERS_CHECK"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "effect_ierde_sense_nearby_monsters")) and ((((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 1) or (((not ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor_no_roof" end)()))) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_alien" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)())))) == true
    end

    EOC["EOC_IERDE_DETECT_NEARBY_MONSTERS_CHECK"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_ierde_sense_nearby_monsters")) and ((((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 1) or (((not ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor_no_roof" end)()))) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_alien" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)()))) then
        do local _g = H.safe_id('mutation', "IERDE_DETECT_NEARBY_MONSTERS_EARTH"); if H.u(ctx) and _g then services.mutations.invoke_activation(H.u(ctx), _g, false) end end
        return true
    end
    return false
    end

    COND["EOC_IERDE_EARTHEN_SHIELD_REDUCER"] = function(ctx)
        return H.var_num(H.u(ctx), "earthen_shield_protection_level") >= 1
    end

    EOC["EOC_IERDE_EARTHEN_SHIELD_REDUCER"] = function(ctx)
    if H.var_num(H.u(ctx), "earthen_shield_protection_level") >= 1 then
        H.set_var("actor", H.u(ctx), ctx, "earthen_shield_protection_level", (H.var_num(H.u(ctx), "earthen_shield_protection_level")) - (1))
        return true
    else
        do local _eg = H.safe_id('effect', "effect_ierde_earthen_shield"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return false
    end
    end

    COND["EOC_IERDE_EARTHEN_SHIELD_SPELL"] = function(ctx)
        return ((((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_alien" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)()))) == true
    end

    EOC["EOC_IERDE_EARTHEN_SHIELD_SPELL"] = function(ctx)
    if (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_alien" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)())) then
        H.eoc_add_effect(H.u(ctx), "effect_ierde_earthen_shield", (((H.char_spell_level(H.u(ctx), "ierde_earthen_shield_spell") * 15) + 300) * H._jm_scaling_factor(ctx, (((H.char_snap(H.u(ctx)) or {}).stats or {}).strength or 0))), nil, nil, nil)
        H.set_var("actor", H.u(ctx), ctx, "earthen_shield_protection_level", (((H.char_spell_level(H.u(ctx), "ierde_earthen_shield_spell") * 1) * services.random.native_float(0.5, 1.5)) + 4))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be on living earth or stone to create the earthen shield.")), "bad")
        return false
    end
    end

    COND["EOC_IERDE_ENTRAP_TARGET_IN_STONE"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) == true
    end

    EOC["EOC_IERDE_ENTRAP_TARGET_IN_STONE"] = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)()) then
        H.eoc_cast_spell(H.u(ctx), "ierde_trap_target_local_terrain_bash", false, nil)
        do local _p, _g = (H.creature_snap(H.u(ctx)) or {}).position, H.safe_id('terrain_furniture_transform', "ter_ierde_entrap_target_in_stone"); if _p and _g then services.world.transform_radius(_p, 1, _g, nil) end end
        do local _p, _g = (H.creature_snap(H.u(ctx)) or {}).position, H.safe_id('terrain_furniture_transform', "ter_ierde_entrap_target_in_stone_ground_zero"); if _p and _g then services.world.transform_radius(_p, 0, _g, nil) end end
        return true
    end
    return false
    end

    COND["EOC_IERDE_GOBLIN_FRUIT"] = function(ctx)
        return ((((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_alien" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)()))) == true
    end

    EOC["EOC_IERDE_GOBLIN_FRUIT"] = function(ctx)
    if (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_alien" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)())) then
        H.eoc_spawn_item(H.u(ctx), "spell_spawned_goblin_fruit_ierde", 1, true, false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be on living earth or stone to call forth a goblin fruit.")), "bad")
        return false
    end
    end

    COND["EOC_IERDE_IRON_ARMOR_SPELL"] = function(ctx)
        return ((((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_alien" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)()))) == true
    end

    EOC["EOC_IERDE_IRON_ARMOR_SPELL"] = function(ctx)
    if (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_alien" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)())) then
        H.eoc_cast_spell(H.u(ctx), "ierde_iron_armor_spell_real", false, { hit_self = true })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be on living earth or stone to infuse yourself with iron.")), "bad")
        return false
    end
    end

    COND["EOC_IERDE_NO_SLEEP_MEDITATE"] = function(ctx)
        return (((((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) + H.char_val_extra(H.u(ctx), "sleep_deprivation")) >= 0)
    end

    EOC["EOC_IERDE_NO_SLEEP_MEDITATE"] = function(ctx)
    if ((((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) + H.char_val_extra(H.u(ctx), "sleep_deprivation")) >= 0 then
        do local _g = H.safe_id('activity', "ACT_IERDE_NO_SLEEP_MEDITATE"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, 30600))) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You're feeling refreshed and have no need to begin a vigil.")), "mixed")
        return false
    end
    end

    eoc_ierde_reveal_map_item_01 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_ierde_reveal_earth_map_01" } }, { "EOC_IERDE_REVEAL_MAP_ITEM_01_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_IERDE_REVEAL_MAP_ITEM_01"] = eoc_ierde_reveal_map_item_01

    EOC["EOC_IERDE_REVEAL_MAP_ITEM_01_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "reveal_map", { target = _p }) end end
    return true
    end

    eoc_ierde_reveal_map_item_02 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_ierde_reveal_earth_map_02" } }, { "EOC_IERDE_REVEAL_MAP_ITEM_02_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_IERDE_REVEAL_MAP_ITEM_02"] = eoc_ierde_reveal_map_item_02

    EOC["EOC_IERDE_REVEAL_MAP_ITEM_02_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "reveal_map", { target = _p }) end end
    return true
    end

    eoc_ierde_reveal_map_item_03 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_ierde_reveal_earth_map_03" } }, { "EOC_IERDE_REVEAL_MAP_ITEM_03_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_IERDE_REVEAL_MAP_ITEM_03"] = eoc_ierde_reveal_map_item_03

    EOC["EOC_IERDE_REVEAL_MAP_ITEM_03_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "reveal_map", { target = _p }) end end
    return true
    end

    eoc_ierde_reveal_map_item_04 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_ierde_reveal_earth_map_04" } }, { "EOC_IERDE_REVEAL_MAP_ITEM_04_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_IERDE_REVEAL_MAP_ITEM_04"] = eoc_ierde_reveal_map_item_04

    EOC["EOC_IERDE_REVEAL_MAP_ITEM_04_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "reveal_map", { target = _p }) end end
    return true
    end

    eoc_ierde_reveal_map_item_05 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_ierde_reveal_earth_map_05" } }, { "EOC_IERDE_REVEAL_MAP_ITEM_05_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_IERDE_REVEAL_MAP_ITEM_05"] = eoc_ierde_reveal_map_item_05

    EOC["EOC_IERDE_REVEAL_MAP_ITEM_05_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "reveal_map", { target = _p }) end end
    return true
    end

    eoc_ierde_reveal_map_item_06 = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_ierde_reveal_earth_map_06" } }, { "EOC_IERDE_REVEAL_MAP_ITEM_06_ACTIVATE" }, {  })
    return true
    end
    EOC["EOC_IERDE_REVEAL_MAP_ITEM_06"] = eoc_ierde_reveal_map_item_06

    EOC["EOC_IERDE_REVEAL_MAP_ITEM_06_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "reveal_map", { target = _p }) end end
    return true
    end

    COND["EOC_IERDE_SLEEP_IN_EARTH_REMOVER"] = function(ctx)
        return (not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == (-9))) and (H.char_has_trait(H.u(ctx), "IERDE_STONE_SLEEP") == 1)
    end

    EOC["EOC_IERDE_SLEEP_IN_EARTH_REMOVER"] = function(ctx)
    if (not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == (-9))) and (H.char_has_trait(H.u(ctx), "IERDE_STONE_SLEEP") == 1) then
        H.lose_trait(H.u(ctx), "IERDE_STONE_SLEEP")
        return true
    end
    return false
    end

    COND["EOC_IERDE_TUNNEL_ATTUNEMENT_CHECK"] = function(ctx)
        return ((((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-2))) == true
    end

    EOC["EOC_IERDE_TUNNEL_ATTUNEMENT_CHECK"] = function(ctx)
    if (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-2)) then
        H.eoc_cast_spell(H.u(ctx), "ierde_tunnel_translocation_attune_real", false, { targeted = true })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be deep underground on and on the living earth  to cast this spell.")), "mixed")
        return false
    end
    end

    COND["EOC_IERDE_TUNNEL_TRANSLOCATE_CHECK"] = function(ctx)
        return ((((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-2))) == true
    end

    EOC["EOC_IERDE_TUNNEL_TRANSLOCATE_CHECK"] = function(ctx)
    if (((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) <= (-2)) then
        H.eoc_cast_spell(H.u(ctx), "paraclesian_translocate", false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be standing deep underground and on the living earth to translocate.")), "mixed")
        return false
    end
    end

    COND["EOC_PARACLESIANS_CANNOT_USE_PURIFIER"] = function(ctx)
        return H.char_has_any_trait(H.u(ctx), { "ARVORE", "HOMULLUS", "IERDE", "SALAMANDER", "SYLPH", "UNDINE" })
    end

    EOC["EOC_PARACLESIANS_CANNOT_USE_PURIFIER"] = function(ctx)
    if H.char_has_any_trait(H.u(ctx), { "ARVORE", "HOMULLUS", "IERDE", "SALAMANDER", "SYLPH", "UNDINE" }) then
        do local _a, _v = H.u(ctx), "mutagen_human"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    EOC["EOC_RESHAPE_EARTH_CHURN_EARTH"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "ierde_reshape_the_earth_churn_earth", false, { targeted = true })
    return true
    end

    EOC["EOC_RESHAPE_EARTH_DIRT_TO_STONE"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "ierde_reshape_the_earth_to_stone", false, { targeted = true })
    return true
    end

    EOC["EOC_RESHAPE_EARTH_LOWER_EARTH"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "ierde_reshape_the_earth_lower", false, { targeted = true })
    return true
    end

    EOC["EOC_RESHAPE_EARTH_MAKE_PIT"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "ierde_reshape_the_earth_pits", false, { targeted = true })
    return true
    end

    EOC["EOC_RESHAPE_EARTH_MAKE_WALL"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "ierde_reshape_the_earth_walls", false, { targeted = true })
    return true
    end

    EOC["EOC_RESHAPE_EARTH_RAISE_EARTH"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "ierde_reshape_the_earth_raise", false, { targeted = true })
    return true
    end

    EOC["EOC_RESHAPE_EARTH_SMOOTH_STONE"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "ierde_reshape_the_earth_smooth_stone", false, { targeted = true })
    return true
    end

    EOC["EOC_RESHAPE_EARTH_STONE_TO_DIRT"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "ierde_reshape_the_stone_to_dirt", false, { targeted = true })
    return true
    end

    EOC["EOC_SALAMANDER_FIRE_FLY"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_salamander_levitation", (12 + (((H.char_spell_count(H.u(ctx), "SALAMANDER") * 1.6) + (H.char_skill(H.u(ctx), "gramarye") * 2.4)) * services.random.native_float(2, 4))), nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_salamander_featherfall", (15 + (((H.char_spell_count(H.u(ctx), "SALAMANDER") * 1.6) + (H.char_skill(H.u(ctx), "gramarye") * 2.4)) * 4)), nil, nil, nil)
    H.eoc_cast_spell(H.u(ctx), "salamander_fire_fly_real", false, { targeted = true })
    return true
    end

    eoc_salamander_near_fire_check_3 = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "context", "salamander_near_fire", nil, nil, { kind = "field", id = H.safe_id("field", "fd_fire") }, { target_max_radius = 5 }, nil, false, true, {  }, {  })
    if (function() local p = H.get_tripoint_var("context", nil, ctx, "salamander_near_fire"); local fg = H.safe_id('field', "fd_fire"); return p ~= nil and fg ~= nil and services.gameplay.environment.field_exists(p, "fd_fire", true) end)() then
        H.set_var("actor", H.u(ctx), ctx, "salamander_near_fire", 1)
    else
        H.set_var("actor", H.u(ctx), ctx, "salamander_near_fire", 0)
    end
    return true
    end
    EOC["EOC_SALAMANDER_NEAR_FIRE_CHECK_3"] = eoc_salamander_near_fire_check_3

    COND["EOC_SALAMANDER_REBORN_IN_FLAMES_COOLDOWN"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "SALAMANDER_PREVENT_DEATH") == 1) and ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_fire"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_fire", true) end)()) and (H.has_effect(H.u(ctx), "effect_salamander_prevented_death")) and services.random.native_probability((1), (7))) == true
    end

    eoc_salamander_reborn_in_flames_cooldown = function(ctx)
    if (H.char_has_trait(H.u(ctx), "SALAMANDER_PREVENT_DEATH") == 1) and ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_fire"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_fire", true) end)()) and (H.has_effect(H.u(ctx), "effect_salamander_prevented_death")) and services.random.native_probability((1), (7)) then
        ccb.presentation.notice(ctx:expand_text(services.translate("As your body takes its final wound, your fae spirit drinks in the heat of the flames and your flesh is renewed.")))
        H.run_eoc("EOC_PERENNIAL_REBIRTH_HEAL", ctx, nil, nil, nil)
        do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(40000 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 40000; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        return true
    end
    return false
    end
    EOC["EOC_SALAMANDER_REBORN_IN_FLAMES_COOLDOWN"] = eoc_salamander_reborn_in_flames_cooldown

    COND["EOC_SALAMANDER_WATER_TO_BOOZE"] = function(ctx)
        return ("SALAMANDER_WATER_TO_BOOZE" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_SALAMANDER_WATER_TO_BOOZE"] = function(ctx)
    if "SALAMANDER_WATER_TO_BOOZE" == (H.var_str("context", nil, ctx, "trait", "")) then
        H.learn_recipe(H.u(ctx), "mixed_alcohol_strong_from_water")
        services.messages.add(ctx:expand_text(services.translate("From the fiery depths of your spirit, knowledge of how to turn various other water into strong alcohol fills your mind.")), "good")
        return true
    end
    return false
    end

    COND["EOC_SALAMANDER_WATER_TO_FUEL"] = function(ctx)
        return ("SALAMANDER_WATER_TO_FUEL" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_SALAMANDER_WATER_TO_FUEL"] = function(ctx)
    if "SALAMANDER_WATER_TO_FUEL" == (H.var_str("context", nil, ctx, "trait", "")) then
        H.learn_recipe(H.u(ctx), "lamp_oil_from_water")
        services.messages.add(ctx:expand_text(services.translate("From the fiery depths of your spirit, knowledge of how to turn various other water into lamp oil fills your mind.")), "good")
        return true
    end
    return false
    end

    EOC["EOC_SUCCESFUL_ROLL_REMAINDER_ELEMENTAL_RECIPE"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You learn how to alter an element.")), "neutral")
    return true
    end

    eoc_successful_roll_remainder_gossamer_recipe = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Your dreams have revealed to you a recipe for gossamer raiment.")), "good")
    return true
    end
    EOC["EOC_SUCCESSFUL_ROLL_REMAINDER_GOSSAMER_RECIPE"] = eoc_successful_roll_remainder_gossamer_recipe

    COND["EOC_SYLPH_GOBLIN_FRUIT"] = function(ctx)
        return ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.weather_val("windpower") >= 15)) or ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 1))
    end

    EOC["EOC_SYLPH_GOBLIN_FRUIT"] = function(ctx)
    if ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.weather_val("windpower") >= 15)) or ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 1)) then
        H.eoc_spawn_item(H.u(ctx), "spell_spawned_goblin_fruit_sylph", 1, true, false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must have a strong enough wind or be above ground level to call forth a goblin fruit.")), "bad")
        return false
    end
    end

    COND["EOC_SYLPH_LIGHTNING_MELEE_ATTACKS_MELEE_CHARACTER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "SYLPH_LIGHTNING_MELEE_ATTACKS_ACTIVE") == 1
    end

    EOC["EOC_SYLPH_LIGHTNING_MELEE_ATTACKS_MELEE_CHARACTER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "SYLPH_LIGHTNING_MELEE_ATTACKS_ACTIVE") == 1 then
        local _a36 = H.u(ctx)
        if _a36 then services.spells.set_mana_raw(_a36, math.floor((H.char_mana(_a36, "current")) - (3))) end
        return true
    end
    return false
    end

    COND["EOC_SYLPH_LIGHTNING_MELEE_ATTACKS_MELEE_MONSTER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "SYLPH_LIGHTNING_MELEE_ATTACKS_ACTIVE") == 1
    end

    EOC["EOC_SYLPH_LIGHTNING_MELEE_ATTACKS_MELEE_MONSTER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "SYLPH_LIGHTNING_MELEE_ATTACKS_ACTIVE") == 1 then
        local _a35 = H.u(ctx)
        if _a35 then services.spells.set_mana_raw(_a35, math.floor((H.char_mana(_a35, "current")) - (3))) end
        return true
    end
    return false
    end

    COND["EOC_SYLPH_MASSIVE_LIGHTNING_BOLT"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true
    end

    EOC["EOC_SYLPH_MASSIVE_LIGHTNING_BOLT"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
        H.eoc_cast_spell(H.u(ctx), "sylph_massive_lightning_bolt_spell_real", false, { targeted = true })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be outdoors to cast Fist of Heaven's Fury.")), "bad")
        return false
    end
    end

    COND["EOC_SYLPH_REVEAL_OVERMAP"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true
    end

    EOC["EOC_SYLPH_REVEAL_OVERMAP"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
        H.eoc_cast_spell(H.u(ctx), "sylph_reveal_overmap_spell_real", false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be outdoors to cast Like a Bird on the Wing.")), "bad")
        return false
    end
    end

    COND["EOC_SYLPH_WIND_ATTUNEMENT_CHECK"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 3)
    end

    EOC["EOC_SYLPH_WIND_ATTUNEMENT_CHECK"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 3) then
        H.eoc_cast_spell(H.u(ctx), "sylph_wind_translocation_attune_real", false, { targeted = true })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be outdoors and high above the earth to cast this spell.")), "mixed")
        return false
    end
    end

    COND["EOC_SYLPH_WIND_TRANSLOCATE_CHECK"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and ((((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 3) or (H.weather_val("windpower") >= 20))
    end

    EOC["EOC_SYLPH_WIND_TRANSLOCATE_CHECK"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and ((((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 3) or (H.weather_val("windpower") >= 20)) then
        H.eoc_cast_spell(H.u(ctx), "paraclesian_translocate", false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be outdoors and in a strong wind or high above the earth to translocate.")), "mixed")
        return false
    end
    end

    EOC["EOC_UNDINE_DRAG_INWARD_SELECTOR"] = function(ctx)
    do
        local switch_val = H.char_spell_level(H.u(ctx), "undine_drag_inward_spell")
        if switch_val == 0 then
            H.eoc_cast_spell(H.u(ctx), "undine_drag_inward_spell_01", false, { targeted = true })
        elseif switch_val == 4 then
            H.eoc_cast_spell(H.u(ctx), "undine_drag_inward_spell_02", false, { targeted = true })
        elseif switch_val == 8 then
            H.eoc_cast_spell(H.u(ctx), "undine_drag_inward_spell_03", false, { targeted = true })
        elseif switch_val == 12 then
            H.eoc_cast_spell(H.u(ctx), "undine_drag_inward_spell_04", false, { targeted = true })
        elseif switch_val == 16 then
            H.eoc_cast_spell(H.u(ctx), "undine_drag_inward_spell_05", false, { targeted = true })
        elseif switch_val == 20 then
            H.eoc_cast_spell(H.u(ctx), "undine_drag_inward_spell_06", false, { targeted = true })
        elseif switch_val == 24 then
            H.eoc_cast_spell(H.u(ctx), "undine_drag_inward_spell_07", false, { targeted = true })
        end
    end
    return true
    end

    COND["EOC_UNDINE_LEARN_FOUL_WATER"] = function(ctx)
        return ("FOUL_WATER" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_UNDINE_LEARN_FOUL_WATER"] = function(ctx)
    if "FOUL_WATER" == (H.var_str("context", nil, ctx, "trait", "")) then
        H.learn_recipe(H.u(ctx), "water_from_water_clean")
        H.learn_recipe(H.u(ctx), "water_clean_from_water")
        services.messages.add(ctx:expand_text(services.translate("Drawn from some atavistic well, knowledge of how to turn foul water into clean, pure water, and vice versa, fills your mind.")), "good")
        return true
    end
    return false
    end

    COND["EOC_UNDINE_LEARN_LIQUID_TO_WATER"] = function(ctx)
        return ("LIQUID_TO_WATER" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_UNDINE_LEARN_LIQUID_TO_WATER"] = function(ctx)
    if "LIQUID_TO_WATER" == (H.var_str("context", nil, ctx, "trait", "")) then
        H.learn_recipe(H.u(ctx), "water_from_liquid")
        H.learn_recipe(H.u(ctx), "water_clean_from_water")
        services.messages.add(ctx:expand_text(services.translate("Drawn from some atavistic well, knowledge of how to turn various other liquids directly into water fills your mind.")), "good")
        return true
    end
    return false
    end

    COND["EOC_UNDINE_LEARN_SALTWATER_TO_FRESHWATER"] = function(ctx)
        return ("SALTWATER_TO_FRESHWATER" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_UNDINE_LEARN_SALTWATER_TO_FRESHWATER"] = function(ctx)
    if "SALTWATER_TO_FRESHWATER" == (H.var_str("context", nil, ctx, "trait", "")) then
        H.learn_recipe(H.u(ctx), "salt_water_from_water")
        H.learn_recipe(H.u(ctx), "water_from_salt_water")
        services.messages.add(ctx:expand_text(services.translate("Drawn from some atavistic well, knowledge of how to turn fresh water into salt water, and vice versa, fills your mind.")), "good")
        return true
    end
    return false
    end

    COND["EOC_UNDINE_WARP_POOL_BOTTOM_FLOOR"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "undine_warp_pool_warper")) == true
    end

    EOC["EOC_UNDINE_WARP_POOL_BOTTOM_FLOOR"] = function(ctx)
    if H.char_at_om_location(H.u(ctx), "undine_warp_pool_warper") then
        H.eoc_loc_var(H.u(ctx), ctx, "global", "undine_pool_lake_port", { terrain = "lake", match = "PREFIX" }, { z = 0, search_range = 400, random = true }, nil, nil, nil, false, true, {  }, {  })
        ccb.presentation.notice(ctx:expand_text(services.translate("You swim down and down, further and further, until you're no longer sure which way is up.  You're in total darkness, still swimming, when you see a light up ahead.  With a goal at last in reach, you swim toward it as the light broadens and expands and, finally, you breach the water's surface.")))
        H.teleport_to_var(ctx, "global", nil, "undine_pool_lake_port", { force = true })
        return true
    end
    return false
    end

    COND["EOC_UNDINE_WATER_FORM_TRAITS_LOSE_WATER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "UNDINE_WATER_FORM_TRAITS") == 1
    end

    EOC["EOC_UNDINE_WATER_FORM_TRAITS_LOSE_WATER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "UNDINE_WATER_FORM_TRAITS") == 1 then
        H.set_char_val_extra(H.u(ctx), "thirst", 4, "+=")
        return true
    end
    return false
    end

    COND["EOC_UNDINE_WATER_PUSH_AWAY"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "UNDINE_WATER_PUSH_AWAY") == 1) and services.random.native_probability(((1 + H.char_has_trait(H.u(ctx), "THRESH_UNDINE")) + H.char_has_trait(H.u(ctx), "THRESH_UNDINE")), (40))) == true
    end

    EOC["EOC_UNDINE_WATER_PUSH_AWAY"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "UNDINE_WATER_PUSH_AWAY") == 1) and services.random.native_probability(((1 + H.char_has_trait(H.u(ctx), "THRESH_UNDINE")) + H.char_has_trait(H.u(ctx), "THRESH_UNDINE")), (40)) then
        H.eoc_cast_spell(H.u(ctx), "undine_water_push_away", false, nil)
        H.eoc_cast_spell(H.u(ctx), "undine_water_push_away", false, nil)
        return true
    end
    return false
    end

    COND["HOMULLUS_MIGRATE_TO_MIMIMIZED_MUTATIONS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HOMULLUS") == 1) and (not (H.char_has_trait(H.u(ctx), "HOMULLUS_MINIMIZED_MUTATIONS") == 1)) and (not (H.char_has_trait(H.u(ctx), "HOMULLUS_EXPANDED_MUTATIONS") == 1))
    end

    EOC["HOMULLUS_MIGRATE_TO_MIMIMIZED_MUTATIONS"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HOMULLUS") == 1) and (not (H.char_has_trait(H.u(ctx), "HOMULLUS_MINIMIZED_MUTATIONS") == 1)) and (not (H.char_has_trait(H.u(ctx), "HOMULLUS_EXPANDED_MUTATIONS") == 1)) then
        do local _g = H.safe_id('mutation', "HOMULLUS_MINIMIZED_MUTATIONS"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["EOC_WEATHER_CONTROL_FLURRIES_TO_NOTHING"] = function(ctx)
        return (H.global_var_num("magic_weather_flurries") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 0)
    end

    eoc_weather_control_flurries_to_nothing = function(ctx)
    if (H.global_var_num("magic_weather_flurries") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 0) then
        H.set_var("global", nil, ctx, "magic_weather_flurries", 0)
        eoc_call_next_weather(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_FLURRIES_TO_NOTHING"] = eoc_weather_control_flurries_to_nothing

    COND["EOC_WEATHER_CONTROL_LIGHT_DRIZZLE_TO_NOTHING"] = function(ctx)
        return (H.global_var_num("magic_weather_light_drizzle") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 0)
    end

    eoc_weather_control_light_drizzle_to_nothing = function(ctx)
    if (H.global_var_num("magic_weather_light_drizzle") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 0) then
        H.set_var("global", nil, ctx, "magic_weather_light_drizzle", 0)
        eoc_call_next_weather(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_LIGHT_DRIZZLE_TO_NOTHING"] = eoc_weather_control_light_drizzle_to_nothing

    COND["EOC_WEATHER_CONTROL_SNOWING_TO_SNOWSTORM"] = function(ctx)
        return (H.global_var_num("magic_weather_snowing") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 5)
    end

    eoc_weather_control_snowing_to_snowstorm = function(ctx)
    if (H.global_var_num("magic_weather_snowing") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 5) then
        if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
            services.messages.add(ctx:expand_text(services.translate("Snow falls thickly, obscuring your vision.")), "neutral")
        end
        H.set_var("global", nil, ctx, "magic_weather_snowing", 0)
        H.set_var("global", nil, ctx, "magic_weather_snowstorm", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_SNOWING_TO_SNOWSTORM"] = eoc_weather_control_snowing_to_snowstorm

    COND["EOC_WEATHER_CONTROL_THUNDERSTORM_TO_LIGHTNINGSTORM"] = function(ctx)
        return (H.global_var_num("magic_weather_thunder") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 6)
    end

    eoc_weather_control_thunderstorm_to_lightningstorm = function(ctx)
    if (H.global_var_num("magic_weather_thunder") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 6) then
        if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
            services.messages.add(ctx:expand_text(services.translate("The sky is continually illuminated by flashing lightning.")), "neutral")
        end
        H.set_var("global", nil, ctx, "magic_weather_thunder", 0)
        H.set_var("global", nil, ctx, "magic_weather_lightning", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_THUNDERSTORM_TO_LIGHTNINGSTORM"] = eoc_weather_control_thunderstorm_to_lightningstorm

    COND["EOC_HOMULLUS_ALL_ROADS_ATTUNEMENT_CHECK"] = function(ctx)
        return (H.test_eoc("EOC_CONDITION_HOMULLUS_NEAR_FACTION", ctx) or (H.chars_nearby(H.u(ctx), 50, "any") >= 15))
    end

    EOC["EOC_HOMULLUS_ALL_ROADS_ATTUNEMENT_CHECK"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_HOMULLUS_NEAR_FACTION", ctx) or (H.chars_nearby(H.u(ctx), 50, "any") >= 15) then
        H.eoc_cast_spell(H.u(ctx), "homullus_civilization_translocate_attune_real", false, { targeted = true })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be within one of the remaining bastions of civilization to cast this spell.")), "mixed")
        return false
    end
    end

    COND["EOC_UNDINE_GOBLIN_FRUIT"] = function(ctx)
        return H.test_eoc("EOC_CONDITION_UNDINE_CLOSE_TO_OR_IN_WATER", ctx)
    end

    EOC["EOC_UNDINE_GOBLIN_FRUIT"] = function(ctx)
    if H.test_eoc("EOC_CONDITION_UNDINE_CLOSE_TO_OR_IN_WATER", ctx) then
        H.eoc_spawn_item(H.u(ctx), "spell_spawned_goblin_fruit_undine", 1, true, false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be standing in water or near a large body of water to call forth a goblin fruit.")), "bad")
        return false
    end
    end

    COND["EOC_HOMULLUS_DEATH_DOOR_REBIRTH"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "DEATH_IS_BUT_A_DOOR") == 1) and (not (H.has_effect(H.u(ctx), "effect_homullus_prevented_death")))
    end

    EOC["EOC_HOMULLUS_DEATH_DOOR_REBIRTH"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "DEATH_IS_BUT_A_DOOR") == 1) and (not (H.has_effect(H.u(ctx), "effect_homullus_prevented_death"))) then
        H.eoc_loc_var(H.u(ctx), ctx, "context", "homullus_death_door_target", nil, nil, { kind = "species", id = H.safe_id("species", "FERAL") }, { target_min_radius = 0, target_max_radius = 30 }, nil, false, true, {  }, {  })
        if not H.truthy((H.var_exists("context", nil, ctx, "homullus_death_door_target") and 1 or 0)) then
            H.eoc_loc_var(H.u(ctx), ctx, "context", "homullus_death_door_target", nil, nil, { kind = "npc" }, { target_min_radius = 0, target_max_radius = 30 }, nil, false, true, {  }, {  })
        end
        if H.truthy((H.var_exists("context", nil, ctx, "homullus_death_door_target") and 1 or 0)) then
            eoc_homullus_death_door_kill_target(H.sub_ctx(ctx))
            do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
            if H.u(ctx) then services.characters.prevent_death(H.u(ctx)); if ctx.prevent_death_fn then ctx.prevent_death_fn() end end
            H.set_char_hp(H.u(ctx), "ALL", 999, "=")
            do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
            local _a31 = H.u(ctx)
            if _a31 then services.characters.adjust(_a31, { pain = math.floor((0) - (H.char_pain(_a31))) }) end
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
            H.eoc_add_effect(H.u(ctx), "effect_homullus_prevented_death", math.max(20160, (1209600 - (15120 * H.char_sum_traits_cat(H.u(ctx), "HOMULLUS", "ALL")))), nil, nil, nil)
            H.teleport_to_var(ctx, "context", nil, "homullus_death_door_target", { force_safe = true })
        end
        return true
    end
    return false
    end

    COND["EOC_HOMULLUS_DOLL_FORM_ANGER_RELATIONS_LOSE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS") == 1) and (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_TRAITS") == 1)
    end

    eoc_homullus_doll_form_anger_relations_lose = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS") == 1) and (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_TRAITS") == 1) then
        H.lose_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS")
        do local _g = H.safe_id('mutation', "HOMULLUS_DOLL_FORM_ANGER_RELATIONS_ATTACKER"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _t = math.max(1, H.rand_int(180, 360)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_HOMULLUS_DOLL_FORM_ANGER_RELATIONS_REGAIN", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_HOMULLUS_DOLL_FORM_ANGER_RELATIONS_LOSE"] = eoc_homullus_doll_form_anger_relations_lose

    COND["EOC_HOMULLUS_DOLL_FORM_MOVEMENT_COUNTER_ZERO_CHECKER_2"] = function(ctx)
        return (H.var_num(H.u(ctx), "doll_form_movement") == 0) and (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS_ATTACKER") == 1)
    end

    eoc_homullus_doll_form_movement_counter_zero_checker_2 = function(ctx)
    if (H.var_num(H.u(ctx), "doll_form_movement") == 0) and (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS_ATTACKER") == 1) then
        eoc_homullus_doll_form_anger_relations_regain(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_HOMULLUS_DOLL_FORM_MOVEMENT_COUNTER_ZERO_CHECKER_2"] = eoc_homullus_doll_form_movement_counter_zero_checker_2

    COND["EOC_HOMULLUS_DOLL_FORM_MOVEMENT_RESETTER"] = function(ctx)
        return H.mons_nearby(H.u(ctx), {  }, 45, nil) == 0
    end

    eoc_homullus_doll_form_movement_resetter = function(ctx)
    if H.mons_nearby(H.u(ctx), {  }, 45, nil) == 0 then
        H.set_var("actor", H.u(ctx), ctx, "doll_form_movement", 0)
        eoc_homullus_doll_form_anger_relations_regain(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_HOMULLUS_DOLL_FORM_MOVEMENT_RESETTER"] = eoc_homullus_doll_form_movement_resetter

    COND["EOC_IERDE_REVEAL_MAP"] = function(ctx)
        return ((((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_alien" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)()))) == true
    end

    EOC["EOC_IERDE_REVEAL_MAP"] = function(ctx)
    if (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DIGGABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DIGGABLE") end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rock_floor" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_railroad_rubble" end)()) or ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_dirt_underground" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_grass_alien" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_vitrified_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_pit_corpsed" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_fungus" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_glassed_sand" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_rubber_mulch" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_swater_surf" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_woodchips" end)())) then
        do
            local switch_val = H.char_spell_level(H.u(ctx), "ierde_reveal_earth_map_spell")
            if switch_val == 0 then
                H.eoc_spawn_item(H.u(ctx), "item_ierde_reveal_earth_map_01", 1, false, false, nil)
                eoc_ierde_reveal_map_item_01(H.sub_ctx(ctx))
                do local g = H.safe_id('item', "item_ierde_reveal_earth_map_01"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
            elseif switch_val == 3 then
                H.eoc_spawn_item(H.u(ctx), "item_ierde_reveal_earth_map_02", 1, false, false, nil)
                eoc_ierde_reveal_map_item_02(H.sub_ctx(ctx))
                do local g = H.safe_id('item', "item_ierde_reveal_earth_map_02"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
            elseif switch_val == 6 then
                H.eoc_spawn_item(H.u(ctx), "item_ierde_reveal_earth_map_03", 1, false, false, nil)
                eoc_ierde_reveal_map_item_03(H.sub_ctx(ctx))
                do local g = H.safe_id('item', "item_ierde_reveal_earth_map_03"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
            elseif switch_val == 9 then
                H.eoc_spawn_item(H.u(ctx), "item_ierde_reveal_earth_map_04", 1, false, false, nil)
                eoc_ierde_reveal_map_item_04(H.sub_ctx(ctx))
                do local g = H.safe_id('item', "item_ierde_reveal_earth_map_04"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
            elseif switch_val == 12 then
                H.eoc_spawn_item(H.u(ctx), "item_ierde_reveal_earth_map_05", 1, false, false, nil)
                eoc_ierde_reveal_map_item_05(H.sub_ctx(ctx))
                do local g = H.safe_id('item', "item_ierde_reveal_earth_map_05"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
            elseif switch_val == 15 then
                H.eoc_spawn_item(H.u(ctx), "item_ierde_reveal_earth_map_06", 1, false, false, nil)
                eoc_ierde_reveal_map_item_06(H.sub_ctx(ctx))
                do local g = H.safe_id('item', "item_ierde_reveal_earth_map_06"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
            end
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Without a direct connection to the living earth, the spell fails.")), "neutral")
        return false
    end
    end

    EOC["EOC_RESHAPE_THE_EARTH_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_RESHAPE_EARTH_MAKE_WALL"] == nil or E.cond["EOC_RESHAPE_EARTH_MAKE_WALL"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Create or Destroy Wall")), description = ctx:expand_text(services.translate("Turn a dirt or stone floor into a wall or vice versa.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_RESHAPE_EARTH_MAKE_WALL" end end
        do local _en = (E.cond["EOC_RESHAPE_EARTH_MAKE_PIT"] == nil or E.cond["EOC_RESHAPE_EARTH_MAKE_PIT"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Create Pit")), description = ctx:expand_text(services.translate("Create a pit.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_RESHAPE_EARTH_MAKE_PIT" end end
        do local _en = (E.cond["EOC_RESHAPE_EARTH_RAISE_EARTH"] == nil or E.cond["EOC_RESHAPE_EARTH_RAISE_EARTH"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Earthen Stairs Up")), description = ctx:expand_text(services.translate("Reshape the dirt or stone into a set of stairs going up.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_RESHAPE_EARTH_RAISE_EARTH" end end
        do local _en = (E.cond["EOC_RESHAPE_EARTH_LOWER_EARTH"] == nil or E.cond["EOC_RESHAPE_EARTH_LOWER_EARTH"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("Earthen Stairs Down")), description = ctx:expand_text(services.translate("Reshape the dirt or stone into a set of stairs going down.")), enabled = _en, hotkey = "4" }); _targets[tostring(4)] = "EOC_RESHAPE_EARTH_LOWER_EARTH" end end
        do local _en = (E.cond["EOC_RESHAPE_EARTH_SMOOTH_STONE"] == nil or E.cond["EOC_RESHAPE_EARTH_SMOOTH_STONE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(5), label = ctx:expand_text(services.translate("Smooth Stone")), description = ctx:expand_text(services.translate("Polish and smooth a stone wall into a mirror-like finish.")), enabled = _en, hotkey = "5" }); _targets[tostring(5)] = "EOC_RESHAPE_EARTH_SMOOTH_STONE" end end
        do local _en = (E.cond["EOC_RESHAPE_EARTH_CHURN_EARTH"] == nil or E.cond["EOC_RESHAPE_EARTH_CHURN_EARTH"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(6), label = ctx:expand_text(services.translate("Churn Earth for Planting")), description = ctx:expand_text(services.translate("Create furrows in the earth suitable for planting crops")), enabled = _en, hotkey = "6" }); _targets[tostring(6)] = "EOC_RESHAPE_EARTH_CHURN_EARTH" end end
        do local _en = (E.cond["EOC_RESHAPE_EARTH_DIRT_TO_STONE"] == nil or E.cond["EOC_RESHAPE_EARTH_DIRT_TO_STONE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(7), label = ctx:expand_text(services.translate("Turn Earth to Stone")), description = ctx:expand_text(services.translate("Turn dirt and earth into solid rock.")), enabled = _en, hotkey = "7" }); _targets[tostring(7)] = "EOC_RESHAPE_EARTH_DIRT_TO_STONE" end end
        do local _en = (E.cond["EOC_RESHAPE_EARTH_STONE_TO_DIRT"] == nil or E.cond["EOC_RESHAPE_EARTH_STONE_TO_DIRT"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(8), label = ctx:expand_text(services.translate("Turn Stone to Earth")), description = ctx:expand_text(services.translate("Turn solid rock into loose soil or dirt.")), enabled = _en, hotkey = "8" }); _targets[tostring(8)] = "EOC_RESHAPE_EARTH_STONE_TO_DIRT" end end
        do local _en = (E.cond["EOC_NONE"] == nil or E.cond["EOC_NONE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(9), label = ctx:expand_text(services.translate("Do nothing")), description = ctx:expand_text(services.translate("Do nothing.")), enabled = _en, hotkey = "9" }); _targets[tostring(9)] = "EOC_NONE" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_SALAMANDER_NEAR_FIRE_CHECK_2"] = function(ctx)
        return (((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_hot_air1"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_hot_air1", true) end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_hot_air2"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_hot_air2", true) end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_hot_air3"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_hot_air3", true) end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_hot_air4"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_hot_air4", true) end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_fire"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_fire", true) end)())) == true
    end

    eoc_salamander_near_fire_check_2 = function(ctx)
    if ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_hot_air1"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_hot_air1", true) end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_hot_air2"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_hot_air2", true) end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_hot_air3"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_hot_air3", true) end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_hot_air4"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_hot_air4", true) end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_fire"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_fire", true) end)()) then
        H.set_var("actor", H.u(ctx), ctx, "salamander_near_fire", 1)
        return true
    else
        eoc_salamander_near_fire_check_3(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_SALAMANDER_NEAR_FIRE_CHECK_2"] = eoc_salamander_near_fire_check_2

    COND["EOC_SALAMANDER_REBORN_IN_FLAMES"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "SALAMANDER_PREVENT_DEATH") == 1) and ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_fire"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_fire", true) end)()) and (not (H.has_effect(H.u(ctx), "effect_salamander_prevented_death")))) == true
    end

    EOC["EOC_SALAMANDER_REBORN_IN_FLAMES"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "SALAMANDER_PREVENT_DEATH") == 1) and ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('field', "fd_fire"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.field_exists(s.creature.position, "fd_fire", true) end)()) and (not (H.has_effect(H.u(ctx), "effect_salamander_prevented_death"))) then
        ccb.presentation.notice(ctx:expand_text(services.translate("As your body takes its final wound, your fae spirit drinks in the heat of the flames and your flesh is renewed.")))
        H.run_eoc("EOC_PERENNIAL_REBIRTH_HEAL", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_salamander_prevented_death", 1209600, nil, nil, nil)
        do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(40000 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 40000; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        return true
    else
        eoc_salamander_reborn_in_flames_cooldown(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_PARACLESIAN_GOSSAMER_RECIPES"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "PARACLESIAN_LEARN_GOSSAMER_RECIPES") == 1) and (not (H.has_effect(H.u(ctx), "effect_paraclesian_learned_gossamer")))
    end

    EOC["EOC_PARACLESIAN_GOSSAMER_RECIPES"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "PARACLESIAN_LEARN_GOSSAMER_RECIPES") == 1) and (not (H.has_effect(H.u(ctx), "effect_paraclesian_learned_gossamer"))) then
        H.eoc_add_effect(H.u(ctx), "effect_paraclesian_learned_gossamer", (services.random.native_int(0, H.round_half_away(864000)) + 345600), nil, nil, nil)
        do local _ok = false; local _ids = {}; for _, s in ipairs({ "tunic_gossamer", "sleeveless_tunic_gossamer", "doublet_gossamer", "dress_gossamer", "gown_gossamer", "cloak_gossamer", "jacket_light_gossamer", "robe_wizard_gossamer", "gloves_light_gossamer", "loincloth_gossamer", "pants_gossamer", "pants_no_pocket_gossamer", "skirt_gossamer", "skirt_long_gossamer", "socks_gossamer", "stockings_gossamer", "slippers_gossamer", "sheet_gossamer_patchwork", "gambeson_gossamer", "gambeson_hood_gossamer", "gambeson_pants_gossamer", "gambeson_batting_gossamer" }) do local g = H.safe_id("recipe", s); if g then table.insert(_ids, g) end end; if H.u(ctx) and #_ids > 0 then local r = services.progression.grant_random_missing(H.u(ctx), "recipe", _ids); _ok = (r.ok and r.value and r.value.granted ~= nil) end; 
            if _ok then eoc_successful_roll_remainder_gossamer_recipe(H.sub_ctx(ctx)) end
        end
        return true
    end
    return false
    end

    COND["EOC_WEATHER_CONTROL_SNOWING_TO_FLURRIES"] = function(ctx)
        return (H.global_var_num("magic_weather_snowing") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 2)
    end

    eoc_weather_control_snowing_to_flurries = function(ctx)
    if (H.global_var_num("magic_weather_snowing") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 2) then
        H.set_var("global", nil, ctx, "magic_weather_snowing", 0)
        H.set_var("global", nil, ctx, "magic_weather_flurries", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        if H.has_effect(H.u(ctx), "effect_controlling_weather") then
            do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_FLURRIES_TO_NOTHING", nil) end end
        else
            do local _t = math.max(1, H.rand_int(math.min((H.var_num(H.u(ctx), "weather_stage_up_lower_bound") * services.random.native_float(2, 5)), 1800), math.min((H.var_num(H.u(ctx), "weather_stage_up_upper_bound") * services.random.native_float(2, 5)), 1800))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_FLURRIES_TO_NOTHING", nil) end end
        end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_SNOWING_TO_FLURRIES"] = eoc_weather_control_snowing_to_flurries

    COND["EOC_WEATHER_CONTROL_DRIZZLE_TO_LIGHT_DRIZZLE"] = function(ctx)
        return (H.global_var_num("magic_weather_drizzle") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 1)
    end

    eoc_weather_control_drizzle_to_light_drizzle = function(ctx)
    if (H.global_var_num("magic_weather_drizzle") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 1) then
        H.set_var("global", nil, ctx, "magic_weather_drizzle", 0)
        H.set_var("global", nil, ctx, "magic_weather_light_drizzle", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        if H.has_effect(H.u(ctx), "effect_controlling_weather") then
            do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_LIGHT_DRIZZLE_TO_NOTHING", nil) end end
        else
            do local _t = math.max(1, H.rand_int(math.min((H.var_num(H.u(ctx), "weather_stage_up_lower_bound") * services.random.native_float(2, 5)), 1800), math.min((H.var_num(H.u(ctx), "weather_stage_up_upper_bound") * services.random.native_float(2, 5)), 1800))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_LIGHT_DRIZZLE_TO_NOTHING", nil) end end
        end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_DRIZZLE_TO_LIGHT_DRIZZLE"] = eoc_weather_control_drizzle_to_light_drizzle

    COND["EOC_WEATHER_CONTROL_FLURRIES_TO_SNOWING"] = function(ctx)
        return (H.global_var_num("magic_weather_flurries") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 3)
    end

    eoc_weather_control_flurries_to_snowing = function(ctx)
    if (H.global_var_num("magic_weather_flurries") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 3) then
        if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
            services.messages.add(ctx:expand_text(services.translate("Snow falls steadily now.")), "neutral")
        end
        H.set_var("global", nil, ctx, "magic_weather_flurries", 0)
        H.set_var("global", nil, ctx, "magic_weather_snowing", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_SNOWING_TO_SNOWSTORM", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_FLURRIES_TO_SNOWING"] = eoc_weather_control_flurries_to_snowing

    COND["EOC_WEATHER_CONTROL_RAINSTORM_TO_THUNDERSTORM"] = function(ctx)
        return (H.global_var_num("magic_weather_rainstorm") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 5)
    end

    eoc_weather_control_rainstorm_to_thunderstorm = function(ctx)
    if (H.global_var_num("magic_weather_rainstorm") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 5) then
        if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
            services.messages.add(ctx:expand_text(services.translate("Thunder rumbles amid the driving rain.")), "neutral")
        end
        H.set_var("global", nil, ctx, "magic_weather_rainstorm", 0)
        H.set_var("global", nil, ctx, "magic_weather_thunder", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_THUNDERSTORM_TO_LIGHTNINGSTORM", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_RAINSTORM_TO_THUNDERSTORM"] = eoc_weather_control_rainstorm_to_thunderstorm

    COND["EOC_HOMULLUS_DOLL_FORM_MOVEMENT_BREAK_CHECKER"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_TRAITS") == 1) and (H.var_num(H.u(ctx), "doll_form_movement") > 0) and services.random.native_probability((H.var_num(H.u(ctx), "doll_form_movement")), (1000))) == true
    end

    EOC["EOC_HOMULLUS_DOLL_FORM_MOVEMENT_BREAK_CHECKER"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_TRAITS") == 1) and (H.var_num(H.u(ctx), "doll_form_movement") > 0) and services.random.native_probability((H.var_num(H.u(ctx), "doll_form_movement")), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("As you take another step, you notice hostile eyes turn toward you.  They don't see you as just a doll now.")), "bad")
        eoc_homullus_doll_form_anger_relations_lose(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_HOMULLUS_RANGED_CHARACTER_CANCEL_MIEN"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS") == 1) and (H.char_has_trait(H.u(ctx), "THRESH_HOMULLUS") == 1)
    end

    EOC["EOC_HOMULLUS_RANGED_CHARACTER_CANCEL_MIEN"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS") == 1) and (H.char_has_trait(H.u(ctx), "THRESH_HOMULLUS") == 1) then
        eoc_homullus_doll_form_anger_relations_lose(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_MELEE_CHARACTER_CANCEL_TOGGLES"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS") == 1) and (H.char_has_trait(H.u(ctx), "THRESH_HOMULLUS") == 1)
    end

    EOC["EOC_MELEE_CHARACTER_CANCEL_TOGGLES"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS") == 1) and (H.char_has_trait(H.u(ctx), "THRESH_HOMULLUS") == 1) then
        eoc_homullus_doll_form_anger_relations_lose(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_MELEE_MONSTER_CANCEL_TOGGLES"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS") == 1) and (H.char_has_trait(H.u(ctx), "THRESH_HOMULLUS") == 1)
    end

    EOC["EOC_MELEE_MONSTER_CANCEL_TOGGLES"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS") == 1) and (H.char_has_trait(H.u(ctx), "THRESH_HOMULLUS") == 1) then
        eoc_homullus_doll_form_anger_relations_lose(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_RANGED_MONSTER_CANCEL_TOGGLES"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS") == 1) and (H.char_has_trait(H.u(ctx), "THRESH_HOMULLUS") == 1)
    end

    EOC["EOC_RANGED_MONSTER_CANCEL_TOGGLES"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_ANGER_RELATIONS") == 1) and (H.char_has_trait(H.u(ctx), "THRESH_HOMULLUS") == 1) then
        eoc_homullus_doll_form_anger_relations_lose(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_HOMULLUS_DOLL_FORM_MOVEMENT_COUNTER_ZERO_CHECKER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_TRAITS") == 1
    end

    EOC["EOC_HOMULLUS_DOLL_FORM_MOVEMENT_COUNTER_ZERO_CHECKER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_TRAITS") == 1 then
        eoc_homullus_doll_form_movement_counter_zero_checker_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_HOMULLUS_DOLL_FORM_MOVEMENT_SET_TO_ZERO"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_TRAITS") == 1
    end

    EOC["EOC_HOMULLUS_DOLL_FORM_MOVEMENT_SET_TO_ZERO"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "HOMULLUS_DOLL_FORM_TRAITS") == 1 then
        eoc_homullus_doll_form_movement_resetter(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_SALAMANDER_NEAR_FIRE_CHECK"] = function(ctx)
        return not ((H.has_effect(H.u(ctx), "sleep")) and (H.var_num(H.u(ctx), "salamander_near_fire") == 0))
    end

    eoc_salamander_near_fire_check = function(ctx)
    if not ((H.has_effect(H.u(ctx), "sleep")) and (H.var_num(H.u(ctx), "salamander_near_fire") == 0)) then
        eoc_salamander_near_fire_check_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_SALAMANDER_NEAR_FIRE_CHECK"] = eoc_salamander_near_fire_check

    COND["EOC_WEATHER_CONTROL_SNOWSTORM_TO_SNOWING"] = function(ctx)
        return (H.global_var_num("magic_weather_snowstorm") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 4)
    end

    eoc_weather_control_snowstorm_to_snowing = function(ctx)
    if (H.global_var_num("magic_weather_snowstorm") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 4) then
        H.set_var("global", nil, ctx, "magic_weather_snowstorm", 0)
        H.set_var("global", nil, ctx, "magic_weather_snowing", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        if H.has_effect(H.u(ctx), "effect_controlling_weather") then
            do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_SNOWING_TO_FLURRIES", nil) end end
        else
            do local _t = math.max(1, H.rand_int(math.min((H.var_num(H.u(ctx), "weather_stage_up_lower_bound") * services.random.native_float(2, 5)), 1800), math.min((H.var_num(H.u(ctx), "weather_stage_up_upper_bound") * services.random.native_float(2, 5)), 1800))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_SNOWING_TO_FLURRIES", nil) end end
        end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_SNOWSTORM_TO_SNOWING"] = eoc_weather_control_snowstorm_to_snowing

    COND["EOC_WEATHER_CONTROL_RAIN_TO_DRIZZLE"] = function(ctx)
        return (H.global_var_num("magic_weather_rain") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 2)
    end

    eoc_weather_control_rain_to_drizzle = function(ctx)
    if (H.global_var_num("magic_weather_rain") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 2) then
        H.set_var("global", nil, ctx, "magic_weather_rain", 0)
        H.set_var("global", nil, ctx, "magic_weather_drizzle", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        if H.has_effect(H.u(ctx), "effect_controlling_weather") then
            do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_DRIZZLE_TO_LIGHT_DRIZZLE", nil) end end
        else
            do local _t = math.max(1, H.rand_int(math.min((H.var_num(H.u(ctx), "weather_stage_up_lower_bound") * services.random.native_float(2, 5)), 1800), math.min((H.var_num(H.u(ctx), "weather_stage_up_upper_bound") * services.random.native_float(2, 5)), 1800))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_DRIZZLE_TO_LIGHT_DRIZZLE", nil) end end
        end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_RAIN_TO_DRIZZLE"] = eoc_weather_control_rain_to_drizzle

    COND["EOC_WEATHER_CONTROL_BELOW_FREEZING_INITIATE"] = function(ctx)
        return (not ((services.weather.current().weather and services.weather.current().weather.value) == "cloudy"))
    end

    eoc_weather_control_below_freezing_initiate = function(ctx)
    if not ((services.weather.current().weather and services.weather.current().weather.value) == "cloudy") then
        services.messages.add(ctx:expand_text(services.translate("The sky clouds over as snow begins to drift down.")), "neutral")
        H.set_var("global", nil, ctx, "magic_weather_flurries", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_FLURRIES_TO_SNOWING", nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Snow slowly begins to drift down from the clouds above.")), "neutral")
        H.set_var("global", nil, ctx, "magic_weather_flurries", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_FLURRIES_TO_SNOWING", nil) end end
        return false
    end
    end
    EOC["EOC_WEATHER_CONTROL_BELOW_FREEZING_INITIATE"] = eoc_weather_control_below_freezing_initiate

    COND["EOC_WEATHER_CONTROL_RAIN_TO_RAINSTORM"] = function(ctx)
        return (H.global_var_num("magic_weather_rain") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 4)
    end

    eoc_weather_control_rain_to_rainstorm = function(ctx)
    if (H.global_var_num("magic_weather_rain") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 4) then
        if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
            services.messages.add(ctx:expand_text(services.translate("The rain falls in lashing sheet.")), "neutral")
        end
        H.set_var("global", nil, ctx, "magic_weather_rain", 0)
        H.set_var("global", nil, ctx, "magic_weather_rainstorm", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_RAINSTORM_TO_THUNDERSTORM", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_RAIN_TO_RAINSTORM"] = eoc_weather_control_rain_to_rainstorm

    COND["EOC_SALAMANDER_NEAR_FIRE_CHECK_CRAFTING"] = function(ctx)
        return (("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRAFT" == (H.var_str("context", nil, ctx, "activity", "")))) and (H.char_has_trait(H.u(ctx), "SALAMANDER") == 1)
    end

    EOC["EOC_SALAMANDER_NEAR_FIRE_CHECK_CRAFTING"] = function(ctx)
    if (("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRAFT" == (H.var_str("context", nil, ctx, "activity", "")))) and (H.char_has_trait(H.u(ctx), "SALAMANDER") == 1) then
        eoc_salamander_near_fire_check(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_SALAMANDER_NEAR_FIRE_CHECK_RECURRING"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "SALAMANDER") == 1
    end

    EOC["EOC_SALAMANDER_NEAR_FIRE_CHECK_RECURRING"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "SALAMANDER") == 1 then
        eoc_salamander_near_fire_check(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_WEATHER_CONTROL_BELOW_FREEZING_DOWNGRADE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_controlling_weather"))
    end

    eoc_weather_control_below_freezing_downgrade = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_controlling_weather")) then
        if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_flurries" then
            eoc_weather_control_flurries_to_nothing(H.sub_ctx(ctx))
        else
            if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_snowing" then
                eoc_weather_control_snowing_to_flurries(H.sub_ctx(ctx))
            else
                if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_snowstorm" then
                    eoc_weather_control_snowstorm_to_snowing(H.sub_ctx(ctx))
                end
            end
        end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_BELOW_FREEZING_DOWNGRADE"] = eoc_weather_control_below_freezing_downgrade

    COND["EOC_WEATHER_CONTROL_RAINSTORM_TO_RAIN"] = function(ctx)
        return (H.global_var_num("magic_weather_rainstorm") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 3)
    end

    eoc_weather_control_rainstorm_to_rain = function(ctx)
    if (H.global_var_num("magic_weather_rainstorm") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 3) then
        H.set_var("global", nil, ctx, "magic_weather_rainstorm", 0)
        H.set_var("global", nil, ctx, "magic_weather_rain", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        if H.has_effect(H.u(ctx), "effect_controlling_weather") then
            do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_RAIN_TO_DRIZZLE", nil) end end
        else
            do local _t = math.max(1, H.rand_int(math.min((H.var_num(H.u(ctx), "weather_stage_up_lower_bound") * services.random.native_float(2, 5)), 1800), math.min((H.var_num(H.u(ctx), "weather_stage_up_upper_bound") * services.random.native_float(2, 5)), 1800))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_RAIN_TO_DRIZZLE", nil) end end
        end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_RAINSTORM_TO_RAIN"] = eoc_weather_control_rainstorm_to_rain

    COND["EOC_WEATHER_CONTROL_BELOW_FREEZING"] = function(ctx)
        return (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_flurries")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_snowing")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_snowstorm"))
    end

    eoc_weather_control_below_freezing = function(ctx)
    if (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_flurries")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_snowing")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_snowstorm")) then
        eoc_weather_control_below_freezing_initiate(H.sub_ctx(ctx))
        return true
    else
        if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_flurries" then
            eoc_weather_control_flurries_to_snowing(H.sub_ctx(ctx))
        else
            if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_snowing" then
                eoc_weather_control_snowing_to_snowstorm(H.sub_ctx(ctx))
            end
        end
        return false
    end
    end
    EOC["EOC_WEATHER_CONTROL_BELOW_FREEZING"] = eoc_weather_control_below_freezing

    COND["EOC_WEATHER_CONTROL_DRIZZLE_TO_RAIN"] = function(ctx)
        return (H.global_var_num("magic_weather_drizzle") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 3)
    end

    eoc_weather_control_drizzle_to_rain = function(ctx)
    if (H.global_var_num("magic_weather_drizzle") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 3) then
        if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
            services.messages.add(ctx:expand_text(services.translate("The rain falls steadily now.")), "neutral")
        end
        H.set_var("global", nil, ctx, "magic_weather_drizzle", 0)
        H.set_var("global", nil, ctx, "magic_weather_rain", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_RAIN_TO_RAINSTORM", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_DRIZZLE_TO_RAIN"] = eoc_weather_control_drizzle_to_rain

    COND["EOC_WEATHER_CONTROL_THUNDERSTORM_TO_RAINSTORM"] = function(ctx)
        return (H.global_var_num("magic_weather_thunder") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 4)
    end

    eoc_weather_control_thunderstorm_to_rainstorm = function(ctx)
    if (H.global_var_num("magic_weather_thunder") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 4) then
        H.set_var("global", nil, ctx, "magic_weather_thunder", 0)
        H.set_var("global", nil, ctx, "magic_weather_rainstorm", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        if H.has_effect(H.u(ctx), "effect_controlling_weather") then
            do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_RAINSTORM_TO_RAIN", nil) end end
        else
            do local _t = math.max(1, H.rand_int(math.min((H.var_num(H.u(ctx), "weather_stage_up_lower_bound") * services.random.native_float(2, 5)), 1800), math.min((H.var_num(H.u(ctx), "weather_stage_up_upper_bound") * services.random.native_float(2, 5)), 1800))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_RAINSTORM_TO_RAIN", nil) end end
        end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_THUNDERSTORM_TO_RAINSTORM"] = eoc_weather_control_thunderstorm_to_rainstorm

    COND["EOC_WEATHER_CONTROL_LIGHT_DRIZZLE_TO_DRIZZLE"] = function(ctx)
        return (H.global_var_num("magic_weather_light_drizzle") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 2)
    end

    eoc_weather_control_light_drizzle_to_drizzle = function(ctx)
    if (H.global_var_num("magic_weather_light_drizzle") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") >= 2) then
        if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
            services.messages.add(ctx:expand_text(services.translate("The rain picks up.")), "neutral")
        end
        H.set_var("global", nil, ctx, "magic_weather_light_drizzle", 0)
        H.set_var("global", nil, ctx, "magic_weather_drizzle", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_DRIZZLE_TO_RAIN", nil) end end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_LIGHT_DRIZZLE_TO_DRIZZLE"] = eoc_weather_control_light_drizzle_to_drizzle

    COND["EOC_WEATHER_CONTROL_LIGHTNINGSTORM_TO_THUNDERSTORM"] = function(ctx)
        return (H.global_var_num("magic_weather_lightning") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 5)
    end

    eoc_weather_control_lightningstorm_to_thunderstorm = function(ctx)
    if (H.global_var_num("magic_weather_lightning") == 1) and (H.var_num(H.u(ctx), "weather_change_limit") <= 5) then
        H.set_var("global", nil, ctx, "magic_weather_lightning", 0)
        H.set_var("global", nil, ctx, "magic_weather_thunder", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        if H.has_effect(H.u(ctx), "effect_controlling_weather") then
            do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_THUNDERSTORM_TO_RAINSTORM", nil) end end
        else
            do local _t = math.max(1, H.rand_int(math.min((H.var_num(H.u(ctx), "weather_stage_up_lower_bound") * services.random.native_float(2, 5)), 1800), math.min((H.var_num(H.u(ctx), "weather_stage_up_upper_bound") * services.random.native_float(2, 5)), 1800))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_THUNDERSTORM_TO_RAINSTORM", nil) end end
        end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_LIGHTNINGSTORM_TO_THUNDERSTORM"] = eoc_weather_control_lightningstorm_to_thunderstorm

    COND["EOC_WEATHER_CONTROL_ABOVE_FREEZING_INITIATE"] = function(ctx)
        return (not ((services.weather.current().weather and services.weather.current().weather.value) == "cloudy"))
    end

    eoc_weather_control_above_freezing_initiate = function(ctx)
    if not ((services.weather.current().weather and services.weather.current().weather.value) == "cloudy") then
        services.messages.add(ctx:expand_text(services.translate("As the clouds roll in, drops of rain begin to fall.")), "neutral")
        H.set_var("global", nil, ctx, "magic_weather_light_drizzle", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_LIGHT_DRIZZLE_TO_DRIZZLE", nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The clouds churn as drops of rain begin to fall.")), "neutral")
        H.set_var("global", nil, ctx, "magic_weather_light_drizzle", 1)
        eoc_call_next_weather(H.sub_ctx(ctx))
        do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_LIGHT_DRIZZLE_TO_DRIZZLE", nil) end end
        return false
    end
    end
    EOC["EOC_WEATHER_CONTROL_ABOVE_FREEZING_INITIATE"] = eoc_weather_control_above_freezing_initiate

    COND["EOC_WEATHER_CONTROL_ABOVE_FREEZING_DOWNGRADE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_controlling_weather"))
    end

    eoc_weather_control_above_freezing_downgrade = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_controlling_weather")) then
        do local _eg = H.safe_id('effect', "effect_controlling_weather_rains"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_controlling_weather_rainstorm"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_light_drizzle" then
            eoc_weather_control_light_drizzle_to_nothing(H.sub_ctx(ctx))
        else
            if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_drizzle" then
                eoc_weather_control_drizzle_to_light_drizzle(H.sub_ctx(ctx))
            else
                if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rain" then
                    eoc_weather_control_rain_to_drizzle(H.sub_ctx(ctx))
                else
                    if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rainstorm" then
                        eoc_weather_control_rainstorm_to_rain(H.sub_ctx(ctx))
                    else
                        if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_thunder" then
                            eoc_weather_control_thunderstorm_to_rainstorm(H.sub_ctx(ctx))
                        else
                            if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_lightning" then
                                eoc_weather_control_lightningstorm_to_thunderstorm(H.sub_ctx(ctx))
                            end
                        end
                    end
                end
            end
        end
        return true
    end
    return false
    end
    EOC["EOC_WEATHER_CONTROL_ABOVE_FREEZING_DOWNGRADE"] = eoc_weather_control_above_freezing_downgrade

    COND["EOC_WEATHER_CONTROL_ABOVE_FREEZING"] = function(ctx)
        return (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_light_drizzle")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_drizzle")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rain")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rainstorm")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_thunder")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_lightning"))
    end

    eoc_weather_control_above_freezing = function(ctx)
    if (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_light_drizzle")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_drizzle")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rain")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rainstorm")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_thunder")) and (not ((services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_lightning")) then
        eoc_weather_control_above_freezing_initiate(H.sub_ctx(ctx))
        return true
    else
        if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_light_drizzle" then
            eoc_weather_control_light_drizzle_to_drizzle(H.sub_ctx(ctx))
        else
            if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_drizzle" then
                eoc_weather_control_drizzle_to_rain(H.sub_ctx(ctx))
            else
                if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rain" then
                    eoc_weather_control_rain_to_rainstorm(H.sub_ctx(ctx))
                else
                    if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_rainstorm" then
                        eoc_weather_control_rainstorm_to_thunderstorm(H.sub_ctx(ctx))
                    else
                        if (services.weather.current().weather and services.weather.current().weather.value) == "magic_weather_thunder" then
                            eoc_weather_control_thunderstorm_to_lightningstorm(H.sub_ctx(ctx))
                        end
                    end
                end
            end
        end
        return false
    end
    end
    EOC["EOC_WEATHER_CONTROL_ABOVE_FREEZING"] = eoc_weather_control_above_freezing

    COND["EOC_WEATHER_CONTROL_DOWNGRADE"] = function(ctx)
        return H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15)
    end

    EOC["EOC_WEATHER_CONTROL_DOWNGRADE"] = function(ctx)
    if H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15) then
        eoc_weather_control_above_freezing_downgrade(H.sub_ctx(ctx))
        return true
    else
        eoc_weather_control_below_freezing_downgrade(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_WEATHER_CONTROL_INITIATE"] = function(ctx)
        return H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15)
    end

    EOC["EOC_WEATHER_CONTROL_INITIATE"] = function(ctx)
    if H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15) then
        eoc_weather_control_above_freezing(H.sub_ctx(ctx))
        return true
    else
        eoc_weather_control_below_freezing(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_WEATHER_CONTROL_LOSE_EFFECT_RESET_VARIABLES"] = function(ctx)
        return ("effect_controlling_weather" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_WEATHER_CONTROL_LOSE_EFFECT_RESET_VARIABLES"] = function(ctx)
    if "effect_controlling_weather" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.set_var("actor", H.u(ctx), ctx, "weather_change_limit", 0)
        do local _t = math.max(1, 3); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_DOWNGRADE", nil) end end
        return true
    end
    return false
    end

end
