--- Persistent scheduled task migrations for DinoMod (owner `"DinoMod"`).
local task_migrations = require("std.task_migrations")

local SAUROPOD_UPDATES = {
    { "sauropod_update_moabosaurus", "dinomod:sauropod_control.update_moabosaurus" },
    { "sauropod_update_haplocanthosaurus", "dinomod:sauropod_control.update_haplocanthosaurus" },
    { "sauropod_update_amargasaurus", "dinomod:sauropod_control.update_amargasaurus" },
    { "sauropod_update_apatosaurus", "dinomod:sauropod_control.update_apatosaurus" },
    { "sauropod_update_brontosaurus", "dinomod:sauropod_control.update_brontosaurus" },
    { "sauropod_update_diplodocus", "dinomod:sauropod_control.update_diplodocus" },
    { "sauropod_update_barosaurus", "dinomod:sauropod_control.update_barosaurus" },
    { "sauropod_update_camarasaurus", "dinomod:sauropod_control.update_camarasaurus" },
    { "sauropod_update_brachiosaurus", "dinomod:sauropod_control.update_brachiosaurus" },
    { "sauropod_update_astrodon", "dinomod:sauropod_control.update_astrodon" },
    { "sauropod_update_alamosaurus", "dinomod:sauropod_control.update_alamosaurus" },
    { "sauropod_update_zapatosaurus", "dinomod:sauropod_control.update_zapatosaurus" },
}

for _, spec in ipairs(SAUROPOD_UPDATES) do
    task_migrations.migrate_task("DinoMod", spec[1], spec[2])
end
