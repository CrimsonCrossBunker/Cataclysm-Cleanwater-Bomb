local ccb = require("ccb")
local services = ccb.services

--- Inventory, NPC, faction, and world helpers extending dialogue.shared_helpers.
return function(M, clamp_int, apply_op, ok_bool, ok_val)

-- Inventory and trade

function M.has_item(actor, item_id)
    local gid = actor and M.safe_id("item", item_id)
    return ok_bool(gid and services.inventory.has_type(actor, gid))
end

function M.has_items(actor, item_id, count, charges)
    local gid = actor and M.safe_id("item", item_id)
    return ok_bool(gid and services.inventory.has_items(actor, gid, count, charges))
end

local function build_sum_entries(spec)
    if type(spec) ~= "table" then
        return nil
    end
    local entries = {}
    for _, entry in ipairs(spec) do
        local gid = M.safe_id("item", entry.item)
        if gid and entry.amount and entry.amount > 0 then
            table.insert(entries, { item = gid, amount = entry.amount })
        end
    end
    return (#entries > 0) and entries or nil
end

function M.has_items_sum(actor, spec)
    local entries = actor and build_sum_entries(spec)
    return ok_bool(entries and services.inventory.has_items_sum(actor, entries))
end

function M.has_item_cat(actor, cat_id, count)
    local gid = actor and M.safe_id("item_category", cat_id)
    return gid ~= nil and ok_val(services.inventory.category_count(actor, gid), 0) >= (count or 1)
end

function M.has_wielded_cat(actor, cat_id)
    local gid = actor and M.safe_id("weapon_category", cat_id)
    return ok_bool(gid and services.inventory.wielded_matches(actor, gid))
end

function M.is_wearing(actor, item_id)
    local gid = actor and M.safe_id("item", item_id)
    return ok_bool(gid and services.inventory.is_wearing(actor, gid))
end

function M.consume_item(actor, item_id, count, charges)
    local gid = actor and M.safe_id("item", item_id)
    if gid then
        services.inventory.consume_by_type(actor, gid, math.floor(count or 0), math.floor(charges or 0))
    end
end

function M.consume_item_sum(u, npc, spec)
    local entries = build_sum_entries(spec)
    if entries and (u or npc) then
        services.inventory.consume_dialogue_sum(u, npc, "alpha", entries)
    end
end

function M.transfer_item(u, npc, item_id, count)
    local gid = (u and npc) and M.safe_id("item", item_id)
    if gid then
        services.inventory.transfer_by_type(u, npc, gid, math.floor(count or 1))
    end
end

function M.receive_item(actor, item_id, count, container_id)
    local gid = actor and M.safe_id("item", item_id)
    if not gid then
        return
    end
    local cgid = (container_id and container_id ~= "") and M.safe_id("item", container_id) or nil
    services.inventory.receive_item(actor, gid, math.floor(count or 1), cgid and { container = cgid } or nil)
end

function M.receive_group(actor, group_id, count)
    local gid = actor and M.safe_id("item_group", group_id)
    if gid then
        for _ = 1, math.max(1, math.floor(count or 1)) do
            services.inventory.receive_group(actor, gid)
        end
    end
end

function M.spawn_item(actor, id_str, count, use_group, force_equip, container_id)
    if not actor then
        return
    end
    local opts = {}
    if force_equip then opts.force_equip = true end
    if container_id and container_id ~= "" then
        opts.container = M.safe_id("item", container_id)
    end
    if use_group then
        local gid = M.safe_id("item_group", id_str)
        if gid then
            for _ = 1, math.max(1, math.floor(count or 1)) do
                services.inventory.receive_group(actor, gid, opts)
            end
        end
        return
    end
    local gid = M.safe_id("item", id_str)
    if gid then
        services.inventory.receive_item(actor, gid, math.floor(count or 1), opts)
    end
end

function M.turn_in_item(ctx, item_id, tally_var)
    M.consume_item(M.npc(ctx), item_id, 1, 0)
    M.set_global(tally_var, M.global_num(tally_var, 0) + 1)
end

-- NPC, follower, and faction queries/updates

function M.npc_opinion(npc, field)
    local ns = M.npc_snap(npc)
    return ns and ns.opinion and ns.opinion[field] or 0
end

function M.npc_mood_read(actor, field)
    return M.npc_opinion(actor, field)
end

function M.npc_faction_trust(npc)
    local r = npc and services.factions.for_character(npc)
    return r and r.ok and r.value and r.value.reputation and r.value.reputation.trusts or 0
end

function M.npc_has_class(npc, cls)
    local ns = M.npc_snap(npc)
    return ns ~= nil and ns.class ~= nil and ns.class.value == cls
end

function M.npc_has_rule(npc, kind, rule)
    local ns = M.npc_snap(npc)
    local rules = ns and ns.ai_rules
    if not rules then
        return false
    end
    if kind == "ally" then
        for _, entry in ipairs(rules.allies or {}) do
            if entry == rule then return true end
        end
        return false
    end
    return rules[kind] == rule
end

function M.npc_has_visible_trait(observed, observer, trait_id)
    local gid = (observed and observer) and M.safe_id("mutation", trait_id)
    return ok_bool(gid and services.mutations.is_visible_to(observed, observer, gid))
end

function M.npc_role_nearby(actor, role)
    return ok_bool(actor and type(role) == "string" and services.npcs.has_role_nearby(actor, role))
end

function M.follower_present(npc, class_id)
    local gid = npc and M.safe_id("npc_class", class_id)
    return ok_bool(gid and services.npcs.has_follower_nearby(npc, gid))
end

function M.faction_rep(faction_id, field)
    local gid = M.safe_id("faction", faction_id)
    local r = gid and services.factions.get(gid)
    return r and r.ok and r.value and r.value.reputation and r.value.reputation[field] or 0
end

function M.faction_trust(faction_id)
    return M.faction_rep(faction_id, "trusts")
end

function M.faction_food(faction_id, vit_id)
    local gid = M.safe_id("faction", faction_id)
    local r = gid and services.factions.food(gid, { limit = 512 })
    if not (r and r.ok and r.value) then
        return 0
    end
    if not vit_id or vit_id == "" then
        return r.value.kcal or 0
    end
    local page = r.value.vitamins
    for _, entry in ipairs((page and page.items) or {}) do
        if entry.id and entry.id.value == vit_id then
            return entry.amount or 0
        end
    end
    return 0
end

function M.adjust_faction_standing(faction_id, val, op)
    local gid = M.safe_id("faction", faction_id)
    if not gid then
        return
    end
    local r = services.factions.get(gid)
    local rep = r and r.ok and r.value and r.value.reputation or {}
    local next_vals = {}
    for _, field in ipairs({ "likes", "respects", "trusts" }) do
        next_vals[field] = clamp_int(apply_op(rep[field] or 0, val, op))
    end
    services.factions.set_reputation(gid, next_vals)
end

-- World, overmap, mapgen, relocation, weather, and time

function M.at_om_location(actor, loc_id)
    if type(loc_id) ~= "string" or loc_id == "" then return false end
    local pos = M.creature_pos(actor)
    return pos ~= nil and services.overmap.matches_location(pos:project_to("omt"), loc_id) == true
end

function M.near_om_location(actor, loc_id, radius)
    if type(loc_id) ~= "string" or loc_id == "" then return false end
    local pos = M.creature_pos(actor)
    return pos ~= nil and services.overmap.matches_location_near(pos:project_to("omt"), loc_id, radius) == true
end

function M.find_location(actor, om_sel, om_opts, wsel, wopts)
    local base_pos = M.creature_pos(actor)
    if not base_pos then
        return nil
    end
    if om_sel ~= nil then
        local resolved_om = om_opts
        if om_opts and om_opts.special_id then
            resolved_om = {}
            for k, v in pairs(om_opts) do resolved_om[k] = v end
            resolved_om.special = M.safe_id("overmap_special", om_opts.special_id)
            resolved_om.special_id = nil
        end
        local tgt = services.overmap.find_target(base_pos:project_to("omt"), om_sel, resolved_om)
        if not tgt then return nil end
        base_pos = tgt:project_to("ms")
    end
    local needs_wfind = wsel ~= nil or (wopts and ((wopts.min_radius or 0) > 0
        or (wopts.max_radius or 0) > 0 or wopts.outdoor_only or wopts.passable_only))
    if needs_wfind then
        local wr = services.world.find_location(base_pos, wsel, wopts or {})
        return (wr.ok and wr.value and wr.value.position) or nil
    end
    return base_pos
end

function M.teleport_actor(actor, pos, opts)
    if not (actor and pos) then
        return false
    end
    local cs = M.creature_snap(actor)
    if cs and cs.kind == "character" and (actor.subtype == "avatar" or actor.subtype == "npc") then
        services.relocation.teleport_character(actor, pos, opts)
    elseif cs then
        services.relocation.teleport_creature(actor, pos, opts)
    else
        services.relocation.teleport_item(actor, pos)
    end
    return true
end

function M.spawn_npc(actor, tpl_id, opts, msg)
    local pos = M.creature_pos(actor)
    local gid = M.safe_id("npc_template", tpl_id)
    local r = (pos and gid) and services.spawns.npc(gid, pos, opts)
    if r and r.ok and msg and msg ~= "" then
        services.messages.add(msg, "neutral")
    end
end

function M.transform_radius(actor, radius, tr_id)
    M.transform_pos_radius(M.creature_pos(actor), radius, tr_id)
end

function M.transform_pos_radius(pos, radius, tr_id, opts)
    local gid = pos and M.safe_id("terrain_furniture_transform", tr_id)
    if gid then
        services.world.transform_radius(pos, radius, gid, opts)
    end
end

function M.mapgen_update_list(actor, upd_ids, om_terrain, dx, dy, reveal_radius)
    local pos = M.creature_pos(actor)
    if not pos then
        return
    end
    local omt = pos:project_to("omt")
    if om_terrain and om_terrain ~= "" then
        omt = services.overmap.find_target(omt, om_terrain)
    end
    if not omt then
        return
    end
    if (dx and dx ~= 0) or (dy and dy ~= 0) then
        omt = omt:add(services.coords.tripoint_rel_omt(dx or 0, dy or 0, 0))
    end
    local tile = services.overmap.tile_token(omt)
    if tile.ok and tile.value then
        for _, upd_id in ipairs(upd_ids) do
            local ug = M.safe_id("update_mapgen", upd_id)
            local ur = ug and services.mapgen.update_token(ug)
            if ur and ur.ok and ur.value then
                services.mapgen.run_update(tile.value, ur.value)
            end
        end
    end
    if reveal_radius and reveal_radius > 0 then
        services.overmap.reveal_native(omt, reveal_radius)
    end
end

function M.mapgen_update(actor, upd_id, om_terrain, dx, dy, reveal_radius)
    M.mapgen_update_list(actor, { upd_id }, om_terrain, dx, dy, reveal_radius)
end

function M.weather_val(prop)
    local w = services.weather.current()
    if not w then
        return 0
    end
    if prop == "temperature" then
        return (w.precise and w.precise.temperature and w.precise.temperature:value("kelvin"))
            or (w.temperature and w.temperature:value("kelvin")) or 0
    elseif prop == "windpower" or prop == "wind" then
        return (w.precise and w.precise.wind_speed_mph) or w.wind_speed_mph or 0
    elseif prop == "humidity" or prop == "pressure" then
        return w.precise and w.precise[prop] or 0
    end
    return 0
end

function M.time_since(point_turns, unit_div)
    if point_turns == nil then
        return -1
    end
    local diff = services.turn() - point_turns
    return (unit_div and unit_div ~= 1) and (diff / unit_div) or diff
end

end
