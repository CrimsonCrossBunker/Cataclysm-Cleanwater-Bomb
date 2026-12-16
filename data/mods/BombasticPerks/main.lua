require("region_settings")

require("dimensions")

require("morale_types")

require("flags")

require("snippets")

require("conditional_enchantments")

require("effect_enchantments")
require("perk_effects")

require("mutation_enchantments")

require("inline_enchantment_conditions")

require("inline_enchantment_values")

require("environment_enchantments")

require("inline_special_vision")

require("body_enchantments")

require("contextual_enchantments")

require("power_enchantments")

require("iron_arm_enchantment")

require("item_enchantments")

require("xp_progression")

require("craft_recipes")

require("second_wind")
require("mutation_abilities")
require("metamagic_casting")

require("terrain_transforms")

require("consumable_effects")
require("jmath")
require("logic.perk_progression")
require("logic.perk_closetland")
require("logic.perk_combat_passive")
require("logic.perk_combat_active")
require("logic.events")
require("logic.perk_activations")
require("logic.items")
require("dialogue.perk_menu")
require("migrations.task_handlers")

if require("ccb").content.is_mod_active("defense_mode") then
    require("mod_interactions.defense_mode.runtime_interaction")
end
