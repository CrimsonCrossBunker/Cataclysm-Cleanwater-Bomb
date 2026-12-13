local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

return function(core)
-- Inventory & item helpers
function core.has_item(actor, item_id)
    local gid = core.safe_id("item", item_id)
    if not (actor and gid) then
        return false
    end
    local r = services.inventory.has_type(actor, gid)
    return r.ok and r.value == true
end

function core.has_items(actor, item_id, count, charges)
    local gid = core.safe_id("item", item_id)
    if not (actor and gid) then
        return false
    end
    local r = services.inventory.has_items(actor, gid, count, charges)
    return r.ok and r.value == true
end

function core.is_wearing(actor, item_id)
    local gid = core.safe_id("item", item_id)
    if not (actor and gid) then
        return false
    end
    local r = services.inventory.is_wearing(actor, gid)
    return r.ok and r.value == true
end

function core.spawn_item(actor, id_str, cnt, use_group, force_eq, cont_str)
    if not actor then
        return
    end
    local opts = {}
    if force_eq then
        opts.force_equip = true
    end
    if cont_str and cont_str ~= "" then
        local cgid = core.safe_id("item", cont_str)
        if cgid then
            opts.container = cgid
        end
    end
    if use_group then
        local gid = core.safe_id("item_group", id_str)
        if gid then
            for _ = 1, math.max(1, math.floor(cnt or 1)) do
                services.inventory.receive_group(actor, gid, opts)
            end
        end
    else
        local gid = core.safe_id("item", id_str)
        if gid then
            services.inventory.receive_item(actor, gid, math.floor(cnt or 1), opts)
        end
    end
end

function core.receive_item(actor, item_id, count, container_id)
    if not actor then
        return
    end
    local gid = core.safe_id("item", item_id)
    if not gid then
        return
    end
    local opts = nil
    if container_id and container_id ~= "" then
        local cgid = core.safe_id("item", container_id)
        if cgid then
            opts = { container = cgid }
        end
    end
    services.inventory.receive_item(actor, gid, math.floor(count or 1), opts)
end

function core.consume_item(actor, item_id, count, charges)
    local gid = core.safe_id("item", item_id)
    if actor and gid then
        services.inventory.consume_by_type(actor, gid, math.floor(count or 0), math.floor(charges or 0))
    end
end

function core.remove_item(actor, item_id)
    local gid = core.safe_id("item", item_id)
    if actor and gid then
        services.inventory.remove_type(actor, gid)
    end
end

function core.transfer_item(u, npc, item_id, count)
    local gid = core.safe_id("item", item_id)
    if u and npc and gid then
        services.inventory.transfer_by_type(u, npc, gid, math.floor(count or 1))
    end
end

function core.set_item_flag(item, flag, enabled)
    local gid = core.safe_id("json_flag", flag)
    if item and gid then
        services.items.set_flag(item, gid, enabled == true)
    end
end

function core.item_has_flag(item, flag)
    local gid = core.safe_id("json_flag", flag)
    if not (item and gid) then
        return false
    end
    local r = services.items.has_flag(item, gid)
    return r.ok and r.value == true
end

function core.activate_item_action(item, user, action)
    local p = core.creature_pos(user)
    if item and user and p then
        services.items.activate(item, user, action, { target = p })
    end
end

