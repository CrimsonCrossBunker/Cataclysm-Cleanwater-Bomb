-- Ported from Cataclysm-BN PR #7929 by AzmodiusX (Jarreth Weiler).
-- Commit range: 9fbc54523b6318cf485cee9123a7f319cae4801c..3fb764cee73080a1ddde054400d3eaa69856532c
-- License: CC-BY-SA-3.0

local ccb = require("ccb")

return ccb.ModDefinition {
    id = "sample-uv-mod",
    name = ccb.content.text("Dynamic Characters"),
    authors = { "Azmodius X (Jarreth Weiler)" },
    description = ccb.content.text(
        "Makes certain states like crouching, lying down, and body size affect your character sprite via UV state modifiers. Currently compatible with: UNDEAD_PEOPLE, UNDEAD_PEOPLE_BASE, MSX++DEAD_PEOPLE."
    ),
    category = "graphical",
    dependencies = { "ccb" },
}
