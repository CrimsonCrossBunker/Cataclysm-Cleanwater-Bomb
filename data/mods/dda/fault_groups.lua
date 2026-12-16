local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        if type(spec) == "string" then
            content.add(content.FaultGroup { id = spec })
        else
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "calls" then
                    opts[k] = v
                end
            end
            local entry = content.FaultGroup(opts)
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
    -- Native weighted fault groups
    { id = "plate_lc", calls = { { "fault", "fault_armor_lc_dented", 100 }, { "fault", "fault_armor_lc_punctured", 5 } } },
    { id = "plate_mc", calls = { { "fault", "fault_armor_mc_dented", 100 }, { "fault", "fault_armor_mc_punctured", 5 } } },
    { id = "plate_hc", calls = { { "fault", "fault_armor_hc_dented", 100 }, { "fault", "fault_armor_hc_punctured", 5 } } },
    { id = "plate_ch", calls = { { "fault", "fault_armor_ch_dented", 100 }, { "fault", "fault_armor_ch_punctured", 5 } } },
    { id = "plate_qt", calls = { { "fault", "fault_armor_qt_dented", 100 }, { "fault", "fault_armor_qt_punctured", 5 } } },
    { id = "fabric_cotton", calls = { { "fault", "fault_cotton_torn", 100 }, { "fault", "fault_cotton_hole", 75 } } },
    { id = "fabric_denim", calls = { { "fault", "fault_denim_torn", 100 }, { "fault", "fault_denim_hole", 75 } } },
    {
        id = "electronic_general",
        calls = {
            { "fault", "fault_electronic_blown_fuse", 100 },
            { "fault", "fault_electronic_blown_capacitor", 100 },
            { "fault", "fault_electronic_shorted_circuit", 100 },
            { "fault", "fault_emp_reboot", 100 },
        },
    },
    {
        id = "handle_short",
        calls = {
            { "fault", "fault_handle_chipping", 100 },
            { "fault", "fault_handle_cracked", 50 },
            { "fault", "fault_handle_broken", 5 },
            { "fault", "fault_handle_off", 5 },
        },
    },
    {
        id = "handle_long",
        calls = {
            { "fault", "fault_handle_long_chipping", 100 },
            { "fault", "fault_handle_long_cracked", 50 },
            { "fault", "fault_handle_long_broken_half", 25 },
            { "fault", "fault_handle_long_broken", 5 },
            { "fault", "fault_handle_long_off", 5 },
        },
    },
    {
        id = "steel_pipe_short",
        calls = { { "fault", "fault_steel_pipe_bent", 100 }, { "fault", "fault_steel_pipe_bent_heavy", 10 } },
    },
    {
        id = "steel_pipe_long",
        calls = {
            { "fault", "fault_steel_pipe_staff_bent", 100 },
            { "fault", "fault_steel_pipe_staff_bent_heavy", 10 },
        },
    },
    { id = "bladed_weapon_craft_failures", calls = { { "fault", "interior_cracks", 100 }, { "fault", "limp_edge", 1 } } },
    {
        id = "blade_general",
        calls = {
            { "fault", "fault_blade_rolled_edge", 100 },
            { "fault", "fault_blade_chipped", 100 },
            { "fault", "fault_blade_cracked", 50 },
            { "fault", "fault_blade_broken", 3 },
            { "fault", "fault_blade_broken_half", 8 },
            { "fault", "fault_blade_broken_tip", 50 },
            { "fault", "fault_blade_bent_tip", 80 },
        },
    },
    {
        id = "blade_general_no_tip",
        calls = {
            { "fault", "fault_blade_rolled_edge", 100 },
            { "fault", "fault_blade_chipped", 100 },
            { "fault", "fault_blade_cracked", 50 },
            { "fault", "fault_blade_broken", 3 },
            { "fault", "fault_blade_broken_half", 8 },
        },
    },
    {
        id = "spearhead",
        calls = {
            { "fault", "fault_spearhead_fracture", 100 },
            { "fault", "fault_spearhead_warped", 100 },
            { "fault", "fault_spearhead_chipping", 100 },
            { "fault", "fault_spearhead_bent_socket", 100 },
            { "fault", "fault_spearhead_broken", 2 },
        },
    },
    {
        id = "staff_short",
        calls = {
            { "fault", "fault_staff_short_chipping", 100 },
            { "fault", "fault_staff_short_cracked", 50 },
            { "fault", "fault_staff_short_broken", 5 },
        },
    },
    {
        id = "staff_long",
        calls = {
            { "fault", "fault_staff_long_chipping", 100 },
            { "fault", "fault_staff_long_cracked", 50 },
            { "fault", "fault_staff_long_broken_half", 25 },
            { "fault", "fault_staff_long_broken", 5 },
        },
    },
    {
        id = "aluminum_bat",
        calls = {
            { "fault", "fault_aluminum_bat_bent", 100 },
            { "fault", "fault_aluminum_bat_bent_heavy", 50 },
            { "fault", "fault_aluminum_bat_handle_broken", 20 },
        },
    },
    {
        id = "batons",
        calls = {
            { "fault", "fault_baton_bent_tip", 100 },
            { "fault", "fault_baton_bent", 60 },
            { "fault", "fault_baton_broken_tip", 30 },
            { "fault", "fault_baton_handle_broken", 10 },
        },
    },
    { id = "tonfas", calls = { { "fault", "fault_tonfa_handle_broken", 70 }, { "fault", "fault_tonfa_broken", 30 } } },
    {
        id = "ax_sheets",
        calls = {
            { "fault", "fault_blade_rolled_edge", 100 },
            { "fault", "fault_steel_pipe_bent", 60 },
            { "fault", "fault_steel_pipe_bent_heavy", 50 },
            { "fault", "fault_pipe_shaft_broken", 40 },
            { "fault", "fault_sheets_detached", 20 },
        },
    },
    { id = "whips", calls = { { "fault", "fault_ripped_tip", 100 }, { "fault", "fault_ripped_thong", 10 } } },
    {
        id = "bladed_whips",
        calls = {
            { "fault", "fault_blade_rolled_edge", 100 },
            { "fault", "fault_ripped_tip", 50 },
            { "fault", "fault_ripped_thong", 5 },
        },
    },
    { id = "knuckles", calls = { { "fault", "fault_cracked", 100 }, { "fault", "fault_shattered", 30 } } },
    {
        id = "knuckles_bladed",
        calls = {
            { "fault", "fault_blade_rolled_edge", 100 },
            { "fault", "fault_cracked", 50 },
            { "fault", "fault_shattered", 15 },
        },
    },
    {
        id = "any_ICE_engine_maintenance",
        calls = {
            { "fault", "fault_engine_belt_drive", 100 },
            { "fault", "fault_engine_filter_air", 100 },
            { "fault", "fault_engine_filter_fuel", 100 },
            { "fault", "fault_engine_starter", 100 },
        },
    },
    {
        id = "diesel_engine_maintenance",
        calls = { { "fault", "fault_engine_glow_plug", 100 }, { "fault", "fault_engine_pump_diesel", 100 } },
    },
    { id = "gasoline_engine_maintenance", calls = { { "fault", "fault_engine_pump_fuel", 100 } } },
    { id = "any_ICE_defect", calls = { { "fault", "fault_engine_immobiliser", 20 } } },
    {
        id = "steam_engine_maintenance",
        calls = {
            { "fault", "fault_engine_belt_drive", 100 },
            { "fault", "fault_engine_filter_air", 100 },
            { "fault", "fault_engine_starter", 100 },
        },
    },
    {
        id = "tire_defects",
        calls = {
            { "fault", "fault_tire_treads", 75 },
            { "fault", "fault_punctured_tires", 20 },
            { "fault", "fault_flat_tire_riding_on_rims", 5 },
        },
    },
}
