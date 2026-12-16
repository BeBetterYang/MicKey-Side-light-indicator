# MicKey · 麦克风静音侧灯

按一下 <kbd>Insert</kbd>，麦克风静音，键盘侧灯亮红色。再按一下，麦克风恢复，侧灯熄灭。在 Windows 中切换静音，灯光也会跟着变。

**[下载 Windows x64 便携版](https://github.com/BeBetterYang/MicKey-Side-light-indicator/raw/refs/heads/main/downloads/MicKey-windows-x64.zip)** · [键盘兼容性](#键盘兼容性) · [从源码构建](#从源码构建)

MicKey 是一个原生 C++ 托盘程序。一个进程即可控制 AL75 Pro 和 FE75 Pro，图标和提示音都已内嵌，无需安装 .NET 或常驻键盘驱动。

| Windows 默认通信麦克风 | 托盘图标 | 键盘侧灯 |
| --- | --- | --- |
| 已静音 | 🔴 红色 | 红色常亮 |
| 已取消静音 | 🟢 绿色 | 熄灭 |
| 设备不可用 | 显示不可用提示 | 可能保留上一次状态 |

> MicKey 读取 Windows **默认通信录音设备**的静音标志，不录音。会议软件内部静音、耳机硬件静音或应用选用其他麦克风时，指示灯可能与通话状态不同。请同时核对应用里的麦克风状态。

## 快速开始

1. 确认键盘符合下方的型号和固件要求。如果运行着旧版 MicKey，先从系统托盘退出。
2. 解压下载的 ZIP，把 `MicScrollLockLed.exe` 放在固定目录并运行。程序启动时会同步当前静音状态。
3. 按 <kbd>Ctrl</kbd> + <kbd>Q</kbd> 或单按 <kbd>Insert</kbd>，观察托盘图标和侧灯。也可以双击托盘图标切换。
4. 右键托盘图标可以查看已识别的键盘、修改快捷键、开关声音提示、重新同步侧灯或启用开机自启动。

单按 <kbd>Insert</kbd> 也会传给当前应用，可能切换编辑器的插入或覆盖模式。声音提示只在通过 MicKey 主动切换时播放。正常退出时，程序会尝试关闭指示灯，并保持麦克风当前状态。

## 键盘兼容性

| 键盘 | 接口与固件要求 | 验证情况 |
| --- | --- | --- |
| AL75 Pro | USB 有线，`3151:4015`，硬件 ID `1876`，固件 `V102` | 已在修改版 V102 实机验证静音、亮红灯、取消静音和熄灯，支持写后读回 |
| FE75 Pro | `258A:00FC`，厂商页 `FF00`，6 字节 Feature 报告，需支持独立灯条指令的定制 `1.06` 固件 | 已通过原生版协议模拟测试，尚未用该版本实机验证。设备接口不提供固件版本和灯态读回 |

两种型号可以各接一把，共用同一套静音通知。若同一型号出现多个匹配接口，程序会跳过该型号以避免误写。双键盘同时连接的场景尚未实机验证。

**关于 AL75 主背光短闪**　原厂 V102 在保存侧灯设置时可能短暂关闭按键背光。测试使用的修改版取消了侧灯命令单独触发的保存操作，两者显示的版本号相同。使用修改版时，单独修改的侧灯设置可能在断电后丢失，可通过托盘重新同步。仓库只提供 Windows 应用，不含固件和刷写工具。

## 从旧版迁移

- 旧版和新版共用单实例锁，以及 `%LOCALAPPDATA%\MicScrollLockLed\settings.json` 中的快捷键和声音选项。通常无需复制配置。
- 如果更换了程序目录，请从新版托盘菜单重新启用开机自启动。
- 旧配置中的 `PollMilliseconds` 在原生版中不参与调度。FE75 旧版每 10 秒补发一次灯光命令的行为也已取消。

## 同步与资源占用

MicKey 使用 Windows Core Audio 回调监听静音和默认设备变化。相同状态会被过滤，连续变化会在 35 毫秒内合并。两个键盘共用一个灯光工作线程。正常空闲时，程序等待系统事件，没有麦克风轮询或 USB 灯光刷新任务。

| 触发条件 | 程序行为 |
| --- | --- |
| 键盘插拔或电脑唤醒 | 等待 600 毫秒后重新识别并同步 |
| 系统暂时无法读取麦克风 | 每 5 秒尝试恢复，成功后停止 |
| AL75 需要改变灯光 | 先查询再写入，800 毫秒后读回验证，必要时再等 500 毫秒复查 |

在一台接入 AL75 Pro 的 Windows x64 电脑上，空闲采样 30 秒，专用工作集约 **1.46 MiB**，总工作集约 **9.82 MiB**，进程累计 CPU 时间在计时精度内未增加。实际占用会随系统、驱动和操作而变化。

## 常见问题

**托盘图标变了，侧灯没变。** 先看托盘菜单顶部是否识别到键盘。确认型号、固件和连接方式，退出占用键盘的驱动或升级助手，再点「重新同步侧灯」。

**FE75 无线唤醒后灯光没跟上。** 接收器可能始终在线，Windows 因此没有发出设备插拔通知。点「重新同步侧灯」即可手动触发同步。

**会议软件里已经静音，托盘仍显示绿色。** 检查会议软件选用的输入设备是否为 Windows 默认通信设备，以及软件是否把静音状态同步到了 Windows。

## 从源码构建

已验证的构建环境为 Windows x64、PowerShell 和 Zig 0.14.1。构建脚本会编译 Win32 资源和 C++17 源码，运行自检并输出可执行文件的 SHA-256。

```powershell
git clone https://github.com/BeBetterYang/MicKey-Side-light-indicator.git
Set-Location MicKey-Side-light-indicator
.\build.ps1 -Zig 'C:\path\to\zig.exe'
```

如果 Zig 已加入 PATH，直接运行 `.\build.ps1` 即可。生成的 `MicScrollLockLed.exe` 可以单独使用。

| 诊断参数 | 用途 |
| --- | --- |
| `--self-test` | 用模拟设备验证两套灯光协议、状态去重、错误处理、配置解析和内嵌资源，不操作实机 |
| `--probe` | 读取麦克风状态和 AL75 设备信息，枚举 FE75 接口，不设置灯光 |
| `--idle-test` | 启动托盘约 40 秒后退出，期间正常同步灯光。请先退出常驻实例 |

入口和托盘逻辑见 [main.cpp](main.cpp)，音频监听见 [audio.h](audio.h)，两种键盘的 HID 协议见 [lights.h](lights.h)，测试见 [checks.h](checks.h)。

<details>
<summary>校验下载文件</summary>

```powershell
Get-FileHash .\MicKey-windows-x64.zip -Algorithm SHA256
Get-FileHash .\MicScrollLockLed.exe -Algorithm SHA256
```

| 文件 | SHA-256 |
| --- | --- |
| `MicKey-windows-x64.zip` | `66C41F9FADDEAF24D690C355586F7B5A6F12CB639B25258CC8ED763BDB56496B` |
| `MicScrollLockLed.exe` | `1BA7BBE3C709C665667ED2316A25A77BCD4871914EEE25C27EFF9A11D35B6E26` |

</details>
