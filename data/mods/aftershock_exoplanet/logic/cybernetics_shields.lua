--- Energy shields, jetpacks, cryosuit UI, shock mine, and bionic blade hooks.
local ccb = require("ccb")
local services = ccb.services
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")

local function setup_shield_item(actor, target_item, shield_uid, shield_max_hp, shield_regen, is_bionic)
    local max_hp = shield_max_hp or 0
    local init_hp = max_hp * 0.1
    H.set_var(target_item, "shield_uid", shield_uid or 0)
    H.set_var(target_item, "shield_is_bionic", is_bionic and 1 or 0)
    H.set_var(target_item, "shield_turn", 0)
    H.set_var(target_item, "ENERGY_SHIELD_HP", init_hp)
    H.set_var(target_item, "ENERGY_SHIELD_MAX_HP", max_hp)
    H.set_var(target_item, "SHIELD_REGEN", shield_regen or 0)
    H.set_var(target_item, "SHIELD_REGEN_RATE", H.global_num("shield_regen_rate", 0))
    local cur_hp = H.var_num(target_item, "ENERGY_SHIELD_HP", 0)
    local stored_max = H.var_num(target_item, "ENERGY_SHIELD_MAX_HP", 0)
    H.set_var(actor, "shield_ratio", stored_max ~= 0 and (cur_hp / stored_max) or 0)
end

local function item_matches_id_and_ammo(actor, item, target_id)
    local snap = H.item_snap(item)
    if not snap or not snap.id or snap.id.value ~= target_id then
        return false
    end
    local r = services.items.has_ammo(item, actor)
    return r.ok and r.value == true
end

local function items_of_id(actor, target_id)
    local out = {}
    local cr = actor and services.inventory.carried_items(actor)
    for _, item in ipairs((cr and cr.ok and cr.value) or {}) do
        local snap = H.item_snap(item)
        if snap and snap.id and snap.id.value == target_id then
            out[#out + 1] = item
        end
    end
    return out
end

-- Jetpack movement handlers

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.jetpack_run_active_2",
    kind = "action",
    params = { actor = "creature", target_item = "item?" },
    run = function(p)
        H.transform_item(p.target_item, "afs_jetpack_active", { active = true })
        H.msg(H.tr("You start using the rocket pack to boost your running speed."), "neutral")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.jetpack_run_deactivate_2",
    kind = "action",
    params = { actor = "creature", target_item = "item?" },
    run = function(p)
        H.transform_item(p.target_item, "afs_jetpack")
        return true
    end,
}

local function is_jetpack_run(p)
    return H.has_worn_flag(p.actor, "JETPACK") and p.movement_mode == "run"
end

local function is_jetpack_not_run(p)
    return H.has_worn_flag(p.actor, "JETPACK") and p.movement_mode ~= "run"
end

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.jetpack_run_active",
    kind = "action",
    params = { actor = "creature?", movement_mode = "any?" },
    when = is_jetpack_run,
    run = function(p)
        if not is_jetpack_run(p) then
            return false
        end
        local wr = services.inventory.worn_items(p.actor)
        for _, item in ipairs((wr.ok and wr.value) or {}) do
            if item_matches_id_and_ammo(p.actor, item, "afs_jetpack") then
                hooks.call("aftershock_exoplanet:cybernetics_hacking.jetpack_run_active_2", {
                    actor = p.actor,
                    target_item = item,
                })
            end
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.jetpack_run_deactivate",
    kind = "action",
    params = { actor = "creature?", movement_mode = "any?" },
    when = is_jetpack_not_run,
    run = function(p)
        if not is_jetpack_not_run(p) then
            return false
        end
        local wr = services.inventory.worn_items(p.actor)
        for _, item in ipairs((wr.ok and wr.value) or {}) do
            if item_matches_id_and_ammo(p.actor, item, "afs_jetpack_active") then
                hooks.call("aftershock_exoplanet:cybernetics_hacking.jetpack_run_deactivate_2", {
                    actor = p.actor,
                    target_item = item,
                })
            end
        end
        return true
    end,
}

-- Shock mine control timer

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.shock_mine_control",
    kind = "action",
    params = { actor = "creature?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if not p.actor then
            return false
        end
        if H.var_exists(p.actor, "death_timer") then
            local timer = H.var_num_opt(p.actor, "death_timer")
            if timer ~= nil and (services.turn() - timer) > 28800 then
                if p.actor.subtype == "monster" then
                    services.monsters.die(p.actor)
                else
                    services.characters.die(p.actor)
                end
            end
        else
            H.set_var(p.actor, "death_timer", services.turn())
        end
        return true
    end,
}

-- Energy shield hooks

local function matches_shield_gen_uid(p)
    return (tonumber(p.shield_uid) or 0) == H.var_num(p.target_item, "shield_gen_uid", 0)