function core.collect_slot_items(actor, slot, recursive)
    local out = {}
    if not actor then
        return out
    end
    local holder = { kind = "character", character = actor, slot = slot }
    local opts = { page_size = 256, recursive = recursive == true }
    local r = services.items.page(holder, opts)
    if not r.ok or not r.value then
        return out
    end
    local page = r.value
    while true do
        for _, entry in ipairs(page.items or {}) do
            out[#out + 1] = entry.handle
        end
        if not page.continuation then
            break
        end
        local nxt = services.items.page(holder, opts, page.continuation)
        if not nxt.ok or not nxt.value then
            break
        end
        page = nxt.value
    end
    return out
end

local function item_matches_crit(snap, crit, item, in_worn, in_wielded)
    if not crit then
        return true
    end
    if crit.id and (not snap.id or snap.id.value ~= crit.id) then
        return false
    end
    if crit.category then
        local cat = type(snap.category) == "table" and snap.category.id or snap.category
        if cat ~= crit.category then
            return false
        end
    end
    if crit.worn_only and not in_worn then
        return false
    end
    if crit.wielded_only and not in_wielded then
        return false
    end
    if crit.flags and item then
        for _, fl in ipairs(crit.flags) do
            if not core.item_has_flag(item, fl) then
                return false
            end
        end
    end
    if crit.excluded_flags and item then
        for _, fl in ipairs(crit.excluded_flags) do
            if core.item_has_flag(item, fl) then
                return false
            end
        end
    end
    return true
end

function core.run_inv_items(actor, mode, title, search_list, on_match, on_empty)
    if not actor then
        if on_empty then
            on_empty()
        end
        return false
    end
    local worn_set = {}
    local wielded_set = {}
    local need_slot_sets = false
    for _, crit in ipairs(search_list or {}) do
        if crit.worn_only or crit.wielded_only then
            need_slot_sets = true
            break
        end
    end
    if need_slot_sets then
        local wr = services.inventory.worn_items(actor)
        for _, w in ipairs((wr and wr.ok and wr.value) or {}) do
            local sn = core.item_snap(w)
            if sn and sn.uid then
                worn_set[sn.uid] = true
            end
        end
        for _, w in ipairs(core.collect_slot_items(actor, "wielded", false)) do
            local sn = core.item_snap(w)
            if sn and sn.uid then
                wielded_set[sn.uid] = true
            end
        end
    end

    local matches = {}
    local carried = services.inventory.carried_items(actor)
    if carried.ok and carried.value then
        for _, item in ipairs(carried.value) do
            local ok_match = (not search_list or #search_list == 0)
            if not ok_match then
                local snap = core.item_snap(item) or {}
                local uid = snap.uid
                local in_worn = uid ~= nil and worn_set[uid] == true
                local in_wielded = uid ~= nil and wielded_set[uid] == true
                for _, crit in ipairs(search_list) do
                    if item_matches_crit(snap, crit, item, in_worn, in_wielded) then
                        if not crit.cond_fn or crit.cond_fn(item, snap) then
                            ok_match = true
                            break
                        end
                    end
                end
            end
            if ok_match then
                matches[#matches + 1] = item
            end
        end
    end

    if #matches == 0 then
        if on_empty then
            on_empty()
        end
        return false
    end

    local picked = {}
    if mode == "all" then
        picked = matches
    elseif mode == "random" then
        picked = { matches[services.random.native_int(1, #matches)] }
    elseif mode == "manual" then
        local r = services.inventory.choose(actor, matches, title)
        if r.ok and r.value and r.value.item then
            picked = { r.value.item }
        end
    elseif mode == "manual_mult" then
        local r = services.inventory.choose_many(actor, matches, title)
        if r.ok and r.value and r.value.items then
            picked = r.value.items
        end
    end

    if #picked == 0 then
        if on_empty then
            on_empty()
        end
        return false
    end

    for _, item in ipairs(picked) do
        on_match(item)
    end
    return true
end

function core.run_map_items(actor, mode, pos, min_r, max_r, title, search_list, on_match)
    local origin = pos or core.creature_pos(actor)
    if not origin then
        return false
    end
    local r = services.items.on_map(origin, math.floor(min_r or 0), math.floor(max_r or 0))
    if not r.ok or not r.value then
        return false
    end
    local matches = {}
    for _, item in ipairs(r.value) do
        local ok_match = (not search_list or #search_list == 0)
        if not ok_match then
            local snap = core.item_snap(item) or {}
            for _, crit in ipairs(search_list) do
                if item_matches_crit(snap, crit, item, false, false) then
                    ok_match = true
                    break
                end
            end
        end
        if ok_match then
            matches[#matches + 1] = item
        end
    end
    local picked = matches
    if mode == "manual" then
        local cr = services.inventory.choose_map(actor, matches, title and { title = title } or nil)
        picked = (cr.ok and cr.value and cr.value.item) and { cr.value.item } or {}
    elseif mode == "manual_mult" then
        local cr = services.inventory.choose_many_map(actor, matches, title and { title = title } or nil)
        picked = (cr.ok and cr.value and cr.value.items) or {}
    elseif mode == "random" and #matches > 0 then
        picked = { matches[services.random.native_int(1, #matches)] }
    end
    for _, item in ipairs(picked) do
        on_match(item)
    end
    return #picked > 0
end

-- World, location, time, weather, UI, missions, text
function core.find_location(actor, om_sel, om_opts, wsel, wopts, adj, z_ovr, base_override)
    local base_pos = base_override or core.creature_pos(actor)
    if not base_pos then
        return nil
    end
    if om_sel ~= nil then
        local resolved_om = om_opts
        if om_opts and om_opts.special_id then
            resolved_om = {}
            for k, v in pairs(om_opts) do
                resolved_om[k] = v
            end
            resolved_om.special = core.safe_id("overmap_special", om_opts.special_id)
            resolved_om.special_id = nil
        end
        local omt = base_pos:project_to("omt")
        local tgt = services.overmap.find_target(omt, om_sel, resolved_om)
        if not tgt then
            return nil
        end
        base_pos = tgt:project_to("ms")
    end
    if wsel ~= nil then
        local wr = services.world.find_location(base_pos, wsel, wopts or {})
        if not (wr.ok and wr.value and wr.value.position) then
            return nil
        end
        base_pos = wr.value.position
    elseif wopts and ((wopts.min_radius and wopts.min_radius > 0) or (wopts.max_radius and wopts.max_radius > 0)
        or wopts.outdoor_only or wopts.passable_only) then
        local wr = services.world.find_location(base_pos, nil, wopts)
        if not (wr.ok and wr.value and wr.value.position) then
            return nil
        end
        base_pos = wr.value.position
    end
    if adj then
        local x = (base_pos.x or 0) + (adj.dx or 0)
        local y = (base_pos.y or 0) + (adj.dy or 0)
        local z = z_ovr and (adj.dz or 0) or ((base_pos.z or 0) + (adj.dz or 0))
        base_pos = services.coords.tripoint_abs_ms(x, y, z)
    end
    return base_pos
end

function core.teleport_actor(actor, pos, opts, avatar_death)
    if not pos then
        return false
    end
    if avatar_death then
        return services.relocation.teleport_deceased_avatar(pos, opts) == true
    end
    if not actor then
        return false
    end
    local cs = core.creature_snap(actor)
    if cs then
        if cs.kind == "character" and (actor.subtype == "avatar" or actor.subtype == "npc") then
            services.relocation.teleport_character(actor, pos, opts)
        else
            services.relocation.teleport_creature(actor, pos, opts)
        end
    else
        services.relocation.teleport_item(actor, pos)
    end
    return true
end

function core.transform_radius(actor, radius, tr_id)
    local pos = core.creature_pos(actor)
    local gid = core.safe_id("terrain_furniture_transform", tr_id)
    if pos and gid then
        services.world.transform_radius(pos, math.floor(radius), gid)
    end
end

function core.transform_pos_radius(pos, radius, tr_id, opts)
    local gid = core.safe_id("terrain_furniture_transform", tr_id)
    if pos and gid then
        services.world.transform_radius(pos, radius, gid, opts)
    end
end

function core.run_mapgen_update(pos, update_ids, om_target, om_special, delay)
    if not pos then
        return
    end
    local omt = pos:project_to("omt")
    if om_target and om_target ~= "" then
        local opts = om_special and { special = core.safe_id("overmap_special", om_special) } or nil
        omt = services.overmap.find_target(omt, om_target, opts)
    end
    if not omt then
        return
    end
    local tile = services.overmap.tile_token(omt)
    if not (tile.ok and tile.value) then
        return
    end
    for _, update_id in ipairs(update_ids) do
        local ug = core.safe_id("update_mapgen", update_id)
        if ug then
            local ur = services.mapgen.update_token(ug)
            if ur.ok and ur.value then
                if delay then
                    services.mapgen.schedule_update(
                        tile.value,
                        ur.value,
                        services.time.duration_from_turns(math.max(1, math.floor(delay)))
                    )
                else
                    services.mapgen.run_update(tile.value, ur.value)
                end
            end
        end
    end
end

function core.emit_sound_at(pos, volume, kind, message, ambient)
    if pos then
        services.sound.emit(pos, volume, kind, message, ambient)
    end
end

function core.spawn_world_item(pos, item_id, count)
    local gid = core.safe_id("item", item_id)
    if pos and gid then
        services.world.spawn_item(pos, gid, count)
    end
end

function core.assign_mission(actor, mission_id)
    local gid = core.safe_id("mission", mission_id)
    if not (actor and gid) then
        return
    end
    local res = services.missions.reserve(gid)
    if res.ok and res.value and res.value.token then
        services.missions.assign(actor, res.value.token)
    end
end

function core.abandon_mission(actor, mission_id)
    if not actor then
        return
    end
    local page = services.missions.active(actor, { limit = 64 })
    for _, m in ipairs((page and page.items) or {}) do
        if m.id and m.id.value == mission_id and m.token then
            services.missions.abandon(actor, m.token)
            break
        end
    end
end

function core.has_mission(actor, mission_id)
    local gid = core.safe_id("mission", mission_id)
    if not (actor and gid) then
        return false
    end
    local r = services.missions.has_active(actor, gid)
    return r.ok and r.value == true
end

function core.weather_id()
    local w = services.weather.current()
    return w and w.weather and w.weather.value or nil
end

function core.weather_val(prop)
    local w = services.weather.current()
    if not w then
        return 0
    end
    if prop == "temperature" then
        return (w.precise and w.precise.temperature and w.precise.temperature:value("kelvin"))
            or (w.temperature and w.temperature:value("kelvin")) or 0
    elseif prop == "windpower" or prop == "wind" then
        return (w.precise and w.precise.wind_speed_mph) or w.wind_speed_mph or 0
    elseif prop == "humidity" then
        return (w.precise and w.precise.humidity) or 0
    elseif prop == "pressure" then
        return (w.precise and w.precise.pressure) or 0
    elseif prop == "precipitation" then
        return (w.precise and w.precise.precipitation_mm_per_hour) or 0
    end
    return 0
end

function core.moon_phase()
    local cal = services.time.calendar()
    local sl = (cal and cal.season_length and cal.season_length.turns) or 7862400
    local moon_dur = (sl / 7862400.0) * (29.530588 * 86400)
    if moon_dur <= 0 then
        return 0
    end
    local tz = (cal and cal.turn_zero and cal.turn_zero.turn) or 0
    local now = services.turn()
    local num_middays = math.floor((now - tz + 43200) / 86400)
    local nearest_mid = num_middays * 86400
    local phase_change = nearest_mid / moon_dur
    return math.floor(phase_change * 8 + 0.5) % 8
end

function core.time_since(point_turns, unit_div)
    if point_turns == nil then
        return -1
    end
    local diff = services.turn() - point_turns
    if unit_div and unit_div ~= 1 then
        return diff / unit_div
    end
    return diff
end

function core.time_until_named(kind, is_since)
    local snap = services.time.snapshot()
    if not snap then
        return 0
    end
    local now = snap.turn or 0
    if kind == "midnight" then
        return is_since and (now % 86400) or (86400 - (now % 86400))
    elseif kind == "noon" then
        local ret = now - ((snap.noon and snap.noon.turn) or 0)
        if not is_since and ret < 0 then
            ret = ret + 86400
        end
        return ret
    end
    local target = nil
    if kind == "sunset" and snap.sunset then
        target = snap.sunset.turn
    elseif kind == "sunrise" and snap.sunrise then
        target = snap.sunrise.turn
    elseif kind == "night_time" and snap.nightfall then
        target = snap.nightfall.turn
    elseif kind == "daylight_time" and snap.daylight then
        target = snap.daylight.turn
    end
    if not target then
        return 0
    end
    local ret = is_since and (now - target) or (target - now)
    if ret < 0 then
        ret = ret + 86400
    end
    return ret
end

function core.rl_dist(a, b)
    if not a or not b or a.z ~= b.z then
        return 999999
    end
    return math.max(math.abs(a.x - b.x), math.abs(a.y - b.y))
end

function core.rand_int(a, b)
    local lo = math.floor(a or 0)
    local hi = math.floor(b or 0)
    if lo > hi then
        lo, hi = hi, lo
    end
    return services.random.native_int(lo, hi)
end

function core.npc_mood_read(actor, field)
    local ns = core.npc_snap(actor)
    if not ns or not ns.opinion then
        return 0
    end
    return ns.opinion[field] or 0
end

function core.npc_mood_write(actor, field, val, op)
    if not actor then
        return
    end
    local cur = core.npc_mood_read(actor, field)
    local nxt = core.apply_op(cur, val, op)
    services.npcs.modify_opinion(actor, { [field] = math.floor(nxt - cur + 0.5) })
end

function core.npc_opinion(npc, field)
    local s = core.npc_snap(npc)
    if not s or not s.opinion then
        return 0
    end
    return s.opinion[field] or 0
end

function core.faction_rep(faction_id, field)
    local gid = core.safe_id("faction", faction_id)
    local r = gid and services.factions.get(gid)
    return (r and r.ok and r.value and r.value.reputation and r.value.reputation[field]) or 0
end

function core.adjust_faction_rep(faction_id, field, val, op)
    local gid = core.safe_id("faction", faction_id)
    if not gid then
        return
    end
    local r = services.factions.get(gid)
    local cur = (r.ok and r.value and r.value.reputation and r.value.reputation[field]) or 0
    local nxt = core.apply_op(cur, val, op)
    services.factions.set_reputation(gid, { [field] = math.floor(nxt + 0.5) })
end

function core.expand_text(text, actor, target, vars)
    if type(text) ~= "string" then
        return ""
    end
    local resolved_actor = actor or services.characters.avatar()
    if resolved_actor then
        local ok, res = pcall(services.text.expand_for, text, resolved_actor, target, nil, vars or {}, true)
        if ok and res and res.ok and res.value ~= nil then
            return res.value
        end
    end
    local out = string.gsub(text, "<context_val:([^>]+)>", function(k)
        local v = vars and vars[k]
        return v == nil and "" or tostring(v)
    end)
    out = string.gsub(out, "<global_val:([^>]+)>", function(k)
        local r = services.variables.get_global(k)
        if r and r.ok and r.value and r.value.exists and r.value.value ~= nil then
            return tostring(r.value.value)
        end
        return ""
    end)
    return out
end

function core.msg(text, kind, actor, target, vars)
    services.messages.add(core.expand_text(services.translate(text), actor, target, vars), kind or "neutral")
end

function core.notice(text, actor, target, vars)
    ccb.presentation.notice(core.expand_text(services.translate(text), actor, target, vars))
end

function core.run_choice_menu(title, specs, actor, target, extra_params, opts)
    local choices = {}
    local targets = {}
    local base_params = { actor = actor, target = target }
    if extra_params then
        for k, v in pairs(extra_params) do
            base_params[k] = v
        end
    end
    for _, spec in ipairs(specs) do
        local enabled = true
        if spec.query_id then
            enabled = hooks.query(spec.query_id, base_params) == true
        end
        if enabled or spec.show_disabled then
            local key = tostring(spec.index)
            choices[#choices + 1] = {
                id = key,
                label = core.expand_text(services.translate(spec.label), actor, target, extra_params),
                description = spec.description
                    and core.expand_text(services.translate(spec.description), actor, target, extra_params)
                    or nil,
                enabled = enabled,
                hotkey = spec.hotkey,
            }
            targets[key] = spec.action_id or false
        end
    end
    if #choices == 0 then
        return nil
    end
    local chosen = services.interaction.choose(choices, {
        title = core.expand_text(services.translate(title), actor, target, extra_params),
        allow_cancel = opts and opts.allow_cancel or false,
    })
    local picked_id = chosen and chosen.accepted and chosen.id or nil
    local target_hook = picked_id and targets[picked_id] or nil
    if type(target_hook) == "string" and target_hook ~= "" then
        hooks.call(target_hook, base_params)
    end
    return target_hook
end

function core.weighted_pick(entries)
    local weights = {}
    for i = 1, #entries do
        weights[i] = entries[i].weight or entries[i][2] or 1
    end
    local idx = services.random.weighted_index(weights)
    return entries[idx]
end

function core.schedule(turns, hook_id, params)
    local t = math.max(1, math.floor(turns))
    local actor = params and params.actor or nil
    return hooks.schedule(t, hook_id, params or {}, actor and { scope = "character", actor = actor } or { scope = "world" })
end
end
