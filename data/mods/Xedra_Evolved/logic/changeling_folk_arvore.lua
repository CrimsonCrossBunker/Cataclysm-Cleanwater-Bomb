local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local services = ccb.services

local LIVING_SPECIES_DIRECT = {
    "PLANT", "ARVORE", "FERAL", "SPIDER", "CENTIPEDE", "WORM", "INSECT_FLYING", "INSECT", "MOLLUSK",
}
local LIVING_SPECIES_NON_ZOMBIE = { "MAMMAL", "BIRD", "FISH", "AMPHIBIAN", "REPTILE", "HUMAN" }
local MAJOR_PARTS = { "arm_l", "arm_r", "leg_l", "leg_r", "torso", "head" }

local TREESUNG_RECIPES = {
    "create_chair_wood_treesung", "create_wardrobe_wood_treesung", "create_table_wood_treesung",
    "create_bedframe_wood_treesung", "create_verdant_helm", "create_verdant_cuirass",
    "create_verdant_gauntlets", "create_verdant_leg_guards", "create_verdant_boots",
    "create_verdant_cloak", "create_shortbow_treesung", "create_greatbow_treesung",
    "create_arrow_treesung", "create_spear_treesung", "create_pike_treesung",
    "create_mace_treesung", "create_q_staff_treesung", "create_naginata_treesung",
    "create_baselard_treesung",
}

local REBIRTH_HEAL_CLEAR_EFFECTS = {
    "corroding", "onfire", "dazed", "stunned", "venom_blind", "formication",
    "frostbite", "frostbite_recovery", "wet", "slimed", "migo_atmosphere",
    "fetid_goop", "sap", "nausea", "bleed",
}
local REBIRTH_HEAL_ZERO_VITAMINS = { "redcells", "bad_food", "blood", "instability" }
local REBIRTH_ALTARS = {
    "forest_thick", "arvore_genius_loci_NW", "arvore_genius_loci_NE",
    "arvore_genius_loci_SW", "arvore_genius_loci_SE",
}

local BRIARS_MENU = {
    { index = 1, action_id = "xedra:changeling_folk.arvore_briars_selector_arc", query_id = "xedra:changeling_folk.arvore_briars_selector_arc.can", spell_id = "arvore_summon_briars_arc", label = "Thorny Arc", description = "Summon a spray of brambles to entrap an enemy.", hotkey = "1", show_disabled = true },
    { index = 2, action_id = "xedra:changeling_folk.arvore_briars_selector_line", query_id = "xedra:changeling_folk.arvore_briars_selector_line.can", spell_id = "arvore_summon_briars_line", label = "Wall of Brambles", description = "Summon a wall of thorns to fortify a location.", hotkey = "2", show_disabled = true },
    { index = 3, label = "Do nothing", description = "Do nothing.", hotkey = "3", show_disabled = true },
}

local GROWING_WOOD_MENU = {
    { index = 1, action_id = "xedra:changeling_folk.growing_wood_walls", query_id = "xedra:changeling_folk.growing_wood_walls.can", spell_id = "arvore_growing_wood_walls_wall", label = "Grow Wooden Wall", description = "Grow a wall of solid wood from the earth, grow or remove bark from a wall, or turn one of your wooden floors into a bark wall.", hotkey = "1", show_disabled = true },
    { index = 2, action_id = "xedra:changeling_folk.growing_wood_floors", query_id = "xedra:changeling_folk.growing_wood_floors.can", spell_id = "arvore_growing_wood_walls_floor", label = "Grow Wooden Floor", description = "Grow a floor of bark from the earth, roof over a bark floor, or turn one of your wooden walls into a bark floor.", hotkey = "2", show_disabled = true },
    { index = 3, action_id = "xedra:changeling_folk.growing_wood_doors", query_id = "xedra:changeling_folk.growing_wood_doors.can", spell_id = "arvore_growing_wood_walls_door", label = "Grow Wooden Door", description = "Grow a bramble door from a wooden wall or return the wall to solid wood.", hotkey = "3", show_disabled = true },
    { index = 4, action_id = "xedra:changeling_folk.growing_wood_branches", query_id = "xedra:changeling_folk.growing_wood_branches.can", spell_id = "arvore_growing_wood_walls_branch", label = "Grow Leafy Branch", description = "Grow a leafy branch.  It won't provide shelter but it helps it feel like home.", hotkey = "4", show_disabled = true },
    { index = 5, label = "Do nothing", description = "Do nothing.", hotkey = "5", show_disabled = true },
}

