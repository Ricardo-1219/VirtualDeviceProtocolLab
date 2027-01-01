# 系统架构说明

## 1. 进程与运行边界

系统由两个可执行程序组成：

- `device_lab.exe`：Qt Widgets 桌面监控端，监听 TCP、解析消息、展示状态并保存历史。
- `device_simulator.exe`：独立虚拟设备进程，通过 TCP 与监控端交互。

监控端可以启动多个模拟器进程。模拟器不链接监控端的界面代码，也不直接修改 Qt 控件；所有设备状态变化均来自真实 Socket 收包与协议解析。

## 2. 分层结构

| 层 | 关键类 | 职责 |
|---|---|---|
| 展示层 | `MainWindow`、Qt Charts | 四个功能页面、筛选、状态反馈、曲线、日志原文 |
| Model/View 层 | `DeviceTableModel`、`CommunicationLogModel`、`AlarmTableModel`、两个代理模型 | 设备表、通信表、告警表的数据组织和筛选排序 |
| 业务控制层 | `AppController` | 握手、会话表、序号检测、心跳、命令任务、ACK 与告警 |
| 协议层 | `ProtocolCodec`、`ProtocolMessage`、`ProtocolSelfTest` | 信封校验、消息构造、解析和边界自检 |
| 持久化层 | `DatabaseWorker` | 独立线程中的 SQLite 建表、写入、历史查询和统计 |
| 设备模拟层 | `VirtualDevice`、`SimulatorLauncher` | 数据生成、延迟/丢包/断线故障、进程生命周期 |

## 3. 关键数据流

### 3.1 遥测上报

1. `VirtualDevice::sendTelemetry()` 生成带公共信封的 `telemetry` 消息。
2. `QTcpSocket` 将 NDJSON 写入本地 TCP。
3. `AppController::onReadyRead()` 按换行分帧并调用 `ProtocolCodec::parseLine()`。
4. 控制器执行序号、设备标识和方向检查，更新内存中的 `DeviceState`。
5. `deviceChanged` 更新设备表；`telemetryReceived` 更新详情曲线并排队写入 SQLite。
6. `communicationLogged` 同时进入界面日志模型和持久化队列。

### 3.2 命令与应答

1. 详情页按钮调用 `AppController::sendCommand()`。
2. 服务端生成 `command_seq`，把待处理任务存入 `m_pendingCommands` 并发送 `command`。
3. `VirtualDevice::processCommand()` 执行后发送带 `command_seq` 的 `ack`。
4. 控制器按 `device_id + command_seq` 找到任务并发出 `commandResolved`。
5. 界面显示成功或失败反馈，SQLite 更新命令状态。

### 3.3 故障注入

监控端通过标准的 `inject_fault` 命令控制模拟器。丢包模式下模拟器保留并推进遥测序号，但跳过实际发送，监控端因此可以通过序号跳变推断丢失数量。断线模式先返回 ACK，再关闭 Socket，从而分别验证命令应答链路和离线告警链路。

## 4. 线程职责

| 线程 | 职责 | 线程间通信 |
|---|---|---|
| Qt 主线程 | 界面、事件循环、TCP Socket 非阻塞收发、Model 更新 | 信号与槽 |
| `QThread` 数据库线程 | SQLite 连接、建表、批量写入、历史查询 | 队列连接传递值类型 |
| 独立模拟器进程 | 数据生成、心跳、命令执行、故障行为 | 本地 TCP / NDJSON |

数据库连接始终在数据库线程中创建、使用和关闭，避免跨线程共享 `QSqlDatabase`。

## 5. SQLite 数据模型

| 表 | 关键字段 | 用途 |
|---|---|---|
| `devices` | `device_id`、`online`、传感器值、`last_seen_ms` | 设备状态快照 |
| `telemetry` | `device_id`、`timestamp_ms`、`seq`、温度、湿度、CO₂、电量、功率 | 遥测历史与曲线 |
| `communications` | `timestamp_ms`、`direction`、`msg_type`、`status`、`summary`、`raw` | 通信审计 |
| `commands` | `device_id`、`seq`、`command`、`params_json`、`status`、`detail` | 命令生命周期 |
| `alarms` | `device_id`、`severity`、`code`、`message` | 异常事件 |

`telemetry(device_id, timestamp_ms)`、`communications(timestamp_ms)` 和 `alarms(timestamp_ms)` 建有索引。
