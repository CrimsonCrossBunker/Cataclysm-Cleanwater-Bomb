-- Idiomatic semantic helpers shared by migrated CCB mods.
--
-- Each helper replaces a single-line macro block or closure that the EOC
-- transpiler used to inline at every call site.  The helper bodies keep the
-- exact service calls, guards, and return values of the inlined code.
local ccb = require("ccb")
local services = ccb.services

local M = {}

local function define(H, name, fn)
    if H[name] == nil then
        H[name] = fn
    end
end

local function attach_math(H)
    -- Assignment operators emitted by EOC arithmetic ("=", "+=", "-=", "*=", "/=").
    define(H, "apply_op", function(cur, val, op)
        if op == "=" then return val end
        if op == "+=" then return cur + val end
        if op == "-=" then return cur - val end
        if op == "*=" then return cur * val end
        return cur / val
    end)
end

local function attach_positions(H)
    define(H, "creature_pos", function(actor)
        local cs = H.creature_snap(actor)
        return cs and cs.position
    end)
    define(H, "creature_z", function(actor)
        local cs = H.creature_snap(actor)
        return cs and cs.position and cs.position.z or 0
    end)
    define(H, "char_near_om_loc", function(actor, loc_id, radius)
        local s = H.char_snap(actor)
        if not s or not s.creature then return false end
        return services.overmap.matches_location_near(s.creature.position:project_to('omt'), loc_id, radius)
    end)
    define(H, "char_om_closest", function(actor, opts)
        local s = H.char_snap(actor)
        if not s or not s.creature then return false end
        return services.overmap.closest(s.creature.position:project_to('omt'), opts).ok == true
    end)
end

local function attach_environment(H)
    local function env()
        return services.gameplay.environment
    end
    define(H, "pos_terrain_id", function(pos)
        if not pos then return nil end
        return env().terrain_id(pos)
    end)
    define(H, "char_terrain_id", function(actor)
        local s = H.char_snap(actor)
        if not s or not s.creature then return nil end
        return env().terrain_id(s.creature.position)
    end)
    define(H, "pos_furniture_id", function(pos)
        if not pos then return nil end
        return env().furniture_id(pos)
    end)
    define(H, "pos_terrain_has_flag", function(pos, flag)
        local fg = H.safe_id('json_flag', flag)
        return pos ~= nil and fg ~= nil and env().terrain_has_flag(pos, flag)
    end)
    define(H, "pos_furniture_has_flag", function(pos, flag)
        local fg = H.safe_id('json_flag', flag)
        return pos ~= nil and fg ~= nil and env().furniture_has_flag(pos, flag)
    end)
    define(H, "char_terrain_has_flag", function(actor, flag)
        local s = H.char_snap(actor)
        local fg = H.safe_id('json_flag', flag)
        if not s or not s.creature or not fg then return false end
        return env().terrain_has_flag(s.creature.position, flag)
    end)
    define(H, "creature_terrain_has_flag", function(actor, flag)
        local s = H.creature_snap(actor)
        local fg = H.safe_id('json_flag', flag)
        if not s or not s.position or not fg then return false end
        return env().terrain_has_flag(s.position, flag)
    end)
    define(H, "pos_in_field", function(pos, field)
        local fg = H.safe_id('field', field)
        return pos ~= nil and fg ~= nil and env().field_exists(pos, field, true)
    end)
    define(H, "char_in_field", function(actor, field)
        local s = H.char_snap(actor)
        local fg = H.safe_id('field', field)
        if not s or not s.creature or not fg then return false end
        return env().field_exists(s.creature.position, field, true)
    end)
    define(H, "pos_is_outside", function(pos)
        return pos ~= nil and env().is_outside(pos) == true
    end)
end