end

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_actually_do_shield",
    kind = "action",
    params = { actor = "creature", shield_uid = "any?", target_item = "item?" },
    when = matches_shield_gen_uid,
    run = function(p)
        if not matches_shield_gen_uid(p) then
            return false
        end
        H.set_var(p.actor, "proceed_shield", 1)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_do_shield",
    kind = "action",
    params = { actor = "creature?", target_item = "item?" },
    run = function(p)
        H.set_var(p.actor, "proceed_shield", 0)
        local shield_uid = H.var_num(p.target_item, "shield_uid", 0)
        local cur_hp = H.var_num(p.target_item, "ENERGY_SHIELD_HP", 0)
        local max_hp = H.var_num(p.target_item, "ENERGY_SHIELD_MAX_HP", 0)
        H.set_var(p.actor, "shield_ratio", max_hp ~= 0 and ((cur_hp / max_hp) * 100) or 0)
        if H.var_num(p.target_item, "shield_is_bionic", 0) == 1 and H.char_has_flag(p.actor, "BIO_SHIELD_ACTIVE") then
            H.set_var(p.actor, "proceed_shield", 1)
        elseif p.actor then
            local wr = services.inventory.worn_items(p.actor)
            for _, item in ipairs((wr.ok and wr.value) or {}) do
                hooks.call("aftershock_exoplanet:cybernetics_hacking.afs_actually_do_shield", {
                    actor = p.actor,
                    target_item = item,
                    shield_uid = shield_uid,
                })
            end
        end
        if H.var_num(p.actor, "proceed_shield", 0) == 1 then
            H.adjust_var_num(p.target_item, "shield_turn", 1, "+=")
            local regen = H.var_num(p.target_item, "SHIELD_REGEN", 0)
            local rate = H.var_num(p.target_item, "SHIELD_REGEN_RATE", 0)
            local turn_count = H.var_num(p.target_item, "shield_turn", 0)
            if regen ~= 0 and rate ~= 0 and (turn_count / rate) > 1 then
                H.set_var(p.target_item, "shield_turn", 0)
                local next_hp = math.min(max_hp, cur_hp + regen)
                H.set_var(p.target_item, "ENERGY_SHIELD_HP", next_hp)
            end
        else
            H.remove_item(p.actor, "afs_energy_shield")
            H.set_var(p.actor, "shield_ratio", -1)
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.bio_shield_setup",
    kind = "action",
    params = {
        actor = "creature",
        shield_max_hp = "number?",
        shield_regen = "number?",
        shield_uid = "any?",
        target_item = "item?",
    },
    run = function(p)
        setup_shield_item(p.actor, p.target_item, p.shield_uid, p.shield_max_hp, p.shield_regen, true)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.shield_setup",
    kind = "action",
    params = {
        actor = "creature",
        shield_max_hp = "number?",
        shield_regen = "number?",
        shield_uid = "any?",
        target_item = "item?",
    },
    run = function(p)
        setup_shield_item(p.actor, p.target_item, p.shield_uid, p.shield_max_hp, p.shield_regen, false)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.bio_start_shield",
    kind = "action",
    params = {
        actor = "creature?",
        failure_message = "any?",
        shield_max_hp = "number?",
        shield_regen = "number?",
        shield_regen_rate = "number?",
        success_message = "any?",
    },
    run = function(p)
        if not H.has_worn_flag(p.actor, "ENERGY_SHIELD") then
            H.cast_spell(p.actor, "spawn_shield", { hit_self = true })
            H.msg(tostring(p.success_message or ""), "neutral")
            local shield_uid = services.random.native_int(0, 1200)
            H.set_var(p.actor, "shield_gen_uid", shield_uid)
            H.set_var(p.actor, "shield_power_ratio", H.bionic_power(p.actor, "power_percentage"))
            for _, item in ipairs(items_of_id(p.actor, "afs_energy_shield")) do
                hooks.call("aftershock_exoplanet:cybernetics_hacking.bio_shield_setup", {
                    actor = p.actor,
                    target_item = item,
                    shield_uid = shield_uid,
                    shield_max_hp = p.shield_max_hp,
                    shield_regen = p.shield_regen,
                })
            end
        else
            H.msg(tostring(p.failure_message or ""), "neutral")
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.bio_stop_shield",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.remove_item(p.actor, "afs_energy_shield")
        H.set_var(p.actor, "shield_ratio", -1)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.bio_update_ui",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        H.set_var(p.actor, "shield_power_ratio", H.bionic_power(p.actor, "power_percentage"))
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.start_shield",
    kind = "action",
    params = {
        actor = "creature?",
        failure_message = "any?",
        shield_max_hp = "number?",
        shield_regen = "number?",
        shield_regen_rate = "number?",
        success_message = "any?",
        target = "creature?",
        target_item = "item?",
        transform_target = "any?",
        turn_cost = "number?",
    },
    run = function(p)
        local has_ammo = p.target_item ~= nil and p.actor ~= nil
            and services.items.has_ammo(p.target_item, p.actor).value == true
        if not H.has_worn_flag(p.actor, "ENERGY_SHIELD") and has_ammo then
            services.characters.adjust(p.actor, { moves = -math.floor((p.turn_cost or 0) * 100) })
            H.cast_spell(p.actor, "spawn_shield", { hit_self = true })
            H.msg(tostring(p.success_message or ""), "neutral")
            H.transform_item(p.target_item, tostring(p.transform_target or ""), { active = true })
            local shield_uid = services.random.native_int(0, 1200)
            H.set_var(p.target_item, "shield_gen_uid", shield_uid)
            for _, item in ipairs(items_of_id(p.actor, "afs_energy_shield")) do
                hooks.call("aftershock_exoplanet:cybernetics_hacking.shield_setup", {
                    actor = p.actor,
                    target_item = item,
                    shield_uid = shield_uid,
                    shield_max_hp = p.shield_max_hp,
                    shield_regen = p.shield_regen,
                })
            end
        else
            H.msg(tostring(p.failure_message or ""), "neutral")
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.stop_shield",
    kind = "action",
    params = { actor = "creature?", target_item = "item?", transform_target = "any?" },
    run = function(p)
        H.transform_item(p.target_item, tostring(p.transform_target or ""))
        H.remove_item(p.actor, "afs_energy_shield")
        H.set_var(p.actor, "shield_ratio", -1)
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.afs_drop_update_power",
    kind = "action",
    params = { actor = "creature", target_item = "item?" },
    run = function(p)
        H.set_var(p.actor, "shield_power_ratio", H.bionic_power(p.target_item, "power_percentage"))
        return true
    end,
}

