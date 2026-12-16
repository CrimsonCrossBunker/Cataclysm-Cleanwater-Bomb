-- Vehicle, artisan, toolweapon, armor debug, and drinking-target hooks migrated from eoc_items_vehicles.lua.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services
local H = require("logic.shared.items_factions_helpers")

local LUMBERMILL_PRICES = {
    { key = "number_fabricate_2x4", unit_price = 1 },
    { key = "number_fabricate_plank_short", unit_price = 0.7 },
    { key = "number_fabricate_plank_long", unit_price = 1.5 },
    { key = "number_fabricate_wooden_post", unit_price = 1 },
    { key = "number_fabricate_wooden_post_short", unit_price = 0.7 },
    { key = "number_fabricate_wooden_post_long", unit_price = 1.5 },
    { key = "number_fabricate_wood_panel", unit_price = 8 },
    { key = "number_fabricate_wood_sheet", unit_price = 16 },
    { key = "number_fabricate_wood_beam", unit_price = 25 },
    { key = "number_fabricate_log", unit_price = 5 },
}

local VALID_DRINK_THRESHS = {
    "THRESH_CRUSTACEAN",
    "THRESH_INSECT",
    "THRESH_CEPHALOPOD",
    "THRESH_GASTROPOD",
}

local INVALID_DRINK_SPECIES = {
    "ZOMBIE", "MAMMAL", "AMPHIBIAN", "BIRD", "CYBORG", "REPTILE", "FISH",
    "KRAKEN", "MUTANT", "NETHER", "MIGO", "FUNGUS", "SLIME", "LEECH_PLANT",
    "INSECT", "CENTIPEDE", "INSECT_FLYING", "SPIDER", "PLANT", "MOLLUSK",
    "WORM", "ROBOT", "HORROR", "ABERRATION",
}

local function can_book_combustion_explode(p)
    return type(p) == "table" and p.explode_loc ~= nil
end

hooks.define {
    id = "dda:items_vehicles.book_combustion_explode",
    kind = "action",
    params = {
        actor = "creature?",
        explode_loc = "tripoint?",
    },
    when = can_book_combustion_explode,
    run = function(p)
        if not can_book_combustion_explode(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        if actor then
            services.characters.explosion(actor, {
                power = 50000,
                distance_factor = 0.1,
                max_noise = 35,
                target = p.explode_loc,
            })
        end
        return true
    end,
}

local function run_combustion_item(p, _kind)
    local actor = H.resolve_actor(p)
    local item_handle = H.resolve_item(p)
    local pos = (p and p.explode_loc) or H.find_location(actor, {})
    if pos then
        hooks.call("dda:items_vehicles.book_combustion_explode", {
            actor = actor,
            explode_loc = pos,
        })
    end
    return item_handle ~= nil or pos ~= nil
end

hooks.define {
    id = "dda:items_vehicles.book_combustion_explode_2",
    kind = "action",
    params = {
        actor = "creature?",
        target_item = "item?",
        item = "item?",
        explode_loc = "tripoint?",
    },
    run = function(p)
        return run_combustion_item(p, "books")
    end,
}

hooks.define {
    id = "dda:items_vehicles.manuals_combustion_explode",
    kind = "action",
    params = {
        actor = "creature?",
        target_item = "item?",
        item = "item?",
        explode_loc = "tripoint?",
    },
    run = function(p)
        return run_combustion_item(p, "manuals")
    end,
}

hooks.define {
    id = "dda:items_vehicles.book_combustion",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
        spell_level = "number?",
    },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.run_map_items(actor, {
            min_r = 0,
            max_r = 24,
            mode = "all",
            criteria = { { category = "books" } },
            need_positions = true,
            on_item = function(item, item_pos)
                hooks.call("dda:items_vehicles.book_combustion_explode_2", {
                    actor = actor,
                    target_item = item,
                    explode_loc = item_pos,
                })
            end,
        })
        H.run_map_items(actor, {
            min_r = 0,
            max_r = 24,
            mode = "all",
            criteria = { { category = "manuals" } },
            need_positions = true,
            on_item = function(item, item_pos)
                hooks.call("dda:items_vehicles.manuals_combustion_explode", {
                    actor = actor,
                    target_item = item,
                    explode_loc = item_pos,
                })
            end,
        })
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.lumbermill_fabricate_cleanup",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
    },
    run = function(p)
        local npc = H.resolve_target(p)
        H.set_var(npc, "timer_fabricate_waiting", nil)
        H.set_var(npc, "number_fabricate_price", nil)
        H.set_var(npc, "number_fabricate_wait", nil)
        for i = 1, #LUMBERMILL_PRICES do
            H.set_var(npc, LUMBERMILL_PRICES[i].key, nil)
        end
        return true
    end,
}

