-- Ported from Cataclysm-BN PR #7929 by AzmodiusX (Jarreth Weiler).
-- Commit range: 9fbc54523b6318cf485cee9123a7f319cae4801c..3fb764cee73080a1ddde054400d3eaa69856532c
-- License: CC-BY-SA-3.0

local ccb = require("ccb")

ccb.services.tileset.register {
    id = "sample-uv-mod-tileset",
    compatibility = { "UNDEAD_PEOPLE_BASE", "UNDEAD_PEOPLE", "MSX++DEAD_PEOPLE" },
    atlases = {
        {
            file = "uv-tiles-ex.png",
            sprite_width = 64,
            sprite_height = 96,
            sprite_offset_x = -16,
            sprite_offset_y = -48,
            tiles = {},
            state_modifiers = {
                {
                    id = "body_size",
                    override = false,
                    use_offset = false,
                    blacklist = { "wielded_" },
                    tiles = {
                        { id = "small", fg = 6 },
                        { id = "tiny", fg = 8 },
                        { id = "medium", fg = nil },
                        { id = "large", fg = 10 },
                        { id = "huge", fg = 12 },
                    },
                },
                {
                    id = "body_size",
                    override = false,
                    use_offset = false,
                    whitelist = { "wielded_" },
                    tiles = {
                        { id = "small", fg = 7 },
                        { id = "tiny", fg = 9 },
                        { id = "medium", fg = nil },
                        { id = "large", fg = 11 },
                        { id = "huge", fg = 13 },
                    },
                },
                {
                    id = "downed",
                    override = true,
                    use_offset = false,
                    blacklist = { "wielded_" },
                    tiles = {
                        { id = "normal", fg = nil },
                        { id = "downed", fg = 4 },
                    },
                },
                {
                    id = "downed",
                    override = true,
                    use_offset = false,
                    whitelist = { "wielded_" },
                    tiles = {
                        { id = "normal", fg = nil },
                        { id = "downed", fg = 5 },
                    },
                },
                {
                    id = "lying_down",
                    override = true,
                    use_offset = false,
                    blacklist = { "wielded_" },
                    tiles = {
                        { id = "normal", fg = nil },
                        { id = "lying", fg = 4 },
                    },
                },
                {
                    id = "lying_down",
                    override = true,
                    use_offset = false,
                    whitelist = { "wielded_" },
                    tiles = {
                        { id = "normal", fg = nil },
                        { id = "lying", fg = 5 },
                    },
                },
                {
                    id = "movement_mode",
                    override = false,
                    use_offset = false,
                    blacklist = { "wielded_" },
                    tiles = {
                        { id = "walk", fg = nil },
                        { id = "crouch", fg = 2 },
                        { id = "run", fg = nil },
                        -- Slot 16 is a horizontally mirrored copy of slot 4 (head-right, feet-left).
                        { id = "prone", fg = 16 },
                    },
                },
                {
                    id = "movement_mode",
                    override = false,
                    use_offset = false,
                    whitelist = { "wielded_" },
                    tiles = {
                        { id = "walk", fg = nil },
                        { id = "crouch", fg = 3 },
                        { id = "run", fg = nil },
                        { id = "prone", fg = 5 },
                    },
                },
            },
        },
    },
}