local function should_update_dropped_shield_gen(p)
    return p.activity == "ACT_DROP" and H.var_num(p.actor, "shield_power_ratio", 0) >= 0
end

local function is_energy_shield_item(p)
    return p.itype == "afs_energy_shield"
end

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.check_drop_shield_gen",
    kind = "action",
    params = { activity = "any?", actor = "creature?" },
    when = should_update_dropped_shield_gen,
    run = function(p)
        if not should_update_dropped_shield_gen(p) then
            return false
        end
        H.set_var(p.actor, "shield_power_ratio", -1)
        local wr = services.inventory.worn_items(p.actor)
        for _, item in ipairs((wr.ok and wr.value) or {}) do
            hooks.call("aftershock_exoplanet:cybernetics_hacking.afs_drop_update_power", {
                actor = p.actor,
                target_item = item,
            })
        end
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.detonate_shield",
    kind = "action",
    params = { actor = "creature?", itype = "any?" },
    when = is_energy_shield_item,
    run = function(p)
        if not is_energy_shield_item(p) then
            return false
        end
        H.set_var(p.actor, "shield_ratio", -1)
        if p.actor then
            services.characters.emit(p.actor, "heavy_rad_glimmer", 2)
        end
        H.msg(H.tr("The shield blasts you with radiation as it dissipates."), "bad")
        return true
    end,
}

hooks.define {
    id = "aftershock_exoplanet:cybernetics_hacking.update_ui",
    kind = "action",
    params = { actor = "creature", target_item = "item?" },
    run = function(p)
        H.set_var(p.actor, "cryosuit_power", H.bionic_power(p.target_item, "power_percentage"))
        local power = H.var_num(p.actor, "cryosuit_power", 0)
        if power < 5 and power > 0 and not H.has_effect(p.actor, "afs_cryosuit_warning") then
            if H.has_effect(p.actor, "sleep") then
                H.remove_effect(p.actor, "sleep")
            end
            local warn = H.tr("Your cryosuit sounds a critical power warning!")
            H.notice(warn)
            services.activities.offer_interruption(warn)
            H.add_effect(p.actor, "afs_cryosuit_warning", 900)
        elseif power < 15 and not H.has_effect(p.actor, "afs_cryosuit_warning") then
            if H.has_effect(p.actor, "sleep") then
                H.remove_effect(p.actor, "sleep")
            end
            local warn = H.tr("Your cryosuit sounds a low power warning!")
            H.notice(warn)
            services.activities.offer_interruption(warn)
            H.add_effect(p.actor, "afs_cryosuit_warning", 2700)
        end
        return true
    end,
}

-- Bionic blade toggle flags

local BIONIC_FLAG_HOOKS = {
    { id = "aftershock_exoplanet:cybernetics_hacking.bio_blade_electric_off", key = "bio_blade_electric_on", val = nil },
    { id = "aftershock_exoplanet:cybernetics_hacking.bio_blade_electric_on", key = "bio_blade_electric_on", val = "yes" },
    { id = "aftershock_exoplanet:cybernetics_hacking.bio_superheater_off", key = "bio_superheater_on", val = nil },
    { id = "aftershock_exoplanet:cybernetics_hacking.bio_superheater_on", key = "bio_superheater_on", val = "yes" },
}

for _, spec in ipairs(BIONIC_FLAG_HOOKS) do
    hooks.define {
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            H.set_var(p.actor, spec.key, spec.val)
            return true
        end,
    }
end
