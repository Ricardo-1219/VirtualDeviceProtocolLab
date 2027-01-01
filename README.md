# 设备通信模拟器与协议测试平台

本工程对应 2026 秋季《Qt 应用程序开发》课程设计题库第 39 题。项目由 Qt 桌面监控端、独立虚拟设备模拟器和协议单元测试组成，使用本地 TCP 与逐行 JSON 消息完成设备接入、遥测上报、心跳、控制命令、应答、故障注入和异常检测。

## 当前阶段

已建立协议编解码、字段校验和自动化自检模块。后续将接入独立模拟器、Qt Widgets 监控端、SQLite 持久化和 Release 打包。

## 开发环境

- Qt 6.11.2 MinGW 64-bit
- C++17
- CMake 3.21 及以上
- Ninja
- Windows 11

## 构建

```powershell
$env:PATH = "D:\QT\6.11.2\mingw_64\bin;D:\QT\Tools\mingw1310_64\bin;$env:PATH"
D:\QT\Tools\CMake_64\bin\cmake.exe -S . -B build -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_PREFIX_PATH=D:\QT\6.11.2\mingw_64
D:\QT\Tools\CMake_64\bin\cmake.exe --build build
ctest --test-dir build --output-on-failure
```
