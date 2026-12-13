-- Character stats, needs, variables, inventory, and bionics helpers for MindOverMatter.

local ccb = require("ccb")
local services = ccb.services

local M = {}

function M.attach(H)
    function H.vitamin(actor, vit_id)
        local gid = H.safe_id("vitamin", vit_id)
        if not (actor and gid) then
            return 0
        end
        local r = services.needs.get_vitamin(actor, gid)
        return (r.ok and r.value) or 0
    end

    function H.adjust_vitamin(actor, vit_id, val, op)
        local gid = H.safe_id("vitamin", vit_id)
        if not (actor and gid) then
            return
        end
        local r = services.needs.get_vitamin(actor, gid)
        local cur = (r.ok and r.value) or 0
        services.needs.set_vitamin(actor, gid, math.floor(H.apply_op(cur, val, op) + 0.5))
    end

    function H.adjust_calories(actor, val, op, ignore_weariness)
        if not actor then
            return
        end
        if op == "=" then
            services.needs.set_calories(actor, math.floor(val + 0.5))
            return
        end
        local delta
        if op == "+=" then
            delta = val
        elseif op == "-=" then
            delta = -val
        else
            local snap = H.char_snap(actor)
            local cur = (snap and snap.needs and snap.needs.stored_kcal) or 0
            delta = (op == "*=") and (cur * val - cur) or (cur / val - cur)
        end
        services.needs.modify_calories(actor, math.floor(delta + 0.5), ignore_weariness == true)
    end

    function H.char_stat(actor, field)
        local s = H.char_snap(actor)
        return (s and s.stats and s.stats[field]) or 0
    end

    function H.char_need(actor, field)
        local s = H.char_snap(actor)
        return (s and s.needs and s.needs[field]) or 0
    end

    function H.char_pain(actor)
        local s = H.char_snap(actor)
        return (s and s.creature and s.creature.pain) or 0
    end

    function H.char_health(actor)
        if not actor then
            return 0
        end
        local r = services.needs.get(actor)
        return (r.ok and r.value and r.value.lifestyle) or 0
    end

    function H.set_char_health(actor, val, op)
        if not actor then
            return
        end
        local cur = H.char_health(actor)
        local nxt = H.apply_op(cur, val, op)
        services.needs.modify_health(actor, { lifestyle = math.floor(nxt - cur + 0.5) })
    end

    function H.char_mana(actor, which)
        if not actor then
            return 0
        end
        local r = services.spells.mana(actor)
        return (r.ok and r.value and r.value[which]) or 0
    end

    function H.char_hp(actor, bp, is_max)
        if not actor then
            return 0
        end
        local cs = H.creature_snap(actor)
        if cs and cs.kind == "monster" then
            return is_max and (cs.hp_max or 0) or (cs.hp or 0)
        end
        if bp == "ALL" or bp == "ALL_MAJOR" or bp == "ALL_MINOR" then
            if is_max then
                local s = H.char_snap(actor)
                local sum = 0
                for _, p in ipairs((s and s.body_parts) or {}) do
                    if bp == "ALL" or (bp == "ALL_MAJOR" and p.is_main) or (bp == "ALL_MINOR" and not p.is_main) then
                        sum = sum + (p.hp_max or 0)
                    end
                end
                return sum
            end
            local r = services.characters.hp_group(actor, bp)
            return (r.ok and r.value) or 0
        end
        local gid = H.safe_id("body_part", bp)
        if not gid then
            return 0
        end
        local r = is_max and services.characters.hp_max(actor, gid) or services.characters.hp(actor, gid)
        return (r.ok and r.value) or 0
    end

    function H.set_char_hp(actor, bp, val, op)
        if not actor then
            return
        end
        local cs = H.creature_snap(actor)
        if cs and cs.kind == "monster" then
            local cur = cs.hp or 0
            services.monsters.set_hp(actor, math.floor(H.apply_op(cur, val, op) + 0.5))
            return
        end
        if bp == "ALL" or bp == "ALL_MAJOR" or bp == "ALL_MINOR" then
            if op == "=" then
                services.characters.set_hp_group(actor, bp, math.floor(val + 0.5))
                return
            end
            local s = H.char_snap(actor)
            for _, p in ipairs((s and s.body_parts) or {}) do
                if p.id and (bp == "ALL" or (bp == "ALL_MAJOR" and p.is_main) or (bp == "ALL_MINOR" and not p.is_main)) then
                    local nxt = H.apply_op(p.hp or 0, val, op)
                    services.characters.set_hp(actor, p.id, math.floor(nxt + 0.5), true)
                end
            end
            return
        end
        local gid = H.safe_id("body_part", bp)
        if not gid then
            return
        end
        local cur = H.char_hp(actor, bp, false)
        services.characters.set_hp(actor, gid, math.floor(H.apply_op(cur, val, op) + 0.5), true)
    end

    function H.char_val_extra(actor, aspect)
        if not actor then
            return 0
        end
        local s = H.char_snap(actor)
        if s then
            if aspect == "fine_detail_vision_mod" then return s.senses and s.senses.fine_detail_vision_modifier or 0 end
            if aspect == "activity_level" then return s.activity and s.activity.level_index or 0 end
            if aspect == "morale" then return s.needs and s.needs.morale or 0 end
            if aspect == "focus" then return s.needs and s.needs.focus or 0 end
            if aspect == "instant_thirst" then return s.needs and (s.needs.instant_thirst or s.needs.thirst) or 0 end
            if aspect == "exp" then return s.progression and s.progression.kill_xp or 0 end
            if aspect == "sleep_deprivation" or aspect == "stim" or aspect == "pkill" then
                local nr = services.needs.get(actor)
                local key = (aspect == "stim") and "stimulant" or ((aspect == "pkill") and "painkiller" or "sleep_deprivation")
                return (nr.ok and nr.value and nr.value[key]) or 0
            end
        end
        local cs = H.creature_snap(actor)
        if cs then
            if aspect == "size" then
                local sz = { tiny = 1, small = 2, medium = 3, large = 4, huge = 5 }
                return sz[cs.size] or 3
            end
            if aspect == "difficulty" then return cs.difficulty or 0 end
            if aspect == "anger" then return cs.anger or 0 end
            if aspect == "morale" then return cs.morale or 0 end
        end
        return 0
    end

    function H.set_char_val_extra(actor, aspect, val, op)
        if not actor then
            return
        end
        if aspect == "rad" or aspect == "stim" or aspect == "pkill" or aspect == "sleep_deprivation"
           or aspect == "sleepiness" or aspect == "thirst" or aspect == "instant_thirst"
           or aspect == "focus" or aspect == "stamina" then
            local nr = services.needs.get(actor)
            local nkey = (aspect == "rad") and "radiation"
                or ((aspect == "stim") and "stimulant"
                or ((aspect == "pkill") and "painkiller"
                or ((aspect == "instant_thirst") and "thirst" or aspect)))
            local cur = (nr.ok and nr.value and nr.value[nkey]) or 0
            services.needs.set(actor, { [nkey] = math.floor(H.apply_op(cur, val, op) + 0.5) })
            return
        end
        if aspect == "anger" or aspect == "morale" then
            local cs = H.creature_snap(actor)
            if cs and cs.kind == "monster" then
                local cur = cs[aspect] or 0
                services.monsters.set_disposition(actor, { [aspect] = math.floor(H.apply_op(cur, val, op) + 0.5) })
            end
        end
    end

    function H.var_num(actor, key)
        if not actor then
            return 0
        end
        local r = services.variables.get_number(actor, key)
        if r.ok and r.value and r.value.exists and r.value.value ~= nil then
            return r.value.value
        end
        return 0
    end

    function H.var_str(actor, key, default_val)
        if not actor then
            return default_val or ""
        end
        local r = services.variables.get_string(actor, key)
        if r.ok and r.value and r.value.exists and r.value.value ~= nil then
            return r.value.value
        end
        return default_val or ""
    end

    function H.var_exists(actor, key)
        if not actor then
            return false
        end
        local r = services.variables.get(actor, key)
        return r.ok and r.value and r.value.exists == true
    end

    function H.get_tripoint(actor, key)
        if not actor then
            return nil
        end
        local r = services.variables.get_tripoint(actor, key)
        if r.ok and r.value and r.value.exists then
            return r.value.value
        end
        return nil
    end

    function H.set_var(actor, key, val)
        if actor then
            services.variables.set(actor, key, val)
        end
    end

    function H.global_num(key)
        local r = services.variables.get_global_number(key)
        if r.ok and r.value and r.value.exists and r.value.value ~= nil then
            return r.value.value
        end
        return 0
    end

    function H.global_str(key, default_val)
        local r = services.variables.get_global_string(key)
        if r.ok and r.value and r.value.exists and r.value.value ~= nil then
            return r.value.value
        end
        return default_val or ""
    end

    function H.global_exists(key)
        local r = services.variables.get_global(key)
        return r.ok and r.value and r.value.exists == true
    end

    function H.get_global_tripoint(key)
        local r = services.variables.get_global_tripoint(key)
        if r.ok and r.value and r.value.exists then
            return r.value.value
        end
        return nil
    end

    function H.set_global(key, val)
        services.variables.set_global(key, val)
    end

    function H.has_flag(actor, flag_id)
        local gid = H.safe_id("json_flag", flag_id)
        if not (actor and gid) then
            return false
        end
        local r = services.characters.has_flag(actor, gid)
        return r.ok and r.value == true
    end

    function H.has_worn_flag(actor, flag_id)
        local gid = H.safe_id("json_flag", flag_id)
        if not (actor and gid) then
            return false
        end
        local r = services.inventory.has_worn_flag(actor, gid)
        return r.ok and r.value == true
    end

    function H.wielded_has_flag(actor, flag_id)
        local gid = H.safe_id("json_flag", flag_id)
        if not (actor and gid) then
            return false
        end
        local r = services.inventory.wielded_matches(actor, gid)
        return r.ok and r.value == true
    end

    function H.has_item(actor, item_id)
        local gid = H.safe_id("item", item_id)
        if not (actor and gid) then
            return false
        end
        local r = services.inventory.has_type(actor, gid)
        return r.ok and r.value == true
    end

    function H.has_items(actor, item_id, count, charges)
        local gid = H.safe_id("item", item_id)
        if not (actor and gid) then
            return false
        end
        local r = services.inventory.has_items(actor, gid, count, charges)
        return r.ok and r.value == true
    end

    function H.spawn_item(actor, id_str, cnt, use_group, force_eq, cont_str)
        if not actor then
            return
        end
        local opts = {}
        if force_eq then
            opts.force_equip = true
        end
        if cont_str and cont_str ~= "" then
            local cgid = H.safe_id("item", cont_str)
            if cgid then
                opts.container = cgid
            end
        end
        if use_group then
            local gid = H.safe_id("item_group", id_str)
            if gid then
                for _ = 1, math.max(1, math.floor(cnt or 1)) do
                    services.inventory.receive_group(actor, gid, opts)
                end
            end
        else
            local gid = H.safe_id("item", id_str)
            if gid then
                services.inventory.receive_item(actor, gid, math.floor(cnt or 1), opts)
            end
        end
    end

    function H.consume_item(actor, item_id, count, charges)
        local gid = H.safe_id("item", item_id)
        if actor and gid then
            services.inventory.consume_by_type(actor, gid, math.floor(count or 0), math.floor(charges or 0))
        end
    end

    function H.remove_item(actor, item_id)
        local gid = H.safe_id("item", item_id)
        if actor and gid then
            services.inventory.remove_type(actor, gid)
        end
    end

    function H.item_has_flag(item_handle, flag_id)
        local gid = H.safe_id("json_flag", flag_id)
        if not (item_handle and gid) then
            return false
        end
        local r = services.items.has_flag(item_handle, gid)
        return r.ok and r.value == true
    end

    function H.set_item_flag(item_handle, flag_id, enabled)
        local gid = H.safe_id("json_flag", flag_id)
        if item_handle and gid then
            services.items.set_flag(item_handle, gid, enabled)
        end
    end

    function H.activate_item(item_handle, user, method)
        local p = H.creature_pos(user)
        if item_handle and user and p then
            services.items.activate(item_handle, user, method, { target = p })
        end
    end

    function H.has_bionic(actor, bid)
        if not actor then
            return false
        end
        if bid == "ANY" then
            local s = services.bionics.summary(actor)
            return s.ok and s.value and (s.value.installed_count or 0) > 0
        end
        local gid = H.safe_id("bionic", bid)
        if not gid then
            return false
        end
        local r = services.bionics.has(actor, gid)
        return r.ok and r.value == true
    end

    function H.bionic_power(target, which)
        if not target then
            return 0
        end
        if target.kind == "item" then
            local snap = H.item_snap(target)
            local res = snap and snap.resources
            if not res then
                return 0
            end
            local cur = res.ammo_remaining or 0
            local mx = cur + (res.ammo_capacity_remaining or 0)
            if which == "power" then return cur end
            if which == "power_max" then return mx end
            return mx == 0 and 0 or (cur * 100.0 / mx)
        end
        local r = services.bionics.summary(target)
        if not r.ok or not r.value then
            return 0
        end
        local cur = (r.value.power and r.value.power:value("millijoule")) or 0
        local mx = (r.value.maximum_power and r.value.maximum_power:value("millijoule")) or 0
        if which == "power" then return cur end
        if which == "power_max" then return mx end
        return mx == 0 and 0 or (cur * 100.0 / mx)
    end

    function H.set_bionic_power(target, val, op)
        if not target then
            return
        end
        if target.kind == "item" then
            local cur = H.bionic_power(target, "power")
            local nxt = H.apply_op(cur, val, op)
            local delta = math.floor(nxt + 0.5) - cur
            if delta ~= 0 then
                services.items.modify_battery_charges(target, delta)
            end
            return
        end
        local cur = H.bionic_power(target, "power")
        local nxt = H.apply_op(cur, val, op)
        services.bionics.set_power(target, services.units.new("energy", math.floor(nxt + 0.5), "millijoule"))
    end
end

return M
