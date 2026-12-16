local ccb = require("ccb")
local content = ccb.content

local function add_blacklists(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Blacklist(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_blacklists {
    {
        kind = "profession",
        whitelist = false,
        calls = {
            { "entry", "psi_new_psychic" },
            { "entry", "psi_biokinetic_athlete" },
            { "entry", "psi_clairsentient_doomseer" },
            { "entry", "psi_electrokinetic_engineer" },
            { "entry", "psi_photokinetic_magician" },
            { "entry", "psi_pyrokinetic_firestarter" },
            { "entry", "psi_telekinetic_testsubject" },
            { "entry", "psi_telepath_interrogater" },
            { "entry", "psi_teleporter_slider" },
            { "entry", "psi_vitakinetic_healer" },
            { "entry", "psi_fifth_sun_cuauhpilli_special_forces" },
            { "entry", "newly_biokinetic" },
            { "entry", "mid_biokinetic" },
            { "entry", "late_biokinetic" },
            { "entry", "newly_clairsentient" },
            { "entry", "mid_clairsentient" },
            { "entry", "late_clairsentient" },
            { "entry", "newly_electrokinetic" },
            { "entry", "mid_electrokinetic" },
            { "entry", "late_electrokinetic" },
            { "entry", "newly_photokinetic" },
            { "entry", "mid_photokinetic" },
            { "entry", "late_photokinetic" },
            { "entry", "newly_pyrokinetic" },
            { "entry", "mid_pyrokinetic" },
            { "entry", "late_pyrokinetic" },
            { "entry", "newly_telekinetic" },
            { "entry", "mid_telekinetic" },
            { "entry", "late_telekinetic" },
            { "entry", "newly_telepath" },
            { "entry", "mid_telepath" },
            { "entry", "late_telepath" },
            { "entry", "newly_teleporter" },
            { "entry", "mid_teleporter" },
            { "entry", "late_teleporter" },
            { "entry", "gateway_teleporter" },
            { "entry", "newly_vitakinetic" },
            { "entry", "mid_vitakinetic" },
            { "entry", "late_vitakinetic" },
        },
    },
}
