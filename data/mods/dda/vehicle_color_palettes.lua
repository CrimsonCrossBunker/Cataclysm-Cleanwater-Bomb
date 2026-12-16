local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        if type(spec) == "string" then
            content.add(content.VehicleColorPalette { id = spec })
        else
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "calls" then
                    opts[k] = v
                end
            end
            local entry = content.VehicleColorPalette(opts)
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
    -- Native vehicle color palettes
    {
        id = "car_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Jet black", 10 },
                { "Cataclysm Red", 10 },
                { "Cataclysm Green", 10 },
                { "Signal brown", 10 },
                { "Sapphire blue", 10 },
                { "Purple violet", 10 },
                { "Azure blue", 10 },
                { "Silver grey", 10 },
                { "Black grey", 10 },
                { "Bright red orange", 10 },
                { "Grass green", 10 },
                { "Golden yellow", 10 },
                { "Light blue", 10 },
                { "Telemagenta", 10 },
                { "Pastel blue", 10 },
                { "Traffic white", 10 }
            } },
        },
    },
    {
        id = "cargo_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "inflate", "trunk_flat", "hatch" }, {
                { "White aluminium", 8 },
                { "Silver grey", 8 },
                { "Grey aluminium", 8 },
                { "Black brown", 8 },
                { "Beige", 8 }
            } },
        },
    },
    {
        id = "visibility_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "inflate", "trunk_flat", "hatch" }, {
                { "Capri Blue", 12 },
                { "Cataclysm Red", 20 },
                { "Orange brown", 4 },
                { "Yellow orange", 2 },
                { "Green grey", 4 },
                { "Yellow orange", 4 },
                { "Telemagenta", 4 },
                { "Traffic Purple", 4 }
            } },
        },
    },
    {
        id = "military_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Pine Green", 20 },
                { "Brown grey", 10 },
                { "Black grey", 10 },
                { "Olive Grey", 5 },
                { "Sand Yellow", 5 },
                { "Traffic Purple", 1 }
            } },
        },
    },
    {
        id = "military_fighter",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "wing", "propeller", "windshield", "door", "roof", "trunk_flat", "trunk_carbon_flat", "hatch" }, {
                { "Telegrey 1", 20 },
                { "Pastel turquoise", 10 },
                { "Black grey", 10 },
                { "Brilliant blue", 10 },
                { "Capri blue", 5 },
                { "Traffic Purple", 1 }
            } },
        },
    },
    {
        id = "military_heli",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "wing", "rotor", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Cataclysm Green", 20 },
                { "Black grey", 10 },
                { "Pastel turquoise", 5 },
                { "White aluminium", 5 },
                { "Traffic Purple", 1 }
            } },
        },
    },
    {
        id = "military_boat",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Cataclysm Green", 20 },
                { "Grey aluminium", 10 },
                { "Black grey", 10 },
                { "Yellow Olive", 5 },
                { "Traffic Purple", 1 }
            } },
        },
    },
    {
        id = "police_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Black grey", 10 },
                { "Silver grey", 10 },
                { "Steel Blue", 5 },
                { "Pastel blue", 2 }
            } },
        },
    },
    {
        id = "swat_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Black grey", 10 },
                { "Steel Blue", 5 }
            } },
        },
    },
    {
        id = "construction_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Traffic Yellow", 10 },
                { "Yellow Orange", 5 }
            } },
        },
    },
    {
        id = "farm_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Flame Red", 10 },
                { "Pearl Green", 10 },
                { "Traffic Blue", 2 },
                { "Traffic Orange", 2 },
                { "Lemon Yellow", 2 }
            } },
        },
    },
    {
        id = "firetruck_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Flame Red", 20 },
                { "White aluminium", 5 },
                { "Broom Yellow", 5 },
                { "Yellow Green", 1 }
            } },
        },
    },
    {
        id = "ems_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "White aluminium", 20 },
                { "Flame Red", 10 },
                { "Traffic Yellow", 1 }
            } },
        },
    },
    {
        id = "bus_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Traffic Yellow", 1 }
            } },
        },
    },
    {
        id = "wienermobile_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Yellow Orange", 1 }
            } },
        },
    },
    {
        id = "limo_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Black grey", 10 },
                { "White aluminium", 10 },
                { "Traffic Purple", 1 },
                { "Ultramarine Blue", 1 }
            } },
        },
    },
    {
        id = "sneaky_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Grey aluminium", 10 },
                { "Black grey", 10 },
                { "Traffic Purple", 5 }
            } },
        },
    },
    {
        id = "aircraft_standard",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "wing", "rotor", "propeller", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "Pigeon Blue", 10 },
                { "Black grey", 5 },
                { "Red Orange", 5 },
                { "Pure Orange", 5 },
                { "Traffic Yellow", 5 },
                { "Pearl Green", 5 },
                { "Light Blue", 5 },
                { "Ultramarine Blue", 1 }
            } },
        },
    },
    {
        id = "aircraft_commercial",
        calls = {
            { "group", { "board", "hood", "frunk", "shell_", "wing", "rotor", "propeller", "windshield", "door", "roof", "trunk_flat", "hatch" }, {
                { "White aluminium", 15 },
                { "Gentian blue", 10 },
                { "Red Orange", 10 },
                { "Lemon Yellow", 5 },
                { "Turquoise Green", 5 },
                { "Ultramarine Blue", 1 }
            } },
        },
    },
    {
        id = "wooden_standard",
        calls = {
            { "group", { "woodboard", "woodhalfboard", "boat_board", "raft_board", "wing_wood", "propeller_wood", "windshield", "wood box", "travois", "seat_wood", "wooden_aisle", "door_wood", "roof_wood" }, {
                { "Green beige", 5 },
                { "Beige", 5 },
                { "Brown beige", 5 },
                { "Broom yellow", 5 },
                { "Brown red", 5 },
                { "Beige red", 5 },
                { "Olive grey", 5 },
                { "Beige grey", 5 },
                { "Khaki grey", 5 },
                { "Green brown", 5 },
                { "Ochre brown", 5 },
                { "Clay brown", 5 },
                { "Olive brown", 5 },
                { "Nut brown", 5 },
                { "Sepia brown", 5 },
                { "Chestnut brown", 5 },
                { "Mahogany brown", 5 },
                { "Chocolate brown", 5 },
                { "Beige brown", 5 }
            } },
            { "group", { "clothboard", "cloth_halfboard", "roof_cloth", "cargo_bag" }, {
                { "Oyster white", 5 },
                { "Ivory", 5 },
                { "Light ivory", 5 },
                { "Grey beige", 5 },
                { "Grey blue", 5 },
                { "Silver grey", 5 },
                { "Beige grey", 5 },
                { "Black grey", 5 },
                { "Light grey", 5 },
                { "Cream", 5 },
                { "Grey white", 5 },
                { "Papyrus white", 5 },
                { "Flame red", 5 }
            } },
        },
    },
}
