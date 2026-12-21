--- Shared bionic, spell, recipe, item, mission, location, and mapgen helpers for Aftershock: Exoplanet.
local ccb = require("ccb")
local services = ccb.services

return function(M)
    function M.has_bionic(actor, bionic_id)
        if not actor then
            return false
        end
        if bionic_id == "ANY" then
            local s = services.bionics.summary(actor)
            return s.ok and s.value and (s.value.installed_count or 0) > 0
        end
        local gid = M.safe_id("bionic", bionic_id)
        if not gid then
            return false
        end
        local r = services.bionics.has(actor, gid)
        return r.ok and r.value == true
    end

    function M.bionic_power(actor, which)
        if not actor then
            return 0
        end
        if actor.kind == "item" then
            local ir = services.items.snapshot(actor)
            if not ir.ok or not ir.value or not ir.value.resources then
                return 0
            end
            local res = ir.value.resources
            local cur = res.ammo_remaining or 0
            local mx = cur + (res.ammo_capacity_remaining or 0)
            if which == "power" then
                return cur
            elseif which == "power_max" then
                return mx
            elseif mx == 0 then
                return 0
            end
            return cur * 100.0 / mx
        end
        local r = services.bionics.summary(actor)
        if not r.ok or not r.value then
            return 0
        end
        local cur = (r.value.power and r.value.power:value("millijoule")) or 0
        local mx = (r.value.maximum_power and r.value.maximum_power:value("millijoule")) or 0
        if which == "power" then
            return cur
        elseif which == "power_max" then
            return mx
        elseif mx == 0 then
            return 0
        end
        return cur * 100.0 / mx
    end

    function M.set_bionic_power(actor, val, op)
        if not actor then
            return
        end
        local cur = M.bionic_power(actor, "power")
        local target = M.apply_op(cur, val, op)
        services.bionics.set_power(actor, services.units.new("energy", math.floor(target + 0.5), "millijoule"))
    end

    function M.spell_level(actor, spell_id)
        if not actor then
            return -1
        end
        local r = services.spells.effective_level(actor, spell_id)
        if not r.ok or r.value == nil then
            return -1
        end
        return r.value
    end

    function M.spell_difficulty(actor, spell_id, baseline)
        local gid = M.safe_id("spell", spell_id)
        if not actor or not gid then
            return 0
        end
        local r = services.spells.difficulty(actor, gid, baseline == true)
        if not r.ok or r.value == nil then
            return 0
        end
        return r.value
    end

    function M.spell_exp(actor, spell_id)
        local gid = M.safe_id("spell", spell_id)
        if not actor or not gid then
            return -1
        end
        local r = services.spells.get(actor, gid)
        if not r.ok or not r.value then
            return -1
        end
        return r.value.experience or 0
    end

    function M.adjust_spell_exp(actor, spell_id, val, op)
        local gid = M.safe_id("spell", spell_id)
        if not actor or not gid then
            return
        end
        local cur = M.spell_exp(actor, spell_id)
        services.spells.set_experience(actor, gid, math.floor(M.apply_op(cur, val, op) + 0.5), true)
    end

    function M.cast_spell(caster, spell_id, opts)
        local gid = M.safe_id("spell", spell_id)
        if not caster or not gid then
            return
        end
        local cs = M.creature_snap(caster)
        if cs and cs.kind == "monster" then
            services.monsters.cast_spell(caster, gid, opts)
        else
            services.characters.cast_spell(caster, gid, opts)
        end
    end

    function M.learn_recipe(actor, recipe_id)
        local gid = M.safe_id("recipe", recipe_id)
        if actor and gid then
            services.recipes.learn(actor, gid)
        end
    end

    function M.has_items(actor, item_id, count, charges)
        local gid = M.safe_id("item", item_id)
        if not actor or not gid then
            return false
        end
        local r = services.inventory.has_items(actor, gid, count, charges)
        return r.ok and r.value == true
    end

    function M.consume_item(actor, item_id, count, charges)
        local gid = M.safe_id("item", item_id)
        if actor and gid then
            services.inventory.consume_by_type(actor, gid, math.floor(count or 0), math.floor(charges or 0))
        end
    end

    function M.remove_item(actor, item_id)
        local gid = M.safe_id("item", item_id)
        if actor and gid then
            services.inventory.remove_type(actor, gid)
        end
    end

    function M.spawn_item(actor, id_str, cnt, use_group, force_eq, cont_str)
        if not actor then
            return
        end
        local opts = {}
        if force_eq then
            opts.force_equip = true
        end
        if cont_str and cont_str ~= "" then
            local cgid = M.safe_id("item", cont_str)
            if cgid then
                opts.container = cgid
            end
        end
        if use_group then
            local gid = M.safe_id("item_group", id_str)
            if gid then
                for _ = 1, math.max(1, math.floor(cnt or 1)) do
                    services.inventory.receive_group(actor, gid, opts)
                end
            end
        else
            local gid = M.safe_id("item", id_str)
            if gid then
                services.inventory.receive_item(actor, gid, math.floor(cnt or 1), opts)
            end
        end
    end

    function M.has_software(actor, software_id, count, device_id)
        local ig = M.safe_id("item", software_id)
        if not actor or not ig then
            return false
        end
        local dg = (device_id ~= nil) and M.safe_id("item", device_id) or nil
        local r = services.inventory.has_software(actor, ig, count, dg)
        return r.ok and r.value == true
    end

    function M.wielded_has_skill(actor, skill_id)
        local g = M.safe_id("skill", skill_id)
        if not actor or not g then
            return false
        end
        local r = services.inventory.wielded_matches(actor, g)
        return r.ok and r.value == true
    end

    function M.has_worn_flag(actor, flag_id)
        local g = M.safe_id("json_flag", flag_id)
        if not actor or not g then
            return false
        end
        local r = services.inventory.has_worn_flag(actor, g)
        return r.ok and r.value == true
    end

    function M.set_item_flag(item, flag, enabled)
        local g = M.safe_id("json_flag", flag)
        if item and g then
            services.items.set_flag(item, g, enabled)
        end
    end

    function M.transform_item(item, target_id, opts)
        local g = M.safe_id("item", target_id)
        if item and g then
            services.items.transform(item, g, opts)
        end
    end

    function M.creature_weight(actor)
        if not actor then
            return 0
        end
        local s = M.char_snap(actor)
        if s and s.carrying and s.carrying.weight_grams then
            return s.carrying.weight_grams * 1000
        end
        local ir = services.items.snapshot(actor)
        local w = ir and ir.ok and ir.value and ir.value.weight
        if type(w) == "number" then
            return w
        end
        if w ~= nil then
            local v = w.value
            if type(v) == "function" then
                return w:value("milligram")
            elseif type(v) == "number" then
                return v
            end
        end
        return 0
    end

    function M.has_mission(actor, mission_id)
        local gid = M.safe_id("mission", mission_id)
        if not actor or not gid then
            return false
        end
        local r = services.missions.has_active(actor, gid)
        return r.ok and r.value == true
    end

    function M.assign_mission(actor, mission_id)
        local gid = M.safe_id("mission", mission_id)
        if not actor or not gid then
            return
        end
        local res = services.missions.reserve(gid)
        if res.ok and res.value and res.value.token then
            services.missions.assign(actor, res.value.token)
        end
    end

    function M.abandon_mission(actor, mission_id)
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

    function M.at_om_location(actor, loc_id)
        if type(loc_id) ~= "string" or loc_id == "" then
            return false
        end
        local s = M.char_snap(actor)
        if not s or not s.creature then
            return false
        end
        return services.overmap.matches_location(s.creature.position:project_to("omt"), loc_id)
    end

    function M.near_om_location(actor, loc_id, radius)
        if type(loc_id) ~= "string" or loc_id == "" then
            return false
        end
        local s = M.char_snap(actor)
        if not s or not s.creature then
            return false
        end
        return services.overmap.matches_location_near(s.creature.position:project_to("omt"), loc_id, radius)
    end

    function M.locate_position(actor, om_sel, om_opts, wsel, wopts, adj, z_ovr)
        local cs = M.creature_snap(actor)
        if not cs then
            return nil
        end
        local base_pos = cs.position
        if om_sel ~= nil then
            local omt = base_pos:project_to("omt")
            local tgt = services.overmap.find_target(omt, om_sel, om_opts)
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
        elseif wopts and ((wopts.min_radius and wopts.min_radius > 0)
            or (wopts.max_radius and wopts.max_radius > 0)
            or wopts.outdoor_only or wopts.passable_only)
        then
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

    function M.transform_radius(actor, radius, tr_id)
        local s = M.char_snap(actor)
        local gid = M.safe_id("terrain_furniture_transform", tr_id)
        if s and s.creature and gid then
            services.world.transform_radius(s.creature.position, math.floor(radius), gid)
        end
    end

    function M.transform_pos_radius(pos, radius, tr_id, opts)
        local gid = M.safe_id("terrain_furniture_transform", tr_id)
        if pos and gid then
            services.world.transform_radius(pos, math.floor(radius), gid, opts)
        end
    end

    function M.run_mapgen_update(pos, update_ids, om_target, om_special, delay)
        if not pos then
            return
        end
        local omt = pos:project_to("omt")
        if om_target and om_target ~= "" then
            local opts = om_special and { special = M.safe_id("overmap_special", om_special) } or nil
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
            local ug = M.safe_id("update_mapgen", update_id)
            if ug then
                local ur = services.mapgen.update_token(ug)
                if ur.ok and ur.value then
                    if delay then
                        services.mapgen.schedule_update(
                            tile.value, ur.value,
                            services.time.duration_from_turns(math.max(1, math.floor(delay)))
                        )
                    else
                        services.mapgen.run_update(tile.value, ur.value)
                    end
                end
            end
        end
    end

    function M.pos_terrain_id(pos)
        return pos and services.gameplay.environment.terrain_id(pos) or nil
    end

    function M.pos_furniture_id(pos)
        return pos and services.gameplay.environment.furniture_id(pos) or nil
    end

    function M.pos_terrain_has_flag(pos, flag)
        local fg = M.safe_id("json_flag", flag)
        return pos ~= nil and fg ~= nil and services.gameplay.environment.terrain_has_flag(pos, flag) == true
    end

    function M.pos_furniture_has_flag(pos, flag)
        local fg = M.safe_id("json_flag", flag)
        return pos ~= nil and fg ~= nil and services.gameplay.environment.furniture_has_flag(pos, flag) == true
    end

    function M.mons_nearby(actor, ids, rad, loc)
        local pos = loc or M.creature_pos(actor)
        if not pos then
            return 0
        end
        local gids = nil
        if ids and #ids > 0 then
            gids = {}
            for _, id in ipairs(ids) do
                local g = M.safe_id("monster", id)
                if g then
                    table.insert(gids, g)
                end
            end
        end
        local r = services.monsters.count_nearby(pos, gids, { radius = math.floor(rad or 1000), attitude = "both" })
        return (r.ok and r.value) or 0
    end

    function M.chars_nearby(actor, rad, attitude)
        local s = M.char_snap(actor)
        if not s or not s.creature then
            return 0
        end
        local r = services.characters.count_nearby(
            s.creature.position,
            actor,
            { radius = math.floor(rad or 1000), attitude = attitude or "any" }
        )
        return (r.ok and r.value) or 0
    end

    function M.species_nearby(actor, species_ids, rad, loc)
        local pos = loc or M.creature_pos(actor)
        if not pos then
            return 0
        end
        local gids = {}
        for _, sp in ipairs(species_ids) do
            local g = M.safe_id("species", sp)
            if g then
                table.insert(gids, g)
            end
        end
        if #gids == 0 then
            return 0
        end
        local r = services.monsters.count_species_nearby(pos, gids, { radius = math.floor(rad or 1000), attitude = "both" })
        return (r.ok and r.value) or 0
    end

    function M.emit_sound_at(pos, volume, kind, message, ambient)
        if pos then
            services.sound.emit(pos, volume, kind, message, ambient)
        end
    end
end
