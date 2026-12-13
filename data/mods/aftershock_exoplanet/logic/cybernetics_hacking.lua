--- Electronic lock hacking and motion sensor hooks for Aftershock: Exoplanet.
local ccb = require("ccb")
local services = ccb.services
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local H = require("logic.shared.helpers")

local function hack_skill_value(actor, mult)
    local comp = H.skill_level(actor, "computer")
    local intl = H.char_stat(actor, "intelligence")
    local bonus = H.var_num(actor, "hack_bonus", 0)
    return (comp + (intl / 3) + bonus) * mult
end

local function hack_time_adjust(actor, base_delay, rate, min_delay)
    local adjusted = base_delay - (rate * hack_skill_value(actor, 1))
    return adjusted < min_delay and min_delay or adjusted
end

local function hack_bonus_value(qual, focus)
    local v = 4 * ((focus - 100) / 100)
    return qual + (v >= 0 and math.floor(v) or math.ceil(v))
end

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

local LOCAL_HACK_CALLBACKS = {
    EOC_afs_generic_hack_critical_fail = "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_critical_fail",
    EOC_afs_generic_hack_minor_failures = "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_minor_failures",
    EOC_afs_generic_hack_minor_failure_alarm = "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_minor_failure_alarm",
    EOC_afs_generic_hack_minor_failure_hurt = "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_minor_failure_hurt",
    EOC_afs_hack_generic_success = "aftershock_exoplanet:cybernetics_hacking.afs_hack_generic_success",
    EOC_hack_cryo_storage_unit_success = "aftershock_exoplanet:cybernetics_hacking.hack_cryo_storage_unit_success",
}

local function dispatch_hack_callback(eoc_name, params)
    if type(eoc_name) ~= "string" or eoc_name == "" then
        return
    end
    local hook_id = LOCAL_HACK_CALLBACKS[eoc_name]
    if hook_id then
        hooks.call(hook_id, params)
        return
    end
    transition.call_eoc(eoc_name, params, { optional = true })
