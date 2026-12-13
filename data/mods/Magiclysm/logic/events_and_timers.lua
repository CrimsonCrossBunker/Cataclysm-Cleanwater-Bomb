-- Magiclysm C++ event bridges, fatal-death hook, and recurring hooks.every drivers.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local MH = require("logic.shared.magic_helpers")

local services = ccb.services

local function str_or_nil(v)
    return type(v) == "string" and v or nil
end

local function num_or_nil(v)
    return type(v) == "number" and v or nil
end

local function bind_simple_event(event_name, handler_name, hook_ids)
    ccb.runtime.handler(handler_name, function(payload)
        local actor, target = MH.resolve_event_actor(payload)
        local args = { actor = actor, target = target }
        for _, hid in ipairs(hook_ids) do
            hooks.call(hid, args)
        end
    end)
    ccb.runtime.on("game:" .. event_name, handler_name)
end

bind_simple_event("avatar_enters_omt", "magiclysm:ev_avatar_enters_omt", {
    "magiclysm:encounters_perks.check_elf_in_the_wild_on_omt_enter",
})

bind_simple_event("avatar_moves", "magiclysm:ev_avatar_moves", {
    "magiclysm:earthshaper_druid.druid_traverse_the_wilds_remover",
    "magiclysm:earthshaper_druid.earthshaper_dangersense_checker",
    "magiclysm:earthshaper_druid.earthshaper_sleep_in_earth_remover",
    "magiclysm:encounters_perks.cloak_of_elvenkind_turn_on",
    "magiclysm:encounters_perks.cloak_of_elvenkind_turn_off",
    "magiclysm:earthshaper_druid.druid_waterwalking_removere",
})

ccb.runtime.handler("magiclysm:ev_character_casts_spell", function(payload)
    local actor, _, data = MH.resolve_event_actor(payload)
    local args = {
        actor = actor,
        cost = num_or_nil(data.cost),
        school = str_or_nil(data.school),
        spell = str_or_nil(data.spell),
    }
    hooks.call("magiclysm:arcane_schools.mc_casted_a_spell_learn_boost", args)
    hooks.call("magiclysm:arcane_schools.mc_casted_a_spell_learn_boost_attuned", args)
    hooks.call("magiclysm:arcane_schools.mc_casted_a_spell_learn_boost_biotek", args)
    hooks.call("magiclysm:arcane_schools.mc_casted_a_spell_learn_boost_classless", args)
end)
ccb.runtime.on("game:character_casts_spell", "magiclysm:ev_character_casts_spell")

ccb.runtime.handler("magiclysm:ev_character_gains_effect", function(payload)
    local actor, _, data = MH.resolve_event_actor(payload)
    local args = { actor = actor, effect = str_or_nil(data.effect) }
    hooks.call("magiclysm:conjuration_items.dispel_magic_remove_items", args)
    hooks.call("magiclysm:conjuration_items.disjunction_remove_items", args)
end)
ccb.runtime.on("game:character_gains_effect", "magiclysm:ev_character_gains_effect")

ccb.runtime.handler("magiclysm:ev_character_loses_effect", function(payload)
    local actor, _, data = MH.resolve_event_actor(payload)
    hooks.call("magiclysm:earthshaper_druid.animist_spirit_walking_lose_appearance", {
        actor = actor,
        effect = str_or_nil(data.effect),
    })
end)
ccb.runtime.on("game:character_loses_effect", "magiclysm:ev_character_loses_effect")

bind_simple_event("character_melee_attacks_character", "magiclysm:ev_character_melee_attacks_character", {
    "magiclysm:encounters_perks.melee_character_remove_invisibility_effects",
})

bind_simple_event("character_melee_attacks_monster", "magiclysm:ev_character_melee_attacks_monster", {
    "magiclysm:encounters_perks.melee_monster_remove_invisibility_effects",
})

ccb.runtime.handler("magiclysm:ev_character_takeoff_item", function(payload)
    local actor, _, data = MH.resolve_event_actor(payload)
    local args = { actor = actor, itype = str_or_nil(data.itype) }
    hooks.call("magiclysm:conjuration_items.iron_allergy_unwearing_iron_or_steel", args)
    hooks.call("magiclysm:conjuration_items.loves_shiny_objects_unwearing", args)
    hooks.call("magiclysm:encounters_perks.put_on_wildshape_cloak_fish_remove", args)
    hooks.call("magiclysm:encounters_perks.put_on_wildshape_cloak_bear_remove", args)
    hooks.call("magiclysm:encounters_perks.put_on_wildshape_cloak_deer_followup", args)
end)
ccb.runtime.on("game:character_takeoff_item", "magiclysm:ev_character_takeoff_item")

bind_simple_event("character_takes_damage", "magiclysm:ev_character_takes_damage", {
    "magiclysm:arcane_schools.magus_stop_attack_shield",
    "magiclysm:encounters_perks.orb_of_light_classless_removed_on_damage",
})

