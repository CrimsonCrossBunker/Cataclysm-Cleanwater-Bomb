local ccb = require("ccb")
local services = ccb.services

local E = { run = {}, cond = {}, dyn_cond = {} }
local H = require("ccb_runtime_helpers").attach({}, E)

package.loaded["hook_trans_b_api"] = {
    call_run = function(amount)
        local av = services.characters.avatar()
        local ctx = H.ctx_new(av, av, { amount = amount or 1 })
        return H.run_eoc("EOC_X_TRANSITION_TEST", ctx)
    end,
    call_test = function(threshold)
        local av = services.characters.avatar()
        local ctx = H.ctx_new(av, nil, { threshold = threshold or 0 })
        return H.test_eoc("EOC_X_TRANSITION_TEST", ctx)
    end,
    call_schedule = function(turns, amount)
        return H.schedule_eoc(turns or 1, "eoc:EOC_X_TRANSITION_TEST", { amount = amount or 0 })
    end,
    inspect_transition = function(kind)
        if ccb._hooks_native and ccb._hooks_native.resolve_transition_target then
            return ccb._hooks_native.resolve_transition_target("EOC_X_TRANSITION_TEST", kind or "run")
        end
        return nil
    end,
}
