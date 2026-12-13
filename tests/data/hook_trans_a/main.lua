local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")

hooks.define {
    id = "hook_trans_a:tr.eoc_x_action",
    kind = "action",
    params = {
        actor = "character?",
        target = "character?",
        amount = "number?",
    },
    run = function(p)
        local cur = tonumber(ccb.state.world.get("trans_a_calls")) or 0
        ccb.state.world.set("trans_a_calls", cur + 1)
        ccb.state.world.set("trans_a_last_amount", tonumber(p.amount) or 0)
        ccb.state.world.set("trans_a_has_actor", p.actor ~= nil)
        ccb.state.world.set("trans_a_has_target", p.target ~= nil)
        if p.actor ~= nil then
            ccb.services.variables.set(p.actor, "trans_a_actor_amount", tonumber(p.amount) or 0)
        end
        return true
    end,
}

hooks.define {
    id = "hook_trans_a:tr.eoc_x_query",
    kind = "query",
    params = {
        actor = "character?",
        target = "character?",
        threshold = "number?",
    },
    run = function(p)
        return (tonumber(p.threshold) or 0) >= 10
    end,
}

transition.register_alias("EOC_X_TRANSITION_TEST", {
    hook_id = "hook_trans_a:tr.eoc_x_action",
    query_hook_id = "hook_trans_a:tr.eoc_x_query",
})
