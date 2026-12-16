-- Telekinesis psionic powers, maintained channels, force push/pull, lifting field, and Nether checks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local menus = require("logic.shared.menus")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local JACKING_TOOLS = {}
for idx = 1, 20 do
    JACKING_TOOLS[idx] = "telekin_lifting_jack_" .. idx
end

local LIFTING_TRAITS = {}
for idx = 1, 30 do
    LIFTING_TRAITS[idx] = "TELEKINETIC_LIFTER_" .. idx
end

hooks.define({
    id = "mom:telekinesis.telekin_lifting_field_switcher",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_telekinetic_lifting_field") then
            local trait = LIFTING_TRAITS[helpers.spell_level(actor, "telekinetic_lifting_field")]
            if trait then
                helpers.grant_trait(actor, trait)
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telekinesis.telekin_lifting_field_switcher_remove",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "TELEKINETIC") then
            for i = 30, 1, -1 do
                helpers.lose_trait(actor, LIFTING_TRAITS[i])
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telekinesis.telekin_summon_jacking_tool_switcher",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local item_id = JACKING_TOOLS[helpers.spell_level(actor, "telekinetic_vehicle_lift")]
        if item_id then
            helpers.spawn_item(actor, item_id, 1, false, true)
        end
        return true
    end,
})

local STANDARD_CHANNELED = {
    {
        effect = "effect_telekinetic_levitation",
        spell = "telekinetic_levitation",
        difficulty = 7,
        low_mult = 0.75, low_base = 1, high_mult = 2, high_base = 5,
        drain_hook = "mom:telekinesis.telekin_levitation_drain",
        remove_hook = "mom:telekinesis.telekin_remove_levitation",
        init_hook = "mom:telekinesis.telekin_levitation_initiate",
        start_msg = "You begin floating a hand's breadth above the ground.",
        maintenance = 2,
    },
    {
        effect = "effect_telekinetic_lifting_field",
        spell = "telekinetic_lifting_field",
        difficulty = 4,
        low_mult = 93, low_base = 494, high_mult = 259, high_base = 1674,
        drain_hook = "mom:telekinesis.telekin_lifting_field_drain",
        remove_hook = "mom:telekinesis.telekin_remove_lifting_field",
        init_hook = "mom:telekinesis.telekin_lifting_field_initiate",
        start_msg = "You prepare to hover an item close to hand.",
        add_before_maintenance = true,
        remove_before_maintenance = true,
        on_start = function(a)
            hooks.call("mom:telekinesis.telekin_lifting_field_switcher", { actor = a })
        end,
        on_remove = function(a)
            hooks.call("mom:telekinesis.telekin_lifting_field_switcher_remove", { actor = a })
        end,
    },
    {
        effect = "effect_telekinetic_momentum",
        spell = "telekinetic_momentum",
        difficulty = 3,
        low_mult = 10, low_base = 90, high_mult = 20, high_base = 600,
        drain_hook = "mom:telekinesis.telekin_momentum_drain",
        remove_hook = "mom:telekinesis.telekin_remove_momentum",
        init_hook = "mom:telekinesis.telekin_momentum_initiate",
        start_msg = "The air around you feels more yielding.",
    },
    {
        effect = "effect_telekinetic_armor",
        spell = "telekinetic_shield",
        difficulty = 6,
        low_mult = 15, low_base = 90, high_mult = 25, high_base = 900,
        drain_hook = "mom:telekinesis.telekin_shield_drain",
        remove_hook = "mom:telekinesis.telekin_remove_shield",
        init_hook = "mom:telekinesis.telekin_shield_initiate",
        start_msg = "The air around you shimmers slightly.",
    },
    {
        effect = "effect_telekinetic_strength",
        spell = "telekinetic_strength",
        difficulty = 5,
        low_mult = 30, low_base = 180, high_mult = 60, high_base = 1800,
        start_low_mult = 15, start_low_base = 30, start_high_mult = 30, start_high_base = 120,
        drain_hook = "mom:telekinesis.telekin_strength_drain",
        remove_hook = "mom:telekinesis.telekin_remove_telekinetic_strength",
        init_hook = "mom:telekinesis.telekin_strength_initiate",
        start_msg = "You concentrate and prepare to lift something heavy.",
    },
    {
        effect = "effect_telekinetic_vehicle_lift",
        spell = "telekinetic_vehicle_lift",
        difficulty = 6,
        low_mult = 180, low_base = 600, high_mult = 360, high_base = 1200,
        drain_hook = "mom:telekinesis.telekin_summon_jacking_tool_drain",
        remove_hook = "mom:telekinesis.telekin_remove_jacking_tool",
        init_hook = "mom:telekinesis.telekin_summon_jacking_tool_initiate",
        start_msg = "You ready yourself to lift a car just enough to work on it.",
        add_before_maintenance = true,
        remove_msg = "You let the vehicle settle gently to the ground.",
        remove_msg_type = "bad",
        remove_items = JACKING_TOOLS,
        on_start = function(a)
            hooks.call("mom:telekinesis.telekin_summon_jacking_tool_switcher", { actor = a })
        end,
    },
    {
        effect = "effect_telekinetic_water_walking",
        spell = "telekinetic_water_walk",
        difficulty = 4,
        low_mult = 8, low_base = 15, high_mult = 26, high_base = 75,
        drain_hook = "mom:telekinesis.telekin_water_walking_drain",
        remove_hook = "mom:telekinesis.telekin_remove_water_walking",
        init_hook = "mom:telekinesis.telekin_water_walking",
        start_msg = "Your steps feel very light on the ground.",
        maintenance = 2,
    },
}

