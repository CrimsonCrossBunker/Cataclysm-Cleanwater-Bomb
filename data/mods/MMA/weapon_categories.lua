local ccb = require("ccb")
local content = ccb.content

local weapon_categories = {
    { id = "HYLIAN_IMPROV_WEAPONS", name = ccb.content.text("HYLIAN IMPROVISED WEAPONS") },
    { id = "HYLIAN_MASTER_SWORD", name = ccb.content.text("THE MASTER SWORD") },
    { id = "EXEMPLAR_WEAPON_DESERT_WIND", name = ccb.content.text("Exemplar Weapon: Scimitars") },
    { id = "EXEMPLAR_WEAPON_DIAMOND_MIND", name = ccb.content.text("Exemplar Weapon: Rapiers") },
    { id = "EXEMPLAR_WEAPON_IRON_HEART", name = ccb.content.text("Exemplar Weapon: Katana") },
    { id = "EXEMPLAR_WEAPON_SETTING_SUN", name = ccb.content.text("Exemplar Weapon: Xiphe") },
    { id = "EXEMPLAR_WEAPON_STONE_DRAGON", name = ccb.content.text("Exemplar Weapon: Zweihänder") },
    { id = "EXEMPLAR_WEAPON_TIGER_CLAW", name = ccb.content.text("Exemplar Weapon: Kukri") },
}

for _, spec in ipairs(weapon_categories) do
    content.add(content.WeaponCategory(spec))
end
