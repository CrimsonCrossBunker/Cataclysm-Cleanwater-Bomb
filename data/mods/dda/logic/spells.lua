-- Spell impact runtime handlers migrated from eoc_spells.lua.

local ccb = require("ccb")
local hooks = require("ccb_hooks")

local SPELL_IMPACT_HOOKS = {
    spell_impact_ao_spatial_anchor = "dda:portal_storm.ao_spatial_anchor",
    spell_impact_ao_spatial_anchor_slow = "dda:portal_storm.ao_spatial_anchor_slow",
    spell_impact_ao_surface = "dda:portal_storm.ao_surface",
    spell_impact_ao_book_far_tp = "dda:portal_storm.book_far_tp",
    spell_impact_ao_book_combustion = "dda:items_vehicles.book_combustion",
    spell_impact_ao_magic_cascade_start = "dda:random_encounters.magic_cascade",
    spell_impact_banish_monsters_around_mansion_center = "dda:random_encounters.banish_monsters_around_mansion_center",
    spell_impact_banish_mansion_civilians_banish_self = "dda:random_encounters.banish_self",
    spell_impact_nl_phase_goo = "dda:portal_storm.nl_phase_goo",
    spell_impact_cellar_spider_leg_detach = "dda:bionics_mutations.cellar_spider_leg",
    spell_impact_mon_xedra_officer_banish_haunting_queue_stop = "dda:random_encounters.haunting_queue_stop",
    spell_impact_mon_tainted_shadow_revive_portal_storm_shadow_respawn = "dda:portal_storm.shadow_respawn",
    spell_impact_fear_paralyze = "dda:refugee_factions.fear_paralyze",
    spell_impact_stare = "dda:refugee_factions.stare",
    spell_impact_blank_body_avatar_copy = "dda:random_encounters.blank_body_avatar_copy",
    spell_impact_veiled_butterfly_irradiate = "dda:random_encounters.veiled_butterfly_irradiate",
    spell_impact_mon_zombie_summoner_summon_hordes_spell = "dda:random_encounters.zombie_summoner_summon_hordes",
    spell_impact_quadraphract_control = "dda:bionics_mutations.quadraphract_control",
    spell_impact_yellow_maintenance_check_yellow_maintenance_alarm = "dda:labs_dungeons.yellow_maintenance_alarm",
    spell_impact_blue_maintenance_check_blue_maintenance_alarm = "dda:labs_dungeons.blue_maintenance_alarm",
    spell_impact_blue_maintenance_check2_blue_maintenance_alarm2 = "dda:labs_dungeons.blue_maintenance_alarm2",
    spell_impact_green_researcher_check_green_researcher_alarm = "dda:labs_dungeons.green_researcher_alarm",
    spell_impact_black_security_check_black_security_alarm = "dda:labs_dungeons.black_security_alarm",
    spell_impact_green_maintenance_check_green_maintenance_alarm = "dda:labs_dungeons.green_maintenance_alarm",
    spell_impact_ink_gland_spray_primer_ink_grand_spray = "dda:character_needs.ink_grand_spray",
    spell_impact_mon_reflection_revive_portal_storm_dungeon_reflection = "dda:portal_storm.dungeon_reflection_respawn",
}

for handler_id, hook_id in pairs(SPELL_IMPACT_HOOKS) do
    ccb.runtime.handler(handler_id, function(payload)
        hooks.call(hook_id, {
            actor = payload and payload.caster or nil,
            target = payload and payload.target_creature or nil,
            spell_level = payload and payload.level or 0,
        })
    end)
end

ccb.runtime.handler("spell_impact_base_portal", function(_payload) end)
