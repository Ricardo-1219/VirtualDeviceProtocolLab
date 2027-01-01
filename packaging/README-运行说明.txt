设备通信模拟器与协议测试平台
Qt 课程设计第 39 题

运行环境
--------
Windows 10/11 64 位。
压缩包内已包含 Qt 运行库、Qt SQLite 驱动和 MinGW 运行依赖，不需要安装 Qt。

启动
----
1. 解压整个目录，不要只复制 device_lab.exe。
2. 双击 device_lab.exe。
3. 默认监听 127.0.0.1:5050。
4. 点击右上角“启动三台演示设备”，等待 2 至 3 秒。

主要验证
--------
- 三个模拟器分别以独立 device_simulator.exe 进程运行。
- gateway-03 会发送一条非法 JSON。
- plug-02 会周期性跳过遥测，形成序号缺口。
- 在设备总览双击 env-01，下发“模式配置”并观察 ACK。
- 在详情页点击“模拟设备断线”，观察离线状态和 DEVICE_OFFLINE 事件。
- 通信日志支持筛选、查看原始 NDJSON 和导出 CSV。
- 协议自检页面显示 8 项边界测试。

数据位置
--------
程序首次运行后在程序目录的 data 子目录创建 device_lab.db，
并在 data\simulator_logs 保存由程序启动的模拟器日志。

端口冲突
--------
若 5050 被占用，可在 PowerShell 中执行：

device_lab.exe --port 5065

命令行参数
----------
device_lab.exe --help