ccb.runtime.handler("magiclysm:ev_character_wears_item", function(payload)
    local actor, _, data = MH.resolve_event_actor(payload)
    local args = { actor = actor, itype = str_or_nil(data.itype) }
    hooks.call("magiclysm:conjuration_items.iron_allergy_wearing_iron_or_steel", args)
    hooks.call("magiclysm:conjuration_items.loves_shiny_objects_wearing", args)
    hooks.call("magiclysm:encounters_perks.put_on_wildshape_cloak_fish", args)
    hooks.call("magiclysm:encounters_perks.put_on_wildshape_cloak_bear", args)
    hooks.call("magiclysm:encounters_perks.put_on_wildshape_cloak_deer", args)
    hooks.call("magiclysm:conjuration_items.wearing_ring_of_sustenance", args)
end)
ccb.runtime.on("game:character_wears_item", "magiclysm:ev_character_wears_item")

bind_simple_event("character_wields_item", "magiclysm:ev_character_wields_item", {
    "magiclysm:conjuration_items.iron_allergy_wielding_iron_or_steel",
    "magiclysm:conjuration_items.loves_shiny_objects_wielding",
})

bind_simple_event("game_avatar_new", "magiclysm:ev_game_avatar_new", {
    "magiclysm:arcane_schools.mana_leech_start",
})

bind_simple_event("game_begin", "magiclysm:ev_game_begin", {
    "magiclysm:encounters_perks.ravenfolk_hoarder_update",
})

bind_simple_event("game_load", "magiclysm:ev_game_load", {
    "magiclysm:conjuration_items.forge_game_load",
})

bind_simple_event("game_start", "magiclysm:ev_game_start", {
    "magiclysm:encounters_perks.fantasy_species_remove_threshold_game_start",
})

bind_simple_event("opens_spellbook", "magiclysm:ev_opens_spellbook", {
    "magiclysm:arcane_schools.magus_caster_level_boost",
    "magiclysm:arcane_schools.kelvinist_caster_level_boost",
    "magiclysm:arcane_schools.technomancer_caster_level_boost",
    "magiclysm:earthshaper_druid.biomancer_caster_level_boost",
    "magiclysm:earthshaper_druid.animist_caster_level_boost",
    "magiclysm:arcane_schools.stormshaper_caster_level_boost",
    "magiclysm:earthshaper_druid.earthshaper_caster_level_boost",
    "magiclysm:earthshaper_druid.druid_caster_level_boost",
    "magiclysm:arcane_schools.grabbed_arms_makes_somatic_spells_harder",
    "magiclysm:arcane_schools.grabbed_hands_makes_somatic_spells_harder",
    "magiclysm:arcane_schools.broken_limbs_makes_somatic_spells_harder",
    "magiclysm:encounters_perks.thaumic_zombies_increase_difficulty",
    "magiclysm:arcane_schools.no_casting_enervation_spells_effects",
    "magiclysm:arcane_schools.no_casting_conveyance_spells_effects",
    "magiclysm:arcane_schools.no_casting_restoration_spells_effects",
    "magiclysm:arcane_schools.no_casting_transformation_spells_effects",
    "magiclysm:encounters_perks.no_casting_for_empty",
    "magiclysm:arcane_schools.mana_overload_makes_spells_more_difficult",
    "magiclysm:earthshaper_druid.archmage_benefits_progressive_school_difficulty_reductions",
    "magiclysm:earthshaper_druid.perk_caster_level_up_animist",
    "magiclysm:earthshaper_druid.perk_caster_level_up_biomancer",
    "magiclysm:earthshaper_druid.perk_caster_level_up_druid",
    "magiclysm:earthshaper_druid.perk_caster_level_up_earthshaper",
    "magiclysm:arcane_schools.perk_caster_level_up_kelvinist",
    "magiclysm:arcane_schools.perk_caster_level_up_magus",
    "magiclysm:arcane_schools.perk_caster_level_up_stormshaper",
    "magiclysm:arcane_schools.perk_caster_level_up_technomancer",
    "magiclysm:encounters_perks.si_pre_teleport_location_checking",
})

ccb.runtime.handler("magiclysm:ev_spellcasting_finish", function(payload)
    local actor, _, data = MH.resolve_event_actor(payload)
    local args = {
        actor = actor,
        cost = num_or_nil(data.cost),
        difficulty = num_or_nil(data.difficulty),
        school = str_or_nil(data.school),
        spell = str_or_nil(data.spell),
        success = data.success == true,
    }
    hooks.call("magiclysm:arcane_schools.mana_flash_spellcasting_finish", args)
    hooks.call("magiclysm:arcane_schools.mana_lum_external_spellcasting_finish", args)
    hooks.call("magiclysm:arcane_schools.technomancer_caster_level_boost_finish_casting", args)
    hooks.call("magiclysm:encounters_perks.biomancy_is_disturbing", args)
    hooks.call("magiclysm:encounters_perks.si_pre_teleport_power_checking", args)
end)
ccb.runtime.on("game:spellcasting_finish", "magiclysm:ev_spellcasting_finish")

