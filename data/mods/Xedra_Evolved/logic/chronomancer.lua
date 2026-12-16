local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local chrono_state = require("logic.shared.chronomancer_state")
local services = ccb.services

local TIMELOOP_TOGGLED_EFFECTS = {
    "effect_xedra_chronomancer_chronal_accel",
    "effect_xedra_chronomancer_destabilizing_strikes",
    "effect_xedra_chronomancer_stabilize_timeline",
    "effect_xedra_chronomancer_reverse_entropy",
    "effect_xedra_chronomancer_stable_timeloop",
}

hooks.define({
    id = "xedra:chronomancer.looping_wound_damage",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_trait_bool(core.resolve_actor(p), "XEDRA_CHRONOMANCER_LOOPING_WOUND")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "XEDRA_CHRONOMANCER_LOOPING_WOUND") then
            return false
        end
        core.msg("You feel a sharp jolt of pain as a stab wound suddenly opens in your belly!", "bad", actor)
        core.set_char_hp(actor, "torso", 10, "-=")
        core.mod_base_pain(actor, 30)
        local part = core.record_last_damage(actor, "torso", 10, 30)
        chrono_state.clear_legacy_last_damage(actor)
        if part ~= "" and part ~= "bp_null" then
            core.add_effect(actor, "bleed", 600, part)
        end
        hooks.schedule(86400, "xedra:chronomancer.looping_wound_damage", { actor = actor }, actor and {
            scope = "character",
            actor = actor,
        } or nil)
        return true
    end,
})

hooks.define({
    id = "xedra:chronomancer.stable_timeloop_prevent_death",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_effect(core.resolve_actor(p), "effect_xedra_chronomancer_stable_timeloop")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "effect_xedra_chronomancer_stable_timeloop") then
            return { prevent_death = false }
        end
        core.adjust_vitamin(actor, "blood", 0, "=")
        if actor then
            services.characters.prevent_death(actor)
        end
        core.set_char_hp(actor, "ALL", 1000, "=")
        core.remove_effect(actor, "effect_xedra_chronomancer_stable_timeloop")
        return { prevent_death = true }
    end,
})

hooks.define({
    id = "xedra:chronomancer.unstable_powers",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_trait_bool(core.resolve_actor(p), "XEDRA_CHRONOMANCER_UNSTABLE_POWERS")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "XEDRA_CHRONOMANCER_UNSTABLE_POWERS") then
            return false
        end
        local toggled = formulas.xedra_chron_toggled_spell_count(actor)
        if toggled > 0 and services.random.native_float(0, 5) > toggled then
            core.msg("Your chronomantic powers destabilize and you lose their effects!", "neutral", actor)
            for _, eff in ipairs(TIMELOOP_TOGGLED_EFFECTS) do
                core.remove_effect(actor, eff)
            end
        end
        hooks.schedule(core.rand_int(1800, 7200), "xedra:chronomancer.unstable_powers", { actor = actor }, actor and {
            scope = "character",
            actor = actor,
        } or nil)
        return true
    end,
})

hooks.define({
    id = "xedra:chronomancer.damage_reversal",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local rev = core.revert_last_damage(actor, true)
        local amount = rev.amount or 0
        local pain = rev.pain or 0
        local body_part = rev.body_part or "bp_null"
        if not rev.recorded and core.var_num(actor, "xedra_last_damage_taken") > 0 then
            amount = core.var_num(actor, "xedra_last_damage_taken")
            pain = core.var_num(actor, "xedra_last_pain_taken")
            body_part = core.var_str(actor, "xedra_last_damage_taken_bodypart", "bp_null")
        end
        chrono_state.clear_legacy_last_damage(actor)
        if amount > 0 or rev.burn_reverted then
            if amount > 0 then
                if body_part == "" or body_part == "bp_null" then
                    core.set_char_hp(actor, "ALL", amount, "+=")
                    core.remove_effect(actor, "bleed")
                else
                    core.set_char_hp(actor, body_part, amount, "+=")
                    core.mod_base_pain(actor, -pain)
                    core.remove_effect(actor, "bleed", body_part)
                end
            end
            core.msg("Your wound heals!", "good", actor)
        else
            core.msg("You don't have a previous wound to heal.", "neutral", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:chronomancer.time_load_variables_dynamic",
    kind = "action",
    params = {
        actor = "creature?",
        xedra_chronomancer_prefix = "string?",
        avatar_death = "boolean?",
        target_pos = "tripoint?",
    },
    when = function(p)
        return type(p) == "table" and type(p.xedra_chronomancer_prefix) == "string" and p.xedra_chronomancer_prefix ~= ""
    end,
    run = function(p)
        if type(p) ~= "table" or type(p.xedra_chronomancer_prefix) ~= "string" or p.xedra_chronomancer_prefix == "" then
            return false
        end
        return chrono_state.load_state(core.resolve_actor(p), p.xedra_chronomancer_prefix, p.avatar_death == true, p.target_pos)
    end,
})

hooks.define({
    id = "xedra:chronomancer.time_save_variables_dynamic",
    kind = "action",
    params = {
        actor = "creature?",
        xedra_chronomancer_prefix = "string?",
    },
    when = function(p)
        return type(p) == "table" and type(p.xedra_chronomancer_prefix) == "string" and p.xedra_chronomancer_prefix ~= ""
    end,
    run = function(p)
        if type(p) ~= "table" or type(p.xedra_chronomancer_prefix) ~= "string" or p.xedra_chronomancer_prefix == "" then
            return false
        end
        return chrono_state.save_state(core.resolve_actor(p), p.xedra_chronomancer_prefix)
    end,
})

hooks.define({
    id = "xedra:chronomancer.looping_wound_begin",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_trait_bool(core.resolve_actor(p), "XEDRA_CHRONOMANCER_LOOPING_WOUND")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "XEDRA_CHRONOMANCER_LOOPING_WOUND") then
            return false
        end
        hooks.call("xedra:chronomancer.looping_wound_damage", { actor = actor })
        core.spawn_item(actor, "xedra_chrono_knife", 1, false, false)
        return true
    end,
})

