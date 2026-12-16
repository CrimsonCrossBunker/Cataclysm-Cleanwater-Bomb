local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local shapeshift_armor = require("shapeshift_armor")

local services = ccb.services

local HEAL_BREAK_ACTIVITIES = {
    ACT_MULTIPLE_MINE = true, ACT_PICKAXE = true, ACT_CHURN = true,
    ACT_MULTIPLE_CONSTRUCTION = true, ACT_MOP = true, ACT_MULTIPLE_MOP = true,
    ACT_VEHICLE_DECONSTRUCTION = true, ACT_MULTIPLE_CHOP_PLANKS = true,
    ACT_MULTIPLE_CHOP_TREES = true, ACT_PULP = true, ACT_BUILD = true,
    ACT_FERTILIZE_PLOT = true, ACT_CLEAR_RUBBLE = true, ACT_HACKSAW = true,
    ACT_PRYING = true, ACT_CHOP_TREE = true, ACT_CHOP_LOGS = true,
    ACT_CHOP_PLANKS = true, ACT_JACKHAMMER = true, ACT_WORKOUT_HARD = true,
    ACT_WORKOUT_ACTIVE = true, ACT_WORKOUT_MODERATE = true, ACT_TIDY_UP = true,
    ACT_VEHICLE_REPAIR = true, ACT_DISASSEMBLE = true, ACT_MULTIPLE_DIS = true,
    ACT_MULTIPLE_BUTCHER = true, ACT_BUTCHER = true,
}

local ASTRAL_WEARY_EFFECTS = { weary_5 = true, weary_6 = true, weary_7 = true, weary_8 = true }
local BEAR_SIZE_CALORIE_FACTOR = { [1] = 12, [2] = 6, [3] = 2, [4] = 1.5 }
local SUBSUME_FLAGS = { "SHAPESHIFTED_ARMOR", "SEMITANGIBLE", "UNRESTRICTED", "INTANGIBLE_ARMOR", "UNBREAKABLE" }
local RESTORE_FLAGS = { "SEMITANGIBLE", "INTANGIBLE_ARMOR", "UNRESTRICTED", "SHAPESHIFTED_ARMOR", "UNBREAKABLE" }

local function scale_bear_calories(actor, op)
    local factor = BEAR_SIZE_CALORIE_FACTOR[core.var_num(actor, "preshift_size")]
    if factor then
        core.adjust_calories(actor, factor, op, false)
    end
end

local function apply_astral_weariness(actor)
    if not (actor and core.has_effect(actor, "effect_hedge_astral_projection")) then
        return false
    end
    local amt = services.random.native_int(0, 8)
    core.adjust_calories(actor, amt, "-=", false)
    core.adjust_calories(actor, amt, "+=", false)
    return true
end

local function attack_cancel_eligible(actor)
    return actor ~= nil
        and (core.has_trait_bool(actor, "HEDGE_FOREST_BUSH_SHAPE")
            or core.has_item(actor, "item_hedge_witchlight")
            or core.has_effect(actor, "effect_invisibility_magic_square"))
end

-- Simple guarded action hooks (seed bearer, activity/combat cancels, books, raziel, sleep, astral checks)

