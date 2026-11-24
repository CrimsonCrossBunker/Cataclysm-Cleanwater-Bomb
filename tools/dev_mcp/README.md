# CCB AI Dev Bridge & Local MCP Server

用于 AI 辅助开发与实机调试的本地零依赖桥接层：**仅在显式传入 `--dev-bridge` 启动参数时开启，且仅绑定本机回环地址并校验随机 128-bit Token**；正常游玩和联机对局零开销、零影响。

## 1. 游戏端启动参数

- `--dev-bridge <host:port>`：开启本地 JSON-RPC 桥接（仅允许 `127.0.0.1`、`localhost`、`::1`；端口传 `0` 自动分配空闲端口）。
- `--dev-bridge-info <path>`：将实际绑定的 `host`、`port`、`token`、`pid` 写入 JSON（POSIX 下权限 `0600`）。
- `--dev-bridge-token <token>`：可选，显式指定认证 Token（未传时自动使用 `std::random_device` 生成 32 位十六进制随机串）。

## 2. MCP 客户端配置

本服务端仅依赖 Python 3 标准库（无需安装第三方 `mcp` 包）：

```json
{
  "mcpServers": {
    "ccb-dev": {
      "command": "python3",
      "args": ["tools/dev_mcp/server.py"]
    }
  }
}
```

命令行快速单次调试与全量实机冒烟示例：

```sh
python3 tools/dev_mcp/server.py --call ccb_launch --args '{"noverify": true}'
python3 tools/dev_mcp/smoke_e2e.py
```

## 3. 提供的 11 个 MCP 工具

- 进程管理：`ccb_launch`、`ccb_connect`、`ccb_stop`
- 状态观测：`ccb_status`、`ccb_snapshot`、`ccb_screen_text`、`ccb_drain_errors`
- 交互与热调试：`ccb_send_keys`、`ccb_eval_lua`、`ccb_reload_lua`、`ccb_debug_action`