local function attach_inventory(H)
    local function wielded_matches(actor, kind, id)
        local g = H.safe_id(kind, id)
        return actor ~= nil and g ~= nil and services.inventory.wielded_matches(actor, g).value == true
    end
    define(H, "wielded_has_flag", function(actor, flag)
        return wielded_matches(actor, 'json_flag', flag)
    end)
    define(H, "wielded_has_skill", function(actor, skill)
        return wielded_matches(actor, 'skill', skill)
    end)
    define(H, "wielded_has_ammo", function(actor, ammo)
        return wielded_matches(actor, 'ammunition', ammo)
    end)
    define(H, "remove_item", function(actor, item_id)
        local g = H.safe_id('item', item_id)
        if g and actor then services.inventory.remove_type(actor, g) end
    end)
    define(H, "set_item_flag", function(item, flag, enabled)
        local g = H.safe_id('json_flag', flag)
        if item and g then services.items.set_flag(item, g, enabled) end
    end)
    define(H, "transform_item", function(item, target_id, opts)
        local g = H.safe_id('item', target_id)
        if item and g then services.items.transform(item, g, opts) end
    end)
    define(H, "has_software", function(actor, software_id, count, device_id)
        local ig = H.safe_id('item', software_id)
        if not ig or not actor then return false end
        local dg = (device_id ~= nil) and H.safe_id('item', device_id) or nil
        local r = services.inventory.has_software(actor, ig, count, dg)
        return r.ok and r.value == true
    end)
    -- Activates an item action targeting the user's current position.
    define(H, "activate_item_action", function(item, user, action)
        local p = H.creature_pos(user)
        if item and user and p then services.items.activate(item, user, action, { target = p }) end
    end)
end

local function attach_character(H)
    define(H, "remove_effect", function(actor, effect_id, body_part)
        local eg = H.safe_id('effect', effect_id)
        local bp = (body_part ~= nil) and H.safe_id('body_part', body_part) or nil
        if actor and eg then services.effects.remove(actor, eg, bp) end
    end)
    define(H, "remove_morale", function(actor, morale_id)
        local g = H.safe_id('morale', morale_id)
        if actor and g then services.morale.remove(actor, g) end
    end)
    define(H, "grant_mutation", function(actor, trait_id)
        local g = H.safe_id('mutation', trait_id)
        if actor and g then services.mutations.grant(actor, g) end
    end)
    define(H, "activate_mutation", function(actor, trait_id)
        local g = H.safe_id('mutation', trait_id)
        if actor and g then services.mutations.invoke_activation(actor, g, true) end
    end)
    define(H, "deactivate_mutation", function(actor, trait_id)
        local g = H.safe_id('mutation', trait_id)
        if actor and g then services.mutations.invoke_activation(actor, g, false) end
    end)
    define(H, "adjust_vitamin", function(actor, vitamin_id, val, op)
        local g = H.safe_id('vitamin', vitamin_id)
        if not (actor and g) then return end
        local r = services.needs.get_vitamin(actor, g)
        local cur = (r.ok and r.value) or 0
        services.needs.set_vitamin(actor, g, math.floor(H.apply_op(cur, val, op) + 0.5))
    end)
    define(H, "adjust_calories", function(actor, val, op, ignore_weariness)
        if not actor then return end
        if op == '=' then
            services.needs.set_calories(actor, math.floor(val + 0.5))
            return
        end
        local cur = (((H.char_snap(actor) or {}).needs or {}).stored_kcal or 0)
        local delta
        if op == '+=' then delta = val
        elseif op == '-=' then delta = -val
        elseif op == '*=' then delta = cur * val - cur
        else delta = cur / val - cur
        end
        services.needs.modify_calories(actor, math.floor(delta + 0.5), ignore_weariness)
    end)
    define(H, "damage_creature", function(actor, damage_type, amount, body_part)
        local g = H.safe_id('damage_type', damage_type)
        if g and actor then
            services.creatures.damage(actor, g, amount, { body_part = H.safe_id('body_part', body_part) })
        end
    end)
    define(H, "kill_creature", function(target)
        if not target then return end
        local cs = H.creature_snap(target)
        if cs and cs.kind == 'monster' then services.monsters.die(target) else services.characters.die(target) end
    end)
end

local function attach_spells(H)
    define(H, "spell_exp_for_level", function(spell_id, level)
        local g = H.safe_id('spell', spell_id)
        return (g and services.spells.experience_for_level(g, math.floor(level))) or 0
    end)
    define(H, "adjust_spell_exp", function(actor, spell_id, val, op)
        local g = H.safe_id('spell', spell_id)
        if not (actor and g) then return end
        local cur = H.char_spell_exp(actor, spell_id)
        services.spells.set_experience(actor, g, math.floor(H.apply_op(cur, val, op) + 0.5), true)
    end)
    define(H, "creature_cast_spell", function(caster, spell_id, opts)
        if not caster then return end
        local cs = H.creature_snap(caster)
        H.eoc_cast_spell(caster, spell_id, (cs and cs.kind == 'monster'), opts)
    end)
