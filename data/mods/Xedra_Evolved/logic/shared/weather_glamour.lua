local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local services = ccb.services

local M = {}

function M.set_changeling_glamour_duration(actor, caster, school, lo_base, lo_spell, lo_skill, hi_base, hi_spell, hi_skill, lo_mult, hi_mult, scope)
    local sc = scope or "actor"
    local lo = (lo_base + (core.spell_count(caster, school) * lo_spell)) + (core.skill(caster, "gramarye") * lo_skill)
    local hi = (hi_base + (core.spell_count(caster, school) * hi_spell)) + (core.skill(caster, "gramarye") * hi_skill)
    if lo_mult ~= nil then
        lo = lo * lo_mult
    end
    if hi_mult ~= nil then
        hi = hi * hi_mult
    end
    if sc == "global" then
        core.set_global("spell_low_duration", lo)
        core.set_global("spell_high_duration", hi)
    else
        core.set_var(actor, "spell_low_duration", lo)
        core.set_var(actor, "spell_high_duration", hi)
    end
    return lo, hi
end

function M.begin_weather_stage_control(actor, opts)
    core.remove_effect(actor, "effect_controlling_weather")
    if opts.message then
        core.msg(opts.message, opts.message_type or "good", actor)
    end
    core.set_var(actor, "weather_change_limit", opts.limit)
    core.set_var(actor, "weather_stage_up_lower_bound", opts.stage_lo)
    core.set_var(actor, "weather_stage_up_upper_bound", opts.stage_hi)
    core.add_effect(actor, opts.weather_effect, 21600)
    local dur
    if opts.glamour then
        local g = opts.glamour
        local lo, hi = M.set_changeling_glamour_duration(
            actor, actor, g.school,
            g.lo_base, g.lo_spell, g.lo_skill,
            g.hi_base, g.hi_spell, g.hi_skill,
            g.mult, g.mult, "actor"
        )
        dur = services.random.native_float(lo, hi)
    else
        dur = services.random.native_float(opts.dur_lo, opts.dur_hi)
    end
    core.add_effect(actor, "effect_controlling_weather", dur)
    local delay = core.rand_int(core.var_num(actor, "weather_stage_up_lower_bound"), core.var_num(actor, "weather_stage_up_upper_bound"))
    hooks.schedule(math.max(1, delay), "xedra:paraclesians.weather_control_initiate", { actor = actor }, {
        scope = "character",
        actor = actor,
    })
end

function M.clear_dense_fog_weather(actor, message, clear_var_first)
    if message then
        core.msg(message, "neutral", actor)
    end
    if clear_var_first then
        core.set_global("magic_weather_dense_fog", 0)
    end
    core.remove_effect(actor, "effect_controlling_weather_fog")
    hooks.schedule(core.rand_int(15, 45), "xedra:paraclesians.call_next_weather", { actor = actor }, {
        scope = "character",
        actor = actor,
    })
    if not clear_var_first then
        core.set_global("magic_weather_dense_fog", 0)
    end
end

function M.distribute_spilled_blood_healing(actor, parts)
    local need = 0
    for _, bp in ipairs(parts) do
        if core.char_hp(actor, bp, false) < core.char_hp(actor, bp, true) then
            need = need + 1
        end
    end
    local per_part = need > 0 and (core.var_num(actor, "blood_total_healing") / need) or 0
    core.set_var(actor, "blood_total_healing", 0)
    for _, bp in ipairs(parts) do
        if need > 0 and core.char_hp(actor, bp, false) < core.char_hp(actor, bp, true) then
            core.set_char_hp(actor, bp, per_part, "+=")
            need = need - 1
        end
    end
end

function M.grant_magic_potential_conduct(actor, debug_msg, mark_portal_storm)
    core.set_global("magic_potential", core.global_num("magic_potential") + 1)
    if mark_portal_storm then
        core.set_global("magic_potential_from_ps", 1)
    end
    core.msg(debug_msg, "debug", actor)
end

function M.continue_mana_trait_spell(actor, opts)
    if core.has_trait_bool(actor, opts.trait) and core.mana(actor, "current") >= opts.mana_cost then
        if actor then
            services.spells.set_mana_raw(actor, math.floor(core.mana(actor, "current") - opts.mana_cost))
        end
        core.msg(opts.active_msg, "good", actor)
        local cur_lvl = core.spell_level(actor, opts.spell)
        local delay = math.max(1, math.floor((cur_lvl + 1) * opts.delay_mult))
        hooks.schedule(delay, opts.continue_hook, { actor = actor }, {
            scope = "character",
            actor = actor,
        })
        local exp_gain = (core.spell_exp_for_level(opts.spell, cur_lvl + 1) - core.spell_exp_for_level(opts.spell, cur_lvl))
            / formulas.spell_train_factor(actor, opts.mana_cost)
        core.adjust_spell_exp(actor, opts.spell, exp_gain, "+=")
        return true
    end
    core.lose_trait(actor, opts.trait)
    core.msg(opts.fade_msg, "neutral", actor)
    return false
end

function M.toggle_mana_trait_spell(actor, opts)
    if not core.has_trait_bool(actor, opts.trait) then
        core.msg(opts.gain_msg, "good", actor)
        core.grant_trait(actor, opts.trait)
        local delay = math.max(1, math.floor((core.spell_level(actor, opts.spell) + 1) * opts.delay_mult))
        hooks.schedule(delay, opts.continue_hook, { actor = actor }, {
            scope = "character",
            actor = actor,
        })
        return true
    end
    core.lose_trait(actor, opts.trait)
    core.msg(opts.fade_msg, "neutral", actor)
    return false
end

function M.complete_boann_quest_reward(actor, item_id)
    core.receive_item(actor, item_id, 1)
    core.set_global("Boann_Quests_Completed", core.global_num("Boann_Quests_Completed") + 1)
end

function M.complete_vampire_hunter_quest_help(help_amt)
    core.set_global("Vampire_Hunter_Quest_Completed", core.global_num("Vampire_Hunter_Quest_Completed") + 1)
    core.set_global("vampire_hunters_owed_help", core.global_num("vampire_hunters_owed_help") + help_amt)
end

return M