local function creature_outside(creature)
    local snap = core.creature_snap(creature)
    return snap ~= nil and snap.outside == true
end

local function is_living_target(creature)
    for _, sp in ipairs(LIVING_SPECIES_DIRECT) do
        if core.has_species(creature, sp) then
            return true
        end
    end
    if not core.has_species(creature, "ZOMBIE") then
        for _, sp in ipairs(LIVING_SPECIES_NON_ZOMBIE) do
            if core.has_species(creature, sp) then
                return true
            end
        end
    end
    return false
end

local function find_adjacent_tree(actor)
    local origin = core.creature_pos(actor)
    if not origin then
        return nil
    end
    local pg = services.world.points_nearby(origin, { max_radius = 1 })
    for _, pt in ipairs((pg and pg.items) or {}) do
        local pos = pt.position or pt
        if core.pos_terrain_has_flag(pos, "TREE") then
            return pos
        end
    end
    return nil
end

local function choose_square(actor, prompt_text, range)
    if not core.is_avatar(actor) then
        return nil
    end
    local ok, pos = pcall(services.targeting.choose_visible_map_square, services.translate(prompt_text), range)
    return ok and pos or nil
end

local function knows_all_treesung_recipes(actor)
    for _, rid in ipairs(TREESUNG_RECIPES) do
        if not core.know_recipe(actor, rid) then
            return false
        end
    end
    return true
end

local function in_forest_for_recipe_whisper(actor)
    local outside_surface = creature_outside(actor) and not (core.creature_z(actor) <= -1) and not core.at_om_location(actor, "field")
    if outside_surface and (core.near_om_loc(actor, "forest", 2) or core.near_om_loc(actor, "forest_thick", 2)) then
        return true
    end
    if core.char_terrain_id(actor) == "t_barkfloor" then
        return true
    end
    return hooks.query("xedra:paraclesians.check_arvore_in_the_forest", { actor = actor }) == true
end

local function can_learn_treesung_recipes(actor)
    return core.has_trait_bool(actor, "ARVORE")
        and core.spell_level(actor, "arvore_tree_singing_spell") >= 1
        and not knows_all_treesung_recipes(actor)
        and in_forest_for_recipe_whisper(actor)
end

local function run_damage_zombies_heal_living_2(actor, caster)
    if not (caster and creature_outside(caster)) then
        return false
    end
    local arvore_cnt = core.spell_count(caster, "ARVORE")
    local scale = formulas.scaling_factor(core.stat(caster, "intelligence"))
    if core.is_npc(actor) then
        for _, bp in ipairs(MAJOR_PARTS) do
            local amt = services.random.native_float(arvore_cnt * 0.75, arvore_cnt * 2.5) * scale
            core.set_char_hp(actor, bp, amt, "+=")
        end
        return true
    end
    local amt = ((arvore_cnt * services.random.native_float(12, 22)) + services.random.native_float(50, 120)) * scale
    if is_living_target(actor) then
        core.set_char_hp(actor, "ALL", amt, "=")
    elseif actor then
        local dmg_gid = core.safe_id("damage_type", "biological")
        if dmg_gid then
            services.creatures.damage(actor, dmg_gid, amt, nil)
        end
    end
    return true
end

local function run_overgrowth_2(actor)
    if core.creature_z(actor) == 0 then
        local rad = math.floor(
            ((((core.spell_count(actor, "ARVORE") / 2) + core.skill(actor, "gramarye"))
                * services.random.native_float(0.8, 1.2))
                + services.random.native_float(1.5, 4))
                * formulas.scaling_factor(core.stat(actor, "intelligence"))
        )
        core.transform_pos_radius(core.creature_pos(actor), rad, "ter_arvore_overgrowth")
        return true
    end
    core.msg("You must be on the surface and not on a building's upper stories to cast Overgrowth!", "bad", actor)
    return false
