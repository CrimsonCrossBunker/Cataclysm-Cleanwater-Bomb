local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.Gate(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_entries {
    -- Native gate definitions
    {
        id = "t_gates_mech_control",
        door = "t_door_metal_locked",
        floor = "t_floor",
        moves = 1800,
        bashing_damage = 40,
        pull_message = "You turn the handle…",
        open_message = "The gate is opened!",
        close_message = "The gate is closed!",
        fail_message = "The gate can't be closed!",
    },
    {
        id = "t_gates_control_concrete",
        door = "t_door_metal_locked",
        floor = "t_floor",
        moves = 1800,
        bashing_damage = 40,
        pull_message = "You turn the handle…",
        open_message = "The gate is opened!",
        close_message = "The gate is closed!",
        fail_message = "The gate can't be closed!",
    },
    {
        id = "t_gates_control_brick",
        door = "t_door_metal_locked",
        floor = "t_floor",
        moves = 1800,
        bashing_damage = 40,
        pull_message = "You turn the handle…",
        open_message = "The gate is opened!",
        close_message = "The gate is closed!",
        fail_message = "The gate can't be closed!",
    },
    {
        id = "t_gates_mech_control_lab",
        door = "t_door_metal_locked",
        floor = "t_thconc_floor",
        moves = 1800,
        bashing_damage = 40,
        pull_message = "You turn the handle…",
        open_message = "The gate is opened!",
        close_message = "The gate is closed!",
        fail_message = "The gate can't be closed!",
    },
    {
        id = "t_gates_control_concrete_lab",
        door = "t_door_metal_locked",
        floor = "t_thconc_floor",
        moves = 1800,
        bashing_damage = 40,
        pull_message = "You turn the handle…",
        open_message = "The gate is opened!",
        close_message = "The gate is closed!",
        fail_message = "The gate can't be closed!",
    },
    {
        id = "t_gates_control_brick_lab",
        door = "t_door_metal_locked",
        floor = "t_thconc_floor",
        moves = 1800,
        bashing_damage = 40,
        pull_message = "You turn the handle…",
        open_message = "The gate is opened!",
        close_message = "The gate is closed!",
        fail_message = "The gate can't be closed!",
    },
    {
        id = "t_barndoor",
        door = "t_door_metal_locked",
        floor = "t_dirtfloor",
        moves = 1800,
        bashing_damage = 40,
        pull_message = "You pull the rope…",
        open_message = "The barn doors opened!",
        close_message = "The barn doors closed!",
        fail_message = "The barn doors can't be closed!",
        calls = {
            { "wall", "t_wall_wood" },
            { "wall", "t_wall_wood_chipped" },
            { "wall", "t_wall_wood_broken" },
            { "wall", "t_wall_wood_widened" },
            { "wall", "t_wood_wall_b" },
            { "wall", "t_wood_wall_black" },
            { "wall", "t_wood_wall_brown" },
            { "wall", "t_wood_wall_cyan" },
            { "wall", "t_wood_wall_g" },
            { "wall", "t_wood_wall_gray" },
            { "wall", "t_wood_wall_orange" },
            { "wall", "t_wood_wall_p" },
            { "wall", "t_wood_wall_P" },
            { "wall", "t_wood_wall_r" },
            { "wall", "t_wood_wall_w" },
            { "wall", "t_wood_wall_y" },
            { "wall", "t_wall_log" },
            { "wall", "t_wall_log_chipped" },
            { "wall", "t_wall_log_broken" },
            { "wall", "t_wall_log_widened" },
        },
    },
    {
        id = "t_palisade_pulley",
        door = "t_palisade_gate",
        floor = "t_palisade_gate_o",
        moves = 1800,
        bashing_damage = 30,
        pull_message = "You pull the rope…",
        open_message = "The palisade gate swings open!",
        close_message = "The palisade gate swings closed with a crash!",
        fail_message = "The palisade gate can't be closed!",
        calls = { { "wall", "t_palisade" }, { "wall", "t_palisade_embrasure" } },
    },
    {
        id = "t_palisade_pulley_wood",
        door = "t_palisade_gate",
        floor = "t_palisade_gate_o",
        moves = 1800,
        bashing_damage = 30,
        pull_message = "You pull the rope…",
        open_message = "The palisade gate swings open!",
        close_message = "The palisade gate swings closed with a crash!",
        fail_message = "The palisade gate can't be closed!",
        calls = { { "wall", "t_palisade" }, { "wall", "t_palisade_embrasure" } },
    },
    {
        id = "t_gates_control_metal",
        door = "t_door_metal_locked",
        floor = "t_metal_floor",
        moves = 1200,
        bashing_damage = 60,
        pull_message = "You throw the lever…",
        open_message = "The door rises!",
        close_message = "The door slams shut!",
        fail_message = "The door can't be closed!",
        calls = {
            { "wall", "t_wall_metal" },
            { "wall", "t_wall_metal_corrugated" },
            { "wall", "t_wall_bulkhead" },
            { "wall", "t_scrap_wall" },
            { "wall", "t_junk_wall" },
        },
    },
    {
        id = "t_string_gates_mech_control",
        door = "t_door_metal_locked",
        floor = "t_metal_floor",
        moves = 1800,
        bashing_damage = 40,
        pull_message = "You turn the lever…",
        open_message = "The doors open, and a gust of air hisses by!",
        close_message = "The doors close while some distant machinery whirrs and thunks!",
        fail_message = "The doors can't be closed!",
    },
    {
        id = "t_nl_gates_mech_control",
        door = "t_nl_door_l",
        floor = "t_nl_metal_floor",
        moves = 1800,
        bashing_damage = 40,
        pull_message = "You turn the lever…",
        open_message = "The doors open!",
        close_message = "The doors close and thunk!",
        fail_message = "The doors can't be closed!",
    },
}
