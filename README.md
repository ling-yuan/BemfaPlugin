# 巴法云远程控制插件

本插件通过巴法云 TCP 接收命令，断线后自动重新连接并订阅。连接状态可显示在 TrafficMonitor 的任务栏窗口中。

## 安装和设置

1. 将与 TrafficMonitor 架构一致的 `BemfaPlugin.dll` 放到 TrafficMonitor 程序目录下的 `plugins` 目录，然后启动或重启 TrafficMonitor。
2. 在 TrafficMonitor 的插件管理中选中「巴法云远程控制」，打开插件设置。
3. 输入 `BEMFA_UID` 和两个设备各自的 Topic。设置窗口会遮盖 UID。留空 UID 会停用连接；留空某个 Topic 会停用该设备。
4. 在 TrafficMonitor 任务栏窗口右键选择「显示设置」，勾选「巴法云连接状态」。任务栏只显示图标：暂停表示未启用，时钟表示连接中，向下箭头表示等待订阅，勾号表示在线，叉号表示订阅失败，循环箭头表示重连中。悬停可查看文字说明。

设置保存到 TrafficMonitor 指定的插件配置目录下的 `BemfaPlugin.ini`。其中的 UID 不加密，请勿共享该文件。

| 设备 | 默认 Topic | 命令 |
| --- | --- | --- |
| 电脑 | `computer009` | `on#1` 调高音量 10 个百分点；`on#2` 调低音量 10 个百分点；`on#50` 请求关机 |
| 落雪音乐 | `lxmusic009` | `on#1` 播放；`on#2` 暂停；`on#3` 下一首；`on#4` 上一首 |

关机请求会在 10 秒后显示确认窗口。可以立即关机或取消。若 30 秒内不操作，电脑会自动关机。请只把电脑 Topic 提供给可信的控制端。

落雪音乐需要启用「开放 API 服务」，端口使用 `23330`。

## 目录结构

- [src/trafficmonitor](src/trafficmonitor)：插件入口、设置交互和配置文件。
- [src/bemfa](src/bemfa)：TCP 连接、心跳、分帧和命令路由。
- [src/localdevice/computer](src/localdevice/computer)：电脑音量和关机控制。
- [src/localdevice/lxmusic](src/localdevice/lxmusic)：落雪音乐播放控制。
- [src/ui](src/ui)：设置和关机确认窗口资源。
- [tests](tests)：协议测试和 DLL 设置测试。

## 构建和测试

使用 Visual Studio 2022 的 C++ 桌面工具链、Windows SDK 和 CMake：

```powershell
cmake -S . -B build/x64 -G "Visual Studio 17 2022" -A x64
cmake --build build/x64 --config Release
ctest --test-dir build/x64 -C Release --output-on-failure
```

32 位构建将 `x64` 换为 `Win32`。DLL 位于相应构建目录的 `Release` 子目录。CMake 默认获取并校验固定版本的官方 SDK 头文件；离线构建可用 `-DTRAFFICMONITOR_SDK_DIR=<目录>` 指定已有头文件。