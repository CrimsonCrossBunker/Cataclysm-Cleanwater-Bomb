-- World, inventory iteration, location search, teleportation, and NPC helpers for MindOverMatter.

local ccb = require("ccb")
local services = ccb.services

local M = {}

local function matches_item_search(H, snap, crit, item_handle)
    if not crit then
        return true
    end
    if crit.id and (not snap or not snap.id or snap.id.value ~= crit.id) then
        return false
    end
    if crit.category then
        local cat = snap and (type(snap.category) == "table" and snap.category.id or snap.category) or nil
        if cat ~= crit.category then
            return false
        end
    end
    if crit.flags and item_handle then
        for i = 1, #crit.flags do
            if not H.item_has_flag(item_handle, crit.flags[i]) then
                return false
            end
        end
    end
    return true
end

function M.attach(H)
    --- Iterates or selects inventory items cleanly via slot paging when `slot = "worn"|"wielded"`.
    function H.run_inv_items(actor, opts)
        if not actor then
            return
        end
        local entries = {}
        if opts.slot == "wielded" or opts.slot == "worn" then
            local pr = services.items.page({ kind = "character", character = actor, slot = opts.slot }, { recursive = false, page_size = 512 })
            if pr.ok and pr.value and pr.value.items then
                for _, row in ipairs(pr.value.items) do
                    if row.handle then
                        entries[#entries + 1] = { handle = row.handle, snap = row.snapshot }
                    end
                end
            end
        else
            local lr = services.inventory.carried_items(actor)
            if lr.ok and lr.value then
                for _, item_handle in ipairs(lr.value) do
                    entries[#entries + 1] = { handle = item_handle, snap = nil }
                end
            end
        end

        local matches = {}
        for i = 1, #entries do
            local entry = entries[i]
            local snap = entry.snap
            if not snap and opts.criteria ~= nil then
                snap = H.item_snap(entry.handle)
            end
            local ok = true
            if opts.criteria ~= nil then
                ok = false
                for j = 1, #opts.criteria do
                    if matches_item_search(H, snap, opts.criteria[j], entry.handle) then
                        ok = true
                        break
                    end
                end
            end
            if ok and opts.filter then
                ok = opts.filter(entry.handle, snap) == true
            end
            if ok then
                matches[#matches + 1] = entry.handle
            end
        end

        if #matches == 0 then
            if opts.on_empty then
                opts.on_empty(actor)
            end
            return
        end

        local picked = {}
        local mode = opts.mode or "all"
        if mode == "all" then
            picked = matches
        elseif mode == "random" then
            picked = { matches[services.random.native_int(1, #matches)] }
        elseif mode == "manual" then
            local r = services.inventory.choose(actor, matches, opts.title and H.expand_text(opts.title, actor) or nil)
            if r.ok and r.value and r.value.item then
                picked = { r.value.item }
            end
        elseif mode == "manual_mult" then
            local r = services.inventory.choose_many(actor, matches, opts.title and H.expand_text(opts.title, actor) or nil)
            if r.ok and r.value and r.value.items then
                picked = r.value.items
            end
        end

        if #picked == 0 then
            if opts.on_empty then
                opts.on_empty(actor)
            end
            return
        end

        for i = 1, #picked do
            if opts.on_item then
                opts.on_item(picked[i])
            end
        end
    end

    function H.run_map_items(actor, opts)
        local origin = opts.pos or H.creature_pos(actor)
        if not origin then
            return
        end
        local r = services.items.on_map(origin, math.floor(opts.min_r or 0), math.floor(opts.max_r or 0))
        if not r.ok or not r.value then
            return
        end
        local matches = {}
        for _, item_handle in ipairs(r.value) do
            local snap = opts.criteria and H.item_snap(item_handle) or nil
            local ok = (opts.criteria == nil)
            if not ok then
                for j = 1, #opts.criteria do
                    if matches_item_search(H, snap, opts.criteria[j], item_handle) then
                        ok = true
                        break
                    end
                end
            end
            if ok and opts.filter then
                ok = opts.filter(item_handle, snap) == true
            end
            if ok then
                matches[#matches + 1] = item_handle
            end
        end
        local picked = matches
        local mode = opts.mode or "all"
        if mode == "manual" then
            local title = opts.title and { title = H.expand_text(opts.title, actor) } or nil
            local cr = services.inventory.choose_map(actor, matches, title)
            picked = (cr.ok and cr.value and cr.value.item) and { cr.value.item } or {}
        elseif mode == "manual_mult" then
            local title = opts.title and { title = H.expand_text(opts.title, actor) } or nil
            local cr = services.inventory.choose_many_map(actor, matches, title)
            picked = (cr.ok and cr.value and cr.value.items) or {}
        elseif mode == "random" and #matches > 0 then
            picked = { matches[services.random.native_int(1, #matches)] }
        end
        for i = 1, #picked do
            if opts.on_item then
                opts.on_item(picked[i])
            end
        end
    end

    function H.find_location(actor, opts)
        local base_pos = opts.origin
        if not base_pos then
            local cs = H.creature_snap(actor)
            if not cs then
                return nil
            end
            base_pos = cs.position
        end
        if opts.om_sel ~= nil then
            local omt = base_pos:project_to("omt")
            local tgt = services.overmap.find_target(omt, opts.om_sel, opts.om_opts)
            if not tgt then
                return nil
            end
            base_pos = tgt:project_to("ms")
        end
        if opts.wsel ~= nil then
            local wr = services.world.find_location(base_pos, opts.wsel, opts.wopts or {})
            if wr.ok and wr.value and wr.value.position then
                return wr.value.position
            end
            return nil
        elseif opts.wopts and ((opts.wopts.min_radius and opts.wopts.min_radius > 0)
            or (opts.wopts.max_radius and opts.wopts.max_radius > 0)
            or opts.wopts.outdoor_only or opts.wopts.passable_only) then
            local wr = services.world.find_location(base_pos, nil, opts.wopts)
            if wr.ok and wr.value and wr.value.position then
                return wr.value.position
            end
            return nil
        end
        return base_pos
    end

    function H.teleport(target, pos, opts)
        if not (target and pos) then
            return
        end
        if target.kind == "item" then
            services.relocation.teleport_item(target, pos)
            return
        end
        local cs = H.creature_snap(target)
        if cs and cs.kind == "monster" then
            services.relocation.teleport_creature(target, pos, opts)
        else
            services.relocation.teleport_character(target, pos, opts)
        end
    end

    function H.at_om_location(actor, loc_id)
        if type(loc_id) ~= "string" or loc_id == "" then
            return false
        end
        local s = H.char_snap(actor)
        if not s or not s.creature then
            return false
        end
        return services.overmap.matches_location(s.creature.position:project_to("omt"), loc_id)
    end

    function H.near_om_loc(actor, loc_id, radius)
        if type(loc_id) ~= "string" or loc_id == "" then
            return false
        end
        local s = H.char_snap(actor)
        if not s or not s.creature then
            return false
        end
        return services.overmap.matches_location_near(s.creature.position:project_to("omt"), loc_id, radius)
    end

    function H.om_closest(actor, opts)
        local s = H.char_snap(actor)
        if not s or not s.creature then
            return false
        end
        return services.overmap.closest(s.creature.position:project_to("omt"), opts).ok == true
    end

    function H.terrain_has_flag(pos, flag_id)
        local fg = H.safe_id("json_flag", flag_id)
        return pos ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(pos, flag_id)
    end

    function H.char_terrain_has_flag(actor, flag_id)
        local s = H.char_snap(actor)
        local fg = H.safe_id("json_flag", flag_id)
        if not s or not s.creature or not fg then
            return false
        end
        return services.gameplay.environment.terrain_has_flag(s.creature.position, flag_id)
    end

    function H.char_terrain_id(actor)
        local s = H.char_snap(actor)
        if not s or not s.creature then
            return nil
        end
        return services.gameplay.environment.terrain_id(s.creature.position)
    end

    function H.on_furniture(actor, furn_id)
        local s = H.char_snap(actor)
        if not s or not s.creature then
            return false
        end
        return services.gameplay.environment.furniture_id(s.creature.position) == furn_id
    end

    function H.pos_in_field(pos, field_id)
        local fg = H.safe_id("field", field_id)
        return pos ~= nil and fg ~= nil and services.gameplay.environment.field_exists(pos, field_id, true)
    end

    function H.add_field_area(pos, field_id, opts)
        if pos and H.safe_id("field", field_id) then
            services.gameplay.environment.add_field_area(pos, field_id, opts)
        end
    end

    function H.mons_nearby(actor, ids, rad, loc)
        local pos = loc or H.creature_pos(actor)
        if not pos then
            return 0
        end
        local gids = nil
        if ids and #ids > 0 then
            gids = {}
            for i = 1, #ids do
                local g = H.safe_id("monster", ids[i])
                if g then
                    gids[#gids + 1] = g
                end
            end
        end
        local r = services.monsters.count_nearby(pos, gids, { radius = math.floor(rad or 1000), attitude = "both" })
        return (r.ok and r.value) or 0
    end

    function H.species_nearby(actor, species_ids, rad, loc)
        local pos = loc or H.creature_pos(actor)
        if not pos then
            return 0
        end
        local gids = {}
        for i = 1, #species_ids do
            local g = H.safe_id("species", species_ids[i])
            if g then
                gids[#gids + 1] = g
            end
        end
        if #gids == 0 then
            return 0
        end
        local r = services.monsters.count_species_nearby(pos, gids, { radius = math.floor(rad or 1000), attitude = "both" })
        return (r.ok and r.value) or 0
    end

    function H.spawn_npc(actor, tpl_id, opts, msg)
        local s = H.char_snap(actor)
        if not s or not s.creature then
            return
        end
        local gid = H.safe_id("npc_template", tpl_id)
        if not gid then
            return
        end
        local r = services.spawns.npc(gid, s.creature.position, opts)
        if r.ok and msg and msg ~= "" then
            services.messages.add(H.expand_text(msg, actor), "neutral")
        end
    end

    function H.run_mapgen_update(pos, update_ids, om_target, om_special, delay)
        if not pos then
            return
        end
        local omt = pos:project_to("omt")
        if om_target and om_target ~= "" then
            local opts = om_special and { special = H.safe_id("overmap_special", om_special) } or nil
            omt = services.overmap.find_target(omt, om_target, opts)
        end
        if not omt then
            return
        end
        local tile = services.overmap.tile_token(omt)
        if not (tile.ok and tile.value) then
            return
        end
        for i = 1, #update_ids do
            local ug = H.safe_id("update_mapgen", update_ids[i])
            if ug then
                local ur = services.mapgen.update_token(ug)
                if ur.ok and ur.value then
                    if delay then
                        services.mapgen.schedule_update(tile.value, ur.value, services.time.duration_from_turns(math.max(1, math.floor(delay))))
                    else
                        services.mapgen.run_update(tile.value, ur.value)
                    end
                end
            end
        end
    end

    function H.emit_sound_at(pos, volume, kind, message, ambient)
        if pos then
            services.sound.emit(pos, volume, kind, message, ambient)
        end
    end

    function H.assign_activity(actor, act_id, turns)
        local gid = H.safe_id("activity", act_id)
        if actor and gid then
            services.activities.assign_timed(actor, gid, services.time.duration_from_turns(math.floor(turns)))
        end
    end

    function H.add_morale(actor, morale_id, bonus, max_bonus, dur_turns, decay_turns)
        local gid = H.safe_id("morale", morale_id)
        if not (actor and gid) then
            return
        end
        local opts = {}
        if dur_turns then opts.duration = services.time.duration_from_turns(math.floor(dur_turns)) end
        if decay_turns then opts.decay_start = services.time.duration_from_turns(math.floor(decay_turns)) end
        services.morale.add(actor, gid, math.floor(bonus), math.floor(max_bonus), opts)
    end

    function H.npc_mood_read(npc, field)
        local ns = H.npc_snap(npc)
        return (ns and ns.opinion and ns.opinion[field]) or 0
    end

    function H.npc_mood_write(npc, field, val, op)
        if not npc then
            return
        end
        local cur = H.npc_mood_read(npc, field)
        local nxt = H.apply_op(cur, val, op)
        services.npcs.modify_opinion(npc, { [field] = math.floor(nxt - cur + 0.5) })
    end

    function H.faction_rep(faction_id, field)
        local g = H.safe_id("faction", faction_id)
        local r = g and services.factions.get(g)
        return (r and r.ok and r.value and r.value.reputation and r.value.reputation[field]) or 0
    end

    function H.complete_achievement(ach_id)
        local gid = H.safe_id("achievement", ach_id)
        if gid then
            services.achievements.complete(gid)
        end
    end

    function H.days_since_cataclysm()
        return services.time.calendar().now.turns_since_cataclysm / 86400
    end

    function H.is_night()
        local snap = services.time.snapshot()
        if not snap then
            return false
        end
        local now = snap.turn or 0
        local night = (snap.nightfall and snap.nightfall.turn) or 0
        local day = (snap.daylight and snap.daylight.turn) or 0
        local time_since_night = now - night
        if time_since_night < 0 then time_since_night = time_since_night + 86400 end
        local time_until_day = day - now
        if time_until_day < 0 then time_until_day = time_until_day + 86400 end
        return time_since_night <= 43200 and time_until_day <= 43200
    end
end

return M
