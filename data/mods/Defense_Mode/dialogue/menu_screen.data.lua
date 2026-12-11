local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates
local actions = ccb.content.dialogue_actions

ccb.content.define_dialogue_topic {
    id = { "TALK_DEFENSE_MODE_MAIN_MENU", "TALK_DEFENSE_MODE_ENEMY_SELECTION", "TALK_DEFENSE_MODE_ADVANCED_GAME_OPTIONS", "TALK_DEFENSE_MODE_DIFFICULTY_SELECTION_MENU", "TALK_DEFENSE_MODE_CUSTOM_DIFFICULTY_MENU" },
    replies = {
        {
            text = ccb.content.text("Play!"),
            next_topic = "TALK_DONE",
            when = predicates.handler("dlg_cond_defense_mode_main_menu_regular_zombies_allowed_special_zombies"),
            actions = { actions.handler("dlg_act_defense_mode_defense_mode_game_start_final_setup") },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_DEFENSE_MODE_MAIN_MENU",
    line = ccb.content.text("Hello, and welcome to Defense Mode!  Please alter the options as you desire, then we'll get started!"),
    replies = {
        {
            text = ccb.content.text("Enemy Options"),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
        },
        {
            text = ccb.content.text("Preset Game Options"),
            next_topic = "TALK_DEFENSE_MODE_PRESET_GAME_MENU",
        },
        {
            text = ccb.content.text("Advanced Game Options"),
            next_topic = "TALK_DEFENSE_MODE_ADVANCED_GAME_OPTIONS",
        },
        {
            text = ccb.content.text("Difficulty Options"),
            next_topic = "TALK_DEFENSE_MODE_DIFFICULTY_SELECTION_MENU",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
    line = ccb.content.text("What kinds of enemies do you want to see?"),
    replies = {
        {
            text = ccb.content.text("Allow regular zombies."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_regular_zombies_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_regular_zombies_allowed") },
        },
        {
            text = ccb.content.text("Disable regular zombies."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_regular_zombies_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_regular_zombies_allowed_2") },
        },
        {
            text = ccb.content.text("Allow special zombies."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_special_zombies_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_special_zombies_allowed") },
        },
        {
            text = ccb.content.text("Disable special zombies."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_special_zombies_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_special_zombies_allowed_2") },
        },
        {
            text = ccb.content.text("Allow spiders."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_spiders_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_spiders_allowed") },
        },
        {
            text = ccb.content.text("Disable spiders."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_spiders_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_spiders_allowed_2") },
        },
        {
            text = ccb.content.text("Allow triffids."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_triffids_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_triffids_allowed_2") },
        },
        {
            text = ccb.content.text("Disable triffids."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_triffids_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_triffids_allowed") },
        },
        {
            text = ccb.content.text("Allow robots."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_robots_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_robots_allowed") },
        },
        {
            text = ccb.content.text("Disable robots."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_robots_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_robots_allowed_2") },
        },
        {
            text = ccb.content.text("Allow eldritch horrors."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_subspace_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_subspace_allowed_2") },
        },
        {
            text = ccb.content.text("Disable eldritch horrors."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_subspace_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_subspace_allowed") },
        },
        {
            text = ccb.content.text("Allow dinosaurs."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_dinomod_dinos_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_dinos_allowed") },
        },
        {
            text = ccb.content.text("Disable dinosaurs."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_dinomod_dinos_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_dinos_allowed_2") },
        },
        {
            text = ccb.content.text("Allow lizardfolk."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_lizardfolk_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_lizardfolk_allowed_2") },
        },
        {
            text = ccb.content.text("Disable lizardfolk."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_lizardfolk_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_lizardfolk_allowed") },
        },
        {
            text = ccb.content.text("Allow golems."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_golems_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_golems_allowed_2") },
        },
        {
            text = ccb.content.text("Disable golems."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_golems_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_golems_allowed") },
        },
        {
            text = ccb.content.text("Allow goblins."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_goblins_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_goblins_allowed") },
        },
        {
            text = ccb.content.text("Disable goblins."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_goblins_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_goblins_allowed_2") },
        },
        {
            text = ccb.content.text("Allow orcs."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_orcs_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_orcs_allowed_2") },
        },
        {
            text = ccb.content.text("Disable orcs."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_orcs_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_orcs_allowed") },
        },
        {
            text = ccb.content.text("Allow megafauna."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_megafauna_megafauna_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_megafauna_allowed_2") },
        },
        {
            text = ccb.content.text("Disable megafauna."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_megafauna_megafauna_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_megafauna_allowed") },
        },
        {
            text = ccb.content.text("Allow psychics."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_mindovermatter_mindovermatter_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_mindovermatter_allowed") },
        },
        {
            text = ccb.content.text("Disable psychics."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_mindovermatter_mindovermatter"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_mindovermatter_allowed_2") },
        },
        {
            text = ccb.content.text("Allow sweets."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_my_sweet_cataclysm_candymonsters_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_candymonsters_allowed_2") },
        },
        {
            text = ccb.content.text("Disable sweets."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_my_sweet_cataclysm_candymonsters"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_candymonsters_allowed") },
        },
        {
            text = ccb.content.text("Mgah'ehye ya nyth'drnn."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_mythos_creatures_mythos_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_mythos_allowed_2") },
        },
        {
            text = ccb.content.text("Mgah ya nyth'drnn."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_mythos_creatures_mythos_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_mythos_allowed") },
        },
        {
            text = ccb.content.text("Allow Exodii."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_xedra_evolved_exodii_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_exodii_allowed") },
        },
        {
            text = ccb.content.text("Disable Exodii."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_xedra_evolved_exodii_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_exodii_allowed_2") },
        },
        {
            text = ccb.content.text("Allow XEDRA offworlders."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_xedra_evolved_xedra_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_xedra_allowed") },
        },
        {
            text = ccb.content.text("Disable XEDRA offworlders."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_xedra_evolved_xedra_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_xedra_allowed_2") },
        },
        {
            text = ccb.content.text("Allow exoplanetary residents."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_aftershock_aftershock_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_aftershock_allowed") },
        },
        {
            text = ccb.content.text("Disable exoplanetary residents."),
            next_topic = "TALK_DEFENSE_MODE_ENEMY_SELECTION",
            when = predicates.handler("dlg_cond_defense_mode_enemy_selection_aftershock_aftershock_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_enemy_selection_aftershock_allowed_2") },
        },
        {
            text = ccb.content.text("Return to main menu."),
            next_topic = "TALK_DEFENSE_MODE_MAIN_MENU",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_DEFENSE_MODE_ADVANCED_GAME_OPTIONS",
    line = ccb.content.text("Please alter these game options as you wish, make the experience just like you want it."),
    replies = {
        {
            text = ccb.content.text("Disable merchant trading."),
            next_topic = "TALK_DEFENSE_MODE_ADVANCED_GAME_OPTIONS",
            when = predicates.handler("dlg_cond_defense_mode_advanced_game_options_trading_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_advanced_game_options_trading_allowed") },
        },
        {
            text = ccb.content.text("Enable merchant trading."),
            next_topic = "TALK_DEFENSE_MODE_ADVANCED_GAME_OPTIONS",
            when = predicates.handler("dlg_cond_defense_mode_advanced_game_options_trading_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_advanced_game_options_trading_allowed_2") },
        },
        {
            text = ccb.content.text("Disable special waves."),
            next_topic = "TALK_DEFENSE_MODE_ADVANCED_GAME_OPTIONS",
            when = predicates.handler("dlg_cond_defense_mode_advanced_game_options_special_waves_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_advanced_game_options_special_waves_allowed_2") },
        },
        {
            text = ccb.content.text("Enable special waves."),
            next_topic = "TALK_DEFENSE_MODE_ADVANCED_GAME_OPTIONS",
            when = predicates.handler("dlg_cond_defense_mode_advanced_game_options_special_waves_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_advanced_game_options_special_waves_allowed") },
        },
        {
            text = ccb.content.text("Disable portal storms."),
            next_topic = "TALK_DEFENSE_MODE_ADVANCED_GAME_OPTIONS",
            when = predicates.handler("dlg_cond_defense_mode_advanced_game_options_portal_storms_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_advanced_game_options_portal_storms_allowed") },
        },
        {
            text = ccb.content.text("Enable portal storms."),
            next_topic = "TALK_DEFENSE_MODE_ADVANCED_GAME_OPTIONS",
            when = predicates.handler("dlg_cond_defense_mode_advanced_game_options_portal_storms_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_advanced_game_options_portal_storms_allowed_2") },
        },
        {
            text = ccb.content.text("Disable random events."),
            next_topic = "TALK_DEFENSE_MODE_ADVANCED_GAME_OPTIONS",
            when = predicates.handler("dlg_cond_defense_mode_advanced_game_options_random_events_allowed"),
            actions = { actions.handler("dlg_act_defense_mode_advanced_game_options_random_events_allowed_2") },
        },
        {
            text = ccb.content.text("Enable random events."),
            next_topic = "TALK_DEFENSE_MODE_ADVANCED_GAME_OPTIONS",
            when = predicates.handler("dlg_cond_defense_mode_advanced_game_options_random_events_allowed_2"),
            actions = { actions.handler("dlg_act_defense_mode_advanced_game_options_random_events_allowed") },
        },
        {
            text = ccb.content.text("Return to main menu."),
            next_topic = "TALK_DEFENSE_MODE_MAIN_MENU",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_DEFENSE_MODE_DIFFICULTY_SELECTION_MENU",
    line = ccb.content.text("How hard do you want your game to be?"),
    replies = {
        {
            text = ccb.content.text("<color_yellow>Easy</color>: No additional enemies spawn per wave, and you get a second chance when you die the first time.  Good for newcomers or those not familiar with isometric horde fighters."),
            next_topic = "TALK_DEFENSE_MODE_DIFFICULTY_SELECTION_MENU",
            actions = { actions.handler("dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_6") },
        },
        {
            text = ccb.content.text("<color_yellow>Normal</color>: The basic way to play, no additional enemies, with no safety nets.  This is considered the default."),
            next_topic = "TALK_DEFENSE_MODE_DIFFICULTY_SELECTION_MENU",
            actions = { actions.handler("dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_4") },
        },
        {
            text = ccb.content.text("<color_yellow>Difficult</color>: More enemies spawn per wave, but nothing too extreme.  You'll have to fight harder to live, but more loot comes with it too."),
            next_topic = "TALK_DEFENSE_MODE_DIFFICULTY_SELECTION_MENU",
            actions = { actions.handler("dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_2") },
        },
        {
            text = ccb.content.text("<color_yellow>Hard</color>: Twice the number of enemies will spawn per wave.  A true challenge to test your metal."),
            next_topic = "TALK_DEFENSE_MODE_DIFFICULTY_SELECTION_MENU",
            actions = { actions.handler("dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_5") },
        },
        {
            text = ccb.content.text("<color_yellow>Nightmare</color>: Three times the number of enemies will attack you, making things a long and brutal slog though guts and blood.  Come prepared to possibly fail a few times."),
            next_topic = "TALK_DEFENSE_MODE_DIFFICULTY_SELECTION_MENU",
            actions = { actions.handler("dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier") },
        },
        {
            text = ccb.content.text("<color_yellow>DOOM</color>: Fives times the number of enemies will attack you.  Armies will come to your door, and what they will be met with is up to you to decide.  Incredibly difficult."),
            next_topic = "TALK_DEFENSE_MODE_DIFFICULTY_SELECTION_MENU",
            actions = { actions.handler("dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_3") },
        },
        {
            text = ccb.content.text("Make a custom difficulty."),
            next_topic = "TALK_DEFENSE_MODE_CUSTOM_DIFFICULTY_MENU",
        },
        {
            text = ccb.content.text("Return to main menu."),
            next_topic = "TALK_DEFENSE_MODE_MAIN_MENU",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_DEFENSE_MODE_CUSTOM_DIFFICULTY_MENU",
    line = ccb.content.text("What difficulty modifier would you prefer?  Current modifier: <global_val:diffulty_modifier>."),
    replies = {
        {
            text = ccb.content.text("Increase by 1"),
            next_topic = "TALK_DEFENSE_MODE_CUSTOM_DIFFICULTY_MENU",
            actions = { actions.handler("dlg_act_defense_mode_custom_difficulty_menu_diffulty_modifier") },
        },
        {
            text = ccb.content.text("Increase by 5"),
            next_topic = "TALK_DEFENSE_MODE_CUSTOM_DIFFICULTY_MENU",
            actions = { actions.handler("dlg_act_defense_mode_custom_difficulty_menu_diffulty_modifier_4") },
        },
        {
            text = ccb.content.text("Decrease by 1"),
            next_topic = "TALK_DEFENSE_MODE_CUSTOM_DIFFICULTY_MENU",
            actions = { actions.handler("dlg_act_defense_mode_custom_difficulty_menu_diffulty_modifier_3") },
        },
        {
            text = ccb.content.text("Decrease by 5"),
            next_topic = "TALK_DEFENSE_MODE_CUSTOM_DIFFICULTY_MENU",
            actions = { actions.handler("dlg_act_defense_mode_custom_difficulty_menu_diffulty_modifier_2") },
        },
        {
            text = ccb.content.text("Choose a preset difficulty."),
            next_topic = "TALK_DEFENSE_MODE_DIFFICULTY_SELECTION_MENU",
        },
        {
            text = ccb.content.text("Return to main menu."),
            next_topic = "TALK_DEFENSE_MODE_MAIN_MENU",
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_DEFENSE_MODE_PRESET_GAME_MENU",
    line = ccb.content.text("We have a grand variety of preselected game modes for you to choose from!  Pick one and play now!"),
    replies = {
        {
            text = ccb.content.text("<color_yellow>Shaun of The Dead</color>: (Defend a bar against classic zombies with your five friends.  Easy and fun.)"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_3"), actions.update_map("shaun_of_the_dead_spawns"), actions.handler("dlg_act_defense_mode_defense_mode_game_start_final_setup") },
        },
        {
            text = ccb.content.text("<color_yellow>Dawn of The Dead</color>: (Classic zombies only, slower and more realistic.)"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_2") },
        },
        {
            text = ccb.content.text("<color_yellow>Eight-Legged Freaks</color>: (Hordes of spiders!  Not arachnophobia friendly!)"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_7") },
        },
        {
            text = ccb.content.text("<color_yellow>Day of The Triffids</color>: (Protect your mansion against the triffids.)"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_6") },
        },
        {
            text = ccb.content.text("<color_yellow>Skynet</color>: (Robots have decided that humans are the enemy!)"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_5") },
        },
        {
            text = ccb.content.text("<color_yellow>The Call of Cthulhu</color>: (Fend off hordes of eldritch horrors.)"),
            next_topic = "TALK_DONE",
            actions = { actions.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_4") },
        },
        {
            text = ccb.content.text("Return to main menu."),
            next_topic = "TALK_DEFENSE_MODE_MAIN_MENU",
        },
    },
}