local function can_lumbermill_fabricate_order(p)
    return type(p) == "table" and p.name ~= nil and p.max ~= nil
end

hooks.define {
    id = "dda:items_vehicles.lumbermill_fabricate_order",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
        name = "any?",
        max = "number?",
    },
    when = can_lumbermill_fabricate_order,
    run = function(p)
        if not can_lumbermill_fabricate_order(p) then
            return false
        end
        local npc = H.resolve_target(p)
        local item_key = "number_fabricate_" .. tostring(p.name)
        local cur = math.floor(H.var_num(npc, item_key))
        local res = services.interaction.input_number(services.translate(""), cur)
        if res and res.accepted ~= false and res.value ~= nil then
            H.set_var(npc, item_key, H.clamp(res.value, 0, tonumber(p.max) or 0))
        end
        local price = 0
        for i = 1, #LUMBERMILL_PRICES do
            local spec = LUMBERMILL_PRICES[i]
            price = price + spec.unit_price * H.var_num(npc, spec.key)
        end
        H.set_var(npc, "number_fabricate_price", price)
        H.set_var(npc, "number_fabricate_wait", math.max(1, math.ceil(price / 150)))
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.armor_info_test_nested",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
        target_item = "item?",
        item = "item?",
        id = "any?",
    },
    run = function(p)
        local actor = H.resolve_actor(p)
        local target_item = H.resolve_item(p)
        local target_creature = H.resolve_target(p)
        local bp_id = p and p.id and tostring(p.id) or ""
        local coverage = target_creature and H.char_coverage(target_creature, bp_id) or 0
        local encumbrance = target_creature and H.char_encumbrance(target_creature, bp_id) or 0
        if coverage > 0 then
            local vars = { coverage = coverage, encumbrance = encumbrance }
            H.msg("  <npc_name>", "neutral", actor, target_item or target_creature, vars)
            H.msg("  coverage:<context_val:coverage>", "neutral", actor, target_item or target_creature, vars)
            H.msg("  encumbrance:<context_val:encumbrance>", "neutral", actor, target_item or target_creature, vars)
        end
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.armor_info_test",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local pg = services.registry.list("body_part", { limit = 5000 })
        for _, entry in ipairs((pg and pg.items) or {}) do
            local bp_id = H.id_str(entry.id) or tostring(entry)
            H.msg("[<context_val:id>]", "neutral", actor, nil, { id = bp_id })
            H.run_inv_items(actor, {
                slot = "worn",
                mode = "all",
                on_item = function(item)
                    hooks.call("dda:items_vehicles.armor_info_test_nested", {
                        actor = actor,
                        target_item = item,
                        id = bp_id,
                    })
                end,
            })
        end
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.blacksmith_weapon_cleanup",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
    },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.set_var(actor, "general_artisans_blacksmith_weapon", nil)
        H.set_var(actor, "general_artisans_blacksmith_weapon_type", nil)
        H.set_var(actor, "number_artisans_blacksmith_weapon_wait", nil)
        H.set_var(actor, "number_artisans_blacksmith_weapon_cost", nil)
        H.set_var(actor, "timer_artisans_u_waiting_on_weapon", nil)
        return true
    end,
}

local function can_blacksmith_choose(p)
    return type(p) == "table" and p.name ~= nil and p.cost ~= nil and p.wait ~= nil
