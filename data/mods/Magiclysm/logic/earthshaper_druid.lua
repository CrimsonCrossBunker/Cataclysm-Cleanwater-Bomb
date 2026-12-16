-- Magiclysm earthshaper spells, earth gate, granite aegis, and map hooks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local MH = require("logic.shared.magic_helpers")

local services = ccb.services

local GRANITE_AEGIS_TERRAINS = {
    t_rock_floor_no_roof = true, t_rock_floor = true, t_dirtfloor_no_roof = true,
    t_clay = true, t_claymound = true, t_claymound_underground = true,
    t_sandmound = true, t_dirtmoundfloor = true, t_dirt = true,
    t_dirt_underground = true, t_forestfloor = true, t_grass = true,
    t_grass_tall = true, t_grass_dead = true, t_grass_white = true,
    t_moss = true, t_soil = true, t_dirtmound = true, t_region_soil = true,
    t_pit_shallow = true, t_pit = true, t_puddle_underground = true,
    t_mud = true, t_mud_underground = true, t_concrete_y = true,
    t_concrete = true, t_thconc_y_olight = true, t_thconc_warning = true,
    t_thconc_y = true, t_thconc_r = true, t_thconc_floor = true,
    t_strconc_floor = true, t_strconc_floor_olight = true,
    t_strconc_floor_no_roof = true, t_railroad_rubble = true,
}

local SLEEP_IN_EARTH_DISALLOWED = {
    t_grass_alien = true, t_vitrified_sand = true, t_pit_corpsed = true,
    t_fungus = true, t_glassed_sand = true, t_rubber_mulch = true,
    t_swater_surf = true, t_woodchips = true,
}

local EARTHSHAPER_BOOST_1_TER = {
    t_dirt = true, t_sand = true, t_sandbox = true, t_mud = true,
    t_rock_floor_no_roof = true, t_dirtfloor_no_roof = true,
}

local EARTHSHAPER_BOOST_2_TER = {
    t_clay = true, t_claymound = true, t_sandmound = true,
    t_dirtmoundfloor = true, t_dirtmound = true,
}

local EARTHSHAPER_MAP_TIERS = {
    {
        min_lvl = 15,
        item_id = "item_earthshaper_map_06",
        run_hook = "magiclysm:earthshaper_druid.earthshaper_map_item_06",
    },
    {
        min_lvl = 12,
        item_id = "item_earthshaper_map_05",
        run_hook = "magiclysm:earthshaper_druid.earthshaper_map_item_05",
    },
    {
        min_lvl = 9,
        item_id = "item_earthshaper_map_04",
        run_hook = "magiclysm:earthshaper_druid.earthshaper_map_item_04",
    },
    {
        min_lvl = 6,
        item_id = "item_earthshaper_map_03",
        run_hook = "magiclysm:earthshaper_druid.earthshaper_map_item_03",
    },
    {
        min_lvl = 3,
        item_id = "item_earthshaper_map_02",
        run_hook = "magiclysm:earthshaper_druid.earthshaper_map_item_02",
    },
    {
        min_lvl = 0,
        item_id = "item_earthshaper_map_01",
        run_hook = "magiclysm:earthshaper_druid.earthshaper_map_item_01",
    },
}

