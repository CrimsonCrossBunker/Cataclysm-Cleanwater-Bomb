-- DDA shared dialogue helpers
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

if H.add_trait == nil then
    H.add_trait = function(actor, trait_id)
        if not actor then return end
        local gid = H.safe_id("mutation", trait_id)
        if not gid then return end
        services.mutations.replace(actor, gid)
    end
end

if H.char_age == nil then
    H.char_age = function(actor)
        local s = H.char_snap(actor)
        if not s or not s.demographics then return 0 end
        return s.demographics.age or 0
    end
end

if H.char_dodge == nil then
    H.char_dodge = function(actor)
        local s = H.char_snap(actor)
        if not s or not s.combat then return 0 end
        return s.combat.dodge or 0
    end
end

if H.char_has_item_cat == nil then
    H.char_has_item_cat = function(actor, cat_id, count)
        if not actor then return false end
        local gid = H.safe_id("item_category", cat_id)
        if not gid then return false end
        local r = services.inventory.category_count(actor, gid)
        return r.ok and (r.value or 0) >= count
    end
end

if H.char_has_items_sum == nil then
    H.char_has_items_sum = function(actor, spec)
        if not actor then return false end
        local entries = {}
        for _, e in ipairs(spec) do
            local gid = H.safe_id("item", e.item)
            if gid then
                table.insert(entries, { item = gid, amount = e.amount })
            end
        end
        if #entries == 0 then return false end
        local r = services.inventory.has_items_sum(actor, entries)
        return r.ok and r.value == true
    end
end

if H.char_has_wielded_cat == nil then
    H.char_has_wielded_cat = function(actor, cat_id)
        if not actor then return false end
        local gid = H.safe_id("weapon_category", cat_id)
        if not gid then return false end
        local r = services.inventory.wielded_matches(actor, gid)
        return r.ok and r.value == true
    end
end

if H.char_near_om_location == nil then
    H.char_near_om_location = function(actor, loc_id, radius)
        local s = H.char_snap(actor)
        if not s or not s.creature then return false end
        return services.overmap.matches_location_near(s.creature.position:project_to("omt"), loc_id, radius)
    end
end

if H.consume_item_sum == nil then
    H.consume_item_sum = function(u, npc, spec)
        local entries = {}
        for _, e in ipairs(spec) do
            local gid = H.safe_id("item", e.item)
            if gid then
                table.insert(entries, { item = gid, amount = e.amount })
            end
        end
        if #entries == 0 then return end
        services.inventory.consume_dialogue_sum(u, npc, "alpha", entries)
    end
end

if H.faction_trust == nil then
    H.faction_trust = function(fac_id)
        local gid = H.safe_id("faction", fac_id)
        if not gid then return 0 end
        local r = services.factions.get(gid)
        if not r.ok or not r.value or not r.value.reputation then return 0 end
        return r.value.reputation.trusts or 0
    end
end

if H.global_var_num_opt == nil then
    H.global_var_num_opt = function(key)
        local r = services.variables.get_global_number(key)
        if not r.ok or not r.value or not r.value.exists or r.value.value == nil then return nil end
        return r.value.value
    end
end

if H.mapgen_update == nil then
    H.mapgen_update = function(actor, upd_id, om_terrain, origin_npc, dx, dy, reveal_radius)
        local origin_omt = nil
        if origin_npc then
            local ns = H.npc_snap(actor)
            if ns then origin_omt = ns.position:project_to("omt") end
        elseif actor then
            local s = H.char_snap(actor)
            if s and s.creature then origin_omt = s.creature.position:project_to("omt") end
        end
        if not origin_omt then return end
        if om_terrain and om_terrain ~= "" then
            origin_omt = services.overmap.find_target(origin_omt, om_terrain, { fallback_to_origin = false })
            if not origin_omt then return end
        end
        if dx ~= 0 or dy ~= 0 then
            origin_omt = origin_omt:add(services.coords.tripoint_rel_omt(dx, dy, 0))
        end
        local tok_r = services.overmap.tile_token(origin_omt)
        if not tok_r.ok or not tok_r.value then return end
        local ugid = H.safe_id("update_mapgen", upd_id)
        if ugid then
            local ur = services.mapgen.update_token(ugid)
            if ur.ok and ur.value then
                services.mapgen.run_update(tok_r.value, ur.value)
            end
        end
        if reveal_radius and reveal_radius > 0 then
            services.overmap.reveal_native(origin_omt, math.floor(reveal_radius))
        end
    end
end

if H.mapgen_update_list == nil then
    H.mapgen_update_list = function(actor, upd_ids, om_terrain, origin_npc, dx, dy, reveal_radius)
        local origin_omt = nil
        if origin_npc then
            local ns = H.npc_snap(actor)
            if ns then origin_omt = ns.position:project_to("omt") end
        elseif actor then
            local s = H.char_snap(actor)
            if s and s.creature then origin_omt = s.creature.position:project_to("omt") end
        end
        if not origin_omt then return end
        if om_terrain and om_terrain ~= "" then
            origin_omt = services.overmap.find_target(origin_omt, om_terrain, { fallback_to_origin = false })
            if not origin_omt then return end
        end
        if dx ~= 0 or dy ~= 0 then
            origin_omt = origin_omt:add(services.coords.tripoint_rel_omt(dx, dy, 0))
        end
        local tok_r = services.overmap.tile_token(origin_omt)
        if not tok_r.ok or not tok_r.value then return end
        for _, upd_id in ipairs(upd_ids) do
            local ugid = H.safe_id("update_mapgen", upd_id)
            if ugid then
                local ur = services.mapgen.update_token(ugid)
                if ur.ok and ur.value then
                    services.mapgen.run_update(tok_r.value, ur.value)
                end
            end
        end
        if reveal_radius and reveal_radius > 0 then
            services.overmap.reveal_native(origin_omt, math.floor(reveal_radius))
        end
    end
end

if H.npc_has_class == nil then
    H.npc_has_class = function(npc, cls)
        local s = H.npc_snap(npc)
        if not s or not s.class then return false end
        return s.class.value == cls
    end
end

if H.npc_has_rule == nil then
    H.npc_has_rule = function(npc, kind, rule)
        local s = H.npc_snap(npc)
        if not s or not s.ai_rules then return false end
        if kind == "aim" then return s.ai_rules.aim == rule end
        if kind == "engagement" then return s.ai_rules.engagement == rule end
        local allies = s.ai_rules.allies or {}
        for _, v in ipairs(allies) do
            if v == rule then return true end
        end
        return false
    end
end

if H.npc_has_visible_trait == nil then
    H.npc_has_visible_trait = function(observed, observer, trait_id)
        if not observed or not observer then return false end
        local gid = H.safe_id("mutation", trait_id)
        if not gid then return false end
        local r = services.mutations.is_visible_to(observed, observer, gid)
        return r.ok and r.value == true
    end
end

if H.npc_role_nearby == nil then
    H.npc_role_nearby = function(actor, role)
        if not actor then return false end
        local r = services.npcs.has_role_nearby(actor, role, 48)
        return r.ok and r.value == true
    end
end

if H.receive_group == nil then
    H.receive_group = function(actor, group_id, count)
        if not actor then return end
        local gid = H.safe_id("item_group", group_id)
        if not gid then return end
        local n = math.max(1, math.floor(count or 1))
        for _ = 1, n do
            services.inventory.receive_group(actor, gid)
        end
    end
end
