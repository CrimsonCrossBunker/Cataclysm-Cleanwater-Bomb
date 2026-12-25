local ccb = require("ccb")

return ccb.ModDefinition {
    id = "railroads",
    name = ccb.content.text("Railroads"),
    authors = { "ZhilkinSerg" },
    description = ccb.content.text("Compatibility shim: surface railroads, stations, bridges, level crossings and motorized draisines are now enabled by default in procedural worlds (North America atlas worlds are unchanged)."),
    category = "buildings",
    dependencies = { "ccb" },
    ordered_data_files = true,
}
