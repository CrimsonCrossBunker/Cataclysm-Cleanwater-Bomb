local ccb = require("ccb")

do
    local item = ccb.content.Item { id = "test_duststorm", copy_from = "test_duststorm" }
    item:on_use("item_use_cause_early_dust_storm", ccb.content.text("Activate"), ccb.content.text("Touch the opening."))
    ccb.content.replace(item)
end