for i = 1, #STANDARD_CHANNELED do
    local spec = STANDARD_CHANNELED[i]
    hooks.define({
        id = spec.drain_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return psionics.maintain_channeled_power(helpers.resolve_actor(p), spec)
        end,
    })

    hooks.define({
        id = spec.remove_hook .. ".can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return helpers.has_effect(helpers.resolve_actor(p), spec.effect)
        end,
    })

    hooks.define({
        id = spec.remove_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            local was_active = helpers.has_effect(actor, spec.effect)
            if spec.on_remove and was_active then
                hooks.call("mom:psionic_maintenance.power_maintenance_minus_one", { actor = actor })
                spec.on_remove(actor)
                helpers.remove_effect(actor, spec.effect)
                return true
            end
            return psionics.end_channeled_power(actor, {
                effect = spec.effect,
                message = spec.remove_msg,
                message_type = spec.remove_msg_type,
                maintenance = spec.maintenance,
                remove_before_maintenance = spec.remove_before_maintenance,
                remove_items = spec.remove_items,
            })
        end,
    })

    hooks.define({
        id = spec.init_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if not helpers.has_effect(actor, spec.effect) then
                local ok = psionics.start_channeled_power(actor, {
                    effect = spec.effect,
                    message = spec.start_msg,
                    add_before_maintenance = spec.add_before_maintenance,
                    maintenance = spec.maintenance,
                    spell = spec.spell,
                    low_mult = spec.start_low_mult or spec.low_mult,
                    low_base = spec.start_low_base or spec.low_base,
                    high_mult = spec.start_high_mult or spec.high_mult,
                    high_base = spec.start_high_base or spec.high_base,
                    drain_hook = spec.drain_hook,
                })
                if ok and spec.on_start then
                    spec.on_start(actor)
                end
                return true
            end
            hooks.call(spec.remove_hook, { actor = actor })
            return false
        end,
    })
end

hooks.define({
    id = "mom:telekinesis.aea_telekin_wave_targets",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        if actor == nil then
            return false
        end
        local caster = helpers.resolve_target(p)
        local caster_pos = helpers.creature_pos(caster)
        local weight_ratio = ((8 * 55) + 27.5) / (helpers.creature_weight(actor) / 1000000)
        local shove_lvl = helpers.clamp((weight_ratio - 1) * 1.5, 0, 20)
        if helpers.prob(weight_ratio * 1000, 1000) then
            helpers.add_effect(actor, "downed", 2)
        end
        if caster_pos then
            services.characters.knockback(actor, {
                force = math.floor(shove_lvl),
                stun = 2,
                dam_mult = math.floor(1 + (shove_lvl * 0.4)),
                direction = caster_pos,
            })
        end
        return true
    end,
})

