local ccb = require("ccb")

return ccb.ModDefinition {
    id = "hook_cap_sibling",
    name = "Hook Capability Sibling Fixture",
    version = "0.1.0",
    dependencies = { "ccb", "hook_cap_base" },
}
