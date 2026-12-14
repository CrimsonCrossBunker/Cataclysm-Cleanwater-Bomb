local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        if type(spec) == "string" then
            content.add(content.FieldType { id = spec })
        else
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "calls" then
                    opts[k] = v
                end
            end
            local entry = content.FieldType(opts)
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
    -- Native field-type definitions
    {
        id = "fd_bile_adv",
        underwater_age_speedup_turns = 1500,
        decay_amount_factor = 2,
        half_life_turns = 86400,
        phase = "liquid",
        description_affix = "covered_in",
        looks_like = "fd_bile",
        splattering = true,
        accelerated_decay = true,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("thick bile splatter"),
                color = "pink",
            } },
            { "intensity", {
                name = ccb.content.text("thick bile stain"),
                color = "pink",
                light_emitted = 1.0,
            } },
            { "intensity", {
                name = ccb.content.text("puddle of thick bile"),
                color = "pink",
                light_emitted = 3.0,
            } },
        },
    },
    {
        id = "fd_darkness",
        percent_spread = 50,
        half_life_turns = 10,
        calls = {
            { "intensity", {
                name = ccb.content.text("darkness"),
                local_light_override = 0.0,
            } },
        },
    },
    {
        id = "fd_fire_FAKE",
        priority = 4,
        half_life_turns = 1,
        phase = "plasma",
        looks_like = "fd_fire",
        display_items = false,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("glittering embers"),
                symbol = "4",
                color = "yellow",
                light_emitted = 5.0,
                translucency = 0.7,
            } },
            { "intensity", {
                name = ccb.content.text("spark shower"),
                symbol = "4",
                color = "light_red",
                light_emitted = 15.0,
                translucency = 0.4,
            } },
            { "intensity", {
                name = ccb.content.text("wall of flames"),
                symbol = "4",
                color = "red",
                light_emitted = 40.0,
                translucency = 0.1,
            } },
        },
    },
    {
        id = "fd_biolum",
        priority = 4,
        half_life_turns = 6,
        phase = "plasma",
        description_affix = "illuminated_by",
        has_electricity = true,
        display_items = false,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("glimmer"),
                symbol = "6",
                color = "cyan",
                light_emitted = 4.0,
            } },
            { "intensity", {
                name = ccb.content.text("glow"),
                symbol = "6",
                color = "cyan",
                light_emitted = 9.0,
            } },
            { "intensity", {
                name = ccb.content.text("shine"),
                symbol = "6",
                color = "blue",
                light_emitted = 20.0,
            } },
        },
    },
    {
        id = "fd_shadow",
        percent_spread = 50,
        half_life_turns = 10,
        calls = {
            { "intensity", {
                name = ccb.content.text("shadow"),
                local_light_override = 3.7,
            } },
        },
    },
    {
        id = "fd_hot_air_sauna",
        outdoor_age_speedup_turns = 1800,
        decay_amount_factor = 5,
        percent_spread = 40,
        priority = -1,
        half_life_turns = 300,
        phase = "gas",
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("hot air sauna"),
                symbol = "&",
                convection_temperature_modifier = 60,
            } },
            { "intensity", {
                name = ccb.content.text("hot air sauna"),
                symbol = "&",
                color = "yellow",
                convection_temperature_modifier = 70,
            } },
            { "intensity", {
                name = ccb.content.text("hot air sauna"),
                symbol = "&",
                color = "red",
                convection_temperature_modifier = 80,
            } },
        },
    },
    {
        id = "fd_electricity_unlit",
        priority = 4,
        half_life_turns = 4,
        phase = "plasma",
        description_affix = "illuminated_by",
        looks_like = "fd_electricity",
        has_electricity = true,
        display_items = false,
        display_field = false,
        calls = {
            { "intensity", {
                name = ccb.content.text("sparks"),
                symbol = "9",
                dangerous = true,
            } },
            { "intensity", {
                name = ccb.content.text("sparks"),
                symbol = "9",
                dangerous = true,
            } },
            { "intensity", {
                name = ccb.content.text("sparks"),
                symbol = "9",
                dangerous = true,
            } },
            { "intensity", {
                name = ccb.content.text("electric crackle"),
                symbol = "9",
                color = "cyan",
                dangerous = true,
            } },
            { "intensity", {
                name = ccb.content.text("electric crackle"),
                symbol = "9",
                color = "cyan",
                dangerous = true,
            } },
            { "intensity", {
                name = ccb.content.text("electric crackle"),
                symbol = "9",
                color = "cyan",
                dangerous = true,
            } },
            { "intensity", {
                name = ccb.content.text("electric cloud"),
                symbol = "9",
                color = "blue",
                dangerous = true,
                light_emitted = 5.0,
            } },
            { "intensity", {
                name = ccb.content.text("electric cloud"),
                symbol = "9",
                color = "blue",
                dangerous = true,
                light_emitted = 5.0,
            } },
            { "intensity", {
                name = ccb.content.text("electric cloud"),
                symbol = "9",
                color = "blue",
                dangerous = true,
                light_emitted = 5.0,
            } },
            { "intensity", {
                name = ccb.content.text("electric cloud"),
                symbol = "9",
                color = "blue",
                dangerous = true,
                light_emitted = 5.0,
            } },
        },
    },
    {
        id = "fd_direction",
        priority = 10,
        half_life_turns = 1,
        phase = "gas",
        looks_like = "footstep",
        accelerated_decay = true,
        display_items = true,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("Detected something"),
                symbol = ".",
            } },
        },
    },
    {
        id = "fd_churned_earth",
        half_life_turns = 60,
        phase = "solid",
        looks_like = "t_dirtmound",
        accelerated_decay = true,
        display_items = true,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("churned earth"),
                symbol = "^",
                color = "brown",
            } },
        },
    },
    {
        id = "fd_last_known",
        calls = {
            { "intensity", {
                name = ccb.content.text("last known position"),
            } },
        },
    },
    {
        id = "fd_construction_site",
        priority = 1,
        looks_like = "fd_shadow",
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("Construction site"),
                symbol = ".",
            } },
        },
    },
    {
        id = "fd_air_conditioner_radiosphere",
        priority = -1,
        phase = "gas",
        display_field = false,
        calls = {
            { "intensity", {
                name = ccb.content.text("warm air"),
                symbol = "&",
                convection_temperature_modifier = 40,
            } },
        },
    },
    {
        id = "fd_mechanical_fluid",
        half_life_turns = 864000,
        phase = "liquid",
        description_affix = "covered_in",
        looks_like = "fd_sludge",
        splattering = true,
        moppable = true,
        display_field = true,
        mopsafe = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("mechanical fluid splatter"),
                color = "light_gray",
            } },
            { "intensity", {
                name = ccb.content.text("mechanical fluid stain"),
                color = "light_gray",
            } },
            { "intensity", {
                name = ccb.content.text("puddle of mechanical fluid"),
                color = "dark_gray",
            } },
        },
    },
    {
        id = "fd_dirty_water",
        half_life_turns = 7200,
        phase = "liquid",
        description_affix = "covered_in",
        looks_like = "water",
        moppable = true,
        display_field = true,
        mopsafe = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("dirty water splatter"),
                color = "light_gray",
            } },
            { "intensity", {
                name = ccb.content.text("dirty water stain"),
                color = "light_gray",
            } },
            { "intensity", {
                name = ccb.content.text("puddle of dirty water"),
                color = "dark_gray",
            } },
        },
    },
    {
        id = "fd_ammo_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("ammo loot zone"),
                symbol = "a",
            } },
        },
    },
    {
        id = "fd_armor_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("armor loot zone"),
                symbol = "A",
            } },
        },
    },
    {
        id = "fd_artifacts_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("artifacts loot zone"),
                symbol = "*",
            } },
        },
    },
    {
        id = "fd_auto_drink_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("auto drink zone"),
                symbol = "D",
            } },
        },
    },
    {
        id = "fd_auto_eat_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("auto eat zone"),
                symbol = "E",
            } },
        },
    },
    {
        id = "fd_basecamp_food_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("basecamp food zone"),
                symbol = "F",
            } },
        },
    },
    {
        id = "fd_basecamp_storage_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("basecamp storage zone"),
                symbol = "S",
            } },
        },
    },
    {
        id = "fd_bionics_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("bionics loot zone"),
                symbol = "b",
            } },
        },
    },
    {
        id = "fd_books_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("books loot zone"),
                symbol = "B",
            } },
        },
    },
    {
        id = "fd_chemical_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("chemical loot zone"),
                symbol = "C",
            } },
        },
    },
    {
        id = "fd_chop_trees_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("chop trees zone"),
                symbol = "T",
            } },
        },
    },
    {
        id = "fd_clothing_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("clothing loot zone"),
                symbol = "c",
            } },
        },
    },
    {
        id = "fd_construction_blueprint_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("construction blueprint zone"),
                symbol = "#",
            } },
        },
    },
    {
        id = "fd_containers_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("containers loot zone"),
                symbol = ">",
            } },
        },
    },
    {
        id = "fd_corpses_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("corpses loot zone"),
                symbol = "@",
            } },
        },
    },
    {
        id = "fd_currency_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("currency loot zone"),
                symbol = "$",
            } },
        },
    },
    {
        id = "fd_custom_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("custom loot zone"),
                symbol = "?",
            } },
        },
    },
    {
        id = "fd_default_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("default loot zone"),
                symbol = "!",
            } },
        },
    },
    {
        id = "fd_disassembly_work_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("disassembly work zone"),
                symbol = "-",
            } },
        },
    },
    {
        id = "fd_drink_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("drink loot zone"),
                symbol = "d",
            } },
        },
    },
    {
        id = "fd_drugs_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("drugs loot zone"),
                symbol = "+",
            } },
        },
    },
    {
        id = "fd_farm_plot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("farm plot zone"),
                symbol = "P",
            } },
        },
    },
    {
        id = "fd_filthy_armor_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("filthy armor loot zone"),
                symbol = "/",
            } },
        },
    },
    {
        id = "fd_filthy_clothing_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("filthy clothing loot zone"),
                symbol = "\\",
            } },
        },
    },
    {
        id = "fd_firewood_source_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("firewood source zone"),
                symbol = "6",
            } },
        },
    },
    {
        id = "fd_fishing_spot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("fishing spot zone"),
                symbol = "W",
            } },
        },
    },
    {
        id = "fd_food_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("food loot zone"),
                symbol = "f",
            } },
        },
    },
    {
        id = "fd_fuel_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("fuel loot zone"),
                symbol = "'",
            } },
        },
    },
    {
        id = "fd_guns_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("guns loot zone"),
                symbol = "g",
            } },
        },
    },
    {
        id = "fd_ignore_favorites_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("ignore favorites loot zone"),
                symbol = "I",
            } },
        },
    },
    {
        id = "fd_ignore_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("ignore loot zone"),
                symbol = "i",
            } },
        },
    },
    {
        id = "fd_item_group_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("item group loot zone"),
                symbol = "9",
            } },
        },
    },
    {
        id = "fd_keys_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("keys loot zone"),
                symbol = "k",
            } },
        },
    },
    {
        id = "fd_magazines_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("magazines loot zone"),
                symbol = "m",
            } },
        },
    },
    {
        id = "fd_manuals_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("manuals loot zone"),
                symbol = "M",
            } },
        },
    },
    {
        id = "fd_maps_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("maps loot zone"),
                symbol = "e",
            } },
        },
    },
    {
        id = "fd_martial_arts_manuals_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("martial arts manuals loot zone"),
                symbol = "O",
            } },
        },
    },
    {
        id = "fd_mine_terrain_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("mine terrain zone"),
                symbol = "x",
            } },
        },
    },
    {
        id = "fd_mods_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("mods loot zone"),
                symbol = "h",
            } },
        },
    },
    {
        id = "fd_mop_tile_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("mop tile zone"),
                symbol = "~",
            } },
        },
    },
    {
        id = "fd_mutagens_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("mutagens loot zone"),
                symbol = "H",
            } },
        },
    },
    {
        id = "fd_no_auto_pickup_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("no auto pickup zone"),
                symbol = "1",
            } },
        },
    },
    {
        id = "fd_no_npc_pickup_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("no NPC pickup zone"),
                symbol = "2",
            } },
        },
    },
    {
        id = "fd_npc_ignore_sounds_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("npc_ignore_sounds zone"),
                symbol = "3",
            } },
        },
    },
    {
        id = "fd_npc_investigation_area_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("NPC investigation area zone"),
                symbol = "4",
            } },
        },
    },
    {
        id = "fd_npc_no_go_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("NPC no-go zone"),
                symbol = "X",
            } },
        },
    },
    {
        id = "fd_npc_retreat_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("NPC retreat zone"),
                symbol = "5",
            } },
        },
    },
    {
        id = "fd_other_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("other loot zone"),
                symbol = "o",
            } },
        },
    },
    {
        id = "fd_perishable_drink_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("perishable drink loot zone"),
                symbol = "p",
            } },
        },
    },
    {
        id = "fd_perishable_food_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("perishable food loot zone"),
                symbol = "P",
            } },
        },
    },
    {
        id = "fd_seeds_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("seeds loot zone"),
                symbol = "s",
            } },
        },
    },
    {
        id = "fd_spare_parts_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("spare parts loot zone"),
                symbol = "S",
            } },
        },
    },
    {
        id = "fd_start_point_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("start point zone"),
                symbol = "7",
            } },
        },
    },
    {
        id = "fd_strip_corpses_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("strip_corpses loot zone"),
                symbol = "j",
            } },
        },
    },
    {
        id = "fd_tools_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("tools loot zone"),
                symbol = "t",
            } },
        },
    },
    {
        id = "fd_tool_magazines_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("tool_magazines loot zone"),
                symbol = "J",
            } },
        },
    },
    {
        id = "fd_traps_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("traps loot zone"),
                symbol = "^",
            } },
        },
    },
    {
        id = "fd_unload_everything_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("unload everything loot zone"),
                symbol = "u",
            } },
        },
    },
    {
        id = "fd_unsorted_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("unsorted loot zone"),
                symbol = "U",
            } },
        },
    },
    {
        id = "fd_vehicle_deconstruct_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("vehicle deconstruct zone"),
                symbol = "y",
            } },
        },
    },
    {
        id = "fd_vehicle_parts_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("vehicle parts loot zone"),
                symbol = "v",
            } },
        },
    },
    {
        id = "fd_vehicle_patrol_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("vehicle patrol zone"),
                symbol = "8",
            } },
        },
    },
    {
        id = "fd_study_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("study zone"),
                symbol = "S",
            } },
        },
    },
    {
        id = "fd_vehicle_repair_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("vehicle repair zone"),
                symbol = "Y",
            } },
        },
    },
    {
        id = "fd_vehicle_service_output_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("vehicle service output zone"),
                symbol = "V",
            } },
        },
    },
    {
        id = "fd_weapons_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("weapons loot zone"),
                symbol = "w",
            } },
        },
    },
    {
        id = "fd_wood_loot_zone",
        priority = 1,
        display_field = true,
        calls = {
            { "intensity", {
                name = ccb.content.text("wood loot zone"),
                symbol = ";",
            } },
        },
    },
}
