# 设备通信模拟器与协议测试平台

2026 秋季《Qt 应用程序开发》课程设计题库第 39 题。项目以 Qt Widgets 桌面监控端为核心，使用独立虚拟设备进程、TCP NDJSON、SQLite、Qt Charts 和 Model/View 完成设备接入、遥测、心跳、控制命令、ACK、故障注入与异常检测。

## 功能

- 设备总览：在线状态、类型筛选、遥测字段、告警列表和统计卡片。
- 设备详情：实时数值、历史曲线、模式/开关/阈值命令、ACK 和故障注入。
- 通信日志：Model/View 表格、方向与状态筛选、原始报文查看、CSV 导出。
- 协议自检：8 项边界测试，展示每项输入证据或错误信息。
- 独立模拟器：支持多个设备、确定性遥测、延迟、周期丢包、非法 JSON 和断线。
- SQLite：设备、遥测、通信、命令和告警五张业务表，数据库工作在独立 `QThread`。
- 自动演示：启动三台模拟设备，注入异常，保存真实截图、日志和机器可读测试结论。

## 工程结构

```text
src/common/      协议信封、编解码与协议自检
src/simulator/   独立虚拟设备程序
src/server/      监控端、TCP 控制器、数据库工作器与 Model/View
tests/           Qt Test 协议单元测试
resources/       样式资源
docs/            选题、协议、架构、测试与 AI 使用记录
scripts/         构建、演示与发布打包脚本
research/        课程材料提取及报告模板蒸馏证据
evidence/        真实自动演示截图、日志和数据库
deliverables/    最终报告、Release 包及其他交付物
```

## 开发环境

- Windows 11
- Qt 6.11.2 MinGW 64-bit
- MinGW GCC 13.1.0
- CMake 3.21 及以上
- Ninja
- C++17

## 构建

Qt 6.11 的 `moc.exe` 无法在含中文的绝对输出路径中创建文件。脚本会在 `C:\qtlab_src_link` 创建目录联接，所有物理文件仍位于桌面项目目录。

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\scripts\build.ps1
```

产物位于 `build-qt-release/bin/`：

- `device_lab.exe`
- `device_simulator.exe`
- `protocol_tests.exe`

## 运行

开发环境运行：

```powershell
$env:PATH = "D:\QT\6.11.2\mingw_64\bin;$env:PATH"
.\build-qt-release\bin\device_lab.exe
```

启动后点击“启动三台演示设备”。Release 运行包需要从 `deliverables` 解压后直接运行 `device_lab.exe`。

## 自动验证

```powershell
.\scripts\run_demo.ps1 -Port 5067
```

输出目录包含：

- `screenshots/01_dashboard.png`
- `screenshots/02_communication_log.png`
- `screenshots/03_protocol_tests.png`
- `screenshots/04_device_detail.png`
- `screenshots/05_offline_alarm.png`
- `simulator-logs/*.log`
- `data/device_lab.db`
- `auto_demo_evidence.json`

`auto_demo_evidence.json` 中所有检查项为 `true` 时，表示三个模拟器进程、非法报文、序号缺口、命令 ACK、断线告警、SQLite 和协议自检均达到预期。

## 协议与测试

- [通信协议](docs/protocol.md)
- [系统架构](docs/architecture.md)
- [测试方案](docs/test-plan.md)
- [AI 使用记录](docs/ai-usage.md)
- [选题审阅](docs/topic-review.md)

## Git

仓库保留完整开发提交。使用以下命令查看：

```powershell
git log --oneline --decorate
```
