local ccb = require("ccb")

return ccb.ModDefinition {
    id = "mini_doom",
    name = ccb.content.text("Mini DOOM: Purifier Protocol"),
    authors = { "Cataclysm: Cleanwater Bomb Contributors" },
    description = ccb.content.text(
        "Adds a craftable and lootable Purifier Arcade Terminal that runs an original pure-Lua 2.5D raycasting mini-FPS at 60 FPS inside a Canvas window without advancing game turns."
    ),
    category = "misc_additions",
    dependencies = { "ccb" },
}
