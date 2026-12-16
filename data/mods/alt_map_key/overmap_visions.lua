local ccb = require("ccb")
local content = ccb.content

local function replace_overmap_visions(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.OvermapVision(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.replace(entry)
    end
end

replace_overmap_visions {
    {
        id = "isolated_building",
        calls = {
            { "appearance", { name = "building", symbol = "c", color = "brown", looks_like = "cabin", } },
            { "appearance", { name = "building", symbol = "c", color = "brown", looks_like = "cabin", } },
            { "appearance", { name = "building", symbol = "c", color = "brown", looks_like = "cabin", } },
        },
    },
    {
        id = "city_building",
        calls = {
            { "appearance", { name = "city", symbol = "c", color = "light_gray", } },
            { "appearance", { name = "city building", symbol = "b", color = "light_gray", } },
            { "appearance", { name = "city building", symbol = "b", color = "light_gray", } },
        },
    },
    {
        id = "alien_tower",
        calls = {
            { "appearance", { name = "tall alien building", symbol = "a", color = "pink", } },
            { "appearance", { name = "alien tower", symbol = "a", color = "pink", } },
        },
    },
    {
        id = "isolated_tower",
        calls = {
            { "appearance", { name = "tall building", symbol = "t", color = "light_gray", } },
            { "appearance", { name = "tower", symbol = "t", color = "light_gray", } },
        },
    },
    {
        id = "isolated_camp",
        calls = {
            { "appearance", { name = "tent", symbol = "t", color = "light_gray", looks_like = "campsite", } },
            { "appearance", { name = "camp", symbol = "c", color = "light_gray", looks_like = "campsite", } },
            { "appearance", { name = "camp", symbol = "c", color = "light_gray", looks_like = "campsite", } },
        },
    },
    {
        id = "isolated_electronics",
        calls = {
            { "appearance", { name = "infrastructure", symbol = "i", color = "light_gray", } },
            { "appearance", { name = "electrical infrastructure", symbol = "a", color = "light_gray", } },
            { "appearance", { name = "electrical infrastructure", symbol = "a", color = "light_gray", } },
        },
    },
    {
        id = "industrial_building",
        calls = {
            { "appearance", { name = "building", symbol = "b", color = "light_gray", } },
            { "appearance", { name = "industrial building", symbol = "i", color = "light_gray", } },
            { "appearance", { name = "industrial building", symbol = "i", color = "light_gray", } },
        },
    },
    {
        id = "warehouse",
        calls = {
            { "appearance", { name = "building", symbol = "b", color = "light_gray", } },
            { "appearance", { name = "warehouse", symbol = "w", color = "light_gray", } },
            { "appearance", { name = "warehouse", symbol = "w", color = "light_gray", } },
        },
    },
    {
        id = "island",
        calls = {
            { "blend_adjacent",  },
            { "appearance", { name = "island", symbol = "o", color = "brown", } },
        },
    },
    {
        id = "wreckage",
        calls = {
            { "appearance", { name = "wreckage", symbol = "w", color = "dark_gray", } },
            { "appearance", { name = "wreckage", symbol = "w", color = "dark_gray", } },
        },
    },
    {
        id = "forested",
        calls = {
            { "appearance", { name = "forest", symbol = "#", color = "light_green", looks_like = "forest_thick", } },
            { "appearance", { name = "forest", symbol = "#", color = "light_green", looks_like = "forest_thick", } },
            { "appearance", { name = "forest", symbol = "#", color = "light_green", looks_like = "forest_thick", } },
        },
    },
    {
        id = "first_glance_forest",
        calls = {
            { "appearance", { name = "forest", symbol = "#", color = "light_green", looks_like = "forest_thick", } },
            { "appearance", { name = "managed forest", symbol = "#", color = "light_green", looks_like = "forest", } },
        },
    },
    {
        id = "forested_swampy",
        calls = {
            { "appearance", { name = "forest", symbol = "#", color = "light_green", looks_like = "forest_thick", } },
            { "appearance", { name = "swamp", symbol = "#", color = "light_cyan", looks_like = "forest_water", } },
            { "appearance", { name = "swamp", symbol = "#", color = "light_cyan", looks_like = "forest_water", } },
        },
    },
    {
        id = "open_land",
        calls = {
            { "appearance", { name = "field", symbol = ".", color = "brown", looks_like = "field", } },
            { "appearance", { name = "field", symbol = ".", color = "brown", looks_like = "field", } },
        },
    },
    {
        id = "farm_field",
        calls = {
            { "appearance", { name = "field", symbol = ".", color = "brown", looks_like = "field", } },
            { "appearance", { name = "farm field", symbol = "#", color = "brown", } },
        },
    },
    {
        id = "large_pavement",
        calls = {
            { "blend_adjacent",  },
            { "appearance", { name = "pavement", symbol = "-", color = "dark_gray", looks_like = "s_lot", } },
        },
    },
    {
        id = "single_water",
        calls = {
            { "appearance", { name = "water", symbol = "#", color = "blue", looks_like = "pond_field", } },
            { "appearance", { name = "water", symbol = "#", color = "blue", looks_like = "pond_field", } },
        },
    },
    {
        id = "water_body",
        calls = {
            { "appearance", { name = "water body", symbol = "~", color = "blue", looks_like = "river_center", } },
            { "appearance", { name = "water body", symbol = "~", color = "blue", looks_like = "river_center", } },
        },
    },
    {
        id = "roof_or_air",
        calls = {
            { "appearance", { name = "open air", symbol = ".", color = "blue", looks_like = "open_air", } },
            { "appearance", { name = "open air", symbol = ".", color = "blue", looks_like = "open_air", } },
        },
    },
    {
        id = "underground_dirt",
        calls = {
            { "appearance", { name = "underground", symbol = "#", color = "brown", } },
            { "appearance", { name = "basement", symbol = "b", color = "black", } },
        },
    },
    {
        id = "underground_stone",
        calls = {
            { "appearance", { name = "underground", symbol = "#", color = "dark_gray", } },
            { "appearance", { name = "basement", symbol = "b", color = "black", } },
        },
    },
    {
        id = "large_building",
        calls = {
            { "appearance", { name = "large building", symbol = "b", color = "white", } },
            { "appearance", { name = "large building", symbol = "b", color = "white", } },
            { "appearance", { name = "large building", symbol = "b", color = "white", } },
        },
    },
    {
        id = "large_city_building",
        calls = {
            { "appearance", { name = "city", symbol = "c", color = "light_gray", } },
            { "appearance", { name = "large building", symbol = "b", color = "light_gray", } },
            { "appearance", { name = "large building", symbol = "b", color = "light_gray", } },
        },
    },
    {
        id = "large_industrial_building",
        calls = {
            { "appearance", { name = "large industrial building", symbol = "l", color = "light_gray", } },
            { "appearance", { name = "large industrial building", symbol = "l", color = "light_gray", } },
            { "appearance", { name = "large industrial building", symbol = "l", color = "light_gray", } },
        },
    },
    {
        id = "large_structure",
        calls = {
            { "appearance", { name = "structure", symbol = "#", color = "light_gray", } },
            { "appearance", { name = "structure", symbol = "#", color = "light_gray", } },
        },
    },
    {
        id = "large_ship",
        calls = {
            { "appearance", { name = "ship", symbol = "#", color = "red", } },
            { "appearance", { name = "ship", symbol = "#", color = "red", } },
        },
    },
    {
        id = "large_outcropping",
        calls = {
            { "appearance", { name = "stone outcropping", symbol = "o", color = "light_gray", } },
            { "appearance", { name = "stone outcropping", symbol = "o", color = "light_gray", } },
        },
    },
    {
        id = "natural_outcropping",
        calls = {
            { "blend_adjacent",  },
            { "appearance", { name = "outcropping", symbol = "o", color = "brown", } },
            { "appearance", { name = "outcropping", symbol = "o", color = "brown", } },
        },
    },
    {
        id = "natural_depression",
        calls = {
            { "blend_adjacent",  },
            { "appearance", { name = "depression", symbol = "u", color = "brown", } },
            { "appearance", { name = "depression", symbol = "u", color = "brown", } },
        },
    },
    {
        id = "unusual_structure",
        calls = {
            { "appearance", { name = "unusual structure", symbol = "u", color = "pink", } },
            { "appearance", { name = "unusual structure", symbol = "u", color = "pink", } },
        },
    },
}
