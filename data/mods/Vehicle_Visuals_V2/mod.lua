local ccb = require("ccb")

return ccb.ModDefinition {
    id = "vehicle_visuals_v2",
    name = ccb.content.text("Vehicle Visuals V2"),
    authors = { "gtax39" },
    description = ccb.content.text("纯俯视 64x64 模块化像素风载具贴图包（spec_version = 2），支持 4 通道类 PBR 漆面遮罩着色、8 邻域无缝拼接车顶、自发光车灯与驾驶舱透视切面细节。"),
    category = "graphical",
    dependencies = { "ccb" },
}
