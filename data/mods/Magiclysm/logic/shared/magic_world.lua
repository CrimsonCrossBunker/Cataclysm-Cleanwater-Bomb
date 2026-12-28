-- World, inventory, item, formula, and shared hook builder helpers for Magiclysm.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local MW = {}
local ENV = services.gameplay.environment

function MW.attach(core)
    local W = {}

    function W.magiclysm_mod_opts()
        local mgid = core.safe_id("mod", "magiclysm")
        return mgid and { mod = mgid } or {}
    end

    function W.jm_limit_caster_level_boost(boost, school_lvl)
        return math.floor(math.min(boost, 1 + (school_lvl / 5)))
    end

    function W.apply_school_level_boost(actor, school_id, raw_boost)
        core.set_var(actor, "level_boost", raw_boost)
        local gid = core.safe_id("mutation", school_id)
        if not (actor and gid) then
            return
        end
        local capped = W.jm_limit_caster_level_boost(
            core.var_num(actor, "level_boost"),
            core.school_level(actor, school_id)
        )
        services.spells.set_school_level_adjustment(actor, gid, capped)
    end

    function W.add_school_level(actor, school_id, delta)
        local gid = core.safe_id("mutation", school_id)
        if not (actor and gid) then
            return
        end
        local cur = 0
        local r = services.spells.school_level_adjustment(actor, gid)
        if r and r.ok and r.value then
            cur = r.value
        end
        services.spells.set_school_level_adjustment(actor, gid, cur + delta)
    end

    function W.proficiency_percent(actor, prof_id)
        local gid = core.safe_id("proficiency", prof_id)
        if not (actor and gid) then
            return 0
        end
        local r = services.proficiencies.get(actor, gid)
        if not (r and r.ok and r.value) then
            return 0
        end
        return (r.value.practice or 0) * 100
    end

    function W.has_proficiency(actor, prof_id)
        if not actor then
            return false
        end
        local r = services.proficiencies.has_id_text(actor, prof_id)
        return r ~= nil and r.ok == true and r.value == true
    end

    function W.jm_proficiency_modifier(actor, prefix)
        return 1 + (
            W.proficiency_percent(actor, prefix .. "_beginner") / 1000
            + W.proficiency_percent(actor, prefix .. "_apprentice") / 1000
            + W.proficiency_percent(actor, prefix .. "_master") / 1000
        )
    end

    function W.jm_npc_transform_damage_mod(caster)
        return 1
            + (W.has_proficiency(caster, "prof_magic_transformation_beginner") and 0.1 or 0)
            + (W.has_proficiency(caster, "prof_magic_transformation_apprentice") and 0.15 or 0)
            + (W.has_proficiency(caster, "prof_magic_transformation_master") and 0.2 or 0)
    end

    function W.jm_mc_spell_cost_train_factor(actor, cost, min_factor, max_factor)
        local max_mana = math.max(1, core.char_mana(actor, "maximum"))
        return math.max(min_factor, math.min(max_factor,
            max_factor - ((((min_factor * math.max(0, cost)) / max_mana) * max_factor) / min_factor)))
    end

    function W.jm_mc_spell_train_focus_factor(focus, level)
        if level > 15 then
            return ((math.max(20, focus) - 50) / 100) + 0.5
        end
        return 1
    end

    function W.define_perk_level_up(hook_id, perk_trait, school_id)
        hooks.define({
            id = hook_id,
            kind = "action",
            params = { actor = "character?" },
            when = function(p)
                return core.has_trait(p.actor, perk_trait)
            end,
            run = function(p)
                if core.has_trait(p.actor, perk_trait) then
                    W.add_school_level(p.actor, school_id, 1)
                end
            end,
        })
    end

    function W.carried_items(actor)
        if not actor then
            return {}
        end
        local r = services.inventory.carried_items(actor)
        return (r and r.ok and r.value) or {}
    end

    function W.worn_items(actor)
        if not actor then
            return {}
        end
        local r = services.inventory.worn_items(actor)
        return (r and r.ok and r.value) or {}
    end

    function W.wielded_items(actor)
        if not actor then
            return {}
        end
        local r = services.items.page({ kind = "character", character = actor, slot = "wielded" }, { recursive = false })
        return (r and r.ok and r.value and r.value.items) or {}
    end

    function W.carried_item_count(actor, item_id)
        local gid = core.safe_id("item", item_id)
        if not (actor and gid) then
            return 0
        end
        local r = services.inventory.items_of_type(actor, gid, false)
        return (r and r.ok and r.value and #r.value) or 0
    end

    function W.carried_charges(actor, item_id)
        local gid = core.safe_id("item", item_id)
        if not (actor and gid) then
            return 0
        end
        local r = services.inventory.resources(actor, gid, 1)
        return (r and r.ok and r.value and r.value.charges) or 0
    end

    function W.has_item(actor, item_id)
        local gid = core.safe_id("item", item_id)
        if not (actor and gid) then
            return false
        end
        local r = services.inventory.has_type(actor, gid)
        return r ~= nil and r.ok == true and r.value == true
    end

    function W.has_items(actor, item_id, count, charges)
        local gid = core.safe_id("item", item_id)
        if not (actor and gid) then
            return false
        end
        local r = services.inventory.has_items(actor, gid, math.floor(count or 1), math.floor(charges or 0))
        return r ~= nil and r.ok == true and r.value == true
    end

    function W.is_wearing(actor, item_id)
        local gid = core.safe_id("item", item_id)
        if not (actor and gid) then
            return false
        end
        local r = services.inventory.is_wearing(actor, gid)
        return r ~= nil and r.ok == true and r.value == true
    end

    function W.consume_item(actor, item_id, count, charges)
        local gid = core.safe_id("item", item_id)
        if actor and gid then
            services.inventory.consume_by_type(actor, gid, math.floor(count or 0), math.floor(charges or 0))
        end
    end

    function W.remove_item_type(actor, item_id)
        local gid = core.safe_id("item", item_id)
        if actor and gid then
            services.inventory.remove_type(actor, gid)
        end
    end

    function W.spawn_item(actor, item_id, count)
        local gid = core.safe_id("item", item_id)
        if actor and gid then
            services.inventory.give(actor, gid, math.floor(count or 1), {})
        end
    end

    function W.destroy_character_item(actor, item, slot_hint)
        if not (actor and item) then
            return
        end
        local pos = core.creature_pos(actor)
        if pos and slot_hint then
            local tr = services.items.transfer(
                item,
                { kind = "character", character = actor, slot = slot_hint },
                { kind = "map_tile", tile = pos },
                1
            )
            if tr and tr.ok and tr.value and tr.value.handle then
                services.world.remove_item(pos, tr.value.handle)
                return
            end
        end
        local ir = services.items.snapshot(item)
        if ir and ir.ok and ir.value and ir.value.id then
            local gid = type(ir.value.id) == "string" and core.safe_id("item", ir.value.id) or ir.value.id
            if gid then
                services.inventory.consume(actor, gid, 1, 0)
            end
        end
    end

    function W.activate_item_action(item, user, action)
        local pos = core.creature_pos(user)
        if item and user and pos then
            services.items.activate(item, user, action, { target = pos })
        end
    end

    function W.item_is_chargeable(item)
        if not item then
            return false
        end
        local ir = services.items.snapshot(item)
        local res = ir and ir.ok and ir.value and ir.value.resources or nil
        return res ~= nil and res.chargeable == true
    end

    function W.item_battery_stats(item)
        if not item then
            return 0, 0
        end
        local ir = services.items.snapshot(item)
        local res = ir and ir.ok and ir.value and ir.value.resources or nil
        if not res or not res.uses_energy then
            return 0, 0
        end
        local cur = res.ammo_remaining or 0
        if not res.chargeable then
            return cur, cur
        end
        local mx = cur + math.max(0, res.ammo_capacity_remaining or 0)
        return cur, mx
    end

    function W.modify_item_battery(item, delta)
        if not item then
            return 0
        end
        local d = math.floor(delta + 0.5)
        if d == 0 then
            return 0
        end
        local ok, res = pcall(services.items.modify_battery_charges, item, d)
        if ok and res and res.ok and res.value then
            return (res.value.after or 0) - (res.value.before or 0)
        end
        return 0
    end

    function W.repair_item_handle(item, factor)
        if not item then
            return false
        end
        local ir = services.items.snapshot(item)
        local cond = ir and ir.ok and ir.value and ir.value.condition or nil
        if not cond then
            return false
        end
        local max_dmg = cond.max_damage or 0
        local cur_dmg = cond.damage or 0
        if max_dmg <= 0 or cur_dmg <= 0 then
            return true
        end
        local repair = math.max(1, math.floor(max_dmg * factor))
        local next_dmg = math.max(0, math.min(max_dmg, cur_dmg - repair))
        services.items.update(item, { damage = next_dmg })
        return true
    end

    function W.terrain_id(pos)
        return pos and ENV.terrain_id(pos) or nil
    end

    function W.terrain_has_flag(pos, flag)
        local fg = core.safe_id("json_flag", flag)
        return pos ~= nil and fg ~= nil and ENV.terrain_has_flag(pos, flag) == true
    end

    function W.char_terrain_id(actor)
        return W.terrain_id(core.creature_pos(actor))
    end

    function W.char_terrain_has_flag(actor, flag)
        return W.terrain_has_flag(core.creature_pos(actor), flag)
    end

    function W.char_on_furniture(actor, furn_id)
        local pos = core.creature_pos(actor)
        return pos ~= nil and ENV.furniture_id(pos) == furn_id
    end

    function W.char_at_om_location(actor, loc_id)
        if type(loc_id) ~= "string" or loc_id == "" then
            return false
        end
        local pos = core.creature_pos(actor)
        if not pos then
            return false
        end
        return services.overmap.matches_location(pos:project_to("omt"), loc_id) == true
    end

    function W.char_near_om_loc(actor, loc_id, radius)
        if type(loc_id) ~= "string" or loc_id == "" then
            return false
        end
        local pos = core.creature_pos(actor)
        if not pos then
            return false
        end
        return services.overmap.matches_location_near(pos:project_to("omt"), loc_id, radius) == true
    end

    function W.is_outside(actor)
        local s = core.char_snap(actor)
        return s ~= nil and s.creature ~= nil and s.creature.outside == true
    end

    function W.is_night()
        return ENV.is_night() == true
    end

    function W.weather_precip()
        local w = services.weather.current()
        if not w then
            return 0
        end
        return (w.precise and w.precise.precipitation_mm_per_hour) or 0
    end

    function W.weather_id()
        local w = services.weather.current()
        return w and w.weather and w.weather.value or nil
    end

    function W.field_strength(actor, fid, loc)
        local pos = loc or core.creature_pos(actor)
        local gid = core.safe_id("field", fid)
        if not (pos and gid) then
            return 0
        end
        return services.world.field_strength(pos, gid) or 0
    end

    function W.chars_nearby(actor, rad, attitude)
        local pos = core.creature_pos(actor)
        if not pos then
            return 0
        end
        local r = services.characters.count_nearby(pos, actor, { radius = math.floor(rad or 1000), attitude = attitude or "any" })
        return (r and r.ok and r.value) or 0
    end

    function W.find_location(actor, om_sel, om_opts, wsel, wopts, adj, z_ovr)
        local base_pos = core.creature_pos(actor)
        if not base_pos then
            return nil
        end
        if om_sel ~= nil then
            local tgt = services.overmap.find_target(base_pos:project_to("omt"), om_sel, om_opts)
            if not tgt then
                return nil
            end
            base_pos = tgt:project_to("ms")
        end
        if wsel ~= nil then
            local wr = services.world.find_location(base_pos, wsel, wopts or {})
            if not (wr and wr.found and wr.position) then
                return nil
            end
            base_pos = wr.position
        elseif wopts and ((wopts.min_radius and wopts.min_radius > 0) or (wopts.max_radius and wopts.max_radius > 0) or wopts.outdoor_only or wopts.passable_only) then
            local wr = services.world.find_location(base_pos, nil, wopts)
            if not (wr and wr.found and wr.position) then
                return nil
            end
            base_pos = wr.position
        end
        if adj then
            local x = (base_pos.x or 0) + (adj.dx or 0)
            local y = (base_pos.y or 0) + (adj.dy or 0)
            local z = z_ovr and (adj.dz or 0) or ((base_pos.z or 0) + (adj.dz or 0))
            base_pos = services.coords.tripoint_abs_ms(x, y, z)
        end
        return base_pos
    end

    function W.teleport(actor, pos, opts)
        if not (actor and pos) then
            return
        end
        if core.is_monster(actor) then
            services.relocation.teleport_creature(actor, pos, opts)
        else
            services.relocation.teleport_character(actor, pos, opts)
        end
    end

    function W.resolve_event_actor(event)
        local actors = (event and event.actors) or {}
        local actor = actors.speaker or actors.avatar_id or actors.character
            or actors.attacker or actors.killer or actors.npc
        if not actor then
            actor = services.characters.avatar()
        end
        local target = actors.interlocutor or actors.item or actors.victim or nil
        local data = (event and event.data) or {}
        return actor, target, data
    end

    function W.expand_template(msg_key, replacements)
        local text = services.translate(msg_key)
        if not replacements then
            return text
        end
        for token, value in pairs(replacements) do
            local safe = tostring(value or ""):gsub("%%", "%%%%")
            text = text:gsub(token, safe)
        end
        return text
    end

    for k, v in pairs(W) do
        core[k] = v
    end
    return W
end

return MW
