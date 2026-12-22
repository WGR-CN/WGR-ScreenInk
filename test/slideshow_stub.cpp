// WGR 测试辅助：模拟 PowerPoint 放映窗口（顶层窗口类名 "screen class"）
// 仅用于验证 WGR 的放映模式检测与“退出放映”按钮，不属于发布内容。
// Esc 或 60 秒后自动退出。
#define UNICODE
#define _UNICODE
#include <windows.h>

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { PostQuitMessage(0); return 0; }
        break;
    case WM_TIMER:
        PostQuitMessage(0);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int nCmdShow) {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.lpszClassName = L"screen class";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    RegisterClassW(&wc);
    const int w = GetSystemMetrics(SM_CXSCREEN);
    const int h = GetSystemMetrics(SM_CYSCREEN);
    HWND wnd = CreateWindowExW(WS_EX_TOPMOST, L"screen class",
                               L"PowerPoint 幻灯片放映（WGR 测试窗口）",
                               WS_POPUP, 0, 0, w, h, nullptr, nullptr, hi, nullptr);
    ShowWindow(wnd, nCmdShow);
    SetTimer(wnd, 1, 60000, nullptr);   // 60 秒自动退出，防止卡屏
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
