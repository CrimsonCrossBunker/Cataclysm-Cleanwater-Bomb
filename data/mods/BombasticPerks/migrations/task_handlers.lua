--- Persistent scheduled task migrations for BombasticPerks legacy EOC timers.
local transition = require("ccb_hooks_transition")

transition.migrate_task(
    "bombastic_perks",
    "eoc:EOC_BOMBASTIC_PERKS_CLOSET_STORAGE_TRAVEL_TO_CLOSETLAND_DEACTIVATE_FUTURE",
    "bombastic_perks:perk_combat.closet_storage_travel_to_closetland_deactivate_future"
)

transition.migrate_task(
    "bombastic_perks",
    "eoc:EOC_bombastic_perks_try_configure",
    "bombastic_perks:perk_combat.try_configure"
)
