-- Domain EOC handlers: aftershock_exoplanet / eoc_cybernetics_hacking
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_afs_hack_failure
    local eoc_hack_bionic_power_consume
    local eoc_hack_item_power_consume
    local eoc_afs_motion_sensor_audio_warning_low
    local eoc_afs_hack_success
    local eoc_afs_motion_sensor_audio_warning_medium
    local eoc_afs_motion_sensor_audio_warning_high

    COND["EOC_JETPACK_RUN_ACTIVE"] = function(ctx)
        return (H.u(ctx) ~= nil and H.safe_id('json_flag', "JETPACK") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "JETPACK")).value == true) and ("run" == (H.var_str("context", nil, ctx, "movement_mode", "")))
    end

    EOC["EOC_JETPACK_RUN_ACTIVE"] = function(ctx)
    if (H.u(ctx) ~= nil and H.safe_id('json_flag', "JETPACK") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "JETPACK")).value == true) and ("run" == (H.var_str("context", nil, ctx, "movement_mode", ""))) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { id = "afs_jetpack", worn_only = true, _cond_fn = function(ctx) return (H.npc(ctx) ~= nil and H.u(ctx) ~= nil and services.items.has_ammo(H.npc(ctx), H.u(ctx)).value == true) end } }, { "_EOC_JETPACK_RUN_ACTIVE" }, {  })
        return true
    end
    return false
    end

    COND["EOC_JETPACK_RUN_DEACTIVATE"] = function(ctx)
        return (H.u(ctx) ~= nil and H.safe_id('json_flag', "JETPACK") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "JETPACK")).value == true) and (not ("run" == (H.var_str("context", nil, ctx, "movement_mode", ""))))
    end

    EOC["EOC_JETPACK_RUN_DEACTIVATE"] = function(ctx)
    if (H.u(ctx) ~= nil and H.safe_id('json_flag', "JETPACK") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "JETPACK")).value == true) and (not ("run" == (H.var_str("context", nil, ctx, "movement_mode", "")))) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { id = "afs_jetpack_active", worn_only = true, _cond_fn = function(ctx) return (H.npc(ctx) ~= nil and H.u(ctx) ~= nil and services.items.has_ammo(H.npc(ctx), H.u(ctx)).value == true) end } }, { "_EOC_JETPACK_RUN_DEACTIVATE" }, {  })
        return true
    end
    return false
    end

    EOC["EOC_SHOCK_MINE_CONTROL"] = function(ctx)
    if H.truthy((H.var_exists("actor", H.u(ctx), ctx, "death_timer") and 1 or 0)) then
        if H.time_since(H.var_num_opt(H.u(ctx), "death_timer"), 1) > 28800 then
            if H.u(ctx) then services.characters.die(H.u(ctx)) end
        end
    else
        H.set_var("actor", H.u(ctx), ctx, "death_timer", services.turn())
    end
    return true
    end

    EOC["EOC_afs_do_shield"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "proceed_shield", 0)
    H.set_var("context", nil, ctx, "shield_uid", H.var_num(H.npc(ctx), "shield_uid"))
    H.set_var("actor", H.u(ctx), ctx, "shield_ratio", ((H.var_num(H.npc(ctx), "ENERGY_SHIELD_HP") / H.var_num(H.npc(ctx), "ENERGY_SHIELD_MAX_HP")) * 100))
    if (H.var_num(H.npc(ctx), "shield_is_bionic") == 1) and H.char_has_flag(H.u(ctx), "BIO_SHIELD_ACTIVE") then
        H.set_var("actor", H.u(ctx), ctx, "proceed_shield", 1)
    else
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true } }, { "_afs_actually_do_shield" }, {  })
    end
    if H.var_num(H.u(ctx), "proceed_shield") == 1 then
        H.set_var("actor", H.npc(ctx), ctx, "shield_turn", (H.var_num(H.npc(ctx), "shield_turn")) + (1))
        if (H.var_num(H.npc(ctx), "SHIELD_REGEN") ~= 0) and ((H.var_num(H.npc(ctx), "shield_turn") / H.var_num(H.npc(ctx), "SHIELD_REGEN_RATE")) > 1) then
            H.set_var("actor", H.npc(ctx), ctx, "shield_turn", 0)
            H.set_var("actor", H.npc(ctx), ctx, "ENERGY_SHIELD_HP", (H.var_num(H.npc(ctx), "ENERGY_SHIELD_HP")) + (H.var_num(H.npc(ctx), "SHIELD_REGEN")))
            H.set_var("actor", H.npc(ctx), ctx, "ENERGY_SHIELD_HP", ((H.var_num(H.npc(ctx), "ENERGY_SHIELD_HP") > H.var_num(H.npc(ctx), "ENERGY_SHIELD_MAX_HP")) and (H.var_num(H.npc(ctx), "ENERGY_SHIELD_MAX_HP")) or (H.var_num(H.npc(ctx), "ENERGY_SHIELD_HP"))))
        end
    else
        H.remove_item(H.u(ctx), "afs_energy_shield")
        H.set_var("actor", H.u(ctx), ctx, "shield_ratio", (-1))
    end
    return true
    end

    EOC["EOC_afs_generic_hack_critical_fail"] = function(ctx)
    H.transform_pos_radius(H.get_tripoint_var("context", nil, ctx, "furn_pos"), 0, "afs_multi_lockdown")
    return true
    end

    EOC["EOC_afs_generic_hack_minor_failure_alarm"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You set off the devices alarm!")), "bad")
    services.weather.override_light(80, services.time.duration_from_turns(H.rand_int(1, 10)), "")
    H.emit_sound_at(H.creature_pos(H.u(ctx)), 15, "alarm", ctx:expand_text(services.translate("Alarm Bleeping")), false)
    return true
    end

    EOC["EOC_afs_generic_hack_minor_failure_hurt"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The device shocks you!")), "bad")
    do local _g, _a = H.safe_id('damage_type', "electric"), H.u(ctx); if _g and _a then services.creatures.damage(_a, _g, 10, nil) end end
    return true
    end

    eoc_afs_hack_failure = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You fail to override the device.")), "bad")
    H.set_var("context", nil, ctx, "failure_roll", services.random.native_int(0, H.round_half_away(9)))
    if (H.var_str("actor", H.u(ctx), ctx, "hack_minor_failure_eoc", "")) == "" then
        H.set_var("actor", H.u(ctx), ctx, "hack_minor_failure_eoc", "EOC_afs_generic_hack_minor_failures")
    end
    if (H.var_str("actor", H.u(ctx), ctx, "hack_critical_fail_eoc", "")) == "" then
        H.set_var("actor", H.u(ctx), ctx, "hack_critical_fail_eoc", "EOC_afs_generic_hack_critical_fail")
    end
    if (ctx:get_number("failure_roll") or 0) <= H.clamp_num(((ctx:get_number("difficulty") or 0) - H._jm_afs_hack_skill(ctx, 1)), 1, 10) then
        H.run_eoc(H.var_str("actor", H.u(ctx), ctx, "hack_critical_fail_eoc", ""), ctx, nil, nil, nil)
        H.set_var("context", nil, ctx, "failure_roll", 10)
    end
    if (ctx:get_number("failure_roll") or 0) <= H.clamp_num((((ctx:get_number("difficulty") or 0) - H._jm_afs_hack_skill(ctx, 1)) + 3), 1, 10) then
        H.run_eoc(H.var_str("actor", H.u(ctx), ctx, "hack_minor_failure_eoc", ""), ctx, nil, nil, nil)
    end
    H.set_var("actor", H.u(ctx), ctx, "hack_minor_failure_eoc", "")
    H.set_var("actor", H.u(ctx), ctx, "hack_critical_fail_eoc", "")
    H.set_var("actor", H.u(ctx), ctx, "hack_success_eoc", "")
    return true
    end
    EOC["EOC_afs_hack_failure"] = eoc_afs_hack_failure

    EOC["EOC_afs_hack_generic_success"] = function(ctx)
    H.transform_pos_radius(H.get_tripoint_var("context", nil, ctx, "furn_pos"), math.floor((ctx:get_number("t_radius") or 0)), "afs_multi_unlock")
    return true
    end

    EOC["EOC_bio_start_shield"] = function(ctx)
    if not (H.u(ctx) ~= nil and H.safe_id('json_flag', "ENERGY_SHIELD") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "ENERGY_SHIELD")).value == true) then
        H.eoc_cast_spell(H.u(ctx), "spawn_shield", false, { hit_self = true })
        services.messages.add(H.var_str("context", nil, ctx, "success_message", ""), "neutral")
        H.set_var("context", nil, ctx, "shield_uid", services.random.native_int(0, H.round_half_away(1200)))
        H.set_var("actor", H.u(ctx), ctx, "shield_gen_uid", (ctx:get_number("shield_uid") or 0))
        H.set_var("actor", H.u(ctx), ctx, "shield_power_ratio", H.char_bionic_power(H.u(ctx), "power_percentage"))
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { id = ((function() local _t = { "afs_energy_shield" }; return _t[services.random.native_int(1, #_t)] end)()) } }, { "_BIO_SHIELD_SETUP" }, {  })
    else
        services.messages.add(H.var_str("context", nil, ctx, "failure_message", ""), "neutral")
    end
    return true
    end

    EOC["EOC_bio_stop_shield"] = function(ctx)
    H.remove_item(H.u(ctx), "afs_energy_shield")
    H.set_var("actor", H.u(ctx), ctx, "shield_ratio", (-1))
    return true
    end

    EOC["EOC_bio_update_ui"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "shield_power_ratio", H.char_bionic_power(H.u(ctx), "power_percentage"))
    return true
    end

    COND["EOC_check_drop_shield_gen"] = function(ctx)
        return ("ACT_DROP" == (H.var_str("context", nil, ctx, "activity", ""))) and (H.var_num(H.u(ctx), "shield_power_ratio") >= 0)
    end

    EOC["EOC_check_drop_shield_gen"] = function(ctx)
    if ("ACT_DROP" == (H.var_str("context", nil, ctx, "activity", ""))) and (H.var_num(H.u(ctx), "shield_power_ratio") >= 0) then
        H.set_var("actor", H.u(ctx), ctx, "shield_power_ratio", (-1))
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true } }, { "_afs_drop_update_power" }, {  })
        return true
    end
    return false
    end

    COND["EOC_detonate_shield"] = function(ctx)
        return ("afs_energy_shield" == (H.var_str("context", nil, ctx, "itype", "")))
    end

    EOC["EOC_detonate_shield"] = function(ctx)
    if "afs_energy_shield" == (H.var_str("context", nil, ctx, "itype", "")) then
        H.set_var("actor", H.u(ctx), ctx, "shield_ratio", (-1))
        if H.u(ctx) then services.characters.emit(H.u(ctx), "heavy_rad_glimmer", 2) end
        services.messages.add(ctx:expand_text(services.translate("The shield blasts you with radiation as it dissipates.")), "bad")
        return true
    end
    return false
    end

    eoc_hack_bionic_power_consume = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { {  } }, { "EOC_hack_bionic_power_consume_found_item" }, {  })
    return true
    end
    EOC["EOC_hack_bionic_power_consume"] = eoc_hack_bionic_power_consume

    EOC["EOC_hack_bionic_power_consume_found_item"] = function(ctx)
    H.set_bionic_power(H.u(ctx), (ctx:get_number("hack_cost_bionic") or 0), "-=")
    H.set_item_flag(H.npc(ctx), "ACTIVE_HACK_TOOL", false)
    return true
    end

    EOC["EOC_hack_cryo_storage_unit_success"] = function(ctx)
    H.transform_pos_radius(H.get_tripoint_var("context", nil, ctx, "furn_pos"), math.floor((ctx:get_number("t_radius") or 0)), "afs_open_cryo_storage")
    do local _p = H.get_tripoint_var("context", nil, ctx, "furn_pos"); local _g = H.safe_id('item_group', "farmlab_cryostorage"); if _p and _g then local _its = services.items.possible_from_group(_g); services.world.spawn_item(_p, _g, 2) end end
    return true
    end

    eoc_hack_item_power_consume = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { {  } }, { "EOC_hack_item_power_consume_found_item" }, {  })
    return true
    end
    EOC["EOC_hack_item_power_consume"] = eoc_hack_item_power_consume

    EOC["EOC_hack_item_power_consume_found_item"] = function(ctx)
    H.set_bionic_power(H.npc(ctx), (ctx:get_number("hack_cost") or 0), "-=")
    H.set_item_flag(H.npc(ctx), "ACTIVE_HACK_TOOL", false)
    return true
    end

    COND["EOC_start_lock_hack"] = function(ctx)
        return ((H.var_exists('context', nil, ctx, "furn_pos") and H.var_exists('context', nil, ctx, "t_delay") and H.var_exists('context', nil, ctx, "difficulty") and H.var_exists('context', nil, ctx, "t_radius")) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false)) == true
    end

    EOC["EOC_start_lock_hack"] = function(ctx)
    if (H.var_exists('context', nil, ctx, "furn_pos") and H.var_exists('context', nil, ctx, "t_delay") and H.var_exists('context', nil, ctx, "difficulty") and H.var_exists('context', nil, ctx, "t_radius")) and (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) then
        H.set_var("context", nil, ctx, "t_delay", H._jm_afs_hack_time_adjust(ctx, (ctx:get_number("t_delay") or 0), 20, 120))
        H.set_var("context", nil, ctx, "hack_cost", ((5 * ((ctx:get_number("t_delay") or 0) / 600)) * math.max(1, (ctx:get_number("power_cost_mult") or 0))))
        H.set_var("context", nil, ctx, "hack_cost_bionic", ((2000000 * ((ctx:get_number("t_delay") or 0) / 600)) * math.max(1, (ctx:get_number("power_cost_mult") or 0))))
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "manual", ctx:expand_text(services.translate("Select a Hacking tool")), { { _cond_fn = function(ctx) return (((function() local g = H.safe_id('quality', "HACK"); if not g or not H.npc(ctx) then return 0 end; local r = services.items.quality(H.npc(ctx), g); return (r.ok and r.value) or 0 end)()) > 0) end }, { _cond_fn = function(ctx) return ((((function() local g = H.safe_id('quality', "HACK"); if not g or not H.npc(ctx) then return 0 end; local r = services.items.quality(H.npc(ctx), g); return (r.ok and r.value) or 0 end)()) > 0) and ((ctx:get_number("hack_cost_bionic") or 0) < H.char_bionic_power(H.u(ctx), "power"))) end }, { _cond_fn = function(ctx) return ((((function() local g = H.safe_id('quality', "HACK"); if not g or not H.npc(ctx) then return 0 end; local r = services.items.quality(H.npc(ctx), g); return (r.ok and r.value) or 0 end)()) > 0) and ((ctx:get_number("hack_cost") or 0) < H.char_bionic_power(H.npc(ctx), "power"))) end } }, { "EOC_hack_with_tool" }, {  })
        return true
    end
    return false
    end

    EOC["EOC_start_shield"] = function(ctx)
    if (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "ENERGY_SHIELD") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "ENERGY_SHIELD")).value == true)) and (H.npc(ctx) ~= nil and H.u(ctx) ~= nil and services.items.has_ammo(H.npc(ctx), H.u(ctx)).value == true) then
        local _u8 = H.u(ctx)
        if _u8 then services.characters.adjust(_u8, { moves = -math.floor((ctx:get_number("turn_cost") or 0) * 100) }) end
        H.eoc_cast_spell(H.u(ctx), "spawn_shield", false, { hit_self = true })
        services.messages.add(H.var_str("context", nil, ctx, "success_message", ""), "neutral")
        H.transform_item(H.npc(ctx), H.var_str("context", nil, ctx, "transform_target", ""), { active = true })
        H.set_var("context", nil, ctx, "shield_uid", services.random.native_int(0, H.round_half_away(1200)))
        H.set_var("actor", H.npc(ctx), ctx, "shield_gen_uid", (ctx:get_number("shield_uid") or 0))
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { id = ((function() local _t = { "afs_energy_shield" }; return _t[services.random.native_int(1, #_t)] end)()) } }, { "_SHIELD_SETUP" }, {  })
    else
        services.messages.add(H.var_str("context", nil, ctx, "failure_message", ""), "neutral")
    end
    return true
    end

    EOC["EOC_stop_shield"] = function(ctx)
    H.transform_item(H.npc(ctx), H.var_str("context", nil, ctx, "transform_target", ""))
    H.remove_item(H.u(ctx), "afs_energy_shield")
    H.set_var("actor", H.u(ctx), ctx, "shield_ratio", (-1))
    return true
    end

    EOC["_BIO_SHIELD_SETUP"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "shield_uid", (ctx:get_number("shield_uid") or 0))
    H.set_var("actor", H.npc(ctx), ctx, "shield_is_bionic", 1)
    H.set_var("actor", H.npc(ctx), ctx, "shield_turn", 0)
    H.set_var("actor", H.npc(ctx), ctx, "SHIELD_REGEN", 0)
    H.set_var("actor", H.npc(ctx), ctx, "SHIELD_REGEN_RATE", 0)
    H.set_var("actor", H.npc(ctx), ctx, "ENERGY_SHIELD_HP", ((ctx:get_number("shield_max_hp") or 0) * 0.1))
    H.set_var("actor", H.npc(ctx), ctx, "ENERGY_SHIELD_MAX_HP", (ctx:get_number("shield_max_hp") or 0))
    H.set_var("actor", H.npc(ctx), ctx, "SHIELD_REGEN", (ctx:get_number("shield_regen") or 0))
    H.set_var("actor", H.npc(ctx), ctx, "SHIELD_REGEN_RATE", H.global_var_num("shield_regen_rate"))
    H.set_var("actor", H.u(ctx), ctx, "shield_ratio", (H.var_num(H.npc(ctx), "ENERGY_SHIELD_HP") / H.var_num(H.npc(ctx), "ENERGY_SHIELD_MAX_HP")))
    return true
    end

    EOC["_EOC_JETPACK_RUN_ACTIVE"] = function(ctx)
    H.transform_item(H.npc(ctx), "afs_jetpack_active", { active = true })
    services.messages.add(ctx:expand_text(services.translate("You start using the rocket pack to boost your running speed.")), "neutral")
    return true
    end

    EOC["_EOC_JETPACK_RUN_DEACTIVATE"] = function(ctx)
    H.transform_item(H.npc(ctx), "afs_jetpack")
    return true
    end

    EOC["_SHIELD_SETUP"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "shield_uid", (ctx:get_number("shield_uid") or 0))
    H.set_var("actor", H.npc(ctx), ctx, "shield_is_bionic", 0)
    H.set_var("actor", H.npc(ctx), ctx, "shield_turn", 0)
    H.set_var("actor", H.npc(ctx), ctx, "SHIELD_REGEN", 0)
    H.set_var("actor", H.npc(ctx), ctx, "SHIELD_REGEN_RATE", 0)
    H.set_var("actor", H.npc(ctx), ctx, "ENERGY_SHIELD_HP", ((ctx:get_number("shield_max_hp") or 0) * 0.1))
    H.set_var("actor", H.npc(ctx), ctx, "ENERGY_SHIELD_MAX_HP", (ctx:get_number("shield_max_hp") or 0))
    H.set_var("actor", H.npc(ctx), ctx, "SHIELD_REGEN", (ctx:get_number("shield_regen") or 0))
    H.set_var("actor", H.npc(ctx), ctx, "SHIELD_REGEN_RATE", H.global_var_num("shield_regen_rate"))
    H.set_var("actor", H.u(ctx), ctx, "shield_ratio", (H.var_num(H.npc(ctx), "ENERGY_SHIELD_HP") / H.var_num(H.npc(ctx), "ENERGY_SHIELD_MAX_HP")))
    return true
    end

    COND["_afs_actually_do_shield"] = function(ctx)
        return (ctx:get_number("shield_uid") or 0) == H.var_num(H.npc(ctx), "shield_gen_uid")
    end

    EOC["_afs_actually_do_shield"] = function(ctx)
    if (ctx:get_number("shield_uid") or 0) == H.var_num(H.npc(ctx), "shield_gen_uid") then
        H.set_var("actor", H.u(ctx), ctx, "proceed_shield", 1)
        return true
    end
    return false
    end

    EOC["_afs_drop_update_power"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "shield_power_ratio", H.char_bionic_power(H.npc(ctx), "power_percentage"))
    return true
    end

    EOC["_update_ui"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "cryosuit_power", H.char_bionic_power(H.npc(ctx), "power_percentage"))
    if (H.var_num(H.u(ctx), "cryosuit_power") < 5) and (H.var_num(H.u(ctx), "cryosuit_power") > 0) and (not (H.has_effect(H.u(ctx), "afs_cryosuit_warning"))) then
        if H.has_effect(H.u(ctx), "sleep") then
            H.remove_effect(H.u(ctx), "sleep")
        end
        ccb.presentation.notice(ctx:expand_text(services.translate("Your cryosuit sounds a critical power warning!")))
        services.activities.offer_interruption(ctx:expand_text(services.translate("Your cryosuit sounds a critical power warning!")))
        H.eoc_add_effect(H.u(ctx), "afs_cryosuit_warning", 900, nil, nil, nil)
    else
        if (H.var_num(H.u(ctx), "cryosuit_power") < 15) and (not (H.has_effect(H.u(ctx), "afs_cryosuit_warning"))) then
            if H.has_effect(H.u(ctx), "sleep") then
                H.remove_effect(H.u(ctx), "sleep")
            end
            ccb.presentation.notice(ctx:expand_text(services.translate("Your cryosuit sounds a low power warning!")))
            services.activities.offer_interruption(ctx:expand_text(services.translate("Your cryosuit sounds a low power warning!")))
            H.eoc_add_effect(H.u(ctx), "afs_cryosuit_warning", 2700, nil, nil, nil)
        end
    end
    return true
    end

    COND["afs_motion_sensor_audio_warning_low"] = function(ctx)
        return H.mons_nearby(H.u(ctx), {  }, 24, nil) > 1
    end

    eoc_afs_motion_sensor_audio_warning_low = function(ctx)
    if H.mons_nearby(H.u(ctx), {  }, 24, nil) > 1 then
        services.messages.add(ctx:expand_text(services.translate("The motion detector emits a single warning beep.")), "info")
        return true
    end
    return false
    end
    EOC["afs_motion_sensor_audio_warning_low"] = eoc_afs_motion_sensor_audio_warning_low

    EOC["afs_motion_sensor_eoc_end_ping"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "flag_motion_sensor_afs_motion_sensor_ping", 0)
    return true
    end

    EOC["eoc_bio_blade_electric_off"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "bio_blade_electric_on", nil)
    return true
    end

    EOC["eoc_bio_blade_electric_on"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "bio_blade_electric_on", "yes")
    return true
    end

    EOC["eoc_bio_superheater_off"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "bio_superheater_on", nil)
    return true
    end

    EOC["eoc_bio_superheater_on"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "bio_superheater_on", "yes")
    return true
    end

    EOC["EOC_afs_generic_hack_minor_failures"] = function(ctx)
    H.set_var("context", nil, ctx, "failure_eoc", ((function() local _t = { "EOC_afs_generic_hack_minor_failure_alarm", "EOC_afs_generic_hack_minor_failure_hurt" }; return _t[services.random.native_int(1, #_t)] end)()))
    H.run_eoc(H.var_str("context", nil, ctx, "failure_eoc", ""), ctx, nil, nil, nil)
    return true
    end

    COND["EOC_afs_hack_success"] = function(ctx)
        return (services.random.native_int(1, 4) + (H._jm_afs_hack_skill(ctx, 1))) > (ctx:get_number("difficulty") or 0)
    end

    eoc_afs_hack_success = function(ctx)
    if (services.random.native_int(1, 4) + (H._jm_afs_hack_skill(ctx, 1))) > (ctx:get_number("difficulty") or 0) then
        if (H.var_str("actor", H.u(ctx), ctx, "hack_success_eoc", "")) == "" then
            H.set_var("actor", H.u(ctx), ctx, "hack_success_eoc", "EOC_afs_hack_generic_success")
        end
        H.run_eoc(H.var_str("actor", H.u(ctx), ctx, "hack_success_eoc", ""), ctx, nil, nil, nil)
        H.set_var("actor", H.u(ctx), ctx, "hack_minor_failure_eoc", "")
        H.set_var("actor", H.u(ctx), ctx, "hack_critical_fail_eoc", "")
        H.set_var("actor", H.u(ctx), ctx, "hack_success_eoc", "")
        return true
    else
        eoc_afs_hack_failure(H.sub_ctx(ctx))
        H.set_var("actor", H.u(ctx), ctx, "hack_minor_failure_eoc", "")
        H.set_var("actor", H.u(ctx), ctx, "hack_critical_fail_eoc", "")
        H.set_var("actor", H.u(ctx), ctx, "hack_success_eoc", "")
        return false
    end
    end
    EOC["EOC_afs_hack_success"] = eoc_afs_hack_success

    COND["afs_motion_sensor_audio_warning_medium"] = function(ctx)
        return H.mons_nearby(H.u(ctx), {  }, 24, nil) > 5
    end

    eoc_afs_motion_sensor_audio_warning_medium = function(ctx)
    if H.mons_nearby(H.u(ctx), {  }, 24, nil) > 5 then
        services.messages.add(ctx:expand_text(services.translate("The motion detector emits a short series of warning beeps.")), "warning")
        return true
    else
        eoc_afs_motion_sensor_audio_warning_low(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["afs_motion_sensor_audio_warning_medium"] = eoc_afs_motion_sensor_audio_warning_medium

    local function to_tripoint(v)
        if type(v) == "userdata" and v.project_to ~= nil then
            return v
        end
        if type(v) == "string" and services.coords and services.coords.tripoint_abs_ms then
            local x, y, z = v:match("(-?%d+)%s*,%s*(-?%d+)%s*,%s*(-?%d+)")
            if x ~= nil then
                return services.coords.tripoint_abs_ms(tonumber(x), tonumber(y), tonumber(z))
            end
        end
        return nil
    end

    local function extract_afs_hack_args(ctx)
        if type(ctx) == "table" and ctx.get == nil then
            return {
                actor = ctx.actor or ctx.u,
                furn_pos = to_tripoint(ctx.furn_pos),
                difficulty = tonumber(ctx.difficulty),
                t_radius = tonumber(ctx.t_radius),
            }
        end
        local actor = H.u(ctx)
        local raw_pos = (ctx and ctx.get and ctx:get("furn_pos")) or H.get_tripoint_var("context", nil, ctx, "furn_pos")
        local diff = (ctx and ctx.get_number and ctx:get_number("difficulty")) or tonumber(ctx and ctx.get and ctx:get("difficulty"))
        local rad = (ctx and ctx.get_number and ctx:get_number("t_radius")) or tonumber(ctx and ctx.get and ctx:get("t_radius"))
        return {
            actor = actor,
            furn_pos = to_tripoint(raw_pos),
            difficulty = diff,
            t_radius = rad,
        }
    end

    local function can_afs_hack_unlock(p)
        local args = extract_afs_hack_args(p)
        return args.furn_pos ~= nil
            and args.difficulty ~= nil
            and args.t_radius ~= nil
            and args.actor ~= nil
            and H.has_effect(args.actor, "afs_hack_done")
    end

    local function run_afs_hack_unlock(p)
        local args = extract_afs_hack_args(p)
        if args.furn_pos ~= nil
            and args.difficulty ~= nil
            and args.t_radius ~= nil
            and args.actor ~= nil
            and H.has_effect(args.actor, "afs_hack_done")
        then
            local sub = H.ctx_new(args.actor, nil, {
                furn_pos = args.furn_pos,
                difficulty = args.difficulty,
                t_radius = args.t_radius,
            })
            eoc_afs_hack_success(H.sub_ctx(sub))
            return true
        end
        return false
    end

    hooks.define {
        id = "aftershock_exoplanet:cybernetics_hacking.afs_hack_unlock",
        kind = "action",
        params = {
            actor = "character?",
            furn_pos = "tripoint|string?",
            difficulty = "number?",
            t_radius = "number?",
        },
        when = can_afs_hack_unlock,
        run = run_afs_hack_unlock,
    }

    COND["EOC_afs_hack_unlock"] = function(ctx)
        return can_afs_hack_unlock(ctx)
    end

    EOC["EOC_afs_hack_unlock"] = function(ctx)
        return run_afs_hack_unlock(ctx)
    end

    COND["afs_motion_sensor_audio_warning_high"] = function(ctx)
        return H.mons_nearby(H.u(ctx), {  }, 24, nil) > 15
    end

    eoc_afs_motion_sensor_audio_warning_high = function(ctx)
    if H.mons_nearby(H.u(ctx), {  }, 24, nil) > 15 then
        services.messages.add(ctx:expand_text(services.translate("The motion detector whines distressingly!")), "warning")
        return true
    else
        eoc_afs_motion_sensor_audio_warning_medium(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["afs_motion_sensor_audio_warning_high"] = eoc_afs_motion_sensor_audio_warning_high

    EOC["EOC_hack_with_tool"] = function(ctx)
    H.set_item_flag(H.npc(ctx), "ACTIVE_HACK_TOOL", true)
    services.messages.add(ctx:expand_text(services.translate("You connect to the lock controller.")), "neutral")
    do local _g = H.safe_id('activity', "ACT_afs_hack"); if H.u(ctx) and _g then services.activities.assign_timed(H.u(ctx), _g, services.time.duration_from_turns(math.max(1, math.floor((ctx:get_number("t_delay") or 0))))) end end
    H.set_var("actor", H.u(ctx), ctx, "hack_bonus", H._jm_afs_hack_bonus(ctx, ((function() local g = H.safe_id('quality', "HACK"); if not g or not H.npc(ctx) then return 0 end; local r = services.items.quality(H.npc(ctx), g); return (r.ok and r.value) or 0 end)()), H.char_val_extra(H.u(ctx), "focus")))
    eoc_hack_item_power_consume(H.sub_ctx(ctx))
    eoc_hack_bionic_power_consume(H.sub_ctx(ctx))
    do
        local _t = math.max(1, math.floor((ctx:get_number("t_delay") or 0)))
        if services.characters then
            local args = extract_afs_hack_args(ctx)
            hooks.schedule(_t, "aftershock_exoplanet:cybernetics_hacking.afs_hack_unlock", {
                furn_pos = args.furn_pos,
                difficulty = args.difficulty,
                t_radius = args.t_radius,
            }, {
                scope = "character",
                actor = args.actor,
            })
        end
    end
    return true
    end

    COND["afs_motion_sensor_eoc"] = function(ctx)
        return H.char_has_items(H.u(ctx), "afs_motion_sensor_on", 0, 1)
    end

    EOC["afs_motion_sensor_eoc"] = function(ctx)
    if H.char_has_items(H.u(ctx), "afs_motion_sensor_on", 0, 1) then
        eoc_afs_motion_sensor_audio_warning_high(H.sub_ctx(ctx))
        H.set_var("actor", H.u(ctx), ctx, "flag_motion_sensor_afs_motion_sensor_ping", (H.var_num(H.u(ctx), "flag_motion_sensor_afs_motion_sensor_ping")) + (1))
        H.schedule_eoc(2, "eoc:afs_motion_sensor_eoc_end_ping")
        return true
    end
    return false
    end

end