end

hooks.define {
    id = "dda:items_vehicles.blacksmith_weapon_choose_type",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
        name = "any?",
        cost = "any?",
        wait = "any?",
    },
    when = can_blacksmith_choose,
    run = function(p)
        if not can_blacksmith_choose(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        hooks.call("dda:items_vehicles.blacksmith_weapon_cleanup", { actor = actor, target = H.resolve_target(p) })
        H.set_var(actor, "general_artisans_blacksmith_weapon_type", tostring(p.name))
        H.set_var(actor, "number_artisans_blacksmith_weapon_cost", tonumber(p.cost) or 0)
        H.set_var(actor, "number_artisans_blacksmith_weapon_wait", tonumber(p.wait) or 0)
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.gunsmith_cleanup",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
    },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.set_var(actor, "general_artisans_gunsmith_ammo", nil)
        H.set_var(actor, "number_artisans_gunsmith_sum0", nil)
        H.set_var(actor, "number_artisans_gunsmith_sum1", nil)
        H.set_var(actor, "number_artisans_gunsmith_sum3", nil)
        H.set_var(actor, "number_artisans_gunsmith_sum5", nil)
        H.set_var(actor, "number_artisans_gunsmith_wait", nil)
        H.set_var(actor, "timer_artisans_u_waiting_on_rounds", nil)
        return true
    end,
}

local function can_gunsmith_item(p)
    return type(p) == "table" and p.item ~= nil and p.coeff ~= nil
end

hooks.define {
    id = "dda:items_vehicles.gunsmith_source",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
        item = "any?",
        coeff = "any?",
    },
    when = can_gunsmith_item,
    run = function(p)
        if not can_gunsmith_item(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.consume_item(actor, tostring(p.item), 100, 0)
        local cur = H.var_num(actor, "number_artisans_gunsmith_credit")
        H.set_var(actor, "number_artisans_gunsmith_credit", cur + (tonumber(p.coeff) or 0))
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.gunsmith_target",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
        item = "any?",
        coeff = "any?",
    },
    when = can_gunsmith_item,
    run = function(p)
        if not can_gunsmith_item(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        local coeff = tonumber(p.coeff) or 0
        H.set_var(actor, "general_artisans_gunsmith_ammo", tostring(p.item))
        H.set_var(actor, "number_artisans_gunsmith_sum0", math.ceil(coeff / 2))
        H.set_var(actor, "number_artisans_gunsmith_sum1", coeff * 2)
        H.set_var(actor, "number_artisans_gunsmith_sum3", coeff * 6)
        H.set_var(actor, "number_artisans_gunsmith_sum5", coeff * 10)
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.item_transporter_test_1",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local pos = H.find_location(actor, {})
        if pos then
            H.set_var(actor, "eoc_sample_item_transporter_loc", pos)
        end
        H.set_var(actor, "eoc_sample_item_transporter_set_coordinates", "yes")
        H.msg("Set coordinates: <u_val:eoc_sample_item_transporter_loc>", "neutral", actor)
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.item_transporter_test_2_run",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
        target_item = "item?",
        item = "item?",
    },
    run = function(p)
        local actor = H.resolve_actor(p)
        local tgt = H.resolve_item(p) or H.resolve_target(p)
        H.msg("Transported: <npc_name>", "neutral", actor, tgt)
        local dest = H.get_tripoint(actor, "eoc_sample_item_transporter_loc")
        if tgt and dest then
            H.teleport(tgt, dest)
        end
        return true
    end,
}

local function can_item_transporter_test_2(p)
    local actor = H.resolve_actor(p)
    return H.var_str(actor, "eoc_sample_item_transporter_set_coordinates", "") == "yes"
end

hooks.define {
    id = "dda:items_vehicles.item_transporter_test_2.can",
    kind = "query",
    params = { actor = "creature?" },
    run = can_item_transporter_test_2,
}

