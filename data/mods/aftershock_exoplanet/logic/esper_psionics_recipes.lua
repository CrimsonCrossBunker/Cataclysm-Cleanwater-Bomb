--- Esper practice recipe teaching hooks for all four psionic schools.
local hooks = require("ccb_hooks")
local H = require("logic.shared.helpers")

local SCHOOL_RECIPES = {
    {
        trait = "AFS_ELECTROKINETIC",
        teacher_id = "aftershock_exoplanet:esper_psionics.afs_electrokinetic_recipe_teacher",
        contemplate_id = "aftershock_exoplanet:esper_psionics.teach_afs_electrokinetic_contemplate_recipes",
        entries = {
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_electrokin_recipe_see_electric",
                spell = "afs_electrokinetic_see_electric",
                recipe = "practice_afs_electrokinetic_see_electric",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_electrokin_recipe_shock_touch",
                spell = "afs_electrokinetic_shock_touch",
                recipe = "practice_afs_electrokinetic_shock_touch",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_electrokin_recipe_zap_enemies",
                spell = "afs_electrokinetic_zap_enemies",
                recipe = "practice_afs_electrokinetic_zap_enemies",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_electrokin_recipe_hacking_interface",
                spell = "afs_electrokinetic_hacking_interface",
                recipe = "practice_afs_electrokinetic_hacking_interface",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_electrokin_recipe_personal_battery",
                spell = "afs_electrokinetic_personal_battery",
                recipe = "practice_afs_electrokinetic_personal_battery",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_electrokin_recipe_recharge_vehicle",
                spell = "afs_electrokinetic_recharge_vehicle",
                recipe = "practice_afs_electrokinetic_recharge_vehicle",
            },
        },
    },
    {
        trait = "AFS_PRECOG",
        teacher_id = "aftershock_exoplanet:esper_psionics.afs_precog_recipe_teacher",
        contemplate_id = "aftershock_exoplanet:esper_psionics.teach_afs_precog_contemplate_recipes",
        entries = {
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_precog_recipe_danger_sense",
                spell = "afs_precog_danger_sense",
                recipe = "practice_afs_precog_danger_sense",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_precog_recipe_damage_foresee",
                spell = "afs_precog_damage_foresee",
                recipe = "practice_afs_precog_damage_foresee",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_precog_recipe_ranged_enhance",
                spell = "afs_precog_ranged_enhance",
                recipe = "practice_afs_precog_ranged_enhance",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_precog_recipe_craft_bonus",
                spell = "afs_precog_craft_bonus",
                recipe = "practice_afs_precog_craft_bonus",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_precog_recipe_dodge_bonus",
                spell = "afs_precog_dodge_bonus",
                recipe = "practice_afs_precog_dodge_bonus",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_precog_recipe_melee_enhance",
                spell = "afs_precog_melee_enhance",
                recipe = "practice_afs_precog_melee_enhance",
            },
        },
    },
    {
        trait = "AFS_TELEKINETIC",
        teacher_id = "aftershock_exoplanet:esper_psionics.afs_telekinetic_recipe_teacher",
        contemplate_id = "aftershock_exoplanet:esper_psionics.teach_afs_telekinetic_contemplate_recipes",
        entries = {
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telekinetic_recipe_move_item",
                spell = "afs_telekinetic_move_item",
                recipe = "practice_afs_telekinetic_move_items",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telekinetic_recipe_move_creature",
                spell = "afs_telekinetic_move_creature",
                recipe = "practice_afs_telekinetic_move_creatures",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telekinetic_recipe_momentum",
                spell = "afs_telekinetic_momentum",
                recipe = "practice_afs_telekinetic_momentum",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telekinetic_recipe_wave_of_force",
                spell = "afs_telekinetic_wave",
                recipe = "practice_afs_telekinetic_wave",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telekinetic_recipe_mindhammer",
                spell = "afs_telekinetic_hammer",
                recipe = "practice_afs_telekinetic_hammer",
            },
        },
    },
    {
        trait = "AFS_TELEPATH",
        teacher_id = "aftershock_exoplanet:esper_psionics.afs_telepath_recipe_teacher",
        contemplate_id = "aftershock_exoplanet:esper_psionics.teach_afs_telepath_contemplate_recipes",
        entries = {
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telepath_recipe_shield",
                spell = "afs_telepathic_shield",
                recipe = "practice_afs_telepathic_shield",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telepath_recipe_suggestion",
                spell = "afs_telepathic_suggestion",
                recipe = "practice_afs_telepathic_suggestion",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telepath_recipe_mind_sense",
                spell = "afs_telepathic_mind_sense",
                recipe = "practice_afs_telepathic_mind_sense",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telepath_recipe_confusion",
                spell = "afs_telepathic_confusion",
                recipe = "practice_afs_telepathic_confusion",
            },
            {
                id = "aftershock_exoplanet:esper_psionics.check_gamebegin_afs_telepath_recipe_blast",
                spell = "afs_telepathic_blast",
                recipe = "practice_afs_telepathic_blast",
            },
        },
    },
}

for _, school in ipairs(SCHOOL_RECIPES) do
    local function has_school_trait(p)
        return H.has_trait(p.actor, school.trait)
    end

    for _, entry in ipairs(school.entries) do
        local function can_learn_recipe_entry(p)
            return has_school_trait(p) and H.spell_level(p.actor, entry.spell) >= 0
        end

        hooks.define {
            id = entry.id,
            kind = "action",
            params = { actor = "creature?" },
            when = can_learn_recipe_entry,
            run = function(p)
                if not can_learn_recipe_entry(p) then
                    return false
                end
                H.learn_recipe(p.actor, entry.recipe)
                return true
            end,
        }
    end

    hooks.define {
        id = school.contemplate_id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            for _, entry in ipairs(school.entries) do
                hooks.call(entry.id, { actor = p.actor })
            end
            return true
        end,
    }

    hooks.define {
        id = school.teacher_id,
        kind = "action",
        params = { actor = "creature?" },
        when = has_school_trait,
        run = function(p)
            if not has_school_trait(p) then
                return false
            end
            return hooks.call(school.contemplate_id, { actor = p.actor })
        end,
    }
end