end

local function run_perennial_rebirth_heal(actor)
    core.set_char_hp(actor, "ALL", 999, "=")
    core.set_char_hp(actor, "ALL_MAJOR", 45, "=")
    core.adjust_calories(actor, 70000, "=", false)
    core.set_char_val_extra(actor, "thirst", 0, "=")
    for _, vit in ipairs(REBIRTH_HEAL_ZERO_VITAMINS) do
        core.adjust_vitamin(actor, vit, 0, "=")
    end
    if actor then
        services.characters.adjust(actor, { pain = math.floor(-core.char_pain(actor)) })
    end
    core.set_char_val_extra(actor, "rad", 0, "=")
    core.remove_wounds_all(actor, "thermal_blister")
    core.remove_wounds_all(actor, "thermal_burn")
    for _, eff in ipairs(REBIRTH_HEAL_CLEAR_EFFECTS) do
        core.remove_effect(actor, eff)
    end
end

local function run_perennial_rebirth_start(actor)
    core.add_effect(actor, "incorporeal", 1)
    core.add_effect(actor, "downed", 1)
    run_perennial_rebirth_heal(actor)
    core.spawn_item(actor, "corpse_painful", 1, false, false)
    core.schedule(1, "xedra:changeling_folk.perennial_rebirth_finalize", { actor = actor })
end

local function register_targeted_spell_choices(specs)
    for _, spec in ipairs(specs) do
        if spec.query_id then
            hooks.define({
                id = spec.query_id,
                kind = "query",
                params = { actor = "creature?" },
                run = function()
                    return true
                end,
            })
        end
        if spec.action_id and spec.spell_id then
            hooks.define({
                id = spec.action_id,
                kind = "action",
                params = { actor = "creature?" },
                run = function(p)
                    core.cast_spell(core.resolve_actor(p), spec.spell_id, false, { targeted = true })
                    return true
                end,
            })
        end
    end
end

register_targeted_spell_choices(BRIARS_MENU)
register_targeted_spell_choices(GROWING_WOOD_MENU)

for _, spec in ipairs({
    { id = "xedra:changeling_folk.arvore_briars_selector", menu = BRIARS_MENU },
    { id = "xedra:changeling_folk.growing_wood_walls_selector", menu = GROWING_WOOD_MENU },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            core.run_choice_menu("Select an option", spec.menu, core.resolve_actor(p), core.resolve_target(p), nil, { allow_cancel = false })
            return true
        end,
    })
end

for _, spec in ipairs({
    {
        id = "xedra:changeling_folk.arvore_summon_floral_boat_action",
        fn = function(actor)
            core.cast_spell(actor, "arvore_summon_floral_boat_real", false, { targeted = true })
        end,
    },
    {
        id = "xedra:changeling_folk.arvore_tree_form_immobile",
        fn = function(actor)
            core.add_effect(actor, "effect_arvore_tree_immobility", 86400, nil, 50000)
        end,
    },
    {
        id = "xedra:changeling_folk.arvore_verdant_imprisonment_success",
        fn = function()
            core.transform_pos_radius(core.global_tripoint("arvore_tree_transform_target"), 0, "ter_arvore_verdant_tree_transform")
        end,
    },
    {
        id = "xedra:changeling_folk.lose_commune_oaks",
        fn = function(actor)
            core.lose_trait(actor, "TREE_COMMUNION")
        end,
    },
    {
        id = "xedra:changeling_folk.perennial_rebirth_heal",
        fn = run_perennial_rebirth_heal,
    },
    {
        id = "xedra:changeling_folk.perennial_rebirth_start",
        fn = run_perennial_rebirth_start,
    },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            spec.fn(core.resolve_actor(p))
            return true
        end,
    })
end