hooks.define {
    id = "dda:items_vehicles.item_transporter_test_2",
    kind = "action",
    params = { actor = "creature?" },
    when = can_item_transporter_test_2,
    run = function(p)
        if not can_item_transporter_test_2(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        H.run_inv_items(actor, {
            mode = "manual_mult",
            title = "Transport what?",
            on_item = function(item)
                hooks.call("dda:items_vehicles.item_transporter_test_2_run", {
                    actor = actor,
                    target_item = item,
                })
            end,
        })
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.item_transporter_test",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local can_exec = hooks.query("dda:items_vehicles.item_transporter_test_2.can", { actor = actor })
        local choices = {
            {
                id = "1",
                label = H.expand_text("Set coordinates", actor),
                description = H.expand_text("Target current coordinates.", actor),
                enabled = true,
                hotkey = "a",
            },
            {
                id = "2",
                label = H.expand_text("Execute transport", actor),
                description = H.expand_text("Transport items to target coordinates", actor),
                enabled = can_exec == true,
                hotkey = "b",
            },
        }
        local res = services.interaction.choose(choices, {
            title = H.expand_text("Select an option", actor),
            allow_cancel = false,
        })
        if res and res.accepted and res.id == "1" then
            hooks.call("dda:items_vehicles.item_transporter_test_1", { actor = actor })
        elseif res and res.accepted and res.id == "2" then
            hooks.call("dda:items_vehicles.item_transporter_test_2", { actor = actor })
        end
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.map_item_test_run",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
        target_item = "item?",
        item = "item?",
        loc = "tripoint?",
    },
    run = function(p)
        local tgt = H.resolve_item(p) or H.resolve_target(p)
        if tgt and p and p.loc then
            H.teleport(tgt, p.loc)
        end
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.map_item_test1",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local loc = H.find_location(actor, {})
        H.run_map_items(actor, {
            pos = loc,
            min_r = 1,
            max_r = 10,
            mode = "manual_mult",
            title = "Test: Item collection",
            on_item = function(item)
                hooks.call("dda:items_vehicles.map_item_test_run", {
                    actor = actor,
                    target_item = item,
                    loc = loc,
                })
            end,
        })
        H.msg("Items rolled at your feet.", "neutral", actor)
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.map_item_test2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        local loc = H.find_location(actor, { adj = { dx = 0, dy = 1, dz = 0 } })
        H.spawn_world_item(loc, "bottle_plastic", 1)
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.mininuke_record",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.set_var(actor, "mininuke_activated", H.var_num(actor, "mininuke_activated") + 1)
        return true
    end,
}

ccb.runtime.handler("dda:ev_activates_mininuke", function(payload)
    local actors = (payload and payload.actors) or {}
    local actor = actors.character or actors.avatar_id or services.characters.avatar()
    hooks.call("dda:items_vehicles.mininuke_record", { actor = actor })
end)
ccb.runtime.on("game:activates_mininuke", "dda:ev_activates_mininuke")

local function can_print_item_charge(p)
    local item_handle = H.resolve_item(p) or H.resolve_target(p)
    return item_handle ~= nil and H.bionic_power(item_handle, "power_max") > 0
end

