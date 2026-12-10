-- Domain EOC handlers: dda / eoc_items_vehicles
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_book_combustion_explode
    local eoc_blacksmith_weapon_cleanup

    EOC["EOC_BOOK_COMBUSTION"] = function(ctx)
    H.eoc_map_run_item_eocs(H.u(ctx), ctx, "all", nil, 0, 24, nil, { { category = "books" } }, { "_BOOK_COMBUSTION_EXPLODE" })
    H.eoc_map_run_item_eocs(H.u(ctx), ctx, "all", nil, 0, 24, nil, { { category = "manuals" } }, { "_MANUALS_COMBUSTION_EXPLODE" })
    return true
    end

    COND["EOC_BOOK_COMBUSTION_EXPLODE"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "explode_loc")) == true
    end

    eoc_book_combustion_explode = function(ctx)
    if H.var_exists('context', nil, ctx, "explode_loc") then
        if H.u(ctx) then services.characters.explosion(H.u(ctx), { power = 50000, distance_factor = 0.1, max_noise = 35, target = H.get_tripoint_var("context", nil, ctx, "explode_loc") }) end
        return true
    end
    return false
    end
    EOC["EOC_BOOK_COMBUSTION_EXPLODE"] = eoc_book_combustion_explode

    EOC["EOC_LUMBERMILL_FABRICATE_cleanup"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "timer_fabricate_waiting", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wait", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_2x4", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_plank_short", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_plank_long", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wooden_post", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wooden_post_short", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wooden_post_long", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wood_panel", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wood_sheet", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wood_beam", nil)
    H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_log", nil)
    return true
    end

    COND["EOC_LUMBERMILL_FABRICATE_order"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "name") and H.var_exists('context', nil, ctx, "max")) == true
    end

    EOC["EOC_LUMBERMILL_FABRICATE_order"] = function(ctx)
    if H.var_exists('context', nil, ctx, "name") and H.var_exists('context', nil, ctx, "max") then
        H.set_var("context", nil, ctx, "item", ctx:expand_text("n_number_fabricate_<context_val:name>"))
        H.set_var("global", nil, ctx, "v_item", H.clamp_num((services.interaction.input_number(services.translate(""), math.floor(H.global_var_num("v_item"))).value), 0, (ctx:get_number("max") or 0)))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", 0)
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + (1 * H.var_num(H.npc(ctx), "number_fabricate_2x4")))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + (0.7 * H.var_num(H.npc(ctx), "number_fabricate_plank_short")))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + (1.5 * H.var_num(H.npc(ctx), "number_fabricate_plank_long")))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + (1 * H.var_num(H.npc(ctx), "number_fabricate_wooden_post")))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + (0.7 * H.var_num(H.npc(ctx), "number_fabricate_wooden_post_short")))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + (1.5 * H.var_num(H.npc(ctx), "number_fabricate_wooden_post_long")))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + (8 * H.var_num(H.npc(ctx), "number_fabricate_wood_panel")))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + (16 * H.var_num(H.npc(ctx), "number_fabricate_wood_sheet")))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + (25 * H.var_num(H.npc(ctx), "number_fabricate_wood_beam")))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_price", (H.var_num(H.npc(ctx), "number_fabricate_price")) + (5 * H.var_num(H.npc(ctx), "number_fabricate_log")))
        H.set_var("actor", H.npc(ctx), ctx, "number_fabricate_wait", math.max(1, math.ceil((H.var_num(H.npc(ctx), "number_fabricate_price") / 150))))
        return true
    end
    return false
    end

    EOC["EOC_armor_info_test"] = function(ctx)
    do
        local _arr = {}; local _pg = services.registry.list("body_part", { limit = 5000 }); if _pg and _pg.items then for _, e in ipairs(_pg.items) do table.insert(_arr, e.id and e.id.value or tostring(e)) end end
        for _, _v in ipairs(_arr) do
            H.set_var("context", nil, ctx, "id", _v)
            services.messages.add(ctx:expand_text(services.translate("[<context_val:id>]")), "neutral")
            H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true } }, { "EOC_armor_info_test_nested" }, {  })
        end
    end
    return true
    end

    EOC["EOC_armor_info_test_nested"] = function(ctx)
    H.set_var("context", nil, ctx, "coverage", H.char_coverage(H.npc(ctx), H.var_str("context", nil, ctx, "id", "")))
    H.set_var("context", nil, ctx, "encumbrance", H.char_encumbrance(H.npc(ctx), H.var_str("context", nil, ctx, "id", "")))
    if (ctx:get_number("coverage") or 0) > 0 then
        services.messages.add(ctx:expand_text(services.translate("  <npc_name>")), "neutral")
        services.messages.add(ctx:expand_text(services.translate("  coverage:<context_val:coverage>")), "neutral")
        services.messages.add(ctx:expand_text(services.translate("  encumbrance:<context_val:encumbrance>")), "neutral")
    end
    return true
    end

    eoc_blacksmith_weapon_cleanup = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "general_artisans_blacksmith_weapon", nil)
    H.set_var("actor", H.u(ctx), ctx, "general_artisans_blacksmith_weapon_type", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_weapon_wait", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_weapon_cost", nil)
    H.set_var("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_weapon", nil)
    return true
    end
    EOC["EOC_blacksmith_weapon_cleanup"] = eoc_blacksmith_weapon_cleanup

    EOC["EOC_gunsmith_cleanup"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "general_artisans_gunsmith_ammo", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum0", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum1", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum3", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum5", nil)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_wait", nil)
    H.set_var("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_rounds", nil)
    return true
    end

    COND["EOC_gunsmith_source"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "item") and H.var_exists('context', nil, ctx, "coeff")) == true
    end

    EOC["EOC_gunsmith_source"] = function(ctx)
    if H.var_exists('context', nil, ctx, "item") and H.var_exists('context', nil, ctx, "coeff") then
        H.consume_item(H.u(ctx), H.var_str("context", nil, ctx, "item", ""), 100, 0)
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_credit", (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit")) + (ctx:get_number("coeff") or 0))
        return true
    end
    return false
    end

    COND["EOC_gunsmith_target"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "item") and H.var_exists('context', nil, ctx, "coeff")) == true
    end

    EOC["EOC_gunsmith_target"] = function(ctx)
    if H.var_exists('context', nil, ctx, "item") and H.var_exists('context', nil, ctx, "coeff") then
        H.set_var("actor", H.u(ctx), ctx, "general_artisans_gunsmith_ammo", H.var_str("context", nil, ctx, "item", ""))
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum0", math.ceil(((ctx:get_number("coeff") or 0) / 2)))
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum1", ((ctx:get_number("coeff") or 0) * 2))
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum3", ((ctx:get_number("coeff") or 0) * 6))
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_sum5", ((ctx:get_number("coeff") or 0) * 10))
        return true
    end
    return false
    end

    EOC["EOC_item_transporter_test_1"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "eoc_sample_item_transporter_loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
    H.set_var("actor", H.u(ctx), ctx, "eoc_sample_item_transporter_set_coordinates", "yes")
    services.messages.add(ctx:expand_text(services.translate("Set coordinates: <u_val:eoc_sample_item_transporter_loc>")), "neutral")
    return true
    end

    COND["EOC_item_transporter_test_2"] = function(ctx)
        return ("yes" == (H.var_str("actor", H.u(ctx), ctx, "eoc_sample_item_transporter_set_coordinates", "")))
    end

    EOC["EOC_item_transporter_test_2"] = function(ctx)
    if "yes" == (H.var_str("actor", H.u(ctx), ctx, "eoc_sample_item_transporter_set_coordinates", "")) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "manual_mult", ctx:expand_text(services.translate("Transport what?")), nil, { "EOC_item_transporter_test_2_run" }, {  })
        return true
    end
    return false
    end

    EOC["EOC_item_transporter_test_2_run"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Transported: <npc_name>")), "neutral")
    if H.npc(ctx) then H.teleport_to_var(ctx, "actor", H.u(ctx), "eoc_sample_item_transporter_loc", nil, H.npc(ctx)) end
    return true
    end

    EOC["EOC_map_item_test1"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "context", "loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
    H.eoc_map_run_item_eocs(H.u(ctx), ctx, "manual_mult", H.get_tripoint_var("context", nil, ctx, "loc"), 1, 10, ctx:expand_text(services.translate("Test: Item collection")), nil, { "EOC_map_item_test_run" })
    services.messages.add(ctx:expand_text(services.translate("Items rolled at your feet.")), "neutral")
    return true
    end

    EOC["EOC_map_item_test2"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "context", "loc", nil, nil, nil, nil, { dy = 1 }, false, true, {  }, {  })
    do local _p = H.get_tripoint_var("context", nil, ctx, "loc"); local _g = H.safe_id('item', "bottle_plastic"); if _p and _g then services.world.spawn_item(_p, _g, 1) end end
    return true
    end

    EOC["EOC_map_item_test_run"] = function(ctx)
    if H.npc(ctx) then H.teleport_to_var(ctx, "context", nil, "loc", nil, H.npc(ctx)) end
    return true
    end

    EOC["EOC_mininuke_record"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "mininuke_activated", (H.var_num(H.u(ctx), "mininuke_activated")) + (1))
    return true
    end

    COND["EOC_print_item_charge"] = function(ctx)
        return H.char_bionic_power(H.npc(ctx), "power_max") > 0
    end

    EOC["EOC_print_item_charge"] = function(ctx)
    if H.char_bionic_power(H.npc(ctx), "power_max") > 0 then
        H.set_var("global", nil, ctx, "ITEM_POWER", H.char_bionic_power(H.npc(ctx), "power"))
        H.set_var("global", nil, ctx, "ITEM_POWER_MAX", H.char_bionic_power(H.npc(ctx), "power_max"))
        H.set_var("global", nil, ctx, "ITEM_POWER_PERC", H.char_bionic_power(H.npc(ctx), "power_percentage"))
        services.messages.add(ctx:expand_text(services.translate("<global_val:ITEM_POWER> / <global_val:ITEM_POWER_MAX> (<global_val:ITEM_POWER_PERC>%)")), "neutral")
        return true
    end
    return false
    end

    COND["EOC_toolweapon_activate"] = function(ctx)
        return not (H.u(ctx) ~= nil and services.characters.is_underwater(H.u(ctx)).value == true)
    end

    EOC["EOC_toolweapon_activate"] = function(ctx)
    if not (H.u(ctx) ~= nil and services.characters.is_underwater(H.u(ctx)).value == true) then
        if H.npc(ctx) ~= nil and H.u(ctx) ~= nil and services.items.has_ammo(H.npc(ctx), H.u(ctx)).value == true then
            local _u9 = H.u(ctx)
            if _u9 then services.characters.adjust(_u9, { moves = -math.floor((ctx:get_number("turn_cost") or 0) * 100) }) end
            do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then services.sound.emit(_p, math.floor((ctx:get_number("volume") or 0)), "combat", H.var_str("context", nil, ctx, "success_message", ""), false) end end
            services.messages.add(H.var_str("context", nil, ctx, "success_message", ""), "neutral")
            do local _g = H.safe_id('item', H.var_str("context", nil, ctx, "transform_target", "")); if H.npc(ctx) and _g then services.items.transform(H.npc(ctx), _g, { active = true }) end end
        else
            services.messages.add(H.var_str("context", nil, ctx, "failure_message", ""), "neutral")
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("The <npc_name> won't start underwater.")), "neutral")
        return false
    end
    end

    EOC["item_talks_to_you"] = function(ctx)
    if H.char_hp(H.npc(ctx), "ALL", false) < H.char_hp(H.npc(ctx), "bp_null", true) then
        services.messages.add(ctx:expand_text(services.translate("Your <npc_name> says \"<schizo_weapon_talk_damaged>\"")), "neutral")
    else
        if (H.char_hp(H.u(ctx), "ALL", false) * 1.4) < H.char_hp(H.u(ctx), "bp_null", true) then
            services.messages.add(ctx:expand_text(services.translate("Your <npc_name> says \"<schizo_weapon_talk_bleeding>\"")), "neutral")
        else
            if (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and (H.mons_nearby(H.u(ctx), {  }, 10, nil) >= 1) then
                services.messages.add(ctx:expand_text(services.translate("Your <npc_name> says \"<schizo_weapon_talk_monster>\"")), "neutral")
            else
                services.messages.add(ctx:expand_text(services.translate("Your <npc_name> says \"<schizo_weapon_talk_misc>\"")), "neutral")
            end
        end
    end
    return true
    end

    COND["target_valid_drink"] = function(ctx)
        return (not (H.char_has_flag(H.npc(ctx), "BLEED_IMMUNE"))) and (not (H.char_has_trait(H.npc(ctx), "ACIDBLOOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CRUSTACEAN") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_INSECT") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CEPHALOPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_GASTROPOD") == 1)) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ZOMBIE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MAMMAL") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MAMMAL")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "AMPHIBIAN") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "AMPHIBIAN")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "BIRD") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "BIRD")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "CYBORG") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CYBORG")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "REPTILE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "REPTILE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "FISH") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "FISH")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "KRAKEN") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "KRAKEN")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MUTANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MUTANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MIGO")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "FUNGUS") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "FUNGUS")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "SLIME") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SLIME")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "LEECH_PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "LEECH_PLANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "INSECT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "INSECT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "CENTIPEDE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CENTIPEDE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "INSECT_FLYING") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "INSECT_FLYING")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "SPIDER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SPIDER")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PLANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MOLLUSK") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MOLLUSK")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "WORM") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "WORM")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ROBOT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ROBOT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "HORROR") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "HORROR")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PLANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ABERRATION") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ABERRATION")).value == true)))
    end

    EOC["target_valid_drink"] = function(ctx)
    if (not (H.char_has_flag(H.npc(ctx), "BLEED_IMMUNE"))) and (not (H.char_has_trait(H.npc(ctx), "ACIDBLOOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CRUSTACEAN") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_INSECT") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_CEPHALOPOD") == 1)) and (not (H.char_has_trait(H.npc(ctx), "THRESH_GASTROPOD") == 1)) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ZOMBIE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ZOMBIE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MAMMAL") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MAMMAL")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "AMPHIBIAN") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "AMPHIBIAN")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "BIRD") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "BIRD")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "CYBORG") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CYBORG")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "REPTILE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "REPTILE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "FISH") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "FISH")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "KRAKEN") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "KRAKEN")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MUTANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MUTANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "NETHER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "NETHER")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MIGO") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MIGO")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "FUNGUS") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "FUNGUS")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "SLIME") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SLIME")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "LEECH_PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "LEECH_PLANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "INSECT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "INSECT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "CENTIPEDE") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "CENTIPEDE")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "INSECT_FLYING") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "INSECT_FLYING")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "SPIDER") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "SPIDER")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PLANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "MOLLUSK") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "MOLLUSK")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "WORM") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "WORM")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ROBOT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ROBOT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "HORROR") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "HORROR")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "PLANT") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "PLANT")).value == true))) and (not (H.npc(ctx) ~= nil and (H.safe_id('species', "ABERRATION") ~= nil and services.creatures.has_species(H.npc(ctx), H.safe_id('species', "ABERRATION")).value == true))) then
        return true
    end
    return false
    end

    COND["weapon_talk_hallucination"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "sleep"))) and (not (H.has_effect(H.u(ctx), "took_thorazine"))) and ((H.char_has_trait(H.u(ctx), "SCHIZOPHRENIC") == 1) or (H.has_effect(H.u(ctx), "hallu")))
    end

    EOC["weapon_talk_hallucination"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "sleep"))) and (not (H.has_effect(H.u(ctx), "took_thorazine"))) and ((H.char_has_trait(H.u(ctx), "SCHIZOPHRENIC") == 1) or (H.has_effect(H.u(ctx), "hallu"))) then
        if ((H.char_snap(H.u(ctx)) or {}).creature or {}).has_weapon == true then
            H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { wielded_only = true } }, { "item_talks_to_you" }, {  })
        else
            H.run_eoc("minor_hallucinations", ctx, nil, nil, nil)
        end
        return true
    else
        H.run_eoc("minor_hallucinations", ctx, nil, nil, nil)
        return false
    end
    end

    EOC["_BOOK_COMBUSTION_EXPLODE"] = function(ctx)
    H.eoc_loc_var(H.npc(ctx), ctx, "context", "explode_loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
    eoc_book_combustion_explode(H.sub_ctx(ctx, { ["explode_loc"] = H.var_str("context", nil, ctx, "explode_loc", "") }, services.characters.avatar()))
    return true
    end

    EOC["_MANUALS_COMBUSTION_EXPLODE"] = function(ctx)
    H.eoc_loc_var(H.npc(ctx), ctx, "context", "explode_loc", nil, nil, nil, nil, nil, false, true, {  }, {  })
    eoc_book_combustion_explode(H.sub_ctx(ctx, { ["explode_loc"] = H.var_str("context", nil, ctx, "explode_loc", "") }, services.characters.avatar()))
    return true
    end

    COND["EOC_blacksmith_weapon_choose_type"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "name") and H.var_exists('context', nil, ctx, "cost") and H.var_exists('context', nil, ctx, "wait")) == true
    end

    EOC["EOC_blacksmith_weapon_choose_type"] = function(ctx)
    if H.var_exists('context', nil, ctx, "name") and H.var_exists('context', nil, ctx, "cost") and H.var_exists('context', nil, ctx, "wait") then
        eoc_blacksmith_weapon_cleanup(H.sub_ctx(ctx))
        H.copy_var("context", nil, "name", "actor", H.u(ctx), "general_artisans_blacksmith_weapon_type", ctx)
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_weapon_cost", (ctx:get_number("cost") or 0))
        H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_weapon_wait", (ctx:get_number("wait") or 0))
        return true
    end
    return false
    end

    EOC["EOC_item_transporter_test"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_item_transporter_test_1"] == nil or E.cond["EOC_item_transporter_test_1"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Set coordinates")), description = ctx:expand_text(services.translate("Target current coordinates.")), enabled = _en, hotkey = "a" }); _targets[tostring(1)] = "EOC_item_transporter_test_1" end end
        do local _en = (E.cond["EOC_item_transporter_test_2"] == nil or E.cond["EOC_item_transporter_test_2"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Execute transport")), description = ctx:expand_text(services.translate("Transport items to target coordinates")), enabled = _en, hotkey = "b" }); _targets[tostring(2)] = "EOC_item_transporter_test_2" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

end
