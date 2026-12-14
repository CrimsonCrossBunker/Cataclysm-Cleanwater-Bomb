local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        if type(spec) == "string" then
            content.add(content.OvermapVision { id = spec })
        else
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "calls" then
                    opts[k] = v
                end
            end
            local entry = content.OvermapVision(opts)
            if spec.calls then
                for _, call in ipairs(spec.calls) do
                    entry[call[1]](entry, table.unpack(call, 2))
                end
            end
            content.add(entry)
        end
    end
end

register_entries {
    -- Native composable overmap-vision profiles
    "default",
    "always_full",
    {
        id = "isolated_building",
        calls = {
            { "appearance", {
                name = "building",
                symbol = "^",
                color = "light_gray",
                looks_like = "cabin",
            } },
            { "appearance", {
                name = "building",
                symbol = "^",
                color = "light_gray",
                looks_like = "cabin",
            } },
            { "appearance", {
                name = "building",
                symbol = "^",
                color = "light_gray",
                looks_like = "cabin",
            } },
        },
    },
    {
        id = "city_building",
        calls = {
            { "appearance", {
                name = "city",
                symbol = "#",
                color = "light_gray",
            } },
            { "appearance", {
                name = "city building",
                symbol = "O",
                color = "light_gray",
            } },
            { "appearance", {
                name = "city building",
                symbol = "O",
                color = "light_gray",
            } },
        },
    },
    {
        id = "alien_tower",
        calls = {
            { "appearance", {
                name = "tall alien building",
                symbol = "0",
                color = "pink",
            } },
            { "appearance", {
                name = "alien tower",
                symbol = "0",
                color = "pink",
            } },
        },
    },
    {
        id = "isolated_tower",
        calls = {
            { "appearance", {
                name = "tall building",
                symbol = "0",
                color = "light_gray",
            } },
            { "appearance", {
                name = "tower",
                symbol = "0",
                color = "light_gray",
            } },
        },
    },
    {
        id = "isolated_camp",
        calls = {
            { "appearance", {
                name = "tent",
                symbol = ";",
                color = "light_gray",
                looks_like = "campsite",
            } },
            { "appearance", {
                name = "camp",
                symbol = "+",
                color = "light_gray",
                looks_like = "campsite",
            } },
            { "appearance", {
                name = "camp",
                symbol = "+",
                color = "light_gray",
                looks_like = "campsite",
            } },
        },
    },
    {
        id = "isolated_electronics",
        calls = {
            { "appearance", {
                name = "infrastructure",
                symbol = "&",
                color = "light_gray",
            } },
            { "appearance", {
                name = "electrical infrastructure",
                symbol = "A",
                color = "light_gray",
            } },
            { "appearance", {
                name = "electrical infrastructure",
                symbol = "A",
                color = "light_gray",
            } },
        },
    },
    {
        id = "industrial_building",
        calls = {
            { "appearance", {
                name = "building",
                symbol = "^",
                color = "light_gray",
            } },
            { "appearance", {
                name = "industrial building",
                symbol = "i",
                color = "light_gray",
            } },
            { "appearance", {
                name = "industrial building",
                symbol = "i",
                color = "light_gray",
            } },
        },
    },
    {
        id = "warehouse",
        calls = {
            { "appearance", {
                name = "building",
                symbol = "^",
                color = "light_gray",
            } },
            { "appearance", {
                name = "warehouse",
                symbol = "w",
                color = "light_gray",
            } },
            { "appearance", {
                name = "warehouse",
                symbol = "w",
                color = "light_gray",
            } },
        },
    },
    {
        id = "island",
        calls = {
            { "blend_adjacent" },
            { "appearance", {
                name = "island",
                symbol = "o",
                color = "brown",
            } },
        },
    },
    {
        id = "wreckage",
        calls = {
            { "appearance", {
                name = "wreckage",
                symbol = "^",
                color = "dark_gray",
            } },
            { "appearance", {
                name = "wreckage",
                symbol = "^",
                color = "dark_gray",
            } },
        },
    },
    {
        id = "forested",
        calls = {
            { "appearance", {
                name = "forest",
                symbol = "F",
                color = "green",
                looks_like = "forest_thick",
            } },
            { "appearance", {
                name = "forest",
                symbol = "F",
                color = "green",
                looks_like = "forest_thick",
            } },
            { "appearance", {
                name = "forest",
                symbol = "F",
                color = "green",
                looks_like = "forest_thick",
            } },
        },
    },
    {
        id = "first_glance_forest",
        calls = {
            { "appearance", {
                name = "forest",
                symbol = "F",
                color = "green",
                looks_like = "forest_thick",
            } },
            { "appearance", {
                name = "managed forest",
                symbol = "F",
                color = "green",
                looks_like = "forest",
            } },
        },
    },
    {
        id = "forested_swampy",
        calls = {
            { "appearance", {
                name = "forest",
                symbol = "F",
                color = "green",
                looks_like = "forest_thick",
            } },
            { "appearance", {
                name = "swamp",
                symbol = "F",
                color = "cyan",
                looks_like = "forest_water",
            } },
            { "appearance", {
                name = "swamp",
                symbol = "F",
                color = "cyan",
                looks_like = "forest_water",
            } },
        },
    },
    {
        id = "open_land",
        calls = {
            { "appearance", {
                name = "field",
                symbol = ".",
                color = "brown",
                looks_like = "field",
            } },
            { "appearance", {
                name = "field",
                symbol = ".",
                color = "brown",
                looks_like = "field",
            } },
        },
    },
    {
        id = "farm_field",
        calls = {
            { "appearance", {
                name = "field",
                symbol = ".",
                color = "brown",
                looks_like = "field",
            } },
            { "appearance", {
                name = "farm field",
                symbol = "#",
                color = "i_brown",
            } },
        },
    },
    {
        id = "large_pavement",
        calls = {
            { "blend_adjacent" },
            { "appearance", {
                name = "pavement",
                symbol = "O",
                color = "dark_gray",
                looks_like = "s_lot",
            } },
        },
    },
    {
        id = "single_water",
        calls = {
            { "appearance", {
                name = "water",
                symbol = "O",
                color = "blue",
                looks_like = "pond_field",
            } },
            { "appearance", {
                name = "water",
                symbol = "O",
                color = "blue",
                looks_like = "pond_field",
            } },
        },
    },
    {
        id = "water_body",
        calls = {
            { "appearance", {
                name = "water body",
                symbol = "#",
                color = "blue",
                looks_like = "river_center",
            } },
            { "appearance", {
                name = "water body",
                symbol = "#",
                color = "blue",
                looks_like = "river_center",
            } },
        },
    },
    {
        id = "roof_or_air",
        calls = {
            { "appearance", {
                name = "open air",
                symbol = ".",
                color = "blue",
                looks_like = "open_air",
            } },
            { "appearance", {
                name = "open air",
                symbol = ".",
                color = "blue",
                looks_like = "open_air",
            } },
        },
    },
    {
        id = "underground_dirt",
        calls = {
            { "appearance", {
                name = "underground",
                symbol = "#",
                color = "brown",
            } },
            { "appearance", {
                name = "basement",
                symbol = "O",
                color = "black",
            } },
        },
    },
    {
        id = "underground_stone",
        calls = {
            { "appearance", {
                name = "underground",
                symbol = "#",
                color = "brown",
            } },
            { "appearance", {
                name = "basement",
                symbol = "O",
                color = "black",
            } },
        },
    },
    {
        id = "large_building",
        calls = {
            { "appearance", {
                name = "large building",
                symbol = "+",
                color = "i_white",
            } },
            { "appearance", {
                name = "large building",
                symbol = "+",
                color = "i_white",
            } },
            { "appearance", {
                name = "large building",
                symbol = "+",
                color = "i_white",
            } },
        },
    },
    {
        id = "large_city_building",
        calls = {
            { "appearance", {
                name = "city",
                symbol = "#",
                color = "light_gray",
            } },
            { "appearance", {
                name = "large building",
                symbol = "+",
                color = "i_light_gray",
            } },
            { "appearance", {
                name = "large building",
                symbol = "+",
                color = "i_light_gray",
            } },
        },
    },
    {
        id = "large_industrial_building",
        calls = {
            { "appearance", {
                name = "large industrial building",
                symbol = "^",
                color = "i_white",
            } },
            { "appearance", {
                name = "large industrial building",
                symbol = "^",
                color = "i_white",
            } },
            { "appearance", {
                name = "large industrial building",
                symbol = "^",
                color = "i_white",
            } },
        },
    },
    {
        id = "large_structure",
        calls = {
            { "appearance", {
                name = "structure",
                symbol = "#",
                color = "light_gray",
            } },
            { "appearance", {
                name = "structure",
                symbol = "#",
                color = "light_gray",
            } },
        },
    },
    {
        id = "large_ship",
        calls = {
            { "appearance", {
                name = "ship",
                symbol = "#",
                color = "dark_gray",
            } },
            { "appearance", {
                name = "ship",
                symbol = "#",
                color = "dark_gray",
            } },
        },
    },
    {
        id = "large_outcropping",
        calls = {
            { "appearance", {
                name = "outcropping",
                symbol = "X",
                color = "light_gray",
            } },
            { "appearance", {
                name = "outcropping",
                symbol = "X",
                color = "light_gray",
            } },
        },
    },
    {
        id = "natural_outcropping",
        calls = {
            { "blend_adjacent" },
            { "appearance", {
                name = "outcropping",
                symbol = "^",
                color = "brown",
            } },
            { "appearance", {
                name = "outcropping",
                symbol = "^",
                color = "brown",
            } },
        },
    },
    {
        id = "natural_depression",
        calls = {
            { "blend_adjacent" },
            { "appearance", {
                name = "depression",
                symbol = "U",
                color = "brown",
            } },
            { "appearance", {
                name = "depression",
                symbol = "U",
                color = "brown",
            } },
        },
    },
    {
        id = "unusual_structure",
        calls = {
            { "appearance", {
                name = "unusual structure",
                symbol = "8",
                color = "i_brown",
            } },
            { "appearance", {
                name = "unusual structure",
                symbol = "8",
                color = "i_brown",
            } },
        },
    },
    { id = "blends_till_outlines", calls = { { "blend_adjacent" } } },
    { id = "blends_till_details", calls = { { "blend_adjacent" }, { "blend_adjacent" } } },
}