hooks.define({
    id = "xedra:chronomancer.time_loop_ended_loop",
    kind = "action",
    params = {
        actor = "creature?",
        effect = "string?",
    },
    run = function(p)
        local actor = core.resolve_actor(p)
        if type(p) ~= "table" or p.effect ~= "effect_xedra_time_loop" then
            return false
        end
        core.notice("Your time loop ends!", actor)
        services.activities.offer_interruption(core.expand_text(services.translate("Your time loop ends!"), actor))
        hooks.call("xedra:chronomancer.time_load_variables_dynamic", {
            actor = actor,
            xedra_chronomancer_prefix = "time_loop",
        })
        core.restore_thermal_wounds(actor, "xedra_time_loop", {
            discard_last_damage_if_missing = true,
            fallback_hit = {
                part = core.var_str(actor, "xedra_last_damage_part_before_time_loop", ""),
                amount = core.var_num(actor, "xedra_last_damage_before_time_loop"),
                pain = core.var_num(actor, "xedra_last_pain_before_time_loop"),
            },
        })
        chrono_state.snapshot_legacy_last_damage(actor, "time_loop", "restore")
        return true
    end,
})

local function time_loop_ready(actor)
    local now = services.time.calendar().now.turns_since_cataclysm
    return core.has_effect(actor, "effect_xedra_time_loop") and now >= core.var_num(actor, "xedra_time_loop_next_rewind")
end

hooks.define({
    id = "xedra:chronomancer.time_loop_loop",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return time_loop_ready(core.resolve_actor(p))
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        local now = services.time.calendar().now.turns_since_cataclysm
        if not (core.has_effect(actor, "effect_xedra_time_loop") and now >= core.var_num(actor, "xedra_time_loop_next_rewind")) then
            return false
        end
        core.set_var(actor, "xedra_time_loop_next_rewind", now + 5)
        hooks.call("xedra:chronomancer.time_load_variables_dynamic", {
            actor = actor,
            xedra_chronomancer_prefix = "time_loop",
        })
        core.restore_thermal_wounds(actor, "xedra_time_loop", {
            keep_snapshot = true,
            discard_last_damage_if_missing = true,
            fallback_hit = {
                part = core.var_str(actor, "xedra_last_damage_part_before_time_loop", ""),
                amount = core.var_num(actor, "xedra_last_damage_before_time_loop"),
                pain = core.var_num(actor, "xedra_last_pain_before_time_loop"),
            },
        })
        chrono_state.snapshot_legacy_last_damage(actor, "time_loop", "restore")
        hooks.schedule(5, "xedra:chronomancer.time_loop_loop", { actor = actor }, actor and {
            scope = "character",
            actor = actor,
        } or nil)
        return true
    end,
})

hooks.define({
    id = "xedra:chronomancer.time_freeze_character_end_activity",
    kind = "action",
    params = {
        actor = "creature?",
        effect = "string?",
    },
    run = function(p)
        local actor = core.resolve_actor(p)
        if type(p) ~= "table" or p.effect ~= "effect_xedra_time_freeze" then
            return false
        end
        if actor then
            services.activities.cancel(actor)
        end
        hooks.call("xedra:chronomancer.time_load_variables_dynamic", {
            actor = actor,
            xedra_chronomancer_prefix = "time_freeze",
        })
        return true
    end,
})

hooks.define({
    id = "xedra:chronomancer.time_freeze_character_start_activity",
    kind = "action",
    params = {
        actor = "creature?",
        effect = "string?",
    },
    run = function(p)
        local actor = core.resolve_actor(p)
        if type(p) ~= "table" or p.effect ~= "effect_xedra_time_freeze" then
            return false
        end
        core.assign_activity(actor, "act_xedra_time_freeze", 17280000)
        hooks.call("xedra:chronomancer.time_save_variables_dynamic", {
            actor = actor,
            xedra_chronomancer_prefix = "time_freeze",
        })
        return true
    end,
})

hooks.define({
    id = "xedra:chronomancer.check_gamestart_chronomancer",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "XEDRA_CHRONOMANCER") then
            return false
        end
        hooks.call("xedra:chronomancer.looping_wound_begin", { actor = actor })
        hooks.call("xedra:chronomancer.unstable_powers", { actor = actor })
        core.adjust_vitamin(actor, "xedra_chronomancer_insight", 51, "=")
        return true
    end,
})

hooks.define({
    id = "xedra:chronomancer.time_loop_start_loop",
    kind = "action",
    params = {
        actor = "creature?",
        effect = "string?",
    },
    run = function(p)
        local actor = core.resolve_actor(p)
        if type(p) ~= "table" or p.effect ~= "effect_xedra_time_loop" then
            return false
        end
        core.save_thermal_wounds(actor, "xedra_time_loop", false)
        chrono_state.snapshot_legacy_last_damage(actor, "time_loop", "save")
        hooks.call("xedra:chronomancer.time_save_variables_dynamic", {
            actor = actor,
            xedra_chronomancer_prefix = "time_loop",
        })
        core.set_var(actor, "xedra_time_loop_next_rewind", services.time.calendar().now.turns_since_cataclysm + 5)
        hooks.schedule(5, "xedra:chronomancer.time_loop_loop", { actor = actor }, actor and {
            scope = "character",
            actor = actor,
        } or nil)
        return true
    end,
})