local function define_map_item_tier(num_str)
    local item_id = "item_earthshaper_map_" .. num_str
    local act_hook = "magiclysm:earthshaper_druid.earthshaper_map_item_" .. num_str .. "_activate"
    local scan_hook = "magiclysm:earthshaper_druid.earthshaper_map_item_" .. num_str
    hooks.define({
        id = act_hook,
        kind = "action",
        params = { actor = "character?", target_item = "item?" },
        run = function(p)
            MH.activate_item_action(p.target_item, p.actor, "reveal_map")
            return true
        end,
    })
    hooks.define({
        id = scan_hook,
        kind = "action",
        params = { actor = "character?" },
        run = function(p)
            local gid = MH.safe_id("item", item_id)
            local r = (p.actor and gid) and services.inventory.items_of_type(p.actor, gid, false) or nil
            local matches = (r and r.ok and r.value) or {}
            if #matches > 0 then
                local chosen = matches[services.random.native_int(1, #matches)]
                hooks.call(act_hook, { actor = p.actor, target_item = chosen })
            end
            return true
        end,
    })
end

local function define_utility_tool(suffix, spell_id)
    local base_id = "magiclysm:earthshaper_druid.earthshaper_utility_molding_" .. suffix
    hooks.define({
        id = base_id .. ".can",
        kind = "query",
        params = { actor = "character?" },
        run = function(_)
            return true
        end,
    })
    hooks.define({
        id = base_id,
        kind = "action",
        params = { actor = "character?" },
        run = function(p)
            MH.cast_spell(p.actor, spell_id)
            return true
        end,
    })
end

local function define_boost_step(hook_id, cond_fn, value)
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "character?" },
        when = function(p)
            return cond_fn(p.actor)
        end,
        run = function(p)
            if cond_fn(p.actor) then
                MH.set_var(p.actor, "level_boost", value)
                return true
            end
            return false
        end,
    })
end

local function can_sleep_in_earth(actor)
    local tid = MH.char_terrain_id(actor)
    if tid == "t_rock_floor_no_roof" or tid == "t_rock_floor" or tid == "t_rock_smooth" then
        return true
    end
    return MH.char_terrain_has_flag(actor, "DIGGABLE") and not SLEEP_IN_EARTH_DISALLOWED[tid or ""]
end

local function is_corpse_item(item)
    local ir = services.items.snapshot(item)
    local snap = (ir and ir.ok) and ir.value or nil
    if snap and snap.classification and snap.classification.corpse == true then
        return true
    end
    return MH.item_has_flag(item, "CORPSE")
end

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_dangersense",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if MH.creature_z(p.actor) <= 0 then
            local dur = (MH.spell_level(p.actor, "earthshaper_danger_sense") * 300)
                * MH.jm_proficiency_modifier(p.actor, "prof_magic_channel")
            MH.add_effect(p.actor, "effect_tremorsense", dur)
            return true
        end
        services.messages.add(services.translate("Without a direct connection to the living earth, the spell fails."), "bad")
        return false
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_dangersense_checker",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.creature_z(p.actor) >= 1 and MH.has_effect(p.actor, "effect_tremorsense")
    end,
    run = function(p)
        if MH.creature_z(p.actor) >= 1 and MH.has_effect(p.actor, "effect_tremorsense") then
            MH.remove_effect(p.actor, "effect_tremorsense")
            services.messages.add(
                services.translate("As you break your connection to the living earth, your magical senses fade away."),
                "bad"
            )
        end
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_earth_gate_teleport_check",
    kind = "action",
    params = {
        actor = "character?",
        earthshaper_earth_gate_location = "tripoint?",
        spell_level = "number?",
        target = "creature?",
    },
    run = function(p)
        if not MH.char_terrain_has_flag(p.actor, "DIGGABLE") then
            services.messages.add(services.translate("You must be on the living earth to use Earth Gate."), "bad")
            return false
        end
        services.messages.add(services.translate("Select nearby earth to gate to."), "neutral")
        local dest = p.earthshaper_earth_gate_location
        if dest == nil and MH.is_avatar(p.actor) then
            local range = math.min(60, math.max(10, math.floor(((p.spell_level or MH.spell_level(p.actor, "earthshaper_diggable_teleport")) * 2) + 10)))
            local ok, chosen = pcall(services.targeting.choose_visible_map_square, services.translate("Select nearby earth to gate to."), range)
            if ok then
                dest = chosen
            end
        end
        if dest ~= nil then
            if MH.terrain_has_flag(dest, "DIGGABLE") then
                MH.teleport(p.actor, dest, { force = true })
                services.messages.add(services.translate("You sink into the earth and re-emerge nearby."), "neutral")
                return true
            end
            services.messages.add(services.translate("You must select a patch of earth to transport to."), "neutral")
            return false
        end
        services.messages.add(services.translate("Canceled"), "neutral")
        return false
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_granite_aegis",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local tid = MH.char_terrain_id(p.actor)
        if GRANITE_AEGIS_TERRAINS[tid or ""] == true and MH.creature_z(p.actor) <= 0 then
            local loc = MH.find_location(p.actor, nil, nil, nil, { min_radius = 0, max_radius = 0, outdoor_only = false })
            if loc then
                MH.set_global("earthshaper_granite_aegis_location", loc)
                local to_stone = MH.safe_id("terrain_furniture_transform", "earthshaper_granite_aegis_to_stone")
                local to_safe = MH.safe_id("terrain_furniture_transform", "earthshaper_granite_aegis_to_stone_safe")
                local from_stone = MH.safe_id("terrain_furniture_transform", "earthshaper_granite_aegis_from_stone")
                if to_stone then
                    services.world.transform_radius(loc, 1, to_stone)
                end
                if to_safe then
                    services.world.transform_radius(loc, 0, to_safe, { delay = services.time.duration_from_turns(0) })
                end
                if from_stone then
                    services.world.transform_radius(loc, 1, from_stone, { delay = services.time.duration_from_turns(MH.rand_int(5, 20)) })
                end
            end
            return true
        end
        services.messages.add(services.translate("You must be on the ground to raise the granite aegis."), "bad")
        return false
    end,
})

