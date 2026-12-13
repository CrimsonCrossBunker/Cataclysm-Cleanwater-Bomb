local ccb = require("ccb")

return ccb.ModDefinition {
    id = "hook_trans_b",
    name = "Hook Transition Unmigrated Caller Mod B",
    version = "0.1.0",
    dependencies = { "ccb", "hook_trans_a" },
}