for _, row in ipairs({
    {
        id = "xedra:hedge_magic.arvore_seed_bearer_switch_effects",
        params = { actor = "creature?", target = "creature?", effect = "string?" },
        guard = function(_, p) return p.effect == "effect_arvore_seedbearer_cooldown" end,
        fn = function(a)
            local ts = services.time_snapshot()
            if ts and ts.season_id == "winter" then
                core.schedule(86400, "xedra:changeling_courts.arvore_seed_bearer_switch_effects_winter", { actor = a })
            else
                core.add_effect(a, "effect_arvore_seedbearer_available", -1)
            end
            return true
        end,
    },
    {
        id = "xedra:hedge_magic.eggsac_host",
        params = { actor = "creature?", target = "creature?" },
        deact_key = "eoc_deact:eoc_eggsac_host",
        deact_pred = function(a) return not (core.has_trait_bool(a, "EGGSAC_SURVIVABLE") or core.has_trait_bool(a, "EGGSAC_FATAL")) end,
        guard = function(a)
            return core.moon_phase() == 3 and (core.has_trait_bool(a, "EGGSAC_SURVIVABLE") or core.has_trait_bool(a, "EGGSAC_FATAL"))
        end,
        fn = function(a, p)
            hooks.call("xedra:hedge_magic.eggsac_mantain_or_remove_switch", { actor = a, target = core.resolve_target(p) })
            return true
        end,
    },
    {
        id = "xedra:hedge_magic.xe_xe_operative_magic_squares_book_understanding",
        params = { actor = "creature?" },
        guard = function(a) return core.has_profession(a, "xe_hedge_mage_magic_squares") end,
        fn = function(a) core.set_var(a, "deciphered_spellbook_hedge_abramelin_the_mage", 1); return true end,
    },
    {
        id = "xedra:hedge_magic.hedge_activity_level_breaks_increase_healing_rate",
        params = { actor = "creature?" },
        deact_key = "eoc_deact:EOC_HEDGE_ACTIVITY_LEVEL_BREAKS_INCREASE_HEALING_RATE",
        deact_pred = function(a) return not core.has_trait_bool(a, "HEDGE_MAGIC") end,
        guard = function(a)
            return core.has_effect(a, "effect_hedge_increase_healing_rate") and core.char_val_extra(a, "activity_level") >= 3
        end,
        fn = function(a) core.remove_effect(a, "effect_hedge_increase_healing_rate"); return true end,
    },
    {
        id = "xedra:hedge_magic.hedge_activity_type_breaks_increase_healing_rate",
        params = { actor = "creature?", activity = "string?" },
        guard = function(a, p)
            return core.has_effect(a, "effect_hedge_increase_healing_rate") and HEAL_BREAK_ACTIVITIES[p.activity] == true
        end,
        fn = function(a) core.remove_effect(a, "effect_hedge_increase_healing_rate"); return true end,
    },
    {
        id = "xedra:hedge_magic.lose_effects_on_sleep",
        params = { actor = "creature?" },
        fn = function(a) core.remove_effect(a, "effect_hedge_protect_the_mind"); return true end,
    },
    {
        id = "xedra:hedge_magic.movement_cancel",
        params = { actor = "creature?" },
        guard = function(a) return core.has_trait_bool(a, "HEDGE_FOREST_BUSH_SHAPE") or core.has_effect(a, "effect_hedge_no_nightmares") end,
        fn = function(a) hooks.call("xedra:hedge_magic.remove_movement_effects", { actor = a }); return true end,
    },
    {
        id = "xedra:hedge_magic.hedge_protect_the_mind_from_psychic_assault",
        params = { actor = "creature?" },
        guard = function(a) return core.has_effect(a, "effect_hedge_protect_the_mind") and core.char_pain(a) >= 30 end,
        fn = function(a)
            core.remove_effect(a, "effect_hedge_protect_the_mind")
            core.msg("Your mental defenses break under the pain!", "bad", a)
            return true
        end,
    },
    {
        id = "xedra:hedge_magic.hedge_wearing_raziel_protective_amulet",
        params = { actor = "creature?" },
        guard = function(a) return core.has_effect(a, "effect_hedge_magic_kamea_of_protection") end,
        fn = function(a)
            if services.random.native_probability(1, 100) then
                core.consume_item(a, "item_hedge_raziel_amulet_protection", 1, 0)
                core.spawn_item(a, "item_hedge_raziel_amulet_protection_done", 1, false, true, nil)
            end
            return true
        end,
    },
    {
        id = "xedra:hedge_magic.minimum_time_asleep",
        params = { actor = "creature?" },
        guard = function(a)
            local snap = core.char_snap(a)
            return ((snap and snap.needs and snap.needs.sleepiness) or 0) <= 100
        end,
        fn = function(a) core.set_char_val_extra(a, "sleepiness", 100, "="); return true end,
    },
    {
        id = "xedra:hedge_magic.sleep_near_sevenoclock",
        params = { actor = "creature?" },
        guard = function(a) return core.has_effect(a, "effect_sleep_shield_check") end,
        fn = function(a)
            hooks.call("xedra:hedge_magic.sleep_shield_sevenoclock", { actor = a })
            hooks.call("xedra:hedge_magic.minimum_time_asleep", { actor = a })
            return true
        end,
    },
    {
        id = "xedra:hedge_magic.hedge_astral_projection_weariness_application",
        params = { actor = "creature?" },
        guard = function(a) return core.has_effect(a, "effect_hedge_astral_projection") end,
        fn = function(a) return apply_astral_weariness(a) end,
    },
    {
        id = "xedra:hedge_magic.hedge_astral_projection_weariness_on_move",
        params = { actor = "creature?" },
        guard = function(a) return core.has_effect(a, "effect_hedge_astral_projection") end,
        fn = function(a) return apply_astral_weariness(a) end,
    },
    {
        id = "xedra:hedge_magic.hedge_astral_projection_weariness_recurring",
        params = { actor = "creature?" },
        guard = function(a) return core.has_effect(a, "effect_hedge_astral_projection") end,
        fn = function(a)
            hooks.call("xedra:hedge_magic.hedge_astral_projection_weariness_application", { actor = a })
            core.schedule(1, "xedra:hedge_magic.hedge_astral_projection_weariness_recurring", { actor = a })
            return true
        end,
    },
    {
        id = "xedra:hedge_magic.hedge_astral_projection_too_much_weariness_ends",
        params = { actor = "creature?", effect = "string?" },
        guard = function(a, p) return ASTRAL_WEARY_EFFECTS[p.effect] == true and core.has_trait_bool(a, "ASTRAL_PROJECTION_APPEARANCE") end,
        fn = function(a) hooks.call("xedra:hedge_magic.hedge_astral_projection_deactivate", { actor = a }); return true end,
    },
}) do
    hooks.define({
        id = row.id,
        kind = "action",
        params = row.params,
        when = (not row.deact_key) and row.guard and function(p)
            local a = core.resolve_actor(p)
            return a ~= nil and row.guard(a, p)
        end or nil,
        run = function(p)
            local a = core.resolve_actor(p)
            if row.deact_key and a and row.deact_pred(a) then
                return core.deact_char(a, row.deact_key)
            end
            if not a or (row.guard and not row.guard(a, p)) then
                return false
            end
            return row.fn(a, p)
        end,
    })