for i = 1, 6 do
    define_map_item_tier(string.format("%02d", i))
end

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_map",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if MH.creature_z(p.actor) <= 0 then
            local lvl = MH.spell_level(p.actor, "earthshaper_reveal_world_map")
            for _, tier in ipairs(EARTHSHAPER_MAP_TIERS) do
                if lvl >= tier.min_lvl then
                    MH.spawn_item(p.actor, tier.item_id, 1)
                    hooks.call(tier.run_hook, { actor = p.actor })
                    MH.remove_item_type(p.actor, tier.item_id)
                    break
                end
            end
            return true
        end
        services.messages.add(services.translate("Without a direct connection to the living earth, the spell fails."), "neutral")
        return false
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_remove_corpses_hit_corpses",
    kind = "action",
    params = { actor = "character?", target_item = "item?", tile_pos = "tripoint?" },
    run = function(p)
        local pos = p.tile_pos or MH.creature_pos(p.actor)
        if pos and p.target_item then
            services.world.remove_item(pos, p.target_item)
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_remove_corpses_per_tile",
    kind = "action",
    params = { actor = "character?", earthshaper_digging_point = "tripoint?" },
    run = function(p)
        local pos = p.earthshaper_digging_point
        if not pos then
            return false
        end
        local r = services.items.on_map(pos, 0, 0)
        for _, item in ipairs((r and r.ok and r.value) or {}) do
            if is_corpse_item(item) then
                hooks.call("magiclysm:earthshaper_druid.earthshaper_remove_corpses_hit_corpses", {
                    actor = p.actor,
                    target_item = item,
                    tile_pos = pos,
                })
            end
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_remove_corpses",
    kind = "action",
    params = {
        actor = "character?",
        earthshaper_target_point = "tripoint?",
        spell_level = "number?",
        target = "creature?",
    },
    run = function(p)
        services.messages.add(services.translate("Select diggable ground."), "neutral")
        local origin = p.earthshaper_target_point
        if origin == nil and MH.is_avatar(p.actor) then
            local ok, chosen = pcall(services.targeting.choose_visible_map_square, services.translate("Select diggable ground."), 20)
            if ok then
                origin = chosen
            end
        end
        if not origin then
            return true
        end
        local tid = MH.terrain_id(origin)
        if tid == "t_rock_floor_no_roof" or tid == "t_rock_floor" or MH.terrain_has_flag(origin, "DIGGABLE") then
            local rad = math.floor((MH.spell_level(p.actor, "earthshaper_remove_corpses") * 0.15) + 1)
            local pg = services.world.points_nearby(origin, { max_radius = rad })
            for _, pt in ipairs((pg and pg.items) or {}) do
                hooks.call("magiclysm:earthshaper_druid.earthshaper_remove_corpses_per_tile", {
                    actor = p.actor,
                    earthshaper_digging_point = pt.position,
                })
            end
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_repair_metal_stone_item",
    kind = "action",
    params = { actor = "character?", target_item = "item?" },
    run = function(p)
        if not MH.item_has_flag(p.target_item, "NO_REPAIR") then
            local factor = ((MH.spell_level(p.actor, "earthshaper_repair_metal_stone") * 0.03) + 0.1)
                * MH.jm_proficiency_modifier(p.actor, "prof_magic_channel")
            MH.repair_item_handle(p.target_item, factor)
            return true
        end
        services.messages.add(
            services.translate("The magic simply does not take hold.  The item cannot be repaired, even with sorcery."),
            "bad"
        )
        return false
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_repair_metal_stone",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if not p.actor then
            return false
        end
        local candidates = MH.carried_items(p.actor)
        if #candidates > 0 then
            local r = services.inventory.choose(p.actor, candidates)
            if r and r.ok and r.value and r.value.item then
                hooks.call("magiclysm:earthshaper_druid.earthshaper_repair_metal_stone_item", {
                    actor = p.actor,
                    target_item = r.value.item,
                })
            end
        end
        return true
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_sleep_in_earth_2",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        if can_sleep_in_earth(p.actor) then
            local sleep_pos = MH.find_location(p.actor, nil, nil, nil, { min_radius = 0, max_radius = 0 }, { dz = -9 }, true)
            local ret_pos = MH.find_location(p.actor, nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false)
            if sleep_pos then
                MH.set_var(p.actor, "earthshaper_sleep_in_earth", sleep_pos)
            end
            if ret_pos then
                MH.set_var(p.actor, "earthshaper_sleep_in_earth_return", ret_pos)
            end
            if MH.terrain_id(MH.var_tripoint(p.actor, "earthshaper_sleep_in_earth")) == "t_rock" then
                services.messages.add(
                    services.translate("As you complete the spell, the earth parts beneath you and you sink down into the stone."),
                    "good"
                )
                MH.teleport(p.actor, MH.var_tripoint(p.actor, "earthshaper_sleep_in_earth"), { force = true })
                MH.grant_mutation(p.actor, "EARTHSHAPER_STONE_SLEEP")
            else
                services.messages.add(
                    services.translate("As you nearly complete the spell, you stop in your tracks.  There's something odd about the ground below you, and sinking into it would be too dangerous."),
                    "mixed"
                )
                MH.add_mana_raw(p.actor, 800 * (1 / MH.jm_proficiency_modifier(p.actor, "prof_magic_enhancement")))
            end
            return true
        end
        services.messages.add(services.translate("You must be standing on the living earth to sink into the stone!"), "bad")
        return false
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_sleep_in_earth_remover",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.creature_z(p.actor) ~= -9 and MH.has_trait(p.actor, "EARTHSHAPER_STONE_SLEEP")
    end,
    run = function(p)
        if MH.creature_z(p.actor) ~= -9 and MH.has_trait(p.actor, "EARTHSHAPER_STONE_SLEEP") then
            MH.lose_trait(p.actor, "EARTHSHAPER_STONE_SLEEP")
        end
    end,
})

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_sleep_in_earth",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        if MH.creature_z(p.actor) ~= -9 then
            hooks.call("magiclysm:earthshaper_druid.earthshaper_sleep_in_earth_2", { actor = p.actor })
            return true
        end
        MH.teleport(p.actor, MH.var_tripoint(p.actor, "earthshaper_sleep_in_earth_return"))
        services.messages.add(
            services.translate("As you recite the words of release, you feel yourself rising until you stand in the clear air once again."),
            "good"
        )
        return false
    end,
})

