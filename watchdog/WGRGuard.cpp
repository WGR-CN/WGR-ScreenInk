// WGRGuard - WGR-ScreenInk 独立守护进程
// 仅当 WGR 退出前收到托盘右键菜单“退出 WGR”发出的正常退出事件时才退出；
// 其余任何退出（崩溃、任务管理器结束、外部终止等）都会自动重新拉起 WGR。
// 系统关机/注销（WM_QUERYENDSESSION / WM_ENDSESSION）时不抢着重启，避免阻挡关机。
// 许可证：GPL-3.0-or-later

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cwchar>

namespace {

const wchar_t *kMutexName = L"Local\\WGRGuard_SingleInstance_v1";
const wchar_t *kStopEventName = L"Local\\WGRGuard_Stop_v1";

std::wstring g_logPath;
volatile LONG g_shuttingDown = 0;
volatile LONG g_stopRequested = 0;

std::wstring exeDir()
{
    wchar_t buf[MAX_PATH * 4] = {0};
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])) - 1);
    std::wstring p(buf, n);
    const size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring(L".") : p.substr(0, slash);
}

std::wstring joinPath(const std::wstring &dir, const wchar_t *leaf)
{
    if (dir.empty()) return std::wstring(leaf);
    const wchar_t last = dir[dir.size() - 1];
    if (last == L'\\' || last == L'/') return dir + leaf;
    return dir + L"\\" + leaf;
}

