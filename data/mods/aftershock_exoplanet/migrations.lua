local ccb = require("ccb")
local content = ccb.content

local migrations = {
    { kind = "bionic", from = "bn_bio_solar", to = "bio_microgen" },
    { kind = "bionic", from = "bio_forcefield_bash_cut_weak", to = "bio_shield_weak" },
    { kind = "bionic", from = "bio_forcefield_bash_cut_medium", to = "bio_shield_medium" },
    { kind = "bionic", from = "bio_forcefield_bash_cut_heavy", to = "bio_shield_heavy" },
    { kind = "bionic", from = "bio_forcefield_ballistic_weak", to = "bio_shield_weak" },
    { kind = "bionic", from = "bio_forcefield_ballistic_medium", to = "bio_shield_medium" },
    { kind = "bionic", from = "bio_forcefield_ballistic_heavy", to = "bio_shield_heavy" },
    { kind = "oter", from = "afs_modular_habitat_greenhouse_control_room_1s_roof_north", to = "afs_modular_habitat_roof_north" },
    { kind = "oter", from = "afs_modular_habitat_greenhouse_control_room_1s_roof_south", to = "afs_modular_habitat_roof_south" },
    { kind = "oter", from = "afs_modular_habitat_greenhouse_control_room_1s_roof_east", to = "afs_modular_habitat_roof_east" },
    { kind = "oter", from = "afs_modular_habitat_greenhouse_control_room_1s_roof_west", to = "afs_modular_habitat_roof_west" },
    { kind = "oter", from = "afs_modular_habitat_greenhouse_roof2_north", to = "open_air" },
    { kind = "oter", from = "afs_modular_habitat_greenhouse_roof2_south", to = "open_air" },
    { kind = "oter", from = "afs_modular_habitat_greenhouse_roof2_east", to = "open_air" },
    { kind = "oter", from = "afs_modular_habitat_greenhouse_roof2_west", to = "open_air" },
    { kind = "oter", from = "afs_modular_habitat_greenhouse_roof_north", to = "afs_modular_habitat_roof_north" },
    { kind = "oter", from = "afs_modular_habitat_greenhouse_roof_south", to = "afs_modular_habitat_roof_south" },
    { kind = "oter", from = "afs_modular_habitat_greenhouse_roof_east", to = "afs_modular_habitat_roof_east" },
    { kind = "oter", from = "afs_modular_habitat_greenhouse_roof_west", to = "afs_modular_habitat_roof_west" },
    {
        kind = "oter",
        from = "afs_modular_habitat_greenhouse_control_room_1s_north",
        to = "afs_modular_habitat_greenhouse_control_ramp_north",
    },
    {
        kind = "oter",
        from = "afs_modular_habitat_greenhouse_control_room_1s_south",
        to = "afs_modular_habitat_greenhouse_control_ramp_south",
    },
    {
        kind = "oter",
        from = "afs_modular_habitat_greenhouse_control_room_1s_east",
        to = "afs_modular_habitat_greenhouse_control_ramp_east",
    },
    {
        kind = "oter",
        from = "afs_modular_habitat_greenhouse_control_room_1s_west",
        to = "afs_modular_habitat_greenhouse_control_ramp_west",
    },
    { kind = "oter", from = "s_gas_north", to = "field" },
    { kind = "oter", from = "s_gas_south", to = "field" },
    { kind = "oter", from = "s_gas_east", to = "field" },
    { kind = "oter", from = "s_gas_west", to = "field" },
    { kind = "oter", from = "s_gas_roof_north", to = "field" },
    { kind = "oter", from = "s_gas_roof_south", to = "field" },
    { kind = "oter", from = "s_gas_roof_east", to = "field" },
    { kind = "oter", from = "s_gas_roof_west", to = "field" },
}

for _, spec in ipairs(migrations) do
    content.add(content.Migration(spec))
end
