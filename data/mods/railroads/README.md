# Railroads

Surface railroads, stations, bridges, level crossings, and motorized draisines are now
built into core data (`data/json/` and `data/mods/dda/`) and enabled by default in
procedural worlds (`place_railroads = true`, `place_railroads_before_roads = true`,
with `highways = "default"` preserved). North America atlas worlds (`atlas == true`)
are intentionally unaffected and do not generate procedural railroads or rail-connected
stations.

This Mod is kept as a backwards-compatible no-op shim so existing saves and legacy
`--mods=railroads` invocations continue loading without duplicate content IDs.

地表铁路网、车站、铁路桥、平交道和机动轨道车已合入主数据并默认在原版随机世界生成
（保留 `highways = "default"`）；北美真实高程模式（`atlas == true`）保持不变。
本模组保留为空壳兼容层，确保旧存档与历史 `--mods=railroads` 参数可继续正常加载。
