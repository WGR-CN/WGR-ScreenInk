# WGRGuard（WGR 守护进程）

`WGRGuard.exe` 是 WGR-ScreenInk 的独立守护进程（纯 Win32，无 Qt 依赖）。

## 行为

- WGR 正常启动后自动拉起 `WGRGuard.exe`，并传入当前 WGR 的 PID 与路径。
- 只有用户在**托盘右键菜单**点击“退出 WGR”时，WGR 才会通过命名事件
  `Local\WGR.GracefulExit.<pid>` 通知守护正常退出；守护收到后同步退出，不再重启。
- 其余任何结束方式（崩溃、任务管理器结束、外部终止等）都会被视为非正常关闭，
  守护约 0.5 秒后重新拉起同目录下的 `WGR.exe`（带 `--guard-restart`，跳过“重大更新”弹窗）；
  若 WGR 启动后 3 秒内又退出，则按 1→2→4→5 秒退避，避免异常循环时高频重启。
- 检测到 Windows 关机/注销（`WM_QUERYENDSESSION` / `WM_ENDSESSION`）时不抢着重启，避免阻止系统关机。
- 单实例：`Local\WGRGuard_SingleInstance_v1` 互斥量保证同一会话只有一个守护进程。
- 日志：WGR 同目录 `wgr-guard.log`。

## 构建

```powershell
powershell -ExecutionPolicy Bypass -File watchdog\build_watchdog.ps1
```

输出：`bin-m3\WGRGuard.exe`。

## 手动维护

停止守护但保留 WGR 运行（用于升级部署）：

```powershell
WGRGuard.exe --stop
```