hooks.define({
    id = "mom:telekinesis.telekin_wave_targets",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        if actor == nil then
            return false
        end
        local caster = helpers.resolve_target(p) or actor
        local caster_pos = helpers.creature_pos(caster)
        local lvl = helpers.spell_level(caster, "telekinetic_wave") + helpers.spell_level(caster, "telekinetic_wave_knack")
        local cs = helpers.char_snap(caster)
        local intel = (((cs and cs.stats and cs.stats.intelligence) or 0) + 10) / 20
        local scale = helpers.var_num(caster, "nether_attunement_power_scaling")
        local wr = 55
        local ratio = (((lvl * wr) * intel * scale) + (wr / 2)) / (helpers.creature_weight(actor) / 1000000)
        local shove_lvl = helpers.clamp((ratio - 1) * 2, 0, 30)
        helpers.set_var(actor, "telekinesis_power_level", lvl)
        helpers.set_var(actor, "telekinesis_intelligence", intel)
        helpers.set_var(actor, "nether_attunement_telekinesis_scaling", scale)
        helpers.set_var(actor, "telekinesis_weight_ratio", wr)
        helpers.set_var(actor, "weight_ratio", ratio)
        helpers.set_var(actor, "telekinesis_shove_spell_level", shove_lvl)
        if helpers.prob(ratio * 1000, 1000) then
            helpers.add_effect(actor, "downed", 2)
        end
        if caster_pos then
            services.characters.knockback(actor, {
                force = math.floor(shove_lvl),
                stun = 2,
                dam_mult = math.floor(1 + (shove_lvl * 0.4)),
                direction = caster_pos,
            })
        end
        return true
    end,
})

