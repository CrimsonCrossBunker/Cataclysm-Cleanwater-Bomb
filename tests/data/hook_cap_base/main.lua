local ccb = require("ccb")
local hooks = require("ccb_hooks")

local frozen_seen = false
local frozen_run_owner = ""
local frozen_when_owner = ""
local lifecycle_order = {}

ccb.runtime.on("hooks_frozen", function(snapshot)
    frozen_seen = true
    lifecycle_order[#lifecycle_order + 1] = "hooks_frozen"
    local entry = snapshot and snapshot.hooks and snapshot.hooks["hook_cap_base:cap.compute"]
    if entry then
        frozen_run_owner = entry.run_owner_mod_id or ""
        frozen_when_owner = entry.when_owner_mod_id or ""
    end
end)

ccb.runtime.on("character_ready", function()
    lifecycle_order[#lifecycle_order + 1] = "character_ready"
    local val, src = hooks.call("hook_cap_base:cap.compute", { x = 7 })
    ccb.state.world.set("char_ready_frozen_seen", frozen_seen)
    ccb.state.world.set("char_ready_val", val)
    ccb.state.world.set("char_ready_src", src)
end)

ccb.runtime.on("world_ready", function()
    lifecycle_order[#lifecycle_order + 1] = "world_ready"
    ccb.state.world.set("frozen_compute_run_owner", frozen_run_owner)
    ccb.state.world.set("frozen_compute_when_owner", frozen_when_owner)
    ccb.state.world.set("lifecycle_order", table.concat(lifecycle_order, "->"))
end)

hooks.define {
    id = "hook_cap_base:cap.compute",
    kind = "action",
    params = { x = "number" },
    when = function(p)
        return p.x > 0
    end,
    run = function(p)
        return p.x + 1, "base"
    end,
}

hooks.define {
    id = "hook_cap_base:cap.dispatch_internal",
    kind = "action",
    params = { x = "number" },
    run = function(p)
        return hooks.call("hook_cap_base:cap.compute", { x = p.x })
    end,
}

hooks.define {
    id = "hook_cap_base:cap.local_action",
    kind = "action",
    params = { flag = "boolean" },
    when = function(p)
        return p.flag == true
    end,
    run = function(p)
        return "local:" .. tostring(p.flag)
    end,
}

hooks.define {
    id = "hook_cap_base:cap.when_only_query",
    kind = "query",
    params = { x = "number" },
    when = function(p)
        return p.x >= 10
    end,
    run = function(p)
        return p.x + 100
    end,
}

hooks.define {
    id = "hook_cap_base:cap.onion",
    kind = "action",
    params = { trace = "table" },
    run = function(p)
        p.trace[#p.trace + 1] = "base:run"
        return p.trace
    end,
}

hooks.wrap("hook_cap_base:cap.onion", function(next_fn, p)
    p.trace[#p.trace + 1] = "base:before"
    local out = next_fn(p)
    out[#out + 1] = "base:after"
    return out
end)

hooks.define {
    id = "hook_cap_base:cap.sibling_target",
    kind = "query",
    params = { n = "number" },
    run = function(p)
        return p.n, "base"
    end,
}

hooks.define {
    id = "hook_cap_base:cap.marshal_echo",
    kind = "action",
    params = {
        prim_int = "int?",
        prim_num = "number?",
        prim_bool = "boolean?",
        prim_str = "string?",
        pt = "point?",
        tp = "tripoint?",
        actor = "creature?",
        item = "item?",
        veh = "vehicle?",
        zone = "zone?",
        zone_token = "zone?",
        nested = "table?",
    },
    run = function(p)
        return p, "base_echo"
    end,
}

hooks.define {
    id = "hook_cap_base:cap.marshal_any",
    kind = "action",
    params = {},
    run = function(p)
        return p
    end,
}

hooks.define {
    id = "hook_cap_base:cap.on_event",
    kind = "event",
    params = { tag = "string" },
}

hooks.on("hook_cap_base:cap.on_event", function(p)
    local r = ccb.services.variables.get_global("hook_cap_event_log")
    local log = (r.ok and r.value.exists and type(r.value.value) == "string") and r.value.value or ""
    ccb.services.variables.set_global("hook_cap_event_log", log .. "base:" .. p.tag .. ";")
end)

hooks.define {
    id = "hook_cap_base:cap.ping",
    kind = "action",
    params = { remaining = "int" },
    run = function(p)
        if p.remaining <= 0 then
            return 0
        end
        return 1 + hooks.call("hook_cap_base:cap.ping", { remaining = p.remaining - 1 })
    end,
}

hooks.define {
    id = "hook_cap_base:cap.cross_a",
    kind = "action",
    params = { remaining = "int" },
    run = function(p)
        if p.remaining <= 0 then
            return 0
        end
        return 1 + hooks.call("hook_cap_overlay:cap.cross_b", { remaining = p.remaining - 1 })
    end,
}

hooks.define {
    id = "hook_cap_base:cap.impure_rng_query",
    kind = "query",
    params = {},
    run = function()
        return ccb.services.random.int(1, 10)
    end,
}

hooks.define {
    id = "hook_cap_base:cap.impure_write_query",
    kind = "query",
    params = {},
    run = function()
        ccb.state.world.set("illegal", true)
        return true
    end,
}

hooks.define {
    id = "hook_cap_base:cap.impure_when_action",
    kind = "action",
    params = {},
    when = function()
        return ccb.services.random.one_in(2)
    end,
    run = function()
        return "ok"
    end,
}

hooks.define {
    id = "hook_cap_base:cap.impure_schedule_query",
    kind = "query",
    params = {},
    run = function()
        hooks.schedule(1, "hook_cap_base:cap.ping", { remaining = 0 })
        return true
    end,
}

hooks.define {
    id = "hook_cap_base:cap.impure_message_query",
    kind = "query",
    params = {},
    run = function()
        ccb.services.messages.add("blocked_in_query", "neutral")
        return true
    end,
}

hooks.define {
    id = "hook_cap_base:cap.impure_snippet_random_query",
    kind = "query",
    params = {},
    run = function()
        return ccb.services.snippets.random("test")
    end,
}

hooks.define {
    id = "hook_cap_base:cap.impure_snippet_expand_query",
    kind = "query",
    params = {},
    run = function()
        return ccb.services.snippets.expand("hello")
    end,
}

hooks.define {
    id = "hook_cap_base:cap.impure_notice_query",
    kind = "query",
    params = {},
    run = function()
        ccb.presentation.notice("blocked_in_query")
        return true
    end,
}

hooks.define {
    id = "hook_cap_base:cap.pure_readonly_query",
    kind = "query",
    params = {},
    run = function()
        local val = ccb.state.world.get("readonly_ok", "yes")
        local keys = ccb.state.world.keys()
        local tasks = ccb.tasks.list()
        return val == "yes" and type(keys) == "table" and type(tasks) == "table"
    end,
}