define_utility_tool("axe", "eshaper_spawn_axe")

define_utility_tool("hammer", "eshaper_spawn_hammer")

define_utility_tool("knife", "eshaper_spawn_knife")

define_utility_tool("pickaxe", "eshaper_spawn_pickaxe")

define_utility_tool("shovel", "eshaper_spawn_shovel")

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_utility_molding",
    kind = "action",
    params = { actor = "character?", spell_level = "number?", target = "creature?" },
    run = function(p)
        local entries = {
            { id = "hammer", hook = "magiclysm:earthshaper_druid.earthshaper_utility_molding_hammer", label = "Summon Hammer", desc = "Transform the living earth into a hammer.", key = "1" },
            { id = "pickaxe", hook = "magiclysm:earthshaper_druid.earthshaper_utility_molding_pickaxe", label = "Summon Pickaxe", desc = "Transform the living earth into a pickaxe.", key = "2" },
            { id = "axe", hook = "magiclysm:earthshaper_druid.earthshaper_utility_molding_axe", label = "Summon Axe", desc = "Transform the living earth into an axe.", key = "3" },
            { id = "knife", hook = "magiclysm:earthshaper_druid.earthshaper_utility_molding_knife", label = "Summon Knife", desc = "Transform the living earth into a knife.", key = "4" },
            { id = "shovel", hook = "magiclysm:earthshaper_druid.earthshaper_utility_molding_shovel", label = "Summon Shovel", desc = "Transform the living earth into a shovel.", key = "5" },
        }
        local choices = {}
        local targets = {}
        for _, item in ipairs(entries) do
            if hooks.query(item.hook .. ".can", { actor = p.actor }) then
                choices[#choices + 1] = {
                    id = item.id,
                    label = services.translate(item.label),
                    description = services.translate(item.desc),
                    hotkey = item.key,
                    enabled = true,
                }
                targets[item.id] = item.hook
            end
        end
        if #choices > 0 then
            local res = services.interaction.choose(choices, {
                title = services.translate("Select an option"),
                allow_cancel = false,
            })
            if res and res.accepted and res.id and targets[res.id] then
                hooks.call(targets[res.id], { actor = p.actor })
            end
        end
        return true
    end,
})