end

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_critical_fail",
    kind = "action",
    params = { actor = "creature?", furn_pos = "tripoint?" },
    run = function(p)
        H.transform_pos_radius(to_tripoint(p.furn_pos), 0, "afs_multi_lockdown")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_minor_failure_alarm",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.msg(H.tr("You set off the devices alarm!"), "bad")
        services.weather.override_light(80, services.time.duration_from_turns(H.rand_int(1, 10)), "")
        H.emit_sound_at(H.creature_pos(p.actor), 15, "alarm", H.tr("Alarm Bleeping"), false)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_minor_failure_hurt",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.msg(H.tr("The device shocks you!"), "bad")
        local dg = H.safe_id("damage_type", "electric")
        if dg and p.actor then
            services.creatures.damage(p.actor, dg, 10, nil)
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_minor_failures",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local choices = {
            "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_minor_failure_alarm",
            "aftershock_exoplanet:cybernetics_hacking.afs_generic_hack_minor_failure_hurt",
        }
        hooks.call(choices[H.rand_int(1, #choices)], { actor = p.actor })
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_hack_failure",
    kind = "action",
    params = { actor = "creature?", difficulty = "number?", furn_pos = "tripoint?" },
    run = function(p)
        H.msg(H.tr("You fail to override the device."), "bad")
        local failure_roll = services.random.native_int(0, 9)
        local minor = H.var_str(p.actor, "hack_minor_failure_eoc", "")
        if minor == "" then
            minor = "EOC_afs_generic_hack_minor_failures"
        end
        local critical = H.var_str(p.actor, "hack_critical_fail_eoc", "")
        if critical == "" then
            critical = "EOC_afs_generic_hack_critical_fail"
        end
        local diff = (p.difficulty or 0) - hack_skill_value(p.actor, 1)
        if failure_roll <= H.clamp_num(diff, 1, 10) then
            dispatch_hack_callback(critical, { actor = p.actor, furn_pos = p.furn_pos })
            failure_roll = 10
        end
        if failure_roll <= H.clamp_num(diff + 3, 1, 10) then
            dispatch_hack_callback(minor, { actor = p.actor, furn_pos = p.furn_pos })
        end
        H.set_var(p.actor, "hack_minor_failure_eoc", "")
        H.set_var(p.actor, "hack_critical_fail_eoc", "")
        H.set_var(p.actor, "hack_success_eoc", "")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_hack_generic_success",
    kind = "action",
    params = { actor = "creature?", furn_pos = "tripoint?", t_radius = "number?" },
    run = function(p)
        H.transform_pos_radius(to_tripoint(p.furn_pos), math.floor(p.t_radius or 0), "afs_multi_unlock")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.hack_cryo_storage_unit_success",
    kind = "action",
    params = { actor = "creature?", furn_pos = "tripoint?", t_radius = "number?" },
    run = function(p)
        local pos = to_tripoint(p.furn_pos)
        H.transform_pos_radius(pos, math.floor(p.t_radius or 0), "afs_open_cryo_storage")
        local gid = H.safe_id("item_group", "farmlab_cryostorage")
        if pos and gid then
            for _ = 1, 2 do
                services.world.spawn_item_group(pos, gid)
            end
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_hack_success",
    kind = "action",
    params = { actor = "creature?", difficulty = "number?", furn_pos = "tripoint?", t_radius = "number?" },
    run = function(p)
        local pos = to_tripoint(p.furn_pos)
        if (services.random.native_int(1, 4) + hack_skill_value(p.actor, 1)) > (p.difficulty or 0) then
            local success = H.var_str(p.actor, "hack_success_eoc", "")
            if success == "" then
                success = "EOC_afs_hack_generic_success"
            end
            dispatch_hack_callback(success, {
                actor = p.actor,
                furn_pos = pos,
                t_radius = p.t_radius,
            })
            H.set_var(p.actor, "hack_minor_failure_eoc", "")
            H.set_var(p.actor, "hack_critical_fail_eoc", "")
            H.set_var(p.actor, "hack_success_eoc", "")
            return true
        else
            hooks.call("aftershock_exoplanet:cybernetics_hacking.afs_hack_failure", {
                actor = p.actor,
                difficulty = p.difficulty,
                furn_pos = pos,
            })
            H.set_var(p.actor, "hack_minor_failure_eoc", "")
            H.set_var(p.actor, "hack_critical_fail_eoc", "")
            H.set_var(p.actor, "hack_success_eoc", "")
            return false
        end
    end,
}

local function can_hack_unlock(p)
    return to_tripoint(p.furn_pos) ~= nil
        and tonumber(p.difficulty) ~= nil
        and tonumber(p.t_radius) ~= nil
        and p.actor ~= nil
        and H.has_effect(p.actor, "afs_hack_done")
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
    when = can_hack_unlock,
    run = function(p)
        if not can_hack_unlock(p) then
            return false
        end
        return hooks.call("aftershock_exoplanet:cybernetics_hacking.afs_hack_success", {
            actor = p.actor,
            furn_pos = to_tripoint(p.furn_pos),
            difficulty = tonumber(p.difficulty),
            t_radius = tonumber(p.t_radius),
        })
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.hack_bionic_power_consume_found_item",
    kind = "action",
    params = { actor = "creature", hack_cost_bionic = "any?", target_item = "item?" },
    run = function(p)
        H.set_bionic_power(p.actor, tonumber(p.hack_cost_bionic) or 0, "-=")
        H.set_item_flag(p.target_item, "ACTIVE_HACK_TOOL", false)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.hack_bionic_power_consume",
    kind = "action",
    params = { actor = "creature?", hack_cost_bionic = "number?" },
    run = function(p)
        local cr = p.actor and services.inventory.carried_items(p.actor)
        for _, item in ipairs((cr and cr.ok and cr.value) or {}) do
            hooks.call("aftershock_exoplanet:cybernetics_hacking.hack_bionic_power_consume_found_item", {
                actor = p.actor,
                target_item = item,
                hack_cost_bionic = p.hack_cost_bionic,
            })
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.hack_item_power_consume_found_item",
    kind = "action",
    params = { actor = "creature", hack_cost = "any?", target_item = "item?" },
    run = function(p)
        H.set_bionic_power(p.target_item, tonumber(p.hack_cost) or 0, "-=")
        H.set_item_flag(p.target_item, "ACTIVE_HACK_TOOL", false)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.hack_item_power_consume",
    kind = "action",
    params = { actor = "creature?", hack_cost = "number?" },
    run = function(p)
        local cr = p.actor and services.inventory.carried_items(p.actor)
        for _, item in ipairs((cr and cr.ok and cr.value) or {}) do
            hooks.call("aftershock_exoplanet:cybernetics_hacking.hack_item_power_consume_found_item", {
                actor = p.actor,
                target_item = item,
                hack_cost = p.hack_cost,
            })
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.hack_with_tool",
    kind = "action",
    params = {
        actor = "creature",
        difficulty = "number?",
        furn_pos = "tripoint?",
        hack_cost = "number?",
        hack_cost_bionic = "number?",
        t_delay = "number?",
        t_radius = "number?",
        target_item = "item?",
    },
    run = function(p)
        H.set_item_flag(p.target_item, "ACTIVE_HACK_TOOL", true)
        H.msg(H.tr("You connect to the lock controller."), "neutral")
        local act_gid = H.safe_id("activity", "ACT_afs_hack")
        local t_delay = math.max(1, math.floor(p.t_delay or 0))
        if p.actor and act_gid then
            services.activities.assign_timed(p.actor, act_gid, services.time.duration_from_turns(t_delay))
        end
        local hack_qual = 0
        local q_gid = H.safe_id("quality", "HACK")
        if q_gid and p.target_item then
            local qr = services.items.quality(p.target_item, q_gid)
            hack_qual = (qr.ok and qr.value) or 0
        end
        H.set_var(p.actor, "hack_bonus", hack_bonus_value(hack_qual, H.char_val_extra(p.actor, "focus")))
        hooks.call("aftershock_exoplanet:cybernetics_hacking.hack_item_power_consume", {
            actor = p.actor,
            hack_cost = p.hack_cost,
        })
        hooks.call("aftershock_exoplanet:cybernetics_hacking.hack_bionic_power_consume", {
            actor = p.actor,
            hack_cost_bionic = p.hack_cost_bionic,
        })
        if services.characters then
            hooks.schedule(t_delay, "aftershock_exoplanet:cybernetics_hacking.afs_hack_unlock", {
                furn_pos = to_tripoint(p.furn_pos),
                difficulty = p.difficulty,
                t_radius = p.t_radius,
            }, {
                scope = "character",
                actor = p.actor,
            })
        end
        return true
    end,
}

local function can_start_lock_hack(p)
    local snap = H.char_snap(p.actor)
    return p.furn_pos ~= nil and p.t_delay ~= nil and p.difficulty ~= nil and p.t_radius ~= nil
        and snap ~= nil and snap.senses ~= nil and snap.senses.can_see ~= false
end

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.start_lock_hack",
    kind = "action",
    params = {
        actor = "creature?",
        difficulty = "number?",
        furn_pos = "tripoint?",
        power_cost_mult = "number?",
        t_delay = "number?",
        t_radius = "number?",
    },
    when = can_start_lock_hack,
    run = function(p)
        if not can_start_lock_hack(p) then
            return false
        end
        local t_delay = hack_time_adjust(p.actor, p.t_delay or 0, 20, 120)
        local mult = math.max(1, p.power_cost_mult or 0)
        local hack_cost = 5 * (t_delay / 600) * mult
        local hack_cost_bionic = 2000000 * (t_delay / 600) * mult
        local hack_qual_gid = H.safe_id("quality", "HACK")
        local matches = {}
        local cr = p.actor and services.inventory.carried_items(p.actor)
        if hack_qual_gid and cr and cr.ok and cr.value then
            for _, item in ipairs(cr.value) do
                local qr = services.items.quality(item, hack_qual_gid)
                if qr.ok and (qr.value or 0) > 0 then
                    matches[#matches + 1] = item
                end
            end
        end
        if #matches == 0 then
            return true
        end
        local chosen = services.inventory.choose(p.actor, matches, H.tr("Select a Hacking tool"))
        if chosen.ok and chosen.value and chosen.value.item then
            hooks.call("aftershock_exoplanet:cybernetics_hacking.hack_with_tool", {
                actor = p.actor,
                target_item = chosen.value.item,
                furn_pos = p.furn_pos,
                t_delay = t_delay,
                difficulty = p.difficulty,
                t_radius = p.t_radius,
                hack_cost = hack_cost,
                hack_cost_bionic = hack_cost_bionic,
            })
        end
        return true
    end,
}

-- Motion sensor hooks

local function has_low_motion_targets(p)
    return H.mons_nearby(p.actor, {}, 24, nil) > 1
end

local function has_active_motion_sensor(p)
    return H.has_items(p.actor, "afs_motion_sensor_on", 0, 1)
end

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_audio_warning_low",
    kind = "action",
    params = { actor = "creature?" },
    when = has_low_motion_targets,
    run = function(p)
        if not has_low_motion_targets(p) then
            return false
        end
        H.msg(H.tr("The motion detector emits a single warning beep."), "info")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_audio_warning_medium",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if H.mons_nearby(p.actor, {}, 24, nil) > 5 then
            H.msg(H.tr("The motion detector emits a short series of warning beeps."), "warning")
            return true
        end
        hooks.call("aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_audio_warning_low", { actor = p.actor })
        return false
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_audio_warning_high",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if H.mons_nearby(p.actor, {}, 24, nil) > 15 then
            H.msg(H.tr("The motion detector whines distressingly!"), "warning")
            return true
        end
        hooks.call("aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_audio_warning_medium", { actor = p.actor })
        return false
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_eoc_end_ping",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.set_var(p.actor, "flag_motion_sensor_afs_motion_sensor_ping", 0)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_eoc",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    when = has_active_motion_sensor,
    run = function(p)
        if not has_active_motion_sensor(p) then
            return false
        end
        hooks.call("aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_audio_warning_high", { actor = p.actor })
        H.adjust_var_num(p.actor, "flag_motion_sensor_afs_motion_sensor_ping", 1, "+=")
        hooks.schedule(2, "aftershock_exoplanet:cybernetics_hacking.afs_motion_sensor_eoc_end_ping", {}, {
            scope = "character",
            actor = p.actor,
        })
        return true
    end,
}
