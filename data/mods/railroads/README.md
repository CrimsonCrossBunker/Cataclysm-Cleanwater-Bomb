# Railroads

Surface railroads, stations, bridges, level crossings, and motorized draisines are now
built into core data (`data/json/` and `data/mods/dda/`) and enabled by default in
procedural worlds (`place_railroads = true`, `place_railroads_before_roads = true`,
with `highways = "default"` preserved). North America atlas worlds (`atlas == true`)
keep procedural railroads and rail-connected station specials disabled, and instead
place mapped real-world rail lines from `data/raw/north_america_rail.transport`
(Natural Earth 1:10m North America Railroads, Public Domain) when `place_railroads`
is enabled.

This Mod is kept as a backwards-compatible no-op shim so existing saves and legacy
`--mods=railroads` invocations continue loading without duplicate content IDs.

地表铁路网、车站、铁路桥、平交道和机动轨道车已合入主数据并默认在原版随机世界生成
（保留 `highways = "default"`）；北美真实高程模式（`atlas == true`）仍禁用随机铁路与车站，
并在开启 `place_railroads` 时改用 `data/raw/north_america_rail.transport` 放置真实北美铁路网
（Natural Earth 1:10m 北美铁路数据，公共领域）。
本模组保留为空壳兼容层，确保旧存档与历史 `--mods=railroads` 参数可继续正常加载。
