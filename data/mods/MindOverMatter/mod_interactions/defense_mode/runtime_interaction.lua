--- Cross-mod runtime interaction with Defense Mode when defense_mode is active.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local services = ccb.services

local function run_danger_premonition(p, notice_msg, actual_hook)
    local actor = helpers.resolve_actor(p)
    local lvl = helpers.spell_level(actor, "clair_danger_sense")
    if lvl >= 1 then
        ccb.presentation.notice(helpers.expand_text_translated and helpers.expand_text_translated(notice_msg, actor) or notice_msg)
        hooks.schedule(
            math.floor((lvl * 4) + 5),
            actual_hook,
            { actor = actor },
            actor and { scope = "character", actor = actor } or nil
        )
        return true
    end
    return false
end

hooks.override("defense_mode:defense_waves.wave_control", {
    run = function(p)
        local actor = helpers.resolve_actor(p)
        hooks.call("mom:psionic_learning.defense_mode_wave_control_premenition", { actor = actor })
        return true
    end,
})

hooks.override("defense_mode:defense_waves.bandit_attack", {
    run = function(p)
        return run_danger_premonition(
            p,
            services.translate("You feel a multitude of hostile eyes watching you and rapidly getting closer.  The masses have it in for you."),
            "mom:psionic_learning.defense_mode_bandit_attack_actual"
        )
    end,
})

hooks.override("defense_mode:defense_waves.random_npc_robber", {
    run = function(p)
        return run_danger_premonition(
            p,
            services.translate("You feel greedy, insidious eyes watching you and rapidly getting closer.  Someone has it out for your stuff."),
            "mom:psionic_learning.defense_mode_random_npc_robber_actual"
        )
    end,
})