define_boost_step("magiclysm:earthshaper_druid.earthshaper_caster_level_boost_1", function(a)
    return EARTHSHAPER_BOOST_1_TER[MH.char_terrain_id(a) or ""] == true
end, 1)

define_boost_step("magiclysm:earthshaper_druid.earthshaper_caster_level_boost_2", function(a)
    return EARTHSHAPER_BOOST_2_TER[MH.char_terrain_id(a) or ""] == true
end, 2)

define_boost_step("magiclysm:earthshaper_druid.earthshaper_caster_level_boost_3", function(a)
    return MH.char_terrain_id(a) == "t_pit_shallow"
end, 3)

define_boost_step("magiclysm:earthshaper_druid.earthshaper_caster_level_boost_5", function(a)
    return MH.char_terrain_id(a) == "t_pit"
end, 5)

hooks.define({
    id = "magiclysm:earthshaper_druid.earthshaper_caster_level_boost",
    kind = "action",
    params = { actor = "character?" },
    when = function(p)
        return MH.has_trait(p.actor, "EARTHSHAPER")
    end,
    run = function(p)
        if MH.has_trait(p.actor, "EARTHSHAPER") then
            MH.set_var(p.actor, "level_boost", math.max(0, -MH.creature_z(p.actor)))
            hooks.call("magiclysm:earthshaper_druid.earthshaper_caster_level_boost_1", { actor = p.actor })
            hooks.call("magiclysm:earthshaper_druid.earthshaper_caster_level_boost_2", { actor = p.actor })
            hooks.call("magiclysm:earthshaper_druid.earthshaper_caster_level_boost_3", { actor = p.actor })
            hooks.call("magiclysm:earthshaper_druid.earthshaper_caster_level_boost_5", { actor = p.actor })
            local capped = MH.jm_limit_caster_level_boost(MH.var_num(p.actor, "level_boost"), MH.school_level(p.actor, "EARTHSHAPER"))
            local eg = MH.safe_id("mutation", "EARTHSHAPER")
            if eg then
                services.spells.set_school_level_adjustment(p.actor, eg, capped)
            end
        end
    end,
})
