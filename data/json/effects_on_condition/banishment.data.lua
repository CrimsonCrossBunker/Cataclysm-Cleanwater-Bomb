local ccb = require("ccb")

-- NO_I18N
-- NO_I18N
ccb.content.define_spell {
    id = "SPELL_BANISH_SELF",
    name = ccb.content.text_without_extraction("SPELL_BANISH_SELF"),
    description = ccb.content.text_without_extraction("SPELL_BANISH_SELF"),
    valid_targets = { "ground", "self" },
    base_casting_time = 0,
    min_damage = 9999,
    max_damage = 9999,
    shape = "blast",
    effect = "banishment",
}