end

local function attach_factions(H)
    define(H, "faction_rep", function(faction_id, field)
        local g = H.safe_id('faction', faction_id)
        local r = g and services.factions.get(g)
        return (r and r.ok and r.value and r.value.reputation and r.value.reputation[field]) or 0
    end)
    -- Only "=", "+=" and "-=" are valid reputation operators.
    define(H, "adjust_faction_rep", function(faction_id, field, val, op)
        local g = H.safe_id("faction", faction_id)
        if not g then return end
        local r = services.factions.get(g)
        local cur = (r.ok and r.value and r.value.reputation and r.value.reputation[field]) or 0
        services.factions.set_reputation(g, { [field] = math.floor(H.apply_op(cur, val, op) + 0.5) })
    end)
end

local function attach_world(H)
    define(H, "transform_pos_radius", function(pos, radius, transform_id, opts)
        local g = H.safe_id('terrain_furniture_transform', transform_id)
        if pos and g then services.world.transform_radius(pos, radius, g, opts) end
    end)
    define(H, "emit_sound_at", function(pos, volume, kind, message, ambient)
        if pos then services.sound.emit(pos, volume, kind, message, ambient) end
    end)
    define(H, "spawn_world_item", function(pos, item_id, count)
        local g = H.safe_id('item', item_id)
        if pos and g then services.world.spawn_item(pos, g, count) end
    end)
    -- Runs (or, with a delay in turns, schedules) mapgen updates on the overmap
    -- tile at pos, optionally redirected to the nearest om_target tile.
    define(H, "run_mapgen_update", function(pos, update_ids, om_target, om_special, delay)
        if not pos then return end
        local omt = pos:project_to('omt')
        if om_target and om_target ~= '' then
            local opts = om_special and { special = H.safe_id('overmap_special', om_special) } or nil
            omt = services.overmap.find_target(omt, om_target, opts)
        end
        if not omt then return end
        local tile = services.overmap.tile_token(omt)
        if not (tile.ok and tile.value) then return end
        for _, update_id in ipairs(update_ids) do
            local ug = H.safe_id('update_mapgen', update_id)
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
    end)
end

local function attach_missions(H)
    define(H, "assign_mission", function(actor, mission_id)
        local g = H.safe_id('mission', mission_id)
        if not (actor and g) then return end
        local res = services.missions.reserve(g)
        if res.ok and res.value and res.value.token then services.missions.assign(actor, res.value.token) end
    end)
    define(H, "abandon_mission", function(actor, mission_id)
        if not actor then return end
        local page = services.missions.active(actor, { limit = 64 })
        for _, m in ipairs((page and page.items) or {}) do
            if m.id and m.id.value == mission_id and m.token then
                services.missions.abandon(actor, m.token)
                break
            end
        end
    end)
end

local function attach_dispatch(H, E)
    -- Schedules a runtime handler key (for example "eoc:EOC_FOO") after turns.
    define(H, "schedule_eoc", function(turns, handler_key)
        local t = math.max(1, turns)
        if services.characters then ccb.tasks.after(t, handler_key, nil) end
    end)
    -- Appends one EOC menu choice.  spec fields: index, eoc, label,
    -- description, hotkey, show_disabled.
    define(H, "add_eoc_choice", function(ctx, choices, targets, spec)
        local cond = E.cond[spec.eoc]
        local enabled = (cond == nil or cond(ctx) == true)
        if enabled or spec.show_disabled then
            local key = tostring(spec.index)
            table.insert(choices, {
                id = key,
                label = spec.label,
                description = spec.description,
                enabled = enabled,
                hotkey = spec.hotkey,
            })
            targets[key] = spec.eoc
        end
    end)
end

function M.attach(H, E)
    attach_math(H)
    attach_positions(H)
    attach_environment(H)
    attach_inventory(H)
    attach_character(H)
    attach_spells(H)
    attach_factions(H)
    attach_world(H)
    attach_missions(H)
    attach_dispatch(H, E)
    return H
end

return M