end

local function can_give_nightmares(p)
    local a = core.resolve_actor(p)
    return a ~= nil
        and not core.has_effect(a, "effect_hedge_no_nightmares")
        and core.has_effect(a, "nightmares")
        and core.global_num("dream_counter") == 0
end

hooks.override("dda:character_needs.give_nightmares", {
    when = can_give_nightmares,
    run = function(p)
        if not can_give_nightmares(p) then
            return false
        end
        local a = core.resolve_actor(p)
        services.messages.add(services.snippets.native_random("nightmares") or "", "bad")
        core.add_morale(a, "morale_nightmare", math.floor(services.random.native_int(-30, -15)), -30, 3600, 1800)
        core.set_global("dream_counter", 1)
        core.schedule(1, "dda:character_needs.reset_dream_counter", { actor = a })
        return true
    end,
})

-- Lucid dreams, eggsac switch, attack/movement queries & removals, witchlight, sleep shield

hooks.define({
    id = "xedra:hedge_magic.lucid_dream_switch",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        if core.has_effect(actor, "effect_lucid_dream") then
            hooks.call("xedra:dreams_inventors.lucid_dream_force_end", { actor = actor })
            return true
        end
        hooks.call("xedra:dreams_inventors.lucid_dream_force_start", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "xedra:hedge_magic.eggsac_mantain_or_remove_switch",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local target = core.resolve_target(p)
        if not actor then
            return false
        end
        local survivable = core.has_trait_bool(actor, "EGGSAC_SURVIVABLE")
        local wi = services.random.weighted_index({ survivable and 10 or 25, math.max(0, core.stat(actor, "strength")) })
        local hook_id = (wi == 1) and "xedra:conditions.eggsac_mantain" or ((wi == 2) and "xedra:conditions.eggsac_remove" or nil)
        if hook_id then
            hooks.call(hook_id, { actor = actor, target = target })
        end
        return survivable
    end,
})

for _, query_id in ipairs({ "xedra:hedge_magic.melee_eoc_conditions", "xedra:hedge_magic.ranged_eoc_conditions" }) do
    hooks.define({
        id = query_id,
        kind = "query",
        params = { actor = "creature?" },
        run = function(p) return attack_cancel_eligible(core.resolve_actor(p)) end,
    })
end

hooks.define({
    id = "xedra:hedge_magic.remove_attack_effects",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        core.remove_item(actor, "item_hedge_witchlight")
        core.lose_trait(actor, "HEDGE_FOREST_BUSH_SHAPE")
        core.remove_effect(actor, "effect_invisibility_magic_square")
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.remove_movement_effects",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        core.lose_trait(actor, "HEDGE_FOREST_BUSH_SHAPE")
        core.remove_effect(actor, "effect_hedge_no_nightmares")
        return true
    end,
})

for _, spec in ipairs({
    { "xedra:hedge_magic.melee_character_cancel", "xedra:hedge_magic.melee_eoc_conditions" },
    { "xedra:hedge_magic.melee_monster_cancel", "xedra:hedge_magic.melee_eoc_conditions" },
    { "xedra:hedge_magic.ranged_character_cancel", "xedra:hedge_magic.ranged_eoc_conditions" },
    { "xedra:hedge_magic.ranged_monster_cancel", "xedra:hedge_magic.ranged_eoc_conditions" },
}) do
    hooks.define({
        id = spec[1],
        kind = "action",
        params = { actor = "creature?" },
        when = function(p) return hooks.query(spec[2], { actor = core.resolve_actor(p) }) == true end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if actor and hooks.query(spec[2], { actor = actor }) == true then
                hooks.call("xedra:hedge_magic.remove_attack_effects", { actor = actor })
                return true
            end
            return false
        end,
    })
end

hooks.define({
    id = "xedra:hedge_magic.item_hedge_witchlight_dismiss_actual",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor then
            core.msg("The witchlight vanishes without a sound.", "neutral", actor)
            core.remove_item(actor, "item_hedge_witchlight")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.sleep_shield_sevenoclock_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        core.add_effect(actor, "sleep", 28800)
        core.add_effect(actor, "effect_hedge_no_nightmares", 28800)
        core.add_effect(actor, "effect_sleep_shield", 259200)
        local origin = core.creature_pos(actor)
        if origin then
            core.set_var(actor, "SLEEP_SHIELD_location", origin)
        end
        local dest = core.find_location(actor, nil, nil, nil, { min_radius = 0, max_radius = 0 }, { dz = 10 }, true)
        if dest then
            core.set_var(actor, "SLEEP_SHIELD_destination", dest)
            core.teleport_actor(actor, dest, { force = true })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.sleep_shield_sevenoclock",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        if core.creature_z(actor) ~= 10 then
            hooks.call("xedra:hedge_magic.sleep_shield_sevenoclock_2", { actor = actor })
            return true
        end
        core.msg("Distrustful of the shenanigans you used to bring him at such a high altitude, the Man of the Nineteenth Hour refuses to shield you!", "bad", actor)
        return false
    end,
})

-- Astral projection activation/deactivation

hooks.define({
    id = "xedra:hedge_magic.hedge_astral_projection_deactivate_remove_body",
    kind = "action",
    params = { actor = "creature?", item = "item?", pos = "tripoint?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local item = core.resolve_target(p)
        local pos = p.pos or (actor and core.creature_pos(actor)) or nil
        if item and pos then
            services.world.remove_item(pos, item)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_astral_projection_deactivate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        core.remove_item(actor, "item_hedge_astral_projection_cord")
        core.remove_effect(actor, "effect_hedge_astral_projection")
        core.remove_effect(actor, "incorporeal")
        core.lose_trait(actor, "ASTRAL_PROJECTION_APPEARANCE")
        local sg = core.safe_id("spell", "hedge_astral_projection_return")
        if sg then
            services.spells.set_level(actor, sg, -1)
        end
        local origin = core.var_tripoint(actor, "hedge_astral_projection_original_location")
        if origin then
            core.teleport_actor(actor, origin)
        end
        local scan_pos = core.creature_pos(actor)
        core.run_map_items(actor, "all", scan_pos, 0, 0, nil, { { id = "body_astral_projection" } }, function(it)
            hooks.call("xedra:hedge_magic.hedge_astral_projection_deactivate_remove_body", {
                actor = actor, item = it, pos = scan_pos,
            })
        end)
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_astral_projection",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        local origin = core.creature_pos(actor)
        if origin then
            core.set_var(actor, "hedge_astral_projection_original_location", origin)
        end
        core.add_effect(actor, "effect_hedge_astral_projection", -1)
        core.add_effect(actor, "incorporeal", -1)
        core.msg("As you meditate, you feel your spirit slipping free from your body.", "good", actor)
        core.grant_trait(actor, "ASTRAL_PROJECTION_APPEARANCE")
        core.spawn_item(actor, "body_astral_projection", 1, false, false, nil)
        core.spawn_item(actor, "item_hedge_astral_projection_cord", 1, false, true, nil)
        local sg = core.safe_id("spell", "hedge_astral_projection_return")
        if sg then
            services.spells.set_level(actor, sg, 0)
        end
        core.schedule(1, "xedra:hedge_magic.hedge_astral_projection_weariness_recurring", { actor = actor })
        return true
    end,
})

-- Shapeshifting armor & Bear skinchanging

for _, spec in ipairs({
    { "xedra:hedge_magic.shapeshifting_armor_check_return_armor_to_normal", shapeshift_armor.restore },
    { "xedra:hedge_magic.shapeshifting_armor_check_subsume_into_form", shapeshift_armor.subsume },
}) do
    hooks.define({
        id = spec[1],
        kind = "action",
        params = { actor = "character|creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if actor then
                spec[2](actor)
            end
            return true
        end,
    })
end

hooks.define({
    id = "xedra:hedge_magic.shapeshifting_armor_check_subsume_into_form_apply_flags",
    kind = "action",
    params = { actor = "character|creature?", item = "item?" },
    run = function(p)
        local item = core.resolve_target(p)
        if item and not core.item_has_flag(item, "SEMITANGIBLE")
            and not core.item_has_flag(item, "UNRESTRICTED")
            and not core.item_has_flag(item, "INTEGRATED")
        then
            for _, flag_name in ipairs(SUBSUME_FLAGS) do
                core.set_item_flag(item, flag_name, true)
            end
        end
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.shapeshifting_armor_check_subsume_into_form_remove_flags",
    kind = "action",
    params = { actor = "character|creature?", item = "item?" },
    run = function(p)
        local item = core.resolve_target(p)
        if item then
            for _, flag_name in ipairs(RESTORE_FLAGS) do
                core.set_item_flag(item, flag_name, false)
            end
        end
        return true
    end,
})

local function can_cure_bear_fast(actor)
    return actor ~= nil and not core.worn_has_flag(actor, "SKINCHANGED") and core.has_effect(actor, "effect_skinchanged_penalties")
end

hooks.define({
    id = "xedra:hedge_magic.hedge_turn_into_bear_side_effects_cure_fast",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p) return can_cure_bear_fast(core.resolve_actor(p)) end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not can_cure_bear_fast(actor) then
            return false
        end
        local cur_int = core.effect_intensity(actor, "effect_skinchanged_penalties")
        core.set_var(actor, "skinchanged_penalty", cur_int)
        core.remove_effect(actor, "effect_skinchanged_penalties")
        core.add_effect(actor, "effect_skinchanged_penalties", 3600, nil, cur_int - 1)
        if core.stat(actor, "intelligence") >= 4 and core.has_effect(actor, "effect_skinchanged_animalistic_mind") then
            core.remove_effect(actor, "effect_skinchanged_animalistic_mind")
            core.msg("You remember your childhood.  The sound of your mother's voice.  You are not a wild beast!", "good", actor)
        end
        core.schedule(core.rand_int(900, 2700), "xedra:hedge_magic.hedge_turn_into_bear_side_effects_cure_fast", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_turn_into_bear_side_effects",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return actor ~= nil and core.worn_has_flag(actor, "SKINCHANGED")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (actor and core.worn_has_flag(actor, "SKINCHANGED")) then
            return false
        end
        local dur = services.random.native_int(0, 10800) + 3600
        local nxt_int = core.effect_intensity(actor, "effect_skinchanged_penalties") + 1
        core.add_effect(actor, "effect_skinchanged_penalties", dur, nil, nxt_int)
        core.schedule(core.rand_int(900, 2700), "xedra:hedge_magic.hedge_turn_into_bear_side_effects_cure_fast", { actor = actor })
        core.schedule(core.rand_int(21600, 86400), "xedra:hedge_magic.hedge_turn_into_bear_side_effects", { actor = actor })
        if core.stat(actor, "intelligence") <= 3 then
            core.add_effect(actor, "effect_skinchanged_animalistic_mind", 604800)
            core.msg("It would be so easy to walk off into the forest and forget you had ever been human.", "mixed", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_turn_into_bear_remove_item",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not actor then
            return false
        end
        core.msg("Your nonexistence arms somehow remove the mantle and return to your old shape.", "neutral", actor)
        core.lose_trait(actor, "TURN_INTO_BEAR_TRAITS")
        scale_bear_calories(actor, "/=")
        core.consume_item(actor, "item_hedge_turn_into_bear", 1, 0)
        core.spawn_item(actor, "item_hedge_turn_into_bear_off", 1, false, false, nil)
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_turn_into_bear_spawn_item",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor then
            core.spawn_item(actor, "item_hedge_turn_into_bear", 1, false, false, nil)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_turn_into_bear_unwear_item_followup_2",
    kind = "action",
    params = { actor = "creature?", item = "item?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor then
            core.consume_item(actor, "item_hedge_turn_into_bear", 1, 0)
            core.spawn_item(actor, "item_hedge_turn_into_bear_off", 1, false, false, nil)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_turn_into_bear_unwear_item_followup",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if actor then
            core.run_inv_items(actor, "random", nil, { { id = "item_hedge_turn_into_bear" } }, function(it)
                hooks.call("xedra:hedge_magic.hedge_turn_into_bear_unwear_item_followup_2", { actor = actor, item = it })
            end)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_turn_into_bear_unwear_item",
    kind = "action",
    params = { actor = "creature?", itype = "string?" },
    when = function(p) return p.itype == "item_hedge_turn_into_bear" end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (actor and p.itype == "item_hedge_turn_into_bear") then
            return false
        end
        core.lose_trait(actor, "TURN_INTO_BEAR_TRAITS")
        scale_bear_calories(actor, "/=")
        hooks.call("xedra:hedge_magic.shapeshifting_armor_check_return_armor_to_normal", { actor = actor })
        core.schedule(1, "xedra:hedge_magic.hedge_turn_into_bear_unwear_item_followup", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_turn_into_bear_wear_item_intangible",
    kind = "action",
    params = { actor = "creature?", item = "item?" },
    run = function(p)
        core.set_item_flag(core.resolve_target(p), "SEMITANGIBLE", true)
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_turn_into_bear_wear_item_removable",
    kind = "action",
    params = { actor = "creature?", item = "item?" },
    run = function(p)
        local item = core.resolve_target(p)
        core.set_item_flag(item, "NO_TAKEOFF", false)
        core.set_item_flag(item, "SHAPESHIFTED_ARMOR", false)
        return true
    end,
})

hooks.define({
    id = "xedra:hedge_magic.hedge_turn_into_bear_wear_item",
    kind = "action",
    params = { actor = "creature?", itype = "string?" },
    when = function(p) return p.itype == "item_hedge_turn_into_bear" end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (actor and p.itype == "item_hedge_turn_into_bear") then
            return false
        end
        core.msg("As you put the mantle on, your skin writhes, your limbs twist, and thick fur sprouts from your body as you fall onto all fours.", "neutral", actor)
        core.set_var(actor, "preshift_size", core.char_val_extra(actor, "size"))
        scale_bear_calories(actor, "*=")
        hooks.call("xedra:hedge_magic.shapeshifting_armor_check_subsume_into_form", { actor = actor })
        core.grant_trait(actor, "TURN_INTO_BEAR_TRAITS")
        core.run_inv_items(actor, "random", nil, { { worn_only = true } }, function(it)
            hooks.call("xedra:hedge_magic.hedge_turn_into_bear_wear_item_intangible", { actor = actor, item = it })
        end)
        core.run_inv_items(actor, "random", nil, { { worn_only = true } }, function(it)
            hooks.call("xedra:hedge_magic.hedge_turn_into_bear_wear_item_removable", { actor = actor, item = it })
        end)
        core.schedule(core.rand_int(21600, 86400), "xedra:hedge_magic.hedge_turn_into_bear_side_effects", { actor = actor })
        return true
    end,
})
