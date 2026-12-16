local ccb = require("ccb")
local content = ccb.content

local function add_start_locations(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.StartLocation(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_start_locations {
    {
        id = "sloc_wilderness_MA",
        name = ccb.content.text("Wilderness", { context = "start_name" }),
        calls = {
            { "terrain", "field" },
            { "terrain", "forest" },
            { "terrain", "forest_thick" },
            { "terrain", "forest_water" },
            { "city_size", 0, 16 },
            { "city_distance", 0, -1 },
            { "z_levels", 0, 0 },
            { "flag", "ALLOW_OUTSIDE" },
        },
    },
    {
        id = "sloc_road_MA",
        name = ccb.content.text("Road"),
        calls = {
            { "terrain", "road_nesw_manhole" },
            { "terrain", "road", { match = "type" } },
            { "city_size", 0, 16 },
            { "city_distance", 0, -1 },
            { "z_levels", 0, 0 },
            { "flag", "ALLOW_OUTSIDE" },
        },
    },
    {
        id = "sloc_house_MA",
        name = ccb.content.text("House"),
        calls = {
            { "terrain", "house_w_1" },
            { "terrain", "house_2story_basement" },
            { "terrain", "house_crack1" },
            { "terrain", "house_crack2" },
            { "terrain", "house_crack3" },
            { "terrain", "house_wooded" },
            { "terrain", "house_prepper" },
            { "terrain", "house_prepper2" },
            { "terrain", "house_fortified" },
            { "terrain", "duplex" },
            { "terrain", "house_duplex2" },
            { "terrain", "house_duplex3" },
            { "terrain", "house_duplex4" },
            { "terrain", "house_duplex5" },
            { "terrain", "house_duplex6" },
            { "terrain", "house_duplex7" },
            { "terrain", "house_duplex8" },
            { "terrain", "house_duplex9" },
            { "terrain", "house_duplex10" },
            { "terrain", "house_duplex11" },
            { "terrain", "house_w_2" },
            { "terrain", "house_w_3" },
            { "terrain", "house_w_4" },
            { "terrain", "house_w_5" },
            { "terrain", "house_w_6" },
            { "terrain", "house_01" },
            { "terrain", "house_02" },
            { "terrain", "house_03" },
            { "terrain", "house_04" },
            { "terrain", "house_05" },
            { "terrain", "house_06" },
            { "terrain", "house_07" },
            { "terrain", "house_08" },
            { "terrain", "house_09" },
            { "terrain", "house_10" },
            { "terrain", "house_11" },
            { "terrain", "house_12" },
            { "terrain", "house_13" },
            { "terrain", "house_14" },
            { "terrain", "house_15" },
            { "terrain", "house_16" },
            { "terrain", "house_17" },
            { "terrain", "house_18" },
            { "terrain", "house_19" },
            { "terrain", "house_20" },
            { "terrain", "house_21" },
            { "terrain", "house_22" },
            { "terrain", "house_23" },
            { "terrain", "house_24" },
            { "terrain", "house_25" },
            { "terrain", "house_26" },
            { "terrain", "house_27" },
            { "terrain", "house_28" },
            { "terrain", "house_29" },
            { "terrain", "house_30" },
            { "terrain", "house_31" },
            { "terrain", "house_32" },
            { "terrain", "house_garage" },
            { "terrain", "house_garage2" },
            { "terrain", "house_garage3" },
            { "terrain", "house_garage4" },
            { "terrain", "house_garage5" },
            { "terrain", "house_garage6" },
            { "terrain", "house_garage7" },
            { "terrain", "house_garage8" },
            { "terrain", "rural_house1" },
            { "terrain", "rural_house2" },
            { "terrain", "house_toolshed" },
            { "terrain", "house_suicide" },
            { "terrain", "house_quiverfull" },
            { "terrain", "house_rv" },
            { "terrain", "house_porch" },
            { "terrain", "house_patio" },
            { "terrain", "house_modern_1" },
            { "terrain", "house_library" },
            { "terrain", "house_detatched1" },
            { "terrain", "house_detatched2" },
            { "terrain", "house_detatched3" },
            { "terrain", "house_detatched4" },
            { "terrain", "house_detatched5" },
            { "terrain", "house_detatched6" },
            { "terrain", "house_detatched7" },
            { "terrain", "house_detatched8" },
            { "terrain", "house_detatched9" },
            { "terrain", "house_detatched10" },
            { "terrain", "house_dogs" },
            { "terrain", "house_gardener" },
            { "terrain", "house_inner_garden" },
            { "terrain", "house_vacant" },
            { "terrain", "house_vacant2" },
            { "city_size", 0, 16 },
            { "city_distance", 0, -1 },
            { "z_levels", -1, 1 },
            { "flag", "ALLOW_OUTSIDE" },
        },
    },
}