void logLine(const wchar_t *fmt, ...)
{
    if (g_logPath.empty()) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t body[2048] = {0};
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(body, _countof(body), _TRUNCATE, fmt, ap);
    va_end(ap);

    wchar_t line[2300] = {0};
    _snwprintf_s(line, _countof(line), _TRUNCATE,
                 L"%04d-%02d-%02d %02d:%02d:%02d.%03d  %ls\r\n",
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                 st.wMilliseconds, body);

    const int bytes = WideCharToMultiByte(CP_UTF8, 0, line, -1, nullptr, 0, nullptr, nullptr);
    if (bytes <= 1) return;
    std::string utf8(static_cast<size_t>(bytes - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, line, -1, &utf8[0], bytes, nullptr, nullptr);

    HANDLE h = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(h, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
    CloseHandle(h);
}

std::wstring gracefulEventName(DWORD pid)
{
    wchar_t buf[96] = {0};
    _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"Local\\WGR.GracefulExit.%lu", pid);
    return std::wstring(buf);
}

HANDLE openGracefulEvent(DWORD pid, HANDLE process)
{
    const std::wstring name = gracefulEventName(pid);
    for (int i = 0; i < 200; ++i) {
        HANDLE h = OpenEventW(SYNCHRONIZE, FALSE, name.c_str());
        if (h) return h;
        if (process && WaitForSingleObject(process, 0) == WAIT_OBJECT_0) return nullptr;
        Sleep(50);
    }
    return nullptr;
}

LRESULT CALLBACK shutdownWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_QUERYENDSESSION) {
        InterlockedExchange(&g_shuttingDown, 1);
        return TRUE;
    }
    if (msg == WM_ENDSESSION) {
        if (wp) InterlockedExchange(&g_shuttingDown, 1);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HWND createShutdownWindow(HINSTANCE inst)
{
    WNDCLASSW wc = {};
    wc.lpfnWndProc = shutdownWndProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"WGRGuardShutdownWindow";
    RegisterClassW(&wc);
    return CreateWindowExW(0, wc.lpszClassName, L"WGRGuard", WS_POPUP,
                           0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
}

void pumpMessages()
{
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

bool launchWgr(const std::wstring &wgrPath, const std::wstring &workDir,
               DWORD &pidOut, HANDLE &procOut, DWORD &errOut)
{
    pidOut = 0;
    procOut = nullptr;
    errOut = 0;
    if (GetFileAttributesW(wgrPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        errOut = ERROR_FILE_NOT_FOUND;
        return false;
    }
    std::wstring cmd = L"\"" + wgrPath + L"\" --guard-restart";
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    const BOOL ok = CreateProcessW(wgrPath.c_str(), cmdBuf.data(), nullptr, nullptr,
                                   FALSE, 0, nullptr, workDir.c_str(), &si, &pi);
    if (!ok) {
        errOut = GetLastError();
        return false;
    }
    pidOut = pi.dwProcessId;
    procOut = pi.hProcess;
    CloseHandle(pi.hThread);
    return true;
}

bool interruptibleSleep(DWORD ms, HANDLE stopEvent)
{
    const ULONGLONG end = GetTickCount64() + ms;
    while (GetTickCount64() < end) {
        pumpMessages();
        if (InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) return false;
        if (stopEvent && WaitForSingleObject(stopEvent, 0) == WAIT_OBJECT_0) {
            InterlockedExchange(&g_stopRequested, 1);
            return false;
        }
        Sleep(40);
    }
    return true;
}

enum class ExitKind { Abnormal, Graceful, Stopped, Shutdown };

ExitKind monitorProcess(HANDLE process, HANDLE gracefulEvent, HANDLE stopEvent, DWORD &exitCode)
{
    HANDLE waits[3] = {process, stopEvent, gracefulEvent};
    DWORD count = gracefulEvent ? 3 : 2;
    for (;;) {
        pumpMessages();
        if (InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) {
            exitCode = 0;
            return ExitKind::Shutdown;
        }
        const DWORD r = WaitForMultipleObjects(count, waits, FALSE, 200);
        if (r == WAIT_OBJECT_0) {
            GetExitCodeProcess(process, &exitCode);
            pumpMessages();
            if (gracefulEvent && WaitForSingleObject(gracefulEvent, 0) == WAIT_OBJECT_0)
                return ExitKind::Graceful;
            if (InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0)
                return ExitKind::Shutdown;
            return ExitKind::Abnormal;
        }
        if (r == WAIT_OBJECT_0 + 1) {
            GetExitCodeProcess(process, &exitCode);
            InterlockedExchange(&g_stopRequested, 1);
            return ExitKind::Stopped;
        }
        if (gracefulEvent && r == WAIT_OBJECT_0 + 2) {
            WaitForSingleObject(process, 5000);
            GetExitCodeProcess(process, &exitCode);
            return ExitKind::Graceful;
        }
        if (r == WAIT_TIMEOUT) continue;
        if (r == WAIT_FAILED) {
            GetExitCodeProcess(process, &exitCode);
            return ExitKind::Abnormal;
        }
    }
}

std::wstring lowerArg(const wchar_t *s)
{
    std::wstring out = s ? s : L"";
    for (wchar_t &c : out) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return out;
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int)
{
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;

    bool stopMode = false;
    DWORD initialPid = 0;
    std::wstring wgrPath;

    for (int i = 1; i < argc; ++i) {
        const std::wstring a = lowerArg(argv[i]);
        if (a == L"--stop") {
            stopMode = true;
        } else if (a == L"--pid" && i + 1 < argc) {
            initialPid = static_cast<DWORD>(wcstoul(argv[++i], nullptr, 10));
        } else if (a == L"--path" && i + 1 < argc) {
            wgrPath = argv[++i];
        } else if (a == L"--log" && i + 1 < argc) {
            g_logPath = argv[++i];
        }
    }
    LocalFree(argv);

    const std::wstring dir = exeDir();
    if (wgrPath.empty()) wgrPath = joinPath(dir, L"WGR.exe");
    if (g_logPath.empty()) g_logPath = joinPath(dir, L"wgr-guard.log");

    if (stopMode) {
        HANDLE hStop = OpenEventW(EVENT_MODIFY_STATE, FALSE, kStopEventName);
        if (hStop) {
            SetEvent(hStop);
            CloseHandle(hStop);
        }
        return 0;
    }

    if (initialPid == 0) {
        logLine(L"invalid args: --pid is required");
        return 2;
    }

    // 单实例：如果已有守护在运行，先短暂等待其可能正在正常收尾退出；
    // 若等待后仍在运行则本进程直接退出，避免重复守护。
    HANDLE mutex = nullptr;
    for (int i = 0; i < 20; ++i) {
        mutex = CreateMutexW(nullptr, FALSE, kMutexName);
        if (mutex && GetLastError() != ERROR_ALREADY_EXISTS) break;
        if (mutex) {
            CloseHandle(mutex);
            mutex = nullptr;
        }
        Sleep(200);
    }
    if (!mutex) {
        logLine(L"another guard active; duplicate exit");
        return 0;
    }

    std::wstring workDir = dir;
    const size_t slash = wgrPath.find_last_of(L"\\/");
    if (slash != std::wstring::npos) workDir = wgrPath.substr(0, slash);

    HANDLE stopEvent = CreateEventW(nullptr, FALSE, FALSE, kStopEventName);
    HWND hidden = createShutdownWindow(inst);
    pumpMessages();

    logLine(L"guard start pid=%lu wgr=%ls log=%ls", GetCurrentProcessId(), wgrPath.c_str(), g_logPath.c_str());

    HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, initialPid);
    DWORD pid = initialPid;
    if (process) {
        logLine(L"monitoring WGR pid=%lu", pid);
    } else {
        logLine(L"WGR pid=%lu not running at attach (err=%lu); treating as abnormal", initialPid, GetLastError());
    }

    DWORD exitCode = 0;
    DWORD restartDelay = 500;
    ULONGLONG startTick = GetTickCount64();

    for (;;) {
        HANDLE graceful = nullptr;
        if (process) {
            graceful = openGracefulEvent(pid, process);
            if (!graceful) logLine(L"graceful event not found yet for pid=%lu; will treat exit as abnormal unless created later", pid);
            ExitKind kind = monitorProcess(process, graceful, stopEvent, exitCode);
            if (graceful) CloseHandle(graceful);
            CloseHandle(process);
            process = nullptr;

            if (kind == ExitKind::Graceful) {
                logLine(L"graceful exit via tray menu pid=%lu code=%lu -> guard stop", pid, exitCode);
                break;
            }
            if (kind == ExitKind::Stopped) {
                logLine(L"maintenance stop -> guard exiting (WGR pid=%lu left running)", pid);
                break;
            }
            if (kind == ExitKind::Shutdown) {
                logLine(L"system shutdown/logoff detected -> not restarting WGR (pid=%lu)", pid);
                break;
            }
            const ULONGLONG lived = GetTickCount64() - startTick;
            if (lived < 3000) restartDelay = restartDelay < 5000 ? restartDelay * 2 : 5000;
            else restartDelay = 500;
            logLine(L"abnormal exit pid=%lu code=%lu -> restarting WGR in %lu ms", pid, exitCode, restartDelay);
        }

        if (!interruptibleSleep(restartDelay, stopEvent)) {
            if (InterlockedCompareExchange(&g_stopRequested, 0, 0) != 0)
                logLine(L"maintenance stop -> guard exiting before restart");
            else
                logLine(L"system shutdown/logoff detected -> guard exiting");
            break;
        }

        DWORD newPid = 0;
        HANDLE newProc = nullptr;
        DWORD err = 0;
        if (!launchWgr(wgrPath, workDir, newPid, newProc, err)) {
            logLine(L"restart WGR failed err=%lu path=%ls -> retry", err, wgrPath.c_str());
            if (!interruptibleSleep(1500, stopEvent)) break;
            continue;
        }
        pid = newPid;
        process = newProc;
        startTick = GetTickCount64();
        restartDelay = 500;
        logLine(L"restarted WGR newPid=%lu", pid);
    }

    if (stopEvent) CloseHandle(stopEvent);
    if (hidden) DestroyWindow(hidden);
    CloseHandle(mutex);
    return 0;
}