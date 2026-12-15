local task_migrations = require("std.task_migrations")

task_migrations.migrate_task(
    "perk_melee_system",
    "eoc:EOC_PERK_SHRUG_OFF",
    "perk_melee:melee_perks.perk_shrug_off"
)

task_migrations.migrate_task(
    "perk_melee_system",
    "martial_perks_insight_due",
    "perk_melee:insight.insight_due"
)
task_migrations.migrate_task(
    "perk_melee_system",
    "martial_perks_clear_insight_due",
    "perk_melee:insight.clear_insight_due"
)
task_migrations.migrate_task(
    "perk_melee_system",
    "martial_perks_poise_regen_due",
    "perk_melee:poise_spells.poise_regen_due"
)
task_migrations.migrate_task(
    "perk_melee_system",
    "perk_pressure_strikes_deal_damage",
    "perk_melee:pressure_strikes.deal_damage"
)