hooks.define {
    id = "dda:items_vehicles.print_item_charge",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
        target_item = "item?",
        item = "item?",
    },
    when = can_print_item_charge,
    run = function(p)
        if not can_print_item_charge(p) then
            return false
        end
        local actor = H.resolve_actor(p)
        local item_handle = H.resolve_item(p) or H.resolve_target(p)
        H.set_global("ITEM_POWER", H.bionic_power(item_handle, "power"))
        H.set_global("ITEM_POWER_MAX", H.bionic_power(item_handle, "power_max"))
        H.set_global("ITEM_POWER_PERC", H.bionic_power(item_handle, "power_percentage"))
        H.msg("<global_val:ITEM_POWER> / <global_val:ITEM_POWER_MAX> (<global_val:ITEM_POWER_PERC>%)", "neutral", actor, item_handle)
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.toolweapon_activate",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
        target_item = "item?",
        item = "item?",
        turn_cost = "number?",
        volume = "any?",
        success_message = "any?",
        failure_message = "any?",
        transform_target = "any?",
    },
    run = function(p)
        local actor = H.resolve_actor(p)
        local item_handle = H.resolve_item(p)
        local uw = actor and services.characters.is_underwater(actor) or nil
        if not (uw and uw.ok and uw.value == true) then
            local has_ammo = item_handle and actor and services.items.has_ammo(item_handle, actor)
            if has_ammo and has_ammo.ok and has_ammo.value == true then
                local turn_cost = tonumber(p and p.turn_cost) or 0
                if actor then
                    services.characters.adjust(actor, { moves = -math.floor(turn_cost * 100) })
                end
                local succ = tostring((p and p.success_message) or "")
                H.emit_sound_at(H.creature_pos(actor), math.floor(tonumber(p and p.volume) or 0), "combat", succ, false)
                services.messages.add(succ, "neutral")
                H.transform_item(item_handle, tostring((p and p.transform_target) or ""), { active = true })
            else
                services.messages.add(tostring((p and p.failure_message) or ""), "neutral")
            end
            return true
        end
        H.msg("The <npc_name> won't start underwater.", "neutral", actor, item_handle)
        return false
    end,
}

hooks.define {
    id = "dda:items_vehicles.item_talks_to_you",
    kind = "action",
    params = {
        actor = "creature?",
        target = "creature?",
        target_item = "item?",
        item = "item?",
    },
    run = function(p)
        local actor = H.resolve_actor(p)
        local weapon = H.resolve_item(p) or H.resolve_target(p)
        if H.entity_hp(weapon, "ALL", false) < H.entity_hp(weapon, "bp_null", true) then
            H.msg("Your <npc_name> says \"<schizo_weapon_talk_damaged>\"", "neutral", actor, weapon)
        elseif (H.entity_hp(actor, "ALL", false) * 1.4) < H.entity_hp(actor, "bp_null", true) then
            H.msg("Your <npc_name> says \"<schizo_weapon_talk_bleeding>\"", "neutral", actor, weapon)
        else
            local s = H.char_snap(actor)
            local can_see = not (s and s.senses and s.senses.can_see == false)
            if can_see and H.mons_nearby(actor, {}, 10, nil) >= 1 then
                H.msg("Your <npc_name> says \"<schizo_weapon_talk_monster>\"", "neutral", actor, weapon)
            else
                H.msg("Your <npc_name> says \"<schizo_weapon_talk_misc>\"", "neutral", actor, weapon)
            end
        end
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.target_valid_drink",
    kind = "query",
    params = {
        actor = "creature?",
        target = "creature?",
    },
    run = function(p)
        local target = H.resolve_target(p) or H.resolve_actor(p, false)
        if not target then
            return false
        end
        if H.has_flag(target, "BLEED_IMMUNE") or H.has_trait(target, "ACIDBLOOD") then
            return false
        end
        if H.has_any_trait(target, VALID_DRINK_THRESHS) then
            return false
        end
        for i = 1, #INVALID_DRINK_SPECIES do
            if H.has_species(target, INVALID_DRINK_SPECIES[i]) then
                return false
            end
        end
        return true
    end,
}

hooks.define {
    id = "dda:items_vehicles.weapon_talk_hallucination",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        if not actor then
            return false
        end
        if not H.has_effect(actor, "sleep")
           and not H.has_effect(actor, "took_thorazine")
           and (H.has_trait(actor, "SCHIZOPHRENIC") or H.has_effect(actor, "hallu")) then
            local cs = H.char_snap(actor)
            if cs and cs.creature and cs.creature.has_weapon == true then
                H.run_inv_items(actor, {
                    slot = "wielded",
                    mode = "all",
                    on_item = function(item)
                        hooks.call("dda:items_vehicles.item_talks_to_you", {
                            actor = actor,
                            target_item = item,
                        })
                    end,
                })
            else
                hooks.call("dda:character_needs.minor_hallucinations", { actor = actor })
            end
            return true
        end
        hooks.call("dda:character_needs.minor_hallucinations", { actor = actor })
        return false
    end,
}