ccb.runtime.handler("magiclysm:on_avatar_fatal", function(payload)
    local u = (payload and payload.character) or services.characters.avatar()
    local res = hooks.call("magiclysm:conjuration_items.dust_reborn", { actor = u })
    if type(res) == "table" and res.prevent_death == true then
        return false
    end
    return true
end)
ccb.runtime.hook("on_avatar_fatal", "magiclysm:on_avatar_fatal")

local CHARACTER_RECURRING = {
    {
        id = "magiclysm:arcane_schools.attunement_artificer_battery_recharging",
        interval = 60,
        deact_key = "eoc_deact:EOC_ATTUNEMENT_ARTIFICER_BATTERY_RECHARGING",
        legacy_due_key = "__ccb_recurring_17407513098486116086",
    },
    {
        id = "magiclysm:arcane_schools.give_frozen_pressure_off",
        interval = 60,
        deact_key = "eoc_deact:EOC_GIVE_FROZEN_PRESSURE_OFF",
        legacy_due_key = "__ccb_recurring_444221198487968300",
    },
    {
        id = "magiclysm:arcane_schools.give_clairvoyance_off",
        interval = 60,
        deact_key = "eoc_deact:EOC_GIVE_CLAIRVOYANCE_OFF",
        legacy_due_key = "__ccb_recurring_16823144055974662766",
    },
    {
        id = "magiclysm:arcane_schools.give_mind_read",
        interval = 60,
        deact_key = "eoc_deact:EOC_GIVE_MIND_READ",
        legacy_due_key = "__ccb_recurring_2887203830953307734",
    },
    {
        id = "magiclysm:arcane_schools.give_soul_pressure_off",
        interval = 60,
        deact_key = "eoc_deact:EOC_GIVE_SOUL_PRESSURE_OFF",
        legacy_due_key = "__ccb_recurring_9605128001800682558",
    },
    {
        id = "magiclysm:encounters_perks.sun_mage_buff",
        interval = function()
            return MH.rand_int(300, 600)
        end,
        deact_key = "eoc_deact:SUN_MAGE_BUFF",
        legacy_due_key = "__ccb_recurring_17780050948992993758",
    },
    {
        id = "magiclysm:arcane_schools.give_freezing_aura_off",
        interval = 60,
        deact_key = "eoc_deact:EOC_GIVE_FREEZING_AURA_OFF",
        legacy_due_key = "__ccb_recurring_12325978464354275516",
    },
    {
        id = "magiclysm:arcane_schools.give_toxic_aura_off",
        interval = 60,
        deact_key = "eoc_deact:EOC_GIVE_TOXIC_AURA_OFF",
        legacy_due_key = "__ccb_recurring_6031189724737677606",
    },
    {
        id = "magiclysm:conjuration_items.player_in_forge",
        interval = 1800,
        deact_key = "eoc_deact:EOC_PLAYER_IN_FORGE",
        legacy_due_key = "__ccb_recurring_13767618482401387194",
    },
    {
        id = "magiclysm:encounters_perks.fantasy_species_remove_threshold_recurrence",
        interval = 86400,
        deact_key = "eoc_deact:EOC_FANTASY_SPECIES_REMOVE_THRESHOLD_RECURRENCE",
        legacy_due_key = "__ccb_recurring_11510421676828891398",
    },
    {
        id = "magiclysm:encounters_perks.fantasy_species_transform_purifier",
        interval = 10,
        deact_key = "eoc_deact:EOC_FANTASY_SPECIES_TRANSFORM_PURIFIER",
        legacy_due_key = "__ccb_recurring_12395571118145160246",
    },
    {
        id = "magiclysm:arcane_schools.mana_lum_external_random_trigger",
        interval = function()
            return MH.rand_int(3600, 43200)
        end,
        deact_key = "eoc_deact:EOC_MANA_LUM_EXTERNAL_RANDOM_TRIGGER",
        legacy_due_key = "__ccb_recurring_14862986375321869574",
    },
    {
        id = "magiclysm:arcane_schools.perk_portal_storm_mana_mutator",
        interval = function()
            return MH.rand_int(300, 1800)
        end,
        deact_key = "eoc_deact:EOC_PERK_PORTAL_STORM_MANA_MUTATOR",
        legacy_due_key = "__ccb_recurring_12891989280819286752",
    },
}

for _, spec in ipairs(CHARACTER_RECURRING) do
    hooks.every({
        id = spec.id,
        scope = "character",
        avatar_only = true,
        interval = spec.interval,
        deact_key = spec.deact_key,
        legacy_due_key = spec.legacy_due_key,
    })
end

hooks.every({
    id = "magiclysm:arcane_schools.mana_leech_player_not_worn",
    scope = "world",
    interval = 3600,
    start_key = "eoc_glob_started:EOC_MANA_LEECH_PLAYER_NOT_WORN",
    deact_key = "eoc_deact:EOC_MANA_LEECH_PLAYER_NOT_WORN",
})
