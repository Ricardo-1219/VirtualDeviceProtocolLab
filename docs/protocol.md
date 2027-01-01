# 通信协议说明

## 1. 传输约定

- 传输层：本地 TCP，默认监听 `127.0.0.1:5050`。
- 应用层：UTF-8 编码的 NDJSON，每个 JSON 对象占一行，以 `\n` 分帧。
- 单行上限：65536 字节；连接接收缓冲区上限为 256 KiB。
- 首条消息：设备连接后必须先发送 `hello`，服务器接受后设备才可上报业务消息。
- `seq`：按 `msg_type` 独立递增，从 1 开始；服务器据此识别重复、乱序与遥测缺口。
- `timestamp`：Unix 毫秒时间戳。

## 2. 公共信封

| 字段 | 类型 | 必填 | 说明 |
|---|---|---:|---|
| `protocol_version` | string | 是 | 当前固定为 `1.0` |
| `device_id` | string | 是 | 2 至 32 位字母、数字、下划线或连字符 |
| `msg_type` | string | 是 | 消息类型 |
| `timestamp` | integer | 是 | Unix 毫秒时间戳，必须大于 0 |
| `seq` | integer | 是 | 当前消息类型的递增序号 |
| `payload` | object | 是 | 与消息类型对应的数据载荷 |

示例：

```json
{"protocol_version":"1.0","device_id":"env-01","msg_type":"telemetry","timestamp":1798798452314,"seq":1,"payload":{"temperature":23.9,"humidity":57.0,"co2":681,"battery":94.0,"power_w":9.5,"rssi":-48,"mode":"auto"}}
```

## 3. 消息类型

| 方向 | `msg_type` | 载荷字段 | 说明 |
|---|---|---|---|
| 设备→Qt | `hello` | `device_type`、`firmware`、`capabilities`、`interval_ms` | 设备登记与能力声明 |
| Qt→设备 | `hello` | `server`、`accepted`、`heartbeat_timeout_ms` | 握手接受 |
| 设备→Qt | `heartbeat` | `uptime_s`、`rssi` | 保活与信号质量 |
| 设备→Qt | `telemetry` | `temperature`、`humidity`、`co2`、`battery`、`power_w`、`rssi`、`mode` | 遥测样本 |
| 设备→Qt | `event` | `code`、`description` | 设备事件或告警 |
| Qt→设备 | `command` | `command`、`params` | 参数配置、控制或故障注入 |
| 设备→Qt | `ack` | `command_seq`、`command`、`success`、`detail` | 命令应答 |
| Qt→设备 | `error` | `code`、`detail` | 协议错误反馈 |

## 4. 命令与应答

控制命令的 `seq` 由 Qt 服务端生成，设备收到后把该值写入应答的 `command_seq`。服务端使用 `device_id + command_seq` 关联待处理任务，成功、失败和 3 秒超时都会形成同一条命令生命周期记录。

支持的业务命令：

| `command` | `params` | 预期应答 |
|---|---|---|
| `set_mode` | `{"mode":"auto"}` | `success=true`，`detail="mode=auto"` |
| `set_power` | `{"enabled":true}` | `success=true`，`detail="power=on"` |
| `set_threshold` | `{"value":800}` | `success=true`，`detail="threshold=800.0"` |

故障注入命令：

| 模式 | 参数 | 行为 |
|---|---|---|
| `drop_telemetry` | `count` | 保留序号但丢弃指定数量的遥测 |
| `delay_telemetry` | `count`、`delay_ms` | 将指定数量的遥测延迟发送 |
| `disconnect` | `delay_ms` | 先返回 ACK，再主动断开当前连接 |

## 5. 异常处理

- JSON 解析失败、缺字段、字段类型错误、未知消息类型、非法设备标识：记录 `invalid` 日志并向对端发送 `error`。
- 重复或乱序：当前 `seq` 不大于同类型已处理序号时拒绝业务处理，并产生 `DUPLICATE_OR_OUT_OF_ORDER` 告警。
- 遥测缺口：遥测序号跳变时按差值计算推断丢失条数，并产生 `SEQUENCE_GAP` 告警。
- 心跳超时：6 秒未收到心跳时把设备标记为离线，并产生 `HEARTBEAT_TIMEOUT` 告警；后续心跳到达后恢复在线。
- 断线：TCP 断开后立即改为离线并产生 `DEVICE_OFFLINE` 告警。
- 命令超时：3 秒内没有匹配 ACK 时结束待处理任务，并产生 `COMMAND_TIMEOUT` 告警。
