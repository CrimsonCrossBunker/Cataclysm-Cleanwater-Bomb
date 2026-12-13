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
        core.set_var(actor, "xedra_last_damage_taken", 10)
        core.set_var(actor, "xedra_last_damage_taken_bodypart", "torso")
        if actor then
            services.characters.adjust(actor, { pain = 30 })
        end
        core.set_var(actor, "xedra_last_pain_taken", 30)
        core.add_effect(actor, "bleed", 600, "torso")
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
        local dmg = core.var_num(actor, "xedra_last_damage_taken")
        if dmg > 0 then
            local bp = core.var_str(actor, "xedra_last_damage_taken_bodypart", "")
            if bp == "" or bp == "bp_null" then
                core.set_char_hp(actor, "ALL", dmg, "+=")
                core.set_var(actor, "xedra_last_damage_taken", 0)
                core.remove_effect(actor, "bleed")
            else
                core.set_char_hp(actor, bp, dmg, "+=")
                if actor then
                    services.characters.adjust(actor, { pain = math.floor(-core.var_num(actor, "xedra_last_pain_taken")) })
                end
                core.set_var(actor, "xedra_last_damage_taken", 0)
                core.remove_effect(actor, "bleed", bp)
            end
            core.msg("Your wound heals!", "good", actor)
            return true
        else
            core.msg("You don't have a previous wound to heal.", "neutral", actor)
            return false
        end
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
    id = "xedra:chronomancer.track_last_hit",
    kind = "action",
    params = {
        actor = "creature?",
        damage = "number?",
        pain = "number?",
        bodypart = "string?",
    },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.set_var(actor, "xedra_last_damage_taken", (type(p) == "table" and tonumber(p.damage)) or 0)
        core.set_var(actor, "xedra_last_pain_taken", (type(p) == "table" and tonumber(p.pain)) or 0)
        core.set_var(actor, "xedra_last_damage_taken_bodypart", (type(p) == "table" and p.bodypart) or nil)
        return true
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
        return true
    end,
})

hooks.define({
    id = "xedra:chronomancer.time_loop_loop",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_effect(core.resolve_actor(p), "effect_xedra_time_loop")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "effect_xedra_time_loop") then
            return false
        end
        hooks.call("xedra:chronomancer.time_load_variables_dynamic", {
            actor = actor,
            xedra_chronomancer_prefix = "time_loop",
        })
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
        hooks.call("xedra:chronomancer.time_save_variables_dynamic", {
            actor = actor,
            xedra_chronomancer_prefix = "time_loop",
        })
        hooks.schedule(5, "xedra:chronomancer.time_loop_loop", { actor = actor }, actor and {
            scope = "character",
            actor = actor,
        } or nil)
        return true
    end,
})
