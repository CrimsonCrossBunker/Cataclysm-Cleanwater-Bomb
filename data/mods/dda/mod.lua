local ccb = require("ccb")

return ccb.ModDefinition {
    id = "ccb",
    name = ccb.content.text("Base Game"),
    description = ccb.content.text("Core content for Cataclysm: Cleanwater Bomb"),
    category = "content",
    core = true,
    data_path = "../../json",
    ordered_data_files = true,
}
