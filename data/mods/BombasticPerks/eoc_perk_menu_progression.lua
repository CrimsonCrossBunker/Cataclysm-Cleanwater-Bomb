-- Domain EOC handlers: BombasticPerks / eoc_perk_menu_progression
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_give_perk_point
    local eoc_level_up_notification
    local eoc_level_up_exec
    local eoc_level_up

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_DOOR_CHECK"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_doors", (H.var_num(H.u(ctx), "closetland_perk_nearby_doors")) + (1))
    return true
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_FURNITURE_CHECK"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_furniture", (H.var_num(H.u(ctx), "closetland_perk_nearby_furniture")) + (1))
    return true
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_01"] = function(ctx)
    do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_name_1", _ir.value) end end
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "perk_closetland_paths_destination_1", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
    H.set_var("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_dimension_1", services.gameplay.environment.dimension())
    return true
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_02"] = function(ctx)
    do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_name_2", _ir.value) end end
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "perk_closetland_paths_destination_2", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
    H.set_var("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_dimension_2", services.gameplay.environment.dimension())
    return true
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_03"] = function(ctx)
    do local _ir = services.interaction.input_text(ctx:expand_text(services.translate("Input a destination name:")), { default = ctx:expand_text(services.translate("")) }); if _ir and _ir.accepted then H.set_var("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_name_3", _ir.value) end end
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "perk_closetland_paths_destination_3", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
    H.set_var("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_dimension_3", services.gameplay.environment.dimension())
    return true
    end

    COND["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_01"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_1") and 1 or 0))
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_01"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_1") and 1 or 0)) then
        H.eoc_add_effect(H.u(ctx), "blind", 0, nil, nil, nil)
        do local _dr = services.relocation.travel_to_dimension(H.var_str("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_dimension_1", ""), nil)
        end
        H.teleport_to_var(ctx, "actor", H.u(ctx), "perk_closetland_paths_destination_1")
        do local _eg = H.safe_id('effect', "blind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_perk_closetland_sleepiness"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _t = math.max(1, 0); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DEACTIVATE_FUTURE", nil) end end
        return true
    end
    return false
    end

    COND["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_02"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_2") and 1 or 0))
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_02"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_2") and 1 or 0)) then
        H.eoc_add_effect(H.u(ctx), "blind", 0, nil, nil, nil)
        do local _dr = services.relocation.travel_to_dimension(H.var_str("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_dimension_2", ""), nil)
        end
        H.teleport_to_var(ctx, "actor", H.u(ctx), "perk_closetland_paths_destination_2")
        do local _eg = H.safe_id('effect', "blind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_perk_closetland_sleepiness"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _t = math.max(1, 0); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DEACTIVATE_FUTURE", nil) end end
        return true
    end
    return false
    end

    COND["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_03"] = function(ctx)
        return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_3") and 1 or 0))
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_03"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_3") and 1 or 0)) then
        H.eoc_add_effect(H.u(ctx), "blind", 0, nil, nil, nil)
        do local _dr = services.relocation.travel_to_dimension(H.var_str("actor", H.u(ctx), ctx, "perk_closetland_paths_destination_dimension_3", ""), nil)
        end
        H.teleport_to_var(ctx, "actor", H.u(ctx), "perk_closetland_paths_destination_3")
        do local _eg = H.safe_id('effect', "blind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_perk_closetland_sleepiness"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _t = math.max(1, 0); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DEACTIVATE_FUTURE", nil) end end
        return true
    end
    return false
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_WALL_CHECK"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_walls", (H.var_num(H.u(ctx), "closetland_perk_nearby_walls")) + (1))
    return true
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DOOR_CHECK"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_doors", (H.var_num(H.u(ctx), "closetland_perk_nearby_doors")) + (1))
    return true
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_FURNITURE_CHECK"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_furniture", (H.var_num(H.u(ctx), "closetland_perk_nearby_furniture")) + (1))
    return true
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_WALL_CHECK"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_walls", (H.var_num(H.u(ctx), "closetland_perk_nearby_walls")) + (1))
    return true
    end

    COND["EOC_PERK_LEARN_EWWWW_DE_ZOMBIE_GAIN_RECIPE"] = function(ctx)
        return ("perk_ewwww_de_zombie" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_PERK_LEARN_EWWWW_DE_ZOMBIE_GAIN_RECIPE"] = function(ctx)
    if "perk_ewwww_de_zombie" == (H.var_str("context", nil, ctx, "trait", "")) then
        services.messages.add(ctx:expand_text(services.translate("With a flash of insight you now understand how to mix zombie guts into a disguise!")), "neutral")
        H.learn_recipe(H.u(ctx), "item_ewwww_de_zombie")
        return true
    end
    return false
    end

    COND["EOC_give_perk_menu"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "perk_perk_menu") == 1))
    end

    EOC["EOC_give_perk_menu"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "perk_perk_menu") == 1) then
        H.set_var("actor", H.u(ctx), ctx, "num_perks", 0)
        H.set_var("actor", H.u(ctx), ctx, "exp_to_perk", 100)
        H.set_var("actor", H.u(ctx), ctx, "exp_per_level", 300)
        H.set_var("actor", H.u(ctx), ctx, "available_exp", 0)
        H.set_var("actor", H.u(ctx), ctx, "current_level", 0)
        H.set_var("actor", H.u(ctx), ctx, "no_playstyle", 0)
        H.set_var("actor", H.u(ctx), ctx, "perks_toward_playstyle_setting", 6)
        H.set_var("actor", H.u(ctx), ctx, "playstyle_perks_available", 0)
        H.set_var("actor", H.u(ctx), ctx, "no_prerecs", 0)
        H.set_var("actor", H.u(ctx), ctx, "upgraded_to_new_bombastic_version", 1)
        do local _g = H.safe_id('mutation', "perk_perk_menu"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    eoc_give_perk_point = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "num_perks", (H.var_num(H.u(ctx), "num_perks")) + (1))
    return true
    end
    EOC["EOC_give_perk_point"] = eoc_give_perk_point

    COND["EOC_level_up_notification"] = function(ctx)
        return H.var_num(H.u(ctx), "no_notifications") ~= 1
    end

    eoc_level_up_notification = function(ctx)
    if H.var_num(H.u(ctx), "no_notifications") ~= 1 then
        if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_PERK_MENU_MAIN") end
        return true
    end
    return false
    end
    EOC["EOC_level_up_notification"] = eoc_level_up_notification

    COND["EOC_perk_blood_drinking_heal_hp_check"] = function(ctx)
        return (H.char_hp(H.u(ctx), "arm_l", false) < H.char_hp(H.u(ctx), "arm_l", true)) or (H.char_hp(H.u(ctx), "arm_r", false) < H.char_hp(H.u(ctx), "arm_r", true)) or (H.char_hp(H.u(ctx), "leg_l", false) < H.char_hp(H.u(ctx), "leg_l", true)) or (H.char_hp(H.u(ctx), "leg_r", false) < H.char_hp(H.u(ctx), "leg_r", true)) or (H.char_hp(H.u(ctx), "torso", false) < H.char_hp(H.u(ctx), "torso", true)) or (H.char_hp(H.u(ctx), "head", false) < H.char_hp(H.u(ctx), "head", true))
    end

    EOC["EOC_perk_blood_drinking_heal_hp_check"] = function(ctx)
    if (H.char_hp(H.u(ctx), "arm_l", false) < H.char_hp(H.u(ctx), "arm_l", true)) or (H.char_hp(H.u(ctx), "arm_r", false) < H.char_hp(H.u(ctx), "arm_r", true)) or (H.char_hp(H.u(ctx), "leg_l", false) < H.char_hp(H.u(ctx), "leg_l", true)) or (H.char_hp(H.u(ctx), "leg_r", false) < H.char_hp(H.u(ctx), "leg_r", true)) or (H.char_hp(H.u(ctx), "torso", false) < H.char_hp(H.u(ctx), "torso", true)) or (H.char_hp(H.u(ctx), "head", false) < H.char_hp(H.u(ctx), "head", true)) then
        do
            local switch_val = services.random.native_int(0, H.round_half_away(5))
            if switch_val == 0 then
                H.run_eoc("EOC_perk_blood_drinking_heal_arm_l", ctx, nil, nil, nil)
            elseif switch_val == 1 then
                H.run_eoc("EOC_perk_blood_drinking_heal_arm_r", ctx, nil, nil, nil)
            elseif switch_val == 2 then
                H.run_eoc("EOC_perk_blood_drinking_heal_leg_l", ctx, nil, nil, nil)
            elseif switch_val == 3 then
                H.run_eoc("EOC_perk_blood_drinking_heal_leg_r", ctx, nil, nil, nil)
            elseif switch_val == 4 then
                H.run_eoc("EOC_perk_blood_drinking_heal_torso", ctx, nil, nil, nil)
            elseif switch_val == 5 then
                H.run_eoc("EOC_perk_blood_drinking_heal_head", ctx, nil, nil, nil)
            end
        end
        return true
    end
    return false
    end

    COND["EOC_perk_duck_and_weave_reset"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_duck_and_weave") == 1) and (("walk" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("crouch" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("prone" == (H.var_str("context", nil, ctx, "movement_mode", ""))))
    end

    EOC["EOC_perk_duck_and_weave_reset"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_duck_and_weave") == 1) and (("walk" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("crouch" == (H.var_str("context", nil, ctx, "movement_mode", ""))) or ("prone" == (H.var_str("context", nil, ctx, "movement_mode", "")))) then
        H.set_var("actor", H.u(ctx), ctx, "duck_and_weave_counter", 0)
        do local _eg = H.safe_id('effect', "effect_perk_duck_and_weave"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_perk_rage_against_the_unnatural_nether_list"] = function(ctx)
        return H.species_nearby(H.u(ctx), { "NETHER" }, 1, nil) > 0
    end

    EOC["EOC_perk_rage_against_the_unnatural_nether_list"] = function(ctx)
    if H.species_nearby(H.u(ctx), { "NETHER" }, 1, nil) > 0 then
        return true
    end
    return false
    end

    eoc_level_up_exec = function(ctx)
    eoc_give_perk_point(H.sub_ctx(ctx))
    H.set_var("actor", H.u(ctx), ctx, "bperk_leveled_up", 1)
    H.set_var("actor", H.u(ctx), ctx, "used_exp", (H.var_num(H.u(ctx), "used_exp")) + (H.var_num(H.u(ctx), "exp_to_perk")))
    H.set_var("actor", H.u(ctx), ctx, "available_exp", ((H.char_val_extra(H.u(ctx), "exp") + H.var_num(H.u(ctx), "bonus_exp")) - H.var_num(H.u(ctx), "used_exp")))
    H.set_var("actor", H.u(ctx), ctx, "exp_to_perk", (H.var_num(H.u(ctx), "exp_to_perk")) + (H.var_num(H.u(ctx), "exp_per_level")))
    H.set_var("actor", H.u(ctx), ctx, "current_level", (H.var_num(H.u(ctx), "current_level")) + (1))
    H.set_var("actor", H.u(ctx), ctx, "perks_toward_playstyle", (H.var_num(H.u(ctx), "perks_toward_playstyle")) + (1))
    if H.var_num(H.u(ctx), "perks_toward_playstyle") >= H.var_num(H.u(ctx), "perks_toward_playstyle_setting") then
        H.set_var("actor", H.u(ctx), ctx, "playstyle_perks_available", (H.var_num(H.u(ctx), "playstyle_perks_available")) + (1))
        H.set_var("actor", H.u(ctx), ctx, "perks_toward_playstyle", (H.var_num(H.u(ctx), "perks_toward_playstyle")) - (H.var_num(H.u(ctx), "perks_toward_playstyle_setting")))
    end
    return true
    end
    EOC["EOC_level_up_exec"] = eoc_level_up_exec

    COND["EOC_perk_rage_against_the_unnatural_checker_character"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_rage_against_unnatural") == 1) and H.test_eoc("EOC_perk_rage_against_the_unnatural_nether_list", ctx)
    end

    EOC["EOC_perk_rage_against_the_unnatural_checker_character"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_rage_against_unnatural") == 1) and H.test_eoc("EOC_perk_rage_against_the_unnatural_nether_list", ctx) then
        H.eoc_add_effect(H.u(ctx), "effect_perk_rage_against_the_unnatural_penalty", (3 + services.random.native_int(0, H.round_half_away(9))), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_perk_rage_against_the_unnatural_checker_character_ranged"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_rage_against_unnatural") == 1) and H.test_eoc("EOC_perk_rage_against_the_unnatural_nether_list", ctx)
    end

    EOC["EOC_perk_rage_against_the_unnatural_checker_character_ranged"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_rage_against_unnatural") == 1) and H.test_eoc("EOC_perk_rage_against_the_unnatural_nether_list", ctx) then
        H.eoc_add_effect(H.u(ctx), "effect_perk_rage_against_the_unnatural_penalty", (3 + services.random.native_int(0, H.round_half_away(9))), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_perk_rage_against_the_unnatural_checker_monster"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_rage_against_unnatural") == 1) and H.test_eoc("EOC_perk_rage_against_the_unnatural_nether_list", ctx) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER")).value == true)))
    end

    EOC["EOC_perk_rage_against_the_unnatural_checker_monster"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_rage_against_unnatural") == 1) and H.test_eoc("EOC_perk_rage_against_the_unnatural_nether_list", ctx) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER")).value == true))) then
        H.eoc_add_effect(H.u(ctx), "effect_perk_rage_against_the_unnatural_penalty", (3 + services.random.native_int(0, H.round_half_away(9))), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_perk_rage_against_the_unnatural_checker_monster_ranged"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_rage_against_unnatural") == 1) and H.test_eoc("EOC_perk_rage_against_the_unnatural_nether_list", ctx) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER")).value == true)))
    end

    EOC["EOC_perk_rage_against_the_unnatural_checker_monster_ranged"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_rage_against_unnatural") == 1) and H.test_eoc("EOC_perk_rage_against_the_unnatural_nether_list", ctx) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER")).value == true))) then
        H.eoc_add_effect(H.u(ctx), "effect_perk_rage_against_the_unnatural_penalty", (3 + services.random.native_int(0, H.round_half_away(9))), nil, nil, nil)
        return true
    end
    return false
    end

    eoc_level_up = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "available_exp", ((H.char_val_extra(H.u(ctx), "exp") + H.var_num(H.u(ctx), "bonus_exp")) - H.var_num(H.u(ctx), "used_exp")))
    if H.var_num(H.u(ctx), "available_exp") > H.var_num(H.u(ctx), "exp_to_perk") then
        eoc_level_up_exec(H.sub_ctx(ctx))
    end
    if H.var_num(H.u(ctx), "bperk_leveled_up") == 1 then
        H.set_var("actor", H.u(ctx), ctx, "bperk_leveled_up", 0)
        eoc_level_up_notification(H.sub_ctx(ctx))
    end
    return true
    end
    EOC["EOC_level_up"] = eoc_level_up

    EOC["EOC_on_kill_check_exp"] = function(ctx)
    eoc_level_up(H.sub_ctx(ctx))
    return true
    end

end
