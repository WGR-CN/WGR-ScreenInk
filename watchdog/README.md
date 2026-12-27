# LumaInkGuard（LumaInk 守护进程）

`LumaInkGuard.exe` 是 LumaInk 的独立守护进程（纯 Win32，无 Qt 依赖），由旧 WGRGuard 更名演进。

## 行为

- LumaInk 正常启动后自动拉起 `LumaInkGuard.exe`，并传入当前 LumaInk 的 PID 与路径。
- 只有用户在**托盘右键菜单**点击“退出 LumaInk”时，LumaInk 才会通过命名事件
  `Local\LumaInk.GracefulExit.<pid>` 通知守护正常退出；守护收到后同步退出，不再重启。
- 托盘右键“重启 LumaInk”会写入 `Local\LumaInk.Restart.<pid>`；守护保持同一进程，
  约 0.25 秒后拉起同目录 `LumaInk.exe --guard-restart`（跳过“重大更新”弹窗）并继续监控。
- 其余任何结束方式（崩溃、任务管理器结束、外部终止等）都会被视为非正常关闭，
  守护约 0.5 秒后重新拉起同目录下的 `LumaInk.exe`；
  若 LumaInk 启动后 3 秒内又退出，则按 1→2→4→5 秒退避，避免异常循环时高频重启。
- 检测到 Windows 关机/注销（`WM_QUERYENDSESSION` / `WM_ENDSESSION`）时不抢着重启，避免阻止系统关机。
- 单实例：`Local\LumaInkGuard_SingleInstance_v1` 互斥量保证同一会话只有一个守护进程。
- 日志：LumaInk 同目录 `lumaink-guard.log`。

## 构建

```powershell
powershell -ExecutionPolicy Bypass -File watchdog\build_watchdog.ps1
```

输出：`bin-m3\LumaInkGuard.exe`。

## 手动维护

停止守护但保留 LumaInk 运行（用于升级部署）：

```powershell
LumaInkGuard.exe --stop
```