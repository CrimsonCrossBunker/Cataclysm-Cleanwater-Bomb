-- Domain EOC handlers: BombasticPerks / eoc_perk_combat_powers
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_bombastic_perks_closet_storage_different_paths_of_closetland_memorize
    local eoc_bombastic_perks_closet_storage_different_paths_of_closetland_travel
    local eoc_bombastic_perks_closet_storage_travel_to_closetland_initial_arrival
    local eoc_perk_second_chance_prevention_activate
    local eoc_bombastic_perks_try_configure
    local eoc_empath_animal
    local eoc_empath_fungus
    local eoc_empath_insect
    local eoc_empath_nether
    local eoc_empath_zombie
    local eoc_perk_duck_and_weave_2
    local eoc_perk_dice_addition_damage

    eoc_bombastic_perks_closet_storage_different_paths_of_closetland_memorize = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_01"] == nil or E.cond["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_01"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Remember Closetland Path: <u_val:perk_closetland_paths_destination_name_1>")), description = ctx:expand_text(services.translate("Remember this Closetpath.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_01" end end
        do local _en = (E.cond["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_02"] == nil or E.cond["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_02"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Remember Closetland Path: <u_val:perk_closetland_paths_destination_name_2>")), description = ctx:expand_text(services.translate("Remember this Closetpath.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_02" end end
        do local _en = (E.cond["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_03"] == nil or E.cond["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_03"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Remember Closetland Path: <u_val:perk_closetland_paths_destination_name_3>")), description = ctx:expand_text(services.translate("Remember this Closetpath.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_SELECTOR_03" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end
    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_MEMORIZE"] = eoc_bombastic_perks_closet_storage_different_paths_of_closetland_memorize

    eoc_bombastic_perks_closet_storage_different_paths_of_closetland_travel = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_01"] == nil or E.cond["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_01"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Travel Closetland Path: <u_val:perk_closetland_paths_destination_name_1>")), description = ctx:expand_text(services.translate("Travel this Closetpath.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_01" end end
        do local _en = (E.cond["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_02"] == nil or E.cond["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_02"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Travel Closetland Path: <u_val:perk_closetland_paths_destination_name_2>")), description = ctx:expand_text(services.translate("Travel this Closetpath.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_02" end end
        do local _en = (E.cond["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_03"] == nil or E.cond["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_03"](ctx) == true); if _en or (not true) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Travel Closetland Path: <u_val:perk_closetland_paths_destination_name_3>")), description = ctx:expand_text(services.translate("Travel this Closetpath.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL_SELECTOR_03" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end
    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_TRAVEL"] = eoc_bombastic_perks_closet_storage_different_paths_of_closetland_travel

    COND["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_SLEEP_DEPRIVATION_COST_IN_CLOSETLAND"] = function(ctx)
        return (services.gameplay.environment.dimension() == "dimension_perk_closetland")
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_SLEEP_DEPRIVATION_COST_IN_CLOSETLAND"] = function(ctx)
    if services.gameplay.environment.dimension() == "dimension_perk_closetland" then
        if services.random.native_probability(1, (8)) then
            H.set_char_val_extra(H.u(ctx), "sleep_deprivation", 1, "+=")
        end
        if ((H.char_val_extra(H.u(ctx), "sleep_deprivation") >= 1000) or ((((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) > 250)) and services.random.native_probability(1, (450)) then
            services.messages.add(ctx:expand_text(services.translate("You let out another yawn.  Did the shadows get darker for just a moment?")), "mixed")
        end
        return true
    end
    return false
    end

    COND["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_BACK_FROM_CLOSETLAND"] = function(ctx)
        return services.gameplay.environment.dimension() == "dimension_perk_closetland"
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_BACK_FROM_CLOSETLAND"] = function(ctx)
    if services.gameplay.environment.dimension() == "dimension_perk_closetland" then
        H.eoc_add_effect(H.u(ctx), "blind", 0, nil, nil, nil)
        do local _p, _g = H.get_tripoint_var("actor", H.u(ctx), ctx, "closetland_arrival_point"), H.safe_id('terrain_furniture_transform', "perk_closetland_regenerate_light_if_broken"); if _p and _g then services.world.transform_radius(_p, 0, _g, nil) end end
        do local _dr = services.relocation.travel_to_dimension(H.var_str("global", nil, ctx, "closetland_last_dimension", ""), nil)
        end
        H.teleport_to_var(ctx, "actor", H.u(ctx), "closetland_departure_point")
        do local _eg = H.safe_id('effect', "blind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_perk_closetland_sleepiness"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DEACTIVATE_FUTURE"] = function(ctx)
    do local _g = H.safe_id('mutation', "perk_secret_closet_storage"); if H.u(ctx) and _g then services.mutations.invoke_activation(H.u(ctx), _g, false) end end
    return true
    end

    eoc_bombastic_perks_closet_storage_travel_to_closetland_initial_arrival = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "closetland_arrival_point", nil, nil, { kind = "terrain", id = H.safe_id("terrain", "t_closetland_floor_olight") }, { target_min_radius = 0, target_max_radius = 24 }, { dz = 0 }, true, true, {  }, {  })
    H.teleport_to_var(ctx, "actor", H.u(ctx), "closetland_arrival_point")
    do local _eg = H.safe_id('effect', "blind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end
    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_INITIAL_ARRIVAL"] = eoc_bombastic_perks_closet_storage_travel_to_closetland_initial_arrival

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_SLEEPINESS_COST"] = function(ctx)
    H.set_char_val_extra(H.u(ctx), "sleepiness", 20, "+=")
    return true
    end

    COND["EOC_EWWWW_DE_ZOMBIE_ATTACK_ZOMBIE_SUPPRESSOR"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_EWWWW_DE_ZOMBIE_ATTACK_ZOMBIE_SUPPRESSOR"] = function(ctx)
    if H.npc(ctx) ~= nil then
        if (H.u(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "ZOMBIE")).value == true)) and (H.has_effect(H.npc(ctx), "effect_ewwww_de_zombie")) then
            H.eoc_add_effect(H.npc(ctx), "effect_ewwww_de_zombie_canceller", 120, nil, nil, nil)
        end
        return true
    end
    return false
    end

    COND["EOC_EXISTING_CHARACTER_UPDATE_BOMBASTIC_PERKS"] = function(ctx)
        return H.var_num(H.u(ctx), "upgraded_to_new_bombastic_version") ~= 1
    end

    EOC["EOC_EXISTING_CHARACTER_UPDATE_BOMBASTIC_PERKS"] = function(ctx)
    if H.var_num(H.u(ctx), "upgraded_to_new_bombastic_version") ~= 1 then
        H.set_var("actor", H.u(ctx), ctx, "upgraded_to_new_bombastic_version", 1)
        H.set_var("actor", H.u(ctx), ctx, "perks_toward_playstyle_setting", 6)
        H.set_var("actor", H.u(ctx), ctx, "playstyle_perks_available", 0)
        return true
    end
    return false
    end

    COND["EOC_HIVE_QUEEN_ATTACK_INSECT_SUPPRESSOR"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_HIVE_QUEEN_ATTACK_INSECT_SUPPRESSOR"] = function(ctx)
    if H.npc(ctx) ~= nil then
        if ((H.u(ctx) ~= nil and (H.safe_id('species', "INSECT") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "INSECT")).value == true)) or (H.u(ctx) ~= nil and (H.safe_id('species', "INSECT_FLYING") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "INSECT_FLYING")).value == true))) and (H.char_has_trait(H.npc(ctx), "perk_hive_queen") == 1) then
            H.eoc_add_effect(H.npc(ctx), "effect_hive_queen_canceller", 120, nil, nil, nil)
        end
        return true
    end
    return false
    end

    COND["EOC_NETHER_ATTENTION_NIGHTMARES"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_early_to_rise") == 1) and ((((services.turn() % 86400) / 3600) >= 4) or (((services.turn() % 86400) / 3600) <= 7))
    end

    EOC["EOC_NETHER_ATTENTION_NIGHTMARES"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_early_to_rise") == 1) and ((((services.turn() % 86400) / 3600) >= 4) or (((services.turn() % 86400) / 3600) <= 7)) then
        do local _g = H.safe_id('morale', "morale_perk_early_to_rise"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 20, 20, { duration = services.time.duration_from_turns(21600), decay_start = services.time.duration_from_turns(10800) }) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_ABSIT_INVIDIA_HOLY_SYMBOL"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_absit_invidia") == 1) and ("taint" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.u(ctx) ~= nil and H.safe_id('json_flag', "ANTI_EVIL_EYE_GEAR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "ANTI_EVIL_EYE_GEAR")).value == true)
    end

    EOC["EOC_PERK_ABSIT_INVIDIA_HOLY_SYMBOL"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_absit_invidia") == 1) and ("taint" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.u(ctx) ~= nil and H.safe_id('json_flag', "ANTI_EVIL_EYE_GEAR") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "ANTI_EVIL_EYE_GEAR")).value == true) then
        do local _eg = H.safe_id('effect', "taint"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_ABSIT_INVIDIA_SALT"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_absit_invidia") == 1
    end

    EOC["EOC_PERK_ABSIT_INVIDIA_SALT"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_absit_invidia") == 1 then
        do local _eg = H.safe_id('effect', "taint"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("You toss the salt over your shoulder and mutter under your breath the words that you remember from your childhood.")), "mixed")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You toss the salt over your shoulder.  Hey, any luck you can get, right?")), "mixed")
        return false
    end
    end

    COND["EOC_PERK_CLOSETLAND_FALL_ASLEEP_IN_CLOSETLAND"] = function(ctx)
        return (services.gameplay.environment.dimension() == "dimension_perk_closetland") and ("sleep" == (H.var_str("context", nil, ctx, "effect", ""))) and (((H.char_has_trait(H.u(ctx), "perk_dream_armor") == 1) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "bombastic_closetland_dream_armor_warning", "")))) or (not (H.char_has_trait(H.u(ctx), "perk_dream_armor") == 1)))
    end

    EOC["EOC_PERK_CLOSETLAND_FALL_ASLEEP_IN_CLOSETLAND"] = function(ctx)
    if (services.gameplay.environment.dimension() == "dimension_perk_closetland") and ("sleep" == (H.var_str("context", nil, ctx, "effect", ""))) and (((H.char_has_trait(H.u(ctx), "perk_dream_armor") == 1) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "bombastic_closetland_dream_armor_warning", "")))) or (not (H.char_has_trait(H.u(ctx), "perk_dream_armor") == 1))) then
        ccb.presentation.notice(ctx:expand_text(services.translate("You fall asleep and are almost immediately plagued by fitful dreams of being chased through seemingly-endless corridors by a shadowy form with two pale burning eyes, giving you just enough time to rest before resuming the chase.  But at some point, you realize that it's *not* a dream, and you cannot wake up, and you cannot find a way out.\n\nYou never find a way out.")))
        if H.u(ctx) then services.characters.die(H.u(ctx)) end
        return true
    end
    return false
    end

    COND["EOC_PERK_CLOSETLAND_FALL_ASLEEP_IN_CLOSETLAND_BUT_HAS_DREAM_ARMOR"] = function(ctx)
        return (services.gameplay.environment.dimension() == "dimension_perk_closetland") and ("sleep" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.char_has_trait(H.u(ctx), "perk_dream_armor") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "bombastic_closetland_dream_armor_warning", ""))))
    end

    EOC["EOC_PERK_CLOSETLAND_FALL_ASLEEP_IN_CLOSETLAND_BUT_HAS_DREAM_ARMOR"] = function(ctx)
    if (services.gameplay.environment.dimension() == "dimension_perk_closetland") and ("sleep" == (H.var_str("context", nil, ctx, "effect", ""))) and (H.char_has_trait(H.u(ctx), "perk_dream_armor") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "bombastic_closetland_dream_armor_warning", "")))) then
        ccb.presentation.notice(ctx:expand_text(services.translate("You fall asleep for only a moment before being jerked awake.  The room is engulfed in shadows, barely anything visible beyond the tip of your nose, but you feel a palpable sense of menace.  You scramble to your feet and, just as the shadows in the corner begin to grow even darker, frantically take the path away and out of Closetland.")))
        if H.u(ctx) then services.activities.cancel(H.u(ctx)) end
        H.eoc_add_effect(H.u(ctx), "effect_bombastic_escaped_closetland", 86400, nil, nil, nil)
        H.set_var("actor", H.u(ctx), ctx, "bombastic_closetland_dream_armor_warning", "yes")
        do local _g = H.safe_id('mutation', "perk_secret_closet_storage"); if H.u(ctx) and _g then services.mutations.invoke_activation(H.u(ctx), _g, false) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_FIRSTEST_AID"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_firstest_aid") == 1
    end

    EOC["EOC_PERK_FIRSTEST_AID"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_firstest_aid") == 1 then
        do local _eg = H.safe_id('effect', "effect_perk_firstest_aid"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "effect_perk_firstest_aid", 120, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_PERK_MOONSTRUCK"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_moonstruck") == 1
    end

    EOC["EOC_PERK_MOONSTRUCK"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_moonstruck") == 1 then
        do
            local switch_val = H.moon_phase()
            if switch_val == 0 then
                do local _eg = H.safe_id('effect', "effect_perk_moonstruck_full"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
                do local _eg = H.safe_id('effect', "effect_perk_moonstruck_waxing"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
                do local _eg = H.safe_id('effect', "effect_perk_moonstruck_new"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
                H.eoc_add_effect(H.u(ctx), "effect_perk_moonstruck_new", 7200, nil, nil, nil)
            elseif switch_val == 3 then
                do local _eg = H.safe_id('effect', "effect_perk_moonstruck_full"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
                do local _eg = H.safe_id('effect', "effect_perk_moonstruck_waxing"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
                do local _eg = H.safe_id('effect', "effect_perk_moonstruck_new"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
                H.eoc_add_effect(H.u(ctx), "effect_perk_moonstruck_waxing", 7200, nil, nil, nil)
            elseif switch_val == 4 then
                do local _eg = H.safe_id('effect', "effect_perk_moonstruck_full"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
                do local _eg = H.safe_id('effect', "effect_perk_moonstruck_waxing"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
                do local _eg = H.safe_id('effect', "effect_perk_moonstruck_new"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
                H.eoc_add_effect(H.u(ctx), "effect_perk_moonstruck_full", 7200, nil, nil, nil)
            elseif switch_val == 7 then
                do local _eg = H.safe_id('effect', "effect_perk_moonstruck_full"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
                do local _eg = H.safe_id('effect', "effect_perk_moonstruck_waxing"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
                do local _eg = H.safe_id('effect', "effect_perk_moonstruck_new"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
            end
        end
        return true
    end
    return false
    end

    COND["EOC_PERK_PERCUSSIVE_ENTRY_LOSE_BONUS_WHEN_MOVING"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_perk_percussive_entry")
    end

    EOC["EOC_PERK_PERCUSSIVE_ENTRY_LOSE_BONUS_WHEN_MOVING"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_perk_percussive_entry") then
        do local _eg = H.safe_id('effect', "effect_perk_percussive_entry"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_PERCUSSIVE_ENTRY_SMASHING"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_percussive_entry") == 1
    end

    EOC["EOC_PERK_PERCUSSIVE_ENTRY_SMASHING"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_percussive_entry") == 1 then
        H.eoc_add_effect(H.u(ctx), "effect_perk_percussive_entry", 2, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_PERK_PORTAL_STORM_BIRD_MUTATOR"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_bird") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3))) == true
    end

    EOC["EOC_PERK_PORTAL_STORM_BIRD_MUTATOR"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_bird") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3)) then
        services.messages.add(ctx:expand_text(services.translate("Your whole body pulses in time with the raging storm.")), "info")
        do local _a, _v = H.u(ctx), "mutagen_bird"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        if H.u(ctx) then services.mutations.mutate(H.u(ctx), 0, true) end
        do local _a, _v = H.u(ctx), "mutagen_bird"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_PORTAL_STORM_FELINE_MUTATOR"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_feline") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3))) == true
    end

    EOC["EOC_PERK_PORTAL_STORM_FELINE_MUTATOR"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_feline") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3)) then
        services.messages.add(ctx:expand_text(services.translate("Your whole body pulses in time with the raging storm.")), "info")
        do local _a, _v = H.u(ctx), "mutagen_feline"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        if H.u(ctx) then services.mutations.mutate(H.u(ctx), 0, true) end
        do local _a, _v = H.u(ctx), "mutagen_feline"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_PORTAL_STORM_INSECT_MUTATOR"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_insect") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3))) == true
    end

    EOC["EOC_PERK_PORTAL_STORM_INSECT_MUTATOR"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_insect") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3)) then
        services.messages.add(ctx:expand_text(services.translate("Your whole body pulses in time with the raging storm.")), "info")
        do local _a, _v = H.u(ctx), "mutagen_insect"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        if H.u(ctx) then services.mutations.mutate(H.u(ctx), 0, true) end
        do local _a, _v = H.u(ctx), "mutagen_insect"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_PORTAL_STORM_LUPINE_MUTATOR"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_lupine") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3))) == true
    end

    EOC["EOC_PERK_PORTAL_STORM_LUPINE_MUTATOR"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_lupine") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3)) then
        services.messages.add(ctx:expand_text(services.translate("Your whole body pulses in time with the raging storm.")), "info")
        do local _a, _v = H.u(ctx), "mutagen_lupine"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        if H.u(ctx) then services.mutations.mutate(H.u(ctx), 0, true) end
        do local _a, _v = H.u(ctx), "mutagen_lupine"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_PORTAL_STORM_PLANT_MUTATOR"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_plant") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3))) == true
    end

    EOC["EOC_PERK_PORTAL_STORM_PLANT_MUTATOR"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_plant") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3)) then
        services.messages.add(ctx:expand_text(services.translate("Your whole body pulses in time with the raging storm.")), "info")
        do local _a, _v = H.u(ctx), "mutagen_plant"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        if H.u(ctx) then services.mutations.mutate(H.u(ctx), 0, true) end
        do local _a, _v = H.u(ctx), "mutagen_plant"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_PORTAL_STORM_SPIDER_MUTATOR"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_spider") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3))) == true
    end

    EOC["EOC_PERK_PORTAL_STORM_SPIDER_MUTATOR"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_spider") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3)) then
        services.messages.add(ctx:expand_text(services.translate("Your whole body pulses in time with the raging storm.")), "info")
        do local _a, _v = H.u(ctx), "mutagen_spider"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        if H.u(ctx) then services.mutations.mutate(H.u(ctx), 0, true) end
        do local _a, _v = H.u(ctx), "mutagen_spider"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_QUICK_RECOVERY_INIT"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "perk_quick_recovery") == 1) and services.random.native_probability((3), (4)) and ("downed" == (H.var_str("context", nil, ctx, "effect", "")))) == true
    end

    EOC["EOC_PERK_QUICK_RECOVERY_INIT"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_quick_recovery") == 1) and services.random.native_probability((3), (4)) and ("downed" == (H.var_str("context", nil, ctx, "effect", ""))) then
        do local _eg = H.safe_id('effect', "downed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_SECOND_CHANCE_PREVENTION_ACTIVATE"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_second_chance") == 1
    end

    eoc_perk_second_chance_prevention_activate = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_second_chance") == 1 then
        local _a5 = H.u(ctx)
        if _a5 then services.characters.adjust(_a5, { pain = math.floor((0) - (H.char_pain(_a5))) }) end
        H.set_char_hp(H.u(ctx), "ALL_MINOR", 999, "=")
        H.set_char_hp(H.u(ctx), "torso", math.max(H.char_hp(H.u(ctx), "torso", false), 10), "=")
        H.set_char_hp(H.u(ctx), "head", math.max(H.char_hp(H.u(ctx), "head", false), 10), "=")
        H.set_char_hp(H.u(ctx), "arm_l", math.max(H.char_hp(H.u(ctx), "arm_l", false), 10), "=")
        H.set_char_hp(H.u(ctx), "arm_r", math.max(H.char_hp(H.u(ctx), "arm_r", false), 10), "=")
        H.set_char_hp(H.u(ctx), "leg_l", math.max(H.char_hp(H.u(ctx), "leg_l", false), 10), "=")
        H.set_char_hp(H.u(ctx), "leg_r", math.max(H.char_hp(H.u(ctx), "leg_r", false), 10), "=")
        do local _eg = H.safe_id('effect', "onfire"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "dazed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "downed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "bleed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "blind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "deaf"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "stunned"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _g = H.safe_id('mutation', "perk_second_chance_limiter"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        H.eoc_add_effect(H.u(ctx), "effect_perk_second_chance", 5, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_PERK_SECOND_CHANCE_PREVENTION_ACTIVATE"] = eoc_perk_second_chance_prevention_activate

    COND["EOC_PERK_SITUATIONAL_UNCANNY_DODGE_TAKE_DAMAGE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_situational_uncanny_dodge") == 1) and (not (H.has_effect(H.u(ctx), "effect_perk_situational_uncanny_dodge_remover")))
    end

    EOC["EOC_PERK_SITUATIONAL_UNCANNY_DODGE_TAKE_DAMAGE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_situational_uncanny_dodge") == 1) and (not (H.has_effect(H.u(ctx), "effect_perk_situational_uncanny_dodge_remover"))) then
        H.eoc_add_effect(H.u(ctx), "effect_perk_situational_uncanny_dodge_remover", ((180 + services.random.native_int(0, H.round_half_away(120))) + ((H.char_skill(H.u(ctx), "dodge") - 8) * (-30))), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_PERK_SOUP_FOR_SOUL_EFFECTS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_soup_healing") == 1) and (("mre_chickennoodle" == (H.var_str("context", nil, ctx, "itype", ""))) or ("soup_chicken" == (H.var_str("context", nil, ctx, "itype", ""))) or ("soup_instant_chicken_noodle_prepared" == (H.var_str("context", nil, ctx, "itype", ""))))
    end

    EOC["EOC_PERK_SOUP_FOR_SOUL_EFFECTS"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_soup_healing") == 1) and (("mre_chickennoodle" == (H.var_str("context", nil, ctx, "itype", ""))) or ("soup_chicken" == (H.var_str("context", nil, ctx, "itype", ""))) or ("soup_instant_chicken_noodle_prepared" == (H.var_str("context", nil, ctx, "itype", "")))) then
        local _a6 = H.u(ctx)
        if _a6 then services.characters.adjust(_a6, { pain = math.floor(-(5)) }) end
        H.set_char_hp(H.u(ctx), "torso", (3 + services.random.native_int(0, H.round_half_away(4))), "+=")
        H.set_char_hp(H.u(ctx), "head", (3 + services.random.native_int(0, H.round_half_away(4))), "+=")
        H.set_char_hp(H.u(ctx), "arm_l", (3 + services.random.native_int(0, H.round_half_away(4))), "+=")
        H.set_char_hp(H.u(ctx), "arm_r", (3 + services.random.native_int(0, H.round_half_away(4))), "+=")
        H.set_char_hp(H.u(ctx), "leg_l", (3 + services.random.native_int(0, H.round_half_away(4))), "+=")
        H.set_char_hp(H.u(ctx), "leg_r", (3 + services.random.native_int(0, H.round_half_away(4))), "+=")
        if not (H.has_effect(H.u(ctx), "effect_perk_soul_for_soul_sickness_blocker")) then
            H.eoc_add_effect(H.u(ctx), "effect_perk_soul_for_soul_sickness_blocker", 864000, nil, nil, nil)
        end
        do local _eg = H.safe_id('effect', "poison"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "badpoison"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "venom_dmg"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "venom_weaken"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "venom_blind"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "venom_pain"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "paralyzepoison"); local _bp = ("ALL" ~= nil) and H.safe_id('body_part', "ALL") or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_PERK_TWICE_SHY_TAKE_DAMAGE"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_twice_shy") == 1
    end

    EOC["EOC_PERK_TWICE_SHY_TAKE_DAMAGE"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_twice_shy") == 1 then
        H.eoc_add_effect(H.u(ctx), "effect_perk_twice_shy", 5, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_PERK_UNDYING_LOYALTY"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_undying_loyalty") == 1) and (not (H.has_effect(H.u(ctx), "effect_perk_undying_loyalty_self"))) and (not (H.char_has_any_trait(H.u(ctx), { "PRED1", "PRED2", "PRED3", "PRED4", "SAPIOVORE" }))) and (H.chars_nearby(H.u(ctx), 15, "allies") > 0) and (((H.char_hp(H.u(ctx), "head", false) / H.char_hp(H.u(ctx), "head", true)) <= 0.5) or ((H.char_hp(H.u(ctx), "torso", false) / H.char_hp(H.u(ctx), "torso", true)) <= 0.5))
    end

    EOC["EOC_PERK_UNDYING_LOYALTY"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_undying_loyalty") == 1) and (not (H.has_effect(H.u(ctx), "effect_perk_undying_loyalty_self"))) and (not (H.char_has_any_trait(H.u(ctx), { "PRED1", "PRED2", "PRED3", "PRED4", "SAPIOVORE" }))) and (H.chars_nearby(H.u(ctx), 15, "allies") > 0) and (((H.char_hp(H.u(ctx), "head", false) / H.char_hp(H.u(ctx), "head", true)) <= 0.5) or ((H.char_hp(H.u(ctx), "torso", false) / H.char_hp(H.u(ctx), "torso", true)) <= 0.5)) then
        H.eoc_cast_spell(H.u(ctx), "perk_undying_loyalty_spell", false, nil)
        H.eoc_add_effect(H.u(ctx), "effect_perk_undying_loyalty_self", 300, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_PERK_VENGEFUL_TAKE_DAMAGE"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_vengeful") == 1
    end

    EOC["EOC_PERK_VENGEFUL_TAKE_DAMAGE"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_vengeful") == 1 then
        H.eoc_add_effect(H.u(ctx), "effect_perk_vengeful", 2, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_bombastic_perks_avatar_new"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "perk_perk_menu") == 1)) and ((ctx:get_number("is_new_game") or 0) == 0) and ((ctx:get_number("is_debug") or 0) == 0)
    end

    EOC["EOC_bombastic_perks_avatar_new"] = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "perk_perk_menu") == 1)) and ((ctx:get_number("is_new_game") or 0) == 0) and ((ctx:get_number("is_debug") or 0) == 0) then
        H.run_eoc("EOC_give_perk_menu", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_bombastic_perks_try_configure"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "perk_perk_menu") == 1))
    end

    eoc_bombastic_perks_try_configure = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "perk_perk_menu") == 1) then
        if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_PERK_MENU_WELCOME") end
        do local _t = math.max(1, 30); if services.characters then ccb.tasks.after(_t, "eoc:EOC_bombastic_perks_try_configure", nil) end end
        services.messages.add(ctx:expand_text(services.translate("Configuration menu closed, if Bombastic Perks was not properly configured menu will open again in 30 seconds.")), "neutral")
        return true
    end
    return false
    end
    EOC["EOC_bombastic_perks_try_configure"] = eoc_bombastic_perks_try_configure

    COND["EOC_empath_animal"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_empath") == 1) and ("animal" == (services.registry.monster_default_faction(tostring(H.var_str("context", nil, ctx, "victim_type", "") or ''))))
    end

    eoc_empath_animal = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_empath") == 1) and ("animal" == (services.registry.monster_default_faction(tostring(H.var_str("context", nil, ctx, "victim_type", "") or '')))) then
        H.eoc_add_effect(H.u(ctx), "effect_animal", 30, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_empath_animal"] = eoc_empath_animal

    COND["EOC_empath_fungus"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_empath") == 1) and ("fungus" == (services.registry.monster_default_faction(tostring(H.var_str("context", nil, ctx, "victim_type", "") or ''))))
    end

    eoc_empath_fungus = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_empath") == 1) and ("fungus" == (services.registry.monster_default_faction(tostring(H.var_str("context", nil, ctx, "victim_type", "") or '')))) then
        H.eoc_add_effect(H.u(ctx), "effect_fungus", 30, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_empath_fungus"] = eoc_empath_fungus

    COND["EOC_empath_insect"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_empath") == 1) and ("insect" == (services.registry.monster_default_faction(tostring(H.var_str("context", nil, ctx, "victim_type", "") or ''))))
    end

    eoc_empath_insect = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_empath") == 1) and ("insect" == (services.registry.monster_default_faction(tostring(H.var_str("context", nil, ctx, "victim_type", "") or '')))) then
        H.eoc_add_effect(H.u(ctx), "effect_insect", 30, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_empath_insect"] = eoc_empath_insect

    COND["EOC_empath_nether"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_empath") == 1) and ("nether" == (services.registry.monster_default_faction(tostring(H.var_str("context", nil, ctx, "victim_type", "") or ''))))
    end

    eoc_empath_nether = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_empath") == 1) and ("nether" == (services.registry.monster_default_faction(tostring(H.var_str("context", nil, ctx, "victim_type", "") or '')))) then
        H.eoc_add_effect(H.u(ctx), "effect_nether", 30, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_empath_nether"] = eoc_empath_nether

    COND["EOC_empath_zombie"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_empath") == 1) and ("zombie" == (services.registry.monster_default_faction(tostring(H.var_str("context", nil, ctx, "victim_type", "") or ''))))
    end

    eoc_empath_zombie = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_empath") == 1) and ("zombie" == (services.registry.monster_default_faction(tostring(H.var_str("context", nil, ctx, "victim_type", "") or '')))) then
        H.eoc_add_effect(H.u(ctx), "effect_zombie", 30, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_empath_zombie"] = eoc_empath_zombie

    EOC["EOC_perk_artifact_resonance_detection"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true } }, { "EOC_perk_artifact_resonance_detection_active" }, {  })
    return true
    end

    EOC["EOC_perk_artifact_resonance_detection_active"] = function(ctx)
    H.set_var("context", nil, ctx, "artifact_resonance", (((H.char_snap(H.npc(ctx)) or {}).combat or {}).artifact_resonance or 0))
    H.set_var("context", nil, ctx, "your_total_resonance", (((H.char_snap(H.u(ctx)) or {}).combat or {}).artifact_resonance or 0))
    services.messages.add(services.text.expand_for("Exact resonance is <context_val:artifact_resonance>.", ctx), "debug")
    services.messages.add(services.text.expand_for("Your actual resonance is <context_val:your_total_resonance>.", ctx), "debug")
    do
        local switch_val = (ctx:get_number("artifact_resonance") or 0)
        if switch_val == 0 then
            services.messages.add(ctx:expand_text(services.translate("The artifact barely hums at all (resonance 0-250).")), "neutral")
        elseif switch_val == 251 then
            services.messages.add(ctx:expand_text(services.translate("The artifact hums gently (resonance 251-750).")), "neutral")
        elseif switch_val == 751 then
            services.messages.add(ctx:expand_text(services.translate("The artifact hums with a steady pulsing (resonance 751-1500).")), "neutral")
        elseif switch_val == 1501 then
            services.messages.add(ctx:expand_text(services.translate("The artifact hums strongly and your skin tingles (resonance 1501-2500).")), "neutral")
        elseif switch_val == 2501 then
            services.messages.add(ctx:expand_text(services.translate("The artifact hums loudly enough that it's almost vibrating (resonance 2501-5000)")), "neutral")
        elseif switch_val == 5001 then
            services.messages.add(ctx:expand_text(services.translate("The artifact's hum drowns out all other sounds for a moment (resonance 5001+)")), "neutral")
        end
    end
    return true
    end

    COND["EOC_perk_bellringer_application_character"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_bellringer") == 1) and ((H.has_effect(H.npc(ctx), "dazed")) or (H.has_effect(H.npc(ctx), "stunned")))
    end

    EOC["EOC_perk_bellringer_application_character"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_bellringer") == 1) and ((H.has_effect(H.npc(ctx), "dazed")) or (H.has_effect(H.npc(ctx), "stunned"))) then
        H.eoc_add_effect(H.npc(ctx), "effect_perk_bellringer", 1, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_perk_bellringer_application_monster"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_bellringer") == 1) and ((H.has_effect(H.npc(ctx), "dazed")) or (H.has_effect(H.npc(ctx), "stunned")))
    end

    EOC["EOC_perk_bellringer_application_monster"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_bellringer") == 1) and ((H.has_effect(H.npc(ctx), "dazed")) or (H.has_effect(H.npc(ctx), "stunned"))) then
        H.eoc_add_effect(H.npc(ctx), "effect_perk_bellringer", 1, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_perk_blood_drinking_heal"] = function(ctx)
        return (("blood" == (H.var_str("context", nil, ctx, "itype", ""))) or ("animal_blood" == (H.var_str("context", nil, ctx, "itype", ""))) or ("demihuman_blood" == (H.var_str("context", nil, ctx, "itype", ""))) or ("mutant_human_blood" == (H.var_str("context", nil, ctx, "itype", "")))) and (H.char_has_trait(H.u(ctx), "perk_blood_drinking_heal") == 1)
    end

    EOC["EOC_perk_blood_drinking_heal"] = function(ctx)
    if (("blood" == (H.var_str("context", nil, ctx, "itype", ""))) or ("animal_blood" == (H.var_str("context", nil, ctx, "itype", ""))) or ("demihuman_blood" == (H.var_str("context", nil, ctx, "itype", ""))) or ("mutant_human_blood" == (H.var_str("context", nil, ctx, "itype", "")))) and (H.char_has_trait(H.u(ctx), "perk_blood_drinking_heal") == 1) then
        local _a1 = H.u(ctx)
        if _a1 then services.characters.adjust(_a1, { pain = math.floor(-(2)) }) end
        H.run_eoc("EOC_perk_blood_drinking_heal_hp_check", ctx, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_perk_blood_drinking_heal_arm_l"] = function(ctx)
        return H.char_hp(H.u(ctx), "arm_l", false) < H.char_hp(H.u(ctx), "arm_l", true)
    end

    EOC["EOC_perk_blood_drinking_heal_arm_l"] = function(ctx)
    if H.char_hp(H.u(ctx), "arm_l", false) < H.char_hp(H.u(ctx), "arm_l", true) then
        H.set_char_hp(H.u(ctx), "arm_l", 2, "+=")
        return true
    else
        H.run_eoc("EOC_perk_blood_drinking_heal_hp_check", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_perk_blood_drinking_heal_arm_r"] = function(ctx)
        return H.char_hp(H.u(ctx), "arm_r", false) < H.char_hp(H.u(ctx), "arm_r", true)
    end

    EOC["EOC_perk_blood_drinking_heal_arm_r"] = function(ctx)
    if H.char_hp(H.u(ctx), "arm_r", false) < H.char_hp(H.u(ctx), "arm_r", true) then
        H.set_char_hp(H.u(ctx), "arm_r", 2, "+=")
        return true
    else
        H.run_eoc("EOC_perk_blood_drinking_heal_hp_check", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_perk_blood_drinking_heal_head"] = function(ctx)
        return H.char_hp(H.u(ctx), "head", false) < H.char_hp(H.u(ctx), "head", true)
    end

    EOC["EOC_perk_blood_drinking_heal_head"] = function(ctx)
    if H.char_hp(H.u(ctx), "head", false) < H.char_hp(H.u(ctx), "head", true) then
        H.set_char_hp(H.u(ctx), "head", 2, "+=")
        return true
    else
        H.run_eoc("EOC_perk_blood_drinking_heal_hp_check", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_perk_blood_drinking_heal_leg_l"] = function(ctx)
        return H.char_hp(H.u(ctx), "leg_l", false) < H.char_hp(H.u(ctx), "leg_l", true)
    end

    EOC["EOC_perk_blood_drinking_heal_leg_l"] = function(ctx)
    if H.char_hp(H.u(ctx), "leg_l", false) < H.char_hp(H.u(ctx), "leg_l", true) then
        H.set_char_hp(H.u(ctx), "leg_l", 2, "+=")
        return true
    else
        H.run_eoc("EOC_perk_blood_drinking_heal_hp_check", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_perk_blood_drinking_heal_leg_r"] = function(ctx)
        return H.char_hp(H.u(ctx), "leg_r", false) < H.char_hp(H.u(ctx), "leg_r", true)
    end

    EOC["EOC_perk_blood_drinking_heal_leg_r"] = function(ctx)
    if H.char_hp(H.u(ctx), "leg_r", false) < H.char_hp(H.u(ctx), "leg_r", true) then
        H.set_char_hp(H.u(ctx), "leg_r", 2, "+=")
        return true
    else
        H.run_eoc("EOC_perk_blood_drinking_heal_hp_check", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_perk_blood_drinking_heal_torso"] = function(ctx)
        return H.char_hp(H.u(ctx), "torso", false) < H.char_hp(H.u(ctx), "torso", true)
    end

    EOC["EOC_perk_blood_drinking_heal_torso"] = function(ctx)
    if H.char_hp(H.u(ctx), "torso", false) < H.char_hp(H.u(ctx), "torso", true) then
        H.set_char_hp(H.u(ctx), "torso", 2, "+=")
        return true
    else
        H.run_eoc("EOC_perk_blood_drinking_heal_hp_check", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_perk_boomstick_blast_character"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_perk_boomstick_blast_character"] = function(ctx)
    if H.npc(ctx) ~= nil then
        if (H.char_has_trait(H.npc(ctx), "perk_boomstick_blast") == 1) and ((function() local sg = H.safe_id('skill', "shotgun"); return H.npc(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.npc(ctx), sg).value == true end)()) then
            H.eoc_loc_var(H.npc(ctx), ctx, "context", "player_position", nil, nil, nil, nil, nil, false, true, {  }, {  })
            if ctx:has_speaker() and (((function() local p1, p2 = (H.char_snap(H.u(ctx)) or {}).creature.position, H.get_tripoint_var("context", nil, ctx, "player_position"); if not p1 or not p2 then return 0 end; return math.max(math.abs((p1.x or 0)-(p2.x or 0)), math.abs((p1.y or 0)-(p2.y or 0))) end)()) <= 2) then
                if H.u(ctx) then services.characters.knockback(H.u(ctx), { force = math.floor(math.max(((ctx:get_number("damage") or 0) / 25), 5)), stun = 0, dam_mult = math.floor(0.5), direction = H.get_tripoint_var("context", nil, ctx, "player_position") }) end
                H.eoc_add_effect(H.u(ctx), "downed", 1, nil, nil, nil)
            end
        end
        return true
    end
    return false
    end

    COND["EOC_perk_boomstick_blast_monster"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_perk_boomstick_blast_monster"] = function(ctx)
    if H.npc(ctx) ~= nil then
        if (H.char_has_trait(H.npc(ctx), "perk_boomstick_blast") == 1) and ((function() local sg = H.safe_id('skill', "shotgun"); return H.npc(ctx) ~= nil and sg ~= nil and services.inventory.wielded_matches(H.npc(ctx), sg).value == true end)()) then
            H.eoc_loc_var(H.npc(ctx), ctx, "context", "player_position", nil, nil, nil, nil, nil, false, true, {  }, {  })
            if ctx:has_speaker() and (((function() local p1, p2 = (H.char_snap(H.u(ctx)) or {}).creature.position, H.get_tripoint_var("context", nil, ctx, "player_position"); if not p1 or not p2 then return 0 end; return math.max(math.abs((p1.x or 0)-(p2.x or 0)), math.abs((p1.y or 0)-(p2.y or 0))) end)()) <= 2) then
                if H.u(ctx) then services.characters.knockback(H.u(ctx), { force = math.floor(math.max(((ctx:get_number("damage") or 0) / 25), 5)), stun = 0, dam_mult = math.floor(0.5), direction = H.get_tripoint_var("context", nil, ctx, "player_position") }) end
                H.eoc_add_effect(H.u(ctx), "downed", 1, nil, nil, nil)
            end
        end
        return true
    end
    return false
    end

    COND["EOC_perk_duck_and_weave_2"] = function(ctx)
        return H.var_num(H.u(ctx), "duck_and_weave_counter") >= 3
    end

    eoc_perk_duck_and_weave_2 = function(ctx)
    if H.var_num(H.u(ctx), "duck_and_weave_counter") >= 3 then
        H.eoc_add_effect(H.u(ctx), "effect_perk_duck_and_weave", 1, nil, nil, nil)
        return true
    else
        H.set_var("actor", H.u(ctx), ctx, "duck_and_weave_counter", (H.var_num(H.u(ctx), "duck_and_weave_counter")) + (1))
        return false
    end
    end
    EOC["EOC_perk_duck_and_weave_2"] = eoc_perk_duck_and_weave_2

    COND["EOC_praise"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "perk_praise") == 1) and services.random.native_probability((1), (10))) == true
    end

    EOC["EOC_praise"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_praise") == 1) and services.random.native_probability((1), (10)) then
        services.messages.add((services.snippets.native_random("<good_job>") or ''), "good")
        return true
    end
    return false
    end

    EOC["EOC_troubleseek_off"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You stop seeking trouble for now.")), "neutral")
    return true
    end

    EOC["EOC_troubleseek_on"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You start seeking trouble.")), "neutral")
    return true
    end

    EOC["EOC_troubleseeking"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "context", "zombie_horde_target", nil, nil, nil, nil, nil, false, true, {  }, {  })
    do local _p = H.get_tripoint_var("context", nil, ctx, "zombie_horde_target"); if _p then services.hordes.broadcast_signal(_p, math.floor((services.random.native_int(0, H.round_half_away(50)) + 30))) end end
    services.messages.add(ctx:expand_text(services.translate("You suddenly feel that you have found some trouble.")), "mixed")
    return true
    end

    eoc_perk_dice_addition_damage = function(ctx)
    H.set_var("context", nil, ctx, "dice_side_nums", 0)
    if (H.var_str("context", nil, ctx, "ammo", "")) == "plastic_six_dice" then
        H.set_var("context", nil, ctx, "dice_side_nums", 6)
    end
    if ((H.var_str("context", nil, ctx, "ammo", "")) == "RPG_die") or ((H.var_str("context", nil, ctx, "ammo", "")) == "metal_RPG_die") or ("RPG_die" == "metal_RPG_die") then
        H.set_var("context", nil, ctx, "dice_side_nums", ((services.random.native_int(0, H.round_half_away(4)) + 2) * 2))
    end
    H.set_var("context", nil, ctx, "dice_result", (services.random.native_int(0, H.round_half_away(((ctx:get_number("dice_side_nums") or 0) - 1))) + 1))
    services.messages.add(ctx:expand_text(services.translate("Damage dice result: 1D<context_val:dice_side_nums> = <context_val:dice_result>")), "neutral")
    do local _g, _a = H.safe_id('damage_type', "pure"), H.npc(ctx); if _g and _a then services.creatures.damage(_a, _g, (ctx:get_number("dice_result") or 0), nil) end end
    return true
    end
    EOC["eoc_perk_dice_addition_damage"] = eoc_perk_dice_addition_damage

    COND["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND"] = function(ctx)
        return not (services.gameplay.environment.dimension() == "dimension_perk_closetland")
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND"] = function(ctx)
    if not (services.gameplay.environment.dimension() == "dimension_perk_closetland") then
        H.set_var("context", nil, ctx, "closetland_paths_last_dimension", services.gameplay.environment.dimension())
        H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_walls", 0)
        H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_furniture", 0)
        H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_doors", 0)
        do local _o = (H.char_snap(H.u(ctx)) or {}).creature.position; if _o then local _pg = services.world.points_nearby(_o, { max_radius = 1 }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "closetland_terrain_check", _p); if (function() local p = H.get_tripoint_var("context", nil, ctx, "closetland_terrain_check"); local fg = H.safe_id('json_flag', "WALL"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "WALL") end)() then for _, _eid in ipairs({ "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_WALL_CHECK" }) do H.run_eoc(_eid, ctx) end; if false then break end end end end end
        do local _o = (H.char_snap(H.u(ctx)) or {}).creature.position; if _o then local _pg = services.world.points_nearby(_o, { max_radius = 1 }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "closetland_terrain_check", _p); if ((function() local p = H.get_tripoint_var("context", nil, ctx, "closetland_terrain_check"); local fg = H.safe_id('json_flag', "BLOCKSDOOR"); return p ~= nil and fg ~= nil and services.gameplay.environment.furniture_has_flag(p, "BLOCKSDOOR") end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "closetland_terrain_check"); if not p then return false end; local f = services.gameplay.environment.furniture_id(p); return f == "f_safe_l" end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "closetland_terrain_check"); if not p then return false end; local f = services.gameplay.environment.furniture_id(p); return f == "f_safe_c" end)()) then for _, _eid in ipairs({ "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_FURNITURE_CHECK" }) do H.run_eoc(_eid, ctx) end; if false then break end end end end end
        do local _o = (H.char_snap(H.u(ctx)) or {}).creature.position; if _o then local _pg = services.world.points_nearby(_o, { max_radius = 1 }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "closetland_terrain_check", _p); if ((function() local p = H.get_tripoint_var("context", nil, ctx, "closetland_terrain_check"); local fg = H.safe_id('json_flag', "DOOR"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "DOOR") end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "closetland_terrain_check"); local fg = H.safe_id('json_flag', "LOCKED"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "LOCKED") end)()) then for _, _eid in ipairs({ "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_DIFFERENT_PATHS_OF_CLOSETLAND_DOOR_CHECK" }) do H.run_eoc(_eid, ctx) end; if true then break end end end end end
        H.eoc_loc_var(H.u(ctx), ctx, "context", "check_terrain", nil, nil, nil, nil, nil, false, true, {  }, {  })
        if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "check_terrain"); if not p then return false end; local f = services.gameplay.environment.furniture_id(p); return f == "f_toilet" end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "check_terrain"); if not p then return false end; local t = services.gameplay.environment.terrain_id(p); return t == "t_stairs_up" end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "check_terrain"); if not p then return false end; local t = services.gameplay.environment.terrain_id(p); return t == "t_stairs_down" end)()) then
            H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_walls", 0)
        end
        if (H.var_num(H.u(ctx), "closetland_perk_nearby_walls") >= 5) and ((H.var_num(H.u(ctx), "closetland_perk_nearby_walls") + H.var_num(H.u(ctx), "closetland_perk_nearby_furniture")) == 7) and (H.var_num(H.u(ctx), "closetland_perk_nearby_doors") == 1) then
            if (H.var_str("context", nil, ctx, "closetland_paths_last_dimension", "")) == "default" then
                eoc_bombastic_perks_closet_storage_different_paths_of_closetland_memorize(H.sub_ctx(ctx))
            else
                services.messages.add(ctx:expand_text(services.translate("You can't memorize this closet, for some reason.")), "neutral")
            end
        else
            services.messages.add(ctx:expand_text(services.translate("You're not in a closet, and there's no path here to remember.")), "neutral")
        end
        return true
    else
        eoc_bombastic_perks_closet_storage_different_paths_of_closetland_travel(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_bombastic_escaped_closetland"))
    end

    EOC["EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_bombastic_escaped_closetland")) then
        H.set_var("global", nil, ctx, "closetland_last_dimension", services.gameplay.environment.dimension())
        H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_walls", 0)
        H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_furniture", 0)
        H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_doors", 0)
        do local _o = (H.char_snap(H.u(ctx)) or {}).creature.position; if _o then local _pg = services.world.points_nearby(_o, { max_radius = 1 }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "closetland_terrain_check", _p); if (function() local p = H.get_tripoint_var("context", nil, ctx, "closetland_terrain_check"); local fg = H.safe_id('json_flag', "WALL"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "WALL") end)() then for _, _eid in ipairs({ "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_WALL_CHECK" }) do H.run_eoc(_eid, ctx) end; if false then break end end end end end
        do local _o = (H.char_snap(H.u(ctx)) or {}).creature.position; if _o then local _pg = services.world.points_nearby(_o, { max_radius = 1 }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "closetland_terrain_check", _p); if ((function() local p = H.get_tripoint_var("context", nil, ctx, "closetland_terrain_check"); local fg = H.safe_id('json_flag', "BLOCKSDOOR"); return p ~= nil and fg ~= nil and services.gameplay.environment.furniture_has_flag(p, "BLOCKSDOOR") end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "closetland_terrain_check"); if not p then return false end; local f = services.gameplay.environment.furniture_id(p); return f == "f_safe_l" end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "closetland_terrain_check"); if not p then return false end; local f = services.gameplay.environment.furniture_id(p); return f == "f_safe_c" end)()) then for _, _eid in ipairs({ "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_FURNITURE_CHECK" }) do H.run_eoc(_eid, ctx) end; if false then break end end end end end
        do local _o = (H.char_snap(H.u(ctx)) or {}).creature.position; if _o then local _pg = services.world.points_nearby(_o, { max_radius = 1 }); for _, _pt in ipairs((_pg and _pg.items) or {}) do local _p = _pt.position; H.set_var("context", nil, ctx, "closetland_terrain_check", _p); if ((function() local p = H.get_tripoint_var("context", nil, ctx, "closetland_terrain_check"); local fg = H.safe_id('json_flag', "DOOR"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "DOOR") end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "closetland_terrain_check"); local fg = H.safe_id('json_flag', "LOCKED"); return p ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(p, "LOCKED") end)()) then for _, _eid in ipairs({ "EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DOOR_CHECK" }) do H.run_eoc(_eid, ctx) end; if true then break end end end end end
        H.eoc_loc_var(H.u(ctx), ctx, "context", "check_terrain", nil, nil, nil, nil, nil, false, true, {  }, {  })
        if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "check_terrain"); if not p then return false end; local f = services.gameplay.environment.furniture_id(p); return f == "f_toilet" end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "check_terrain"); if not p then return false end; local t = services.gameplay.environment.terrain_id(p); return t == "t_stairs_up" end)()) or ((function() local p = H.get_tripoint_var("context", nil, ctx, "check_terrain"); if not p then return false end; local t = services.gameplay.environment.terrain_id(p); return t == "t_stairs_down" end)()) then
            H.set_var("actor", H.u(ctx), ctx, "closetland_perk_nearby_walls", 0)
        end
        if (H.var_num(H.u(ctx), "closetland_perk_nearby_walls") >= 5) and ((H.var_num(H.u(ctx), "closetland_perk_nearby_walls") + H.var_num(H.u(ctx), "closetland_perk_nearby_furniture")) == 7) and (H.var_num(H.u(ctx), "closetland_perk_nearby_doors") == 1) then
            if ((H.var_str("global", nil, ctx, "closetland_last_dimension", "")) == "default") or ((H.var_str("global", nil, ctx, "closetland_last_dimension", "")) == (H.var_str("global", nil, ctx, "sky_island_target_region_settings", ""))) or ((H.var_str("global", nil, ctx, "closetland_last_dimension", "")) == "highlands") or ("default" == (H.var_str("global", nil, ctx, "sky_island_target_region_settings", ""))) or ("default" == "highlands") or ((H.var_str("global", nil, ctx, "sky_island_target_region_settings", "")) == "highlands") then
                H.eoc_loc_var(H.u(ctx), ctx, "actor", "closetland_departure_point", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
                H.eoc_add_effect(H.u(ctx), "blind", 0, nil, nil, nil)
                H.eoc_add_effect(H.u(ctx), "effect_perk_closetland_temp_levitation", 0, nil, nil, nil)
                do local _dr = services.relocation.travel_to_dimension("dimension_perk_closetland", { npc_travel_radius = 0 })
                end
                H.eoc_add_effect(H.u(ctx), "effect_perk_closetland_sleepiness", -1, nil, nil, nil)
                if not (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "closetland_arrival_point") and 1 or 0))) then
                    eoc_bombastic_perks_closet_storage_travel_to_closetland_initial_arrival(H.sub_ctx(ctx))
                else
                    H.teleport_to_var(ctx, "actor", H.u(ctx), "closetland_arrival_point")
                    do local _eg = H.safe_id('effect', "blind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
                end
                if services.gameplay.mods.is_loaded("skyisland") and (not (H.truthy((H.var_exists("actor", H.u(ctx), ctx, "closetland_has_been_told_about_skyisland_risk") and 1 or 0)))) then
                    ccb.presentation.notice(ctx:expand_text(services.translate("The walls of the closet seem to vibrate to your heartbeat, you feel certain that failing a raid will cause the walls here to briefly vanish, ejecting everything here into nothingness.")))
                    H.set_var("actor", H.u(ctx), ctx, "closetland_has_been_told_about_skyisland_risk", H.global_var_num("true"))
                end
            else
                services.messages.add(ctx:expand_text(services.translate("Try as you might, you can't seem to find the way to the secret realm.")), "neutral")
                do local _t = math.max(1, 0); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DEACTIVATE_FUTURE", nil) end end
            end
        else
            services.messages.add(ctx:expand_text(services.translate("You can only find the path to Closetland if enclosed in a closet.")), "neutral")
            do local _t = math.max(1, 0); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DEACTIVATE_FUTURE", nil) end end
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("After what just happened, going back there would be a terrible idea.  You'd better wait a bit for whatever that was to lose your trail.")), "mixed")
        do local _t = math.max(1, 0); if services.characters then ccb.tasks.after(_t, "eoc:EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DEACTIVATE_FUTURE", nil) end end
        return false
    end
    end

    COND["EOC_PERK_SECOND_CHANCE_PREVENTION"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_second_chance") == 1) and (not (H.char_has_trait(H.u(ctx), "perk_second_chance_limiter") == 1))
    end

    EOC["EOC_PERK_SECOND_CHANCE_PREVENTION"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_second_chance") == 1) and (not (H.char_has_trait(H.u(ctx), "perk_second_chance_limiter") == 1)) then
        ccb.presentation.notice(ctx:expand_text(services.translate("As the wounds overtake you, you feel a surge of inner strength.")))
        eoc_perk_second_chance_prevention_activate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_bombastic_perks_initialize"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "perk_perk_menu") == 1))
    end

    EOC["EOC_bombastic_perks_initialize"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "perk_perk_menu") == 1) then
        services.messages.add(ctx:expand_text(services.translate("Bombastic Perks is loaded, configuration menu should appear.  If the mod is properly loaded you should have a new mutation called \"perk menu\".  If you do not, you can enable the mod manually by activating the \"EOC_bombastic_perks_try_configure\" EOC in debug.")), "neutral")
        eoc_bombastic_perks_try_configure(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_empath"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_empath") == 1)
    end

    EOC["EOC_empath"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_empath") == 1 then
        eoc_empath_zombie(H.sub_ctx(ctx))
        eoc_empath_animal(H.sub_ctx(ctx))
        eoc_empath_nether(H.sub_ctx(ctx))
        eoc_empath_fungus(H.sub_ctx(ctx))
        eoc_empath_insect(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_perk_duck_and_weave"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_duck_and_weave") == 1) and ("run" == (H.var_str("context", nil, ctx, "movement_mode", "")))
    end

    EOC["EOC_perk_duck_and_weave"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_duck_and_weave") == 1) and ("run" == (H.var_str("context", nil, ctx, "movement_mode", ""))) then
        eoc_perk_duck_and_weave_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["event_perk_dice_addition_damage_ranged_attacks_character"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_dice_addition_damage") == 1)
    end

    EOC["event_perk_dice_addition_damage_ranged_attacks_character"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_dice_addition_damage") == 1 then
        eoc_perk_dice_addition_damage(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["event_perk_dice_addition_damage_ranged_attacks_monster"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_dice_addition_damage") == 1)
    end

    EOC["event_perk_dice_addition_damage_ranged_attacks_monster"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_dice_addition_damage") == 1 then
        eoc_perk_dice_addition_damage(H.sub_ctx(ctx))
        return true
    end
    return false
    end

end
