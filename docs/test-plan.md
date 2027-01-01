# 测试方案与判定依据

## 1. 自动化协议测试

`protocol_tests.exe` 链接 `protocol_core`，执行以下检查：

| 编号 | 输入或条件 | 预期结果 |
|---|---|---|
| ST01 | 完整合法心跳 JSON | 解析成功并保留 `device_id`、`seq` |
| ST02 | 不完整 JSON | 解析失败，错误信息指出 JSON 问题 |
| ST03 | 缺失 `timestamp` | 拒绝并指出缺失字段 |
| ST04 | 单字符 `device_id` | 拒绝非法设备标识 |
| ST05 | `set_mode` 命令编码后回读 | `command` 与 `seq=42` 保持一致 |
| ST06 | 命令 ACK | `command_seq=42` 且 `success=true` |
| ST07 | 超过 64 KiB 的消息 | 拒绝超长消息 |
| ST08 | 未知 `msg_type` | 拒绝未知类型 |

运行命令：

```powershell
ctest --test-dir build-qt-release --output-on-failure
```

判定标准：全部 8 个协议自检和 2 个额外单元测试通过。

## 2. 真实进程集成演示

自动演示由 `device_lab.exe --auto-demo` 执行，过程不向界面控件写随机数：

1. 监控端监听 TCP 端口。
2. 启动 `env-01`、`plug-02`、`gateway-03` 三个独立 `device_simulator.exe` 进程。
3. `gateway-03` 在握手后注入一条非法 JSON。
4. `plug-02` 按配置周期性跳过遥测发送，以形成可推断的序号缺口。
5. 向 `env-01` 下发 `set_mode=auto` 并等待 ACK。
6. 向 `gateway-03` 下发断开故障，验证 ACK 后连接的离线告警。
7. 检查通信记录、告警、SQLite 行数、8 项协议自检和截图文件。

最终机器可读结果保存在 `evidence/final-run/auto_demo_evidence.json`。只有 `all_checks_passed=true` 才视为通过。

## 3. 人工可重复观察点

- 设备总览初始在线数为 `3 / 3`。
- 通信日志中能看到 `RX telemetry`、`TX command`、`RX ack`、`invalid` 与 `gap`。
- 详情页中命令反馈显示 `ACK 成功`，并保存 `seq` 与 `command_seq`。
- 断开后设备状态变为红色“离线”，异常与事件区域出现 `DEVICE_OFFLINE`。
- SQLite 文件包含 `devices`、`telemetry`、`communications`、`commands`、`alarms` 五张业务表。