hooks.define({
    id = "xedra:changeling_folk.growing_wood_walls_wall",
    kind = "action",
    params = { actor = "creature?", target_pos = "tripoint?", spell_location = "tripoint?" },
    run = function(p)
        local pos = p and (p.spell_location or p.target_pos) or nil
        if pos then
            core.transform_pos_radius(pos, 0, "ter_arvore_wood_wall")
            local above = services.coords.tripoint_abs_ms(pos.x or 0, pos.y or 0, (pos.z or 0) + 1)
            core.transform_pos_radius(above, 0, "ter_arvore_wood_wall_top")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_damage_zombies_heal_living_2",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        local caster = core.resolve_target(p)
        return caster ~= nil and creature_outside(caster)
    end,
    run = function(p)
        return run_damage_zombies_heal_living_2(core.resolve_actor(p), core.resolve_target(p))
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_damage_zombies_heal_living",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        return core.resolve_actor(p) ~= nil
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        local caster = core.resolve_target(p)
        core.msg("Nature's power roars forth in an explosion of vital energy!", "good", caster or actor)
        run_damage_zombies_heal_living_2(actor, caster)
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_lose_pact_of_green_if_attacking_triffid_2",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        local attacker = core.resolve_target(p)
        return core.has_trait_bool(attacker, "ARVORE_TRIFFID_NEUTRALITY")
            and not core.has_effect(attacker, "effect_arvore_attacked_a_triffid")
    end,
    run = function(p)
        local attacker = core.resolve_target(p)
        if not (core.has_trait_bool(attacker, "ARVORE_TRIFFID_NEUTRALITY")
            and not core.has_effect(attacker, "effect_arvore_attacked_a_triffid")) then
            return false
        end
        core.add_effect(attacker, "effect_arvore_attacked_a_triffid", 10800 + services.random.native_int(0, 43200))
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_lose_pact_of_green_if_attacking_triffid",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    when = function(p)
        return core.has_species(core.resolve_actor(p), "PLANT") and core.resolve_target(p) ~= nil
    end,
    run = function(p)
        local victim = core.resolve_actor(p)
        local attacker = core.resolve_target(p)
        if not (core.has_species(victim, "PLANT") and attacker) then
            return false
        end
        hooks.call("xedra:changeling_folk.arvore_lose_pact_of_green_if_attacking_triffid_2", { actor = victim, target = attacker })
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_overgrowth_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return run_overgrowth_2(core.resolve_actor(p))
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_overgrowth",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if creature_outside(actor) then
            run_overgrowth_2(actor)
            return true
        end
        core.msg("You must be outside to cast Overgrowth!", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_summon_floral_boat_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local tree_pos = find_adjacent_tree(actor)
        if not tree_pos then
            core.msg("You need a nearby tree to transform it into the viridescent vessel.", "bad", actor)
            return true
        end
        hooks.call("xedra:changeling_folk.arvore_summon_floral_boat_action", { actor = actor })
        core.transform_pos_radius(tree_pos, 0, "ter_arvore_tree_to_grass")
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_sun_foods_on_kcal",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "ARVORE_SUN_FOODS") then
            return core.deact_char(actor, "eoc_deact:EOC_ARVORE_SUN_FOODS_ON_KCAL")
        end
        if services.gameplay.environment.is_night() or not creature_outside(actor) then
            return false
        end
        local snap = core.char_snap(actor)
        local kcal = (snap and snap.needs and snap.needs.stored_kcal) or 0
        if kcal <= 179999 and kcal >= 75000 then
            core.adjust_calories(actor, 7, "+=", true)
        elseif kcal <= 74999 then
            core.adjust_calories(actor, 12, "+=", false)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_tree_reduce_thirst",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "ARVORE_TREE_FORM_TRAITS") then
            return core.deact_char(actor, "eoc_deact:EOC_ARVORE_TREE_REDUCE_THIRST")
        end
        local snap = core.char_snap(actor)
        local thirst = (snap and snap.needs and snap.needs.thirst) or 0
        if thirst >= -50 then
            core.set_char_val_extra(actor, "thirst", 1, "-=")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_tree_singing",
    kind = "action",
    params = { actor = "creature?", target_pos = "tripoint?", arvore_treesung_location = "tripoint?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local loc = p and (p.target_pos or p.arvore_treesung_location) or nil
        if not loc then
            if not find_adjacent_tree(actor) then
                core.msg("You must be near a tree to treesing to it", "bad", actor)
                return true
            end
            core.msg("Select nearby tree", "neutral", actor)
            loc = choose_square(actor, "Select nearby tree", 1)
        end
        if loc and core.pos_terrain_has_flag(loc, "TREE") then
            core.assign_activity(actor, "ACT_ARVORE_TREESINGING", 2700)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_tree_singing_learn_recipes",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "ARVORE") then
            return core.deact_char(actor, "eoc_deact:EOC_ARVORE_TREE_SINGING_LEARN_RECIPES")
        end
        if not can_learn_treesung_recipes(actor) then
            return false
        end
        local ids = {}
        for _, rid in ipairs(TREESUNG_RECIPES) do
            local g = core.safe_id("recipe", rid)
            if g then
                ids[#ids + 1] = g
            end
        end
        if actor and #ids > 0 then
            services.progression.grant_random_missing(actor, "recipe", ids)
        end
        core.msg("The trees whisper their knowledge of a recipe to you", "good", actor)
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_verdant_imprisonment_delete_npc_items",
    kind = "action",
    params = { actor = "creature?", target = "creature?", item = "item?" },
    run = function(p)
        core.kill_creature((type(p) == "table" and p.item) or core.resolve_target(p))
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_verdant_imprisonment",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local caster = core.resolve_target(p) or actor
        local pos = core.creature_pos(actor)
        if pos then
            core.set_global("arvore_tree_transform_target", pos)
        end
        if not core.is_npc(actor) then
            core.set_var(actor, "arvore_turn_into_tree_intelligence", formulas.scaling_factor(core.stat(caster, "intelligence")))
            core.set_var(actor, "arvore_turn_into_tree_spell_count", core.spell_count(caster, "ARVORE"))
            core.set_var(actor, "arvore_turn_into_tree_gramarye_level", core.skill(caster, "gramarye"))
            core.cast_spell(actor, "arvore_turn_into_tree_banish", false, { message = "" })
            hooks.call("xedra:changeling_folk.arvore_verdant_imprisonment_success", { actor = actor })
            return true
        end
        local scale = formulas.scaling_factor(core.stat(caster, "intelligence"))
        local cnt = core.spell_count(caster, "ARVORE")
        local sk = core.skill(caster, "gramarye")
        local dmg = services.random.native_float((25 + (cnt * 2.6) + (sk * 3.4)) * scale, (25 + (cnt * 5.6) + (sk * 7.1)) * scale)
        local hp_sum = 0
        for _, bp in ipairs(MAJOR_PARTS) do
            hp_sum = hp_sum + core.char_hp(actor, bp, false)
        end
        local health_comp = hp_sum / 3
        core.set_var(actor, "arvore_turn_into_tree_damage", dmg)
        core.set_var(actor, "health_comparison", health_comp)
        if dmg > health_comp then
            if actor then
                services.characters.die(actor)
            end
            core.run_map_items(actor, "all", nil, 0, 0, nil, nil, function(item)
                hooks.call("xedra:changeling_folk.arvore_verdant_imprisonment_delete_npc_items", { actor = actor, item = item })
            end)
            hooks.call("xedra:changeling_folk.arvore_verdant_imprisonment_success", { actor = actor })
        end
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_walk_wilds_teleport_action",
    kind = "action",
    params = { actor = "creature?", target_pos = "tripoint?", arvore_walk_wilds_location = "tripoint?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.msg("Select tree to step to.", "neutral", actor)
        local range = math.floor(math.min(5 + (core.spell_count(actor, "ARVORE") * 0.65) + (core.skill(actor, "gramarye") * 0.85), 30))
        local loc = p and (p.target_pos or p.arvore_walk_wilds_location) or choose_square(actor, "Select tree to step to.", range)
        if not loc then
            core.msg("Canceled", "neutral", actor)
            return true
        end
        if core.pos_terrain_has_flag(loc, "TREE") or core.pos_terrain_has_flag(loc, "YOUNG") then
            core.teleport_actor(actor, loc, { force = true })
            core.msg("You step into the tree and step out of another one nearby.", "neutral", actor)
        else
            core.msg("You must select a tree to step to.", "neutral", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.arvore_walk_wilds_teleport_check",
    kind = "action",
    params = { actor = "creature?", target_pos = "tripoint?", arvore_walk_wilds_location = "tripoint?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not find_adjacent_tree(actor) then
            core.msg("You need to be standing next to a tree to traverse the wilds.", "bad", actor)
            return true
        end
        hooks.call("xedra:changeling_folk.arvore_walk_wilds_teleport_action", {
            actor = actor,
            target_pos = p and p.target_pos or nil,
            arvore_walk_wilds_location = p and p.arvore_walk_wilds_location or nil,
        })
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.gain_commune_oaks",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "TREE_COMMUNION") then
            core.msg("The trees whisper their secrets to you.  [Check mutations to activate]", "good", actor)
            core.grant_trait(actor, "TREE_COMMUNION")
            core.schedule(60, "xedra:changeling_folk.lose_commune_oaks", { actor = actor })
            return true
        end
        core.msg("You are already in tune with the rhythms of the forest.  Further magic cannot deepen your bond.", "good", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_folk.perennial_rebirth_finalize",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_trait_bool(core.resolve_actor(p), "ARVORE_PERENNIAL_REBIRTH_CASTED")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "ARVORE_PERENNIAL_REBIRTH_CASTED") then
            return false
        end
        local tp = core.var_tripoint(actor, "arvore_perennial_rebirth_teleport")
        if tp then
            core.teleport_actor(actor, tp)
        end
        core.lose_trait(actor, "ARVORE_PERENNIAL_REBIRTH_CASTED")
        core.add_effect(actor, "arvore_perennial_rebirth_cooldown", 2419200)
        if actor then
            services.characters.adjust(actor, { pain = math.floor(-core.char_pain(actor)) })
        end
        core.adjust_calories(actor, 65000, "=", false)
        core.set_char_val_extra(actor, "thirst", 0, "=")
        local pg = services.registry.list("vitamin", { limit = 5000 })
        for _, entry in ipairs((pg and pg.items) or {}) do
            core.adjust_vitamin(actor, entry.id and entry.id.value or tostring(entry), 0, "=")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.perennial_rebirth_initial",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local pos = core.find_location(actor, nil, nil, nil, { min_radius = 0, max_radius = 0 })
        if pos then
            core.set_var(actor, "arvore_perennial_rebirth_teleport", pos)
        end
        core.grant_trait(actor, "ARVORE_PERENNIAL_REBIRTH_CASTED")
        core.msg("You bind your soul to the abundance of nature around you.", "good", actor)
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_folk.perennial_rebirth_initial_check_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        for _, om_id in ipairs(REBIRTH_ALTARS) do
            if core.at_om_location(actor, om_id) then
                hooks.call("xedra:changeling_folk.perennial_rebirth_initial", { actor = actor })
                return true
            end
        end
        core.msg("You need to be in the heart of the forest or at an attuned elemental altar to successfully bind your soul.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_folk.perennial_rebirth_initial_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "arvore_perennial_rebirth_cooldown") then
            hooks.call("xedra:changeling_folk.perennial_rebirth_initial_check_2", { actor = actor })
            return true
        end
        core.msg("Your soul is still attaching itself to your new body.  You need to give it time before attempting to bind it to the forest again.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_folk.perennial_rebirth",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "ARVORE_PERENNIAL_REBIRTH_CASTED") then
            services.characters.prevent_death(actor)
            core.notice("As your body dies, your fae spirit flies free and, drawn to the pull of the heart of the forest, rebirths itself from the bounty of nature.", actor)
            run_perennial_rebirth_start(actor)
            return { prevent_death = true }
        end
        return { prevent_death = false }
    end,
})