hooks.define({
    id = "mom:telekinesis.amalgamation_telekinetic_shielder_application",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target = helpers.resolve_target(p)
        if helpers.species_nearby(actor, { "ZOMBIE", "FERAL" }, 25) > 0 then
            helpers.cast_spell(actor, "amalgamation_telekinetic_shielder_shield_other_spell_self_casting", false, { hit_self = true })
            helpers.add_effect(target, "effect_amalgamation_telekinetic_shielder_counter", 60)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_far_hand_selector_pull.can",
    kind = "query",
    params = {},
    run = function(_) return true end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_far_hand_selector_pull",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.cast_spell(helpers.resolve_actor(p), "telekinetic_item_pull_real", false, { targeted = true })
        return true
    end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_far_hand_selector_push.can",
    kind = "query",
    params = {},
    run = function(_) return true end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_far_hand_selector_push",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.cast_spell(helpers.resolve_actor(p), "telekinetic_item_push_real", false, { targeted = true })
        return true
    end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_far_hand_selector",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        menus.choose(actor, {
            title = "Select an option",
            allow_cancel = false,
            choices = {
                { id = "1", label = "Pull", description = "Pull a set of items to you.",      hotkey = "1", show_disabled = true, run = "mom:telekinesis.telekinetic_far_hand_selector_pull" },
                { id = "2", label = "Push", description = "Push a set of items away from you.", hotkey = "2", show_disabled = true, run = "mom:telekinesis.telekinetic_far_hand_selector_push" },
            },
        }, p)
        return true
    end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_push_direction_picker",
    kind = "action",
    params = { actor = "creature?", target = "creature?", pos = "tripoint?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p)
        local u_pos = helpers.creature_pos(actor)
        local r = (p and p.pos) or helpers.creature_pos(caster)
        if helpers.is_avatar(caster) then
            local picked = services.targeting.choose_visible_map_square(services.translate("Select direction."), 20)
            if not picked then
                return false
            end
            r = picked
        end
        if u_pos and r and actor then
            local dir = services.coords.tripoint_abs_ms(2 * (u_pos.x or 0) - (r.x or 0), 2 * (u_pos.y or 0) - (r.y or 0), u_pos.z or 0)
            local sl = helpers.var_num(actor, "telekinesis_shove_spell_level")
            services.characters.knockback(actor, {
                force = math.floor(sl),
                stun = 1,
                dam_mult = math.floor(1 + (sl * 0.4)),
                direction = dir,
            })
        end
        return true
    end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_push_down_checker",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p) or actor
        if helpers.prob(helpers.var_num(actor, "weight_ratio") * 1000, 1000) then
            helpers.add_effect(actor, "downed", 2)
            helpers.msg("You shove your target off their feet.", "good", caster)
            return true
        end
        helpers.msg("You attempt to shove your target but they are too heavy!", "bad", caster)
        return false
    end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_throw_weight_handler",
    kind = "action",
    params = { actor = "creature?", target = "creature?", pos = "tripoint?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p) or actor
        if not helpers.has_flag(actor, "TELEKIN_PUSH_PULL_IMMUNE") and not helpers.has_flag(actor, "TELEKIN_SHIELD") then
            local cs = helpers.char_snap(caster)
            local intel = (((cs and cs.stats and cs.stats.intelligence) or 0) + 10) / 20
            local scale = helpers.var_num(caster, "nether_attunement_power_scaling")
            local lvl = helpers.var_num(actor, "telekinesis_power_level")
            local wr = helpers.var_num(actor, "telekinesis_weight_ratio")
            local ratio = (((lvl * wr) * intel * scale) + (wr / 2)) / (helpers.creature_weight(actor) / 1000000)
            local shove_lvl = helpers.clamp((ratio - 1) * 2, 0, 30)
            helpers.set_var(actor, "telekinesis_intelligence", intel)
            helpers.set_var(actor, "nether_attunement_telekinesis_scaling", scale)
            helpers.set_var(actor, "weight_ratio", ratio)
            helpers.set_var(actor, "telekinesis_shove_spell_level", shove_lvl)
            helpers.msg("The weight ratio is <u_val:weight_ratio>.", "debug", caster, nil, { weight_ratio = ratio })
            helpers.msg("The effective spell level is <u_val:telekinesis_shove_spell_level>.", "debug", caster, nil, { telekinesis_shove_spell_level = shove_lvl })
            local loc = helpers.creature_pos(actor)
            if shove_lvl < 1 then
                hooks.call("mom:telekinesis.telekinetic_push_down_checker", { actor = actor, target = caster })
            elseif helpers.var_num(actor, "telekinesis_push_pull_selector") == -1 then
                local pull_lvl = shove_lvl * -1
                helpers.set_var(actor, "telekinesis_shove_spell_level", pull_lvl)
                helpers.msg("The effective spell level for pulling is <u_val:telekinesis_shove_spell_level>.", "debug", caster)
                helpers.set_var(caster, "telekinesis_shove_spell_level", pull_lvl)
                if loc then
                    helpers.creature_cast_spell(caster, "telekinetic_force_shove_real", { target = loc })
                end
                hooks.call("mom:telekinesis.telekinetic_push_down_checker", { actor = actor, target = caster })
            elseif helpers.is_avatar(caster) then
                helpers.msg("You hurl your target.", "good", caster)
                hooks.call("mom:telekinesis.telekinetic_push_direction_picker", {
                    actor = actor,
                    target = caster,
                    pos = p and p.pos or nil,
                })
            else
                if loc then
                    helpers.creature_cast_spell(caster, "telekinetic_force_shove_real", { target = loc })
                end
                hooks.call("mom:telekinesis.telekinetic_push_down_checker", { actor = actor, target = caster })
            end
            return true
        end
        helpers.msg("You can't get a hold of the target!", "bad", caster)
        return false
    end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_force_shove_selector_pull.can",
    kind = "query",
    params = {},
    run = function(_) return true end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_force_shove_selector_pull",
    kind = "action",
    params = { actor = "creature?", target = "creature?", pos = "tripoint?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.set_var(actor, "telekinesis_push_pull_selector", -1)
        hooks.call("mom:telekinesis.telekinetic_throw_weight_handler", p)
        return true
    end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_force_shove_selector_push.can",
    kind = "query",
    params = {},
    run = function(_) return true end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_force_shove_selector_push",
    kind = "action",
    params = { actor = "creature?", target = "creature?", pos = "tripoint?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.set_var(actor, "telekinesis_push_pull_selector", 1)
        hooks.call("mom:telekinesis.telekinetic_throw_weight_handler", p)
        return true
    end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_force_shove_selector",
    kind = "action",
    params = { actor = "creature?", target = "creature?", pos = "tripoint?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p) or actor
        helpers.set_var(actor, "telekinesis_power_level", helpers.spell_level(caster, "telekinetic_push") + helpers.spell_level(caster, "telekinetic_push_knack"))
        helpers.set_var(actor, "telekinesis_weight_ratio", 25)
        if helpers.is_avatar(caster) then
            menus.choose(caster, {
                title = "Select an option",
                allow_cancel = false,
                choices = {
                    { id = "1", label = "Shove", description = "Shove a target in a particular direction.",      hotkey = "1", show_disabled = true, run = "mom:telekinesis.telekinetic_force_shove_selector_push" },
                    { id = "2", label = "Pull",  description = "Grab a target and pull them towards you.",        hotkey = "2", show_disabled = true, run = "mom:telekinesis.telekinetic_force_shove_selector_pull" },
                },
            }, p)
            return true
        end
        helpers.set_var(actor, "telekinesis_push_pull_selector", 1)
        hooks.call("mom:telekinesis.telekinetic_throw_weight_handler", p)
        return false
    end,
})

hooks.define({
    id = "mom:telekinesis.telekinetic_move_large_weight_selector",
    kind = "action",
    params = { actor = "creature?", target = "creature?", pos = "tripoint?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p) or actor
        helpers.set_var(actor, "telekinesis_power_level", helpers.spell_level(caster, "telekinetic_move_large_weight"))
        helpers.set_var(actor, "telekinesis_weight_ratio", 150)
        menus.choose(caster, {
            title = "Select an option",
            allow_cancel = false,
            choices = {
                { id = "1", label = "Shove", description = "Shove a target in a particular direction.", hotkey = "1", show_disabled = true, run = "mom:telekinesis.telekinetic_force_shove_selector_push" },
                { id = "2", label = "Pull",  description = "Pull something toward you.",               hotkey = "2", show_disabled = true, run = "mom:telekinesis.telekinetic_force_shove_selector_pull" },
            },
        }, p)
        return true
    end,
})

hooks.define({
    id = "mom:telekinesis.telekin_matrix_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (helpers.has_trait(actor, "TELEKINETIC") or helpers.has_trait(actor, "PSYCHIC_KNACK"))
           and helpers.wielded_has_flag(actor, "MATRIX_CRYSTAL_TELEKINESIS") then
            helpers.set_spell_adj(actor, "caster_level", "TELEKINETIC", "", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "telekinetic_pull_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "telekinetic_push_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "telekinetic_slam_down_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "telekinetic_wave_knack", "", 6, "=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telekinesis.powers_in_nether_check_telekinesis_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.check_nether_matrix_crystal(helpers.resolve_actor(p), "MATRIX_CRYSTAL_TELEKINESIS")
    end,
})

hooks.define({
    id = "mom:telekinesis.powers_in_nether_check_telekinesis",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "TELEKINETIC")
           and (p and p.school) == "TELEKINETIC"
           and (hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor })
                or hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor })) then
            hooks.call("mom:telekinesis.powers_in_nether_check_telekinesis_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:telekinesis.psionics_telekinetic_channeling_failure",
    kind = "action",
    params = { actor = "creature?", school = "string?", success = "bool?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        local diff = (p and p.difficulty) or 0
        if helpers.has_trait(actor, "TELEKINETIC")
           and (p and p.school) == "TELEKINETIC"
           and ((drain >= 200 and not helpers.has_proficiency(actor, "prof_contemplation_telekinesis"))
                or (p and p.success == false)
                or hooks.query("mom:nether_attunement.caught_in_nether_weather", {}))
           and helpers.prob((10 * math.max(1, ((diff - 1) - (helpers.skill_level(actor, "metaphysics") / 2)) * 15)) + drain, 1000) then
            helpers.msg("Your powers rage out of control!", "bad", actor)
            hooks.call("mom:psionic_maintenance.end_psi_powers", { actor = actor })
            helpers.add_effect(actor, "psionic_overload", (30 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            helpers.add_effect(actor, "effect_telekin_overload", (15 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            return true
        end
        return false
    end,
})
