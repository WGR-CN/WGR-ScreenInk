// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
#include "BackdropSource.h"

#include <QDebug>

BackdropSource::BackdropSource() {
    QueryPerformanceFrequency(&m_freq);
}

BackdropSource::~BackdropSource() {
    release();
}

void BackdropSource::release() {
    if (m_memDc) {
        if (m_oldBmp)
            SelectObject(m_memDc, m_oldBmp);   // 恢复原位再删 DC，避免悬空选中
        DeleteDC(m_memDc);
        m_memDc = nullptr;
        m_oldBmp = nullptr;
    }
    if (m_dib) {
        DeleteObject(m_dib);
        m_dib = nullptr;
    }
    m_bits = nullptr;
    m_w = m_h = m_stride = 0;
    m_stats.w = m_stats.h = 0;
}

bool BackdropSource::ensureSize(int widthPx, int heightPx) {
    if (widthPx <= 0 || heightPx <= 0 || widthPx > 8192 || heightPx > 8192) {
        fail(QStringLiteral("invalid sample size %1x%2").arg(widthPx).arg(heightPx));
        return false;
    }
    if (m_dib && m_w == widthPx && m_h == heightPx)
        return true;   // 复用现有 DIB，不重建
    release();

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = widthPx;
    bmi.bmiHeader.biHeight = -heightPx;      // top-down：内存行序与屏幕自上而下一致
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void *bits = nullptr;
    m_dib = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!m_dib || !bits) {
        fail(QStringLiteral("CreateDIBSection failed (GLE=%1)").arg(GetLastError()));
        release();
        return false;
    }
    m_bits = bits;
    m_memDc = CreateCompatibleDC(nullptr);
    if (!m_memDc) {
        fail(QStringLiteral("CreateCompatibleDC failed (GLE=%1)").arg(GetLastError()));
        release();
        return false;
    }
    m_oldBmp = SelectObject(m_memDc, m_dib);
    m_w = widthPx;
    m_h = heightPx;
    m_stride = widthPx * 4;
    m_stats.w = m_w;
    m_stats.h = m_h;
    return true;
}

bool BackdropSource::grab(const QPoint &screenPosPhys, QImage &out) {
    m_stats.lastOk = false;
    if (!m_dib || !m_memDc) {
        fail(QStringLiteral("sampler not initialized (ensureSize first)"));
        return false;
    }

    LARGE_INTEGER t0{}, t1{};
    QueryPerformanceCounter(&t0);
    BOOL okB = FALSE;
    DWORD lastErr = 0;
    if (m_windowTarget && IsWindow(m_windowTarget)) {
        RECT wr{};
        if (!GetWindowRect(m_windowTarget, &wr)) {
            fail(QStringLiteral("GetWindowRect(window target) failed (GLE=%1)").arg(GetLastError()));
            return false;
        }
        HDC wdc = GetWindowDC(m_windowTarget);
        if (!wdc) {
            fail(QStringLiteral("GetWindowDC(window target) failed (GLE=%1)").arg(GetLastError()));
            return false;
        }
        const int relX = screenPosPhys.x() - wr.left;
        const int relY = screenPosPhys.y() - wr.top;
        SetLastError(0);
        okB = BitBlt(m_memDc, 0, 0, m_w, m_h, wdc, relX, relY,
                     m_includeLayered ? (SRCCOPY | CAPTUREBLT) : SRCCOPY);
        lastErr = GetLastError();
        ReleaseDC(m_windowTarget, wdc);
        m_stats.windowCapture = true;
    } else {
        HDC screen = GetDC(nullptr);   // 整个虚拟桌面的屏幕 DC（含副屏负坐标）
        if (!screen) {
            fail(QStringLiteral("GetDC(NULL) failed"));
            return false;
        }
        SetLastError(0);
        okB = BitBlt(m_memDc, 0, 0, m_w, m_h, screen,
                     screenPosPhys.x(), screenPosPhys.y(),
                     m_includeLayered ? (SRCCOPY | CAPTUREBLT) : SRCCOPY);
        lastErr = GetLastError();
        ReleaseDC(nullptr, screen);
        m_stats.windowCapture = false;
    }
    QueryPerformanceCounter(&t1);
    m_stats.lastSampleMs = m_freq.QuadPart > 0
        ? double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(m_freq.QuadPart)
        : 0.0;
    if (m_stats.sampleCount == 0)
        m_stats.avgSampleMs = m_stats.lastSampleMs;
    else
        m_stats.avgSampleMs += (m_stats.lastSampleMs - m_stats.avgSampleMs) * 0.1;
    ++m_stats.sampleCount;

    if (!okB) {
        fail(QStringLiteral("BitBlt failed (GLE=%1)").arg(lastErr));
        return false;
    }
    // 深拷贝：DIB bits 下一帧会被复用，调用方不得持有浅引用
    out = QImage(reinterpret_cast<const uchar *>(m_bits), m_w, m_h, m_stride,
                 QImage::Format_RGB32).copy();
    m_stats.lastOk = true;
    m_lastLoggedError.clear();
    return true;
}

void BackdropSource::fail(const QString &msg) {
    m_stats.lastOk = false;
    m_stats.lastError = msg;
    // 采样循环 30Hz，同一错误只记一次，避免隐藏桌面/无权限时日志刷屏
    if (msg != m_lastLoggedError) {
        m_lastLoggedError = msg;
        qWarning().noquote() << "[Backdrop]" << msg;
    }
}
