// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
#include "BackdropSource.h"

#include <QDebug>

#include <cstring>

#include <d3d11.h>
#include <dxgi1_2.h>

// DXGI Desktop Duplication 状态（仅生产屏幕路径懒初始化，独立于 GDI DIB 生命周期）。
// 隐藏隔离桌面/远程会话不支持时 DuplicateOutput 会失败并记录 fallbackReason，
// 随后回退到 GetDC(NULL)+BitBlt 的 GDI 屏幕路径；窗口 DC 测试路径不使用 DXGI。
struct BackdropDxgi {
    ID3D11Device *dev = nullptr;
    ID3D11DeviceContext *ctx = nullptr;
    IDXGIOutputDuplication *dupl = nullptr;
    ID3D11Texture2D *stage = nullptr;
    int stageW = 0, stageH = 0;
    DXGI_FORMAT stageFormat = DXGI_FORMAT_UNKNOWN;
    int deskLeft = 0, deskTop = 0, deskW = 0, deskH = 0;

    void releaseStage() {
        if (stage) { stage->Release(); stage = nullptr; }
        stageW = stageH = 0;
        stageFormat = DXGI_FORMAT_UNKNOWN;
    }
    void releaseAll() {
        releaseStage();
        if (dupl) { dupl->Release(); dupl = nullptr; }
        if (ctx) { ctx->Release(); ctx = nullptr; }
        if (dev) { dev->Release(); dev = nullptr; }
    }
    ~BackdropDxgi() { releaseAll(); }
};

namespace {
QString hrHex(HRESULT hr) {
    return QStringLiteral("0x%1").arg(quint32(hr), 8, 16, QLatin1Char('0'));
}
} // namespace

BackdropSource::BackdropSource() {
    QueryPerformanceFrequency(&m_freq);
}

BackdropSource::~BackdropSource() {
    release();
}

void BackdropSource::releaseGdi() {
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

void BackdropSource::releaseDxgi() {
    if (m_dxgi) {
        delete m_dxgi;
        m_dxgi = nullptr;
    }
    m_stats.dxgiDuplication = false;
}

void BackdropSource::release() {
    releaseGdi();
    releaseDxgi();
    m_dxgiTried = false;
    m_prevBits.clear();
    m_stats.backend.clear();
    m_stats.fallbackReason.clear();
}

bool BackdropSource::ensureSize(int widthPx, int heightPx) {
    if (widthPx <= 0 || heightPx <= 0 || widthPx > 8192 || heightPx > 8192) {
        fail(QStringLiteral("invalid sample size %1x%2").arg(widthPx).arg(heightPx));
        return false;
    }
    if (m_dib && m_w == widthPx && m_h == heightPx)
        return true;   // 复用现有 DIB，不重建
    releaseGdi();   // 只重建 GDI DIB，保留 DXGI 复制器（stage 按需重建）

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
        releaseGdi();
        return false;
    }
    m_bits = bits;
    m_memDc = CreateCompatibleDC(nullptr);
    if (!m_memDc) {
        fail(QStringLiteral("CreateCompatibleDC failed (GLE=%1)").arg(GetLastError()));
        releaseGdi();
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

bool BackdropSource::ensureDxgi(const QPoint &centerPhys) {
    if (m_dxgi && m_dxgi->dupl && m_dxgi->dev && m_dxgi->ctx)
        return true;
    releaseDxgi();
    m_stats.dxgiDuplication = false;
    if (m_dxgiTried)
        return false;   // 已失败：本次 BackdropSource 生命周期走 GDI 回退，避免逐帧重试开销
    if (!m_allowDxgi) {
        m_dxgiTried = true;
        m_stats.fallbackReason = QStringLiteral("dxgi-disabled-by-caller");
        return false;
    }

    auto failDxgi = [this](const QString &why) {
        m_stats.fallbackReason = why;
        m_dxgiTried = true;
        releaseDxgi();
        qWarning().noquote() << "[Backdrop] DXGI Desktop Duplication unavailable, fallback to GDI screen DC:" << why;
        return false;
    };

    // 与已验证的 DXGI 探测路径一致：默认硬件设备 → 取其 IDXGIAdapter → 在该适配器的输出中匹配采样点。
    // （直接传 EnumAdapters1 的 adapter 给 D3D11CreateDevice 在本机 Intel 驱动上 DuplicateOutput
    //  返回 E_INVALIDARG，故采用默认硬件设备路径。）
    auto *st = new BackdropDxgi;
    D3D_FEATURE_LEVEL fl{};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                   D3D11_SDK_VERSION, &st->dev, &fl, &st->ctx);
    if (FAILED(hr) || !st->dev || !st->ctx) {
        delete st;
        return failDxgi(QStringLiteral("D3D11CreateDevice(HARDWARE) failed hr=%1").arg(hrHex(hr)));
    }
    IDXGIDevice *dxgiDev = nullptr;
    hr = st->dev->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void **>(&dxgiDev));
    if (FAILED(hr) || !dxgiDev) {
        delete st;
        return failDxgi(QStringLiteral("QueryInterface(IDXGIDevice) failed hr=%1").arg(hrHex(hr)));
    }
    IDXGIAdapter *ad = nullptr;
    hr = dxgiDev->GetAdapter(&ad);
    dxgiDev->Release();
    if (FAILED(hr) || !ad) {
        delete st;
        return failDxgi(QStringLiteral("IDXGIDevice::GetAdapter failed hr=%1").arg(hrHex(hr)));
    }
    IDXGIOutput1 *out1 = nullptr;
    DXGI_OUTPUT_DESC chosenDesc{};
    bool found = false;
    for (UINT oi = 0; !found; ++oi) {
        IDXGIOutput *out = nullptr;
        if (ad->EnumOutputs(oi, &out) == DXGI_ERROR_NOT_FOUND)
            break;
        if (!out)
            break;
        DXGI_OUTPUT_DESC od{};
        if (SUCCEEDED(out->GetDesc(&od)) && od.AttachedToDesktop) {
            const RECT &r = od.DesktopCoordinates;
            if (centerPhys.x() >= r.left && centerPhys.x() < r.right
                && centerPhys.y() >= r.top && centerPhys.y() < r.bottom) {
                hr = out->QueryInterface(__uuidof(IDXGIOutput1), reinterpret_cast<void **>(&out1));
                chosenDesc = od;
                found = SUCCEEDED(hr) && out1 != nullptr;
            }
        }
        out->Release();
    }
    ad->Release();
    if (!found || !out1) {
        delete st;
        return failDxgi(QStringLiteral("no attached DXGI output contains sample point (%1,%2)")
                            .arg(centerPhys.x()).arg(centerPhys.y()));
    }
    hr = out1->DuplicateOutput(st->dev, &st->dupl);
    out1->Release();
    if (FAILED(hr) || !st->dupl) {
        delete st;
        return failDxgi(QStringLiteral("DuplicateOutput failed hr=%1").arg(hrHex(hr)));
    }
    st->deskLeft = int(chosenDesc.DesktopCoordinates.left);
    st->deskTop = int(chosenDesc.DesktopCoordinates.top);
    st->deskW = int(chosenDesc.DesktopCoordinates.right - chosenDesc.DesktopCoordinates.left);
    st->deskH = int(chosenDesc.DesktopCoordinates.bottom - chosenDesc.DesktopCoordinates.top);
    m_dxgi = st;
    m_stats.dxgiDuplication = true;
    m_stats.backend = QStringLiteral("dxgi-duplication");
    m_stats.fallbackReason.clear();
    return true;
}

bool BackdropSource::grabDxgi(const QPoint &screenPosPhys, QImage &out, bool *changed) {
    if (changed) *changed = false;
    if (!ensureDxgi(screenPosPhys + QPoint(m_w / 2, m_h / 2)))
        return false;   // 调用方回退 GDI 屏幕路径

    LARGE_INTEGER t0{}, t1{};
    QueryPerformanceCounter(&t0);
    auto finishTiming = [&]() {
        QueryPerformanceCounter(&t1);
        m_stats.lastSampleMs = m_freq.QuadPart > 0
            ? double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(m_freq.QuadPart) : 0.0;
        if (m_stats.sampleCount == 0)
            m_stats.avgSampleMs = m_stats.lastSampleMs;
        else
            m_stats.avgSampleMs += (m_stats.lastSampleMs - m_stats.avgSampleMs) * 0.1;
        ++m_stats.sampleCount;
    };

    IDXGIResource *res = nullptr;
    DXGI_OUTDUPL_FRAME_INFO info{};
    HRESULT hr = m_dxgi->dupl->AcquireNextFrame(0, &info, &res);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
        // 自上次获取后桌面未产生新合成帧：视为无变化，不拷贝/不上传/不重绘
        m_stats.windowCapture = false;
        m_stats.dxgiDuplication = true;
        m_stats.backend = QStringLiteral("dxgi-duplication");
        m_stats.lastOk = true;
        m_stats.lastChanged = false;
        ++m_stats.unchangedCount;
        finishTiming();
        m_lastLoggedError.clear();
        return true;
    }
    if (FAILED(hr) || !res) {
        if (res) res->Release();
        // ACCESS_LOST 等：释放 DXGI，永久回退 GDI 屏幕 DC（记录原因）
        m_stats.fallbackReason = QStringLiteral("AcquireNextFrame failed hr=%1").arg(hrHex(hr));
        m_dxgiTried = true;
        releaseDxgi();
        qWarning().noquote() << "[Backdrop]" << m_stats.fallbackReason << "，回退 GDI 屏幕 DC";
        return false;
    }
    ID3D11Texture2D *tex = nullptr;
    hr = res->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&tex));
    res->Release();
    if (FAILED(hr) || !tex) {
        m_dxgi->dupl->ReleaseFrame();
        m_stats.fallbackReason = QStringLiteral("ID3D11Texture2D QI failed hr=%1").arg(hrHex(hr));
        m_dxgiTried = true;
        releaseDxgi();
        return false;
    }
    D3D11_TEXTURE2D_DESC td{};
    tex->GetDesc(&td);
    const int srcX = screenPosPhys.x() - m_dxgi->deskLeft;
    const int srcY = screenPosPhys.y() - m_dxgi->deskTop;
    if (srcX < 0 || srcY < 0 || srcX + m_w > int(td.Width) || srcY + m_h > int(td.Height)) {
        tex->Release();
        m_dxgi->dupl->ReleaseFrame();
        m_stats.lastOk = false;
        m_stats.lastError = QStringLiteral("DXGI sample rect out of output bounds (%1,%2 %3x%4 vs %5x%6)")
            .arg(srcX).arg(srcY).arg(m_w).arg(m_h).arg(td.Width).arg(td.Height);
        fail(m_stats.lastError);
        finishTiming();
        return true;   // 已处理错误，不再回退 GDI
    }
    if (!m_dxgi->stage || m_dxgi->stageW != m_w || m_dxgi->stageH != m_h
        || m_dxgi->stageFormat != td.Format) {
        m_dxgi->releaseStage();
        D3D11_TEXTURE2D_DESC sd{};
        sd.Width = UINT(m_w);
        sd.Height = UINT(m_h);
        sd.MipLevels = 1;
        sd.ArraySize = 1;
        sd.Format = td.Format;
        sd.SampleDesc.Count = 1;
        sd.Usage = D3D11_USAGE_STAGING;
        sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        hr = m_dxgi->dev->CreateTexture2D(&sd, nullptr, &m_dxgi->stage);
        if (FAILED(hr) || !m_dxgi->stage) {
            tex->Release();
            m_dxgi->dupl->ReleaseFrame();
            m_stats.lastOk = false;
            m_stats.lastError = QStringLiteral("CreateTexture2D(staging) failed hr=%1").arg(hrHex(hr));
            fail(m_stats.lastError);
            finishTiming();
            return true;
        }
        m_dxgi->stageW = m_w;
        m_dxgi->stageH = m_h;
        m_dxgi->stageFormat = td.Format;
    }
    D3D11_BOX box{UINT(srcX), UINT(srcY), 0, UINT(srcX + m_w), UINT(srcY + m_h), 1};
    m_dxgi->ctx->CopySubresourceRegion(m_dxgi->stage, 0, 0, 0, 0, tex, 0, &box);
    tex->Release();

    D3D11_MAPPED_SUBRESOURCE mapped{};
    hr = m_dxgi->ctx->Map(m_dxgi->stage, 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr) || !mapped.pData) {
        m_dxgi->dupl->ReleaseFrame();
        m_stats.lastOk = false;
        m_stats.lastError = QStringLiteral("Map(staging) failed hr=%1").arg(hrHex(hr));
        fail(m_stats.lastError);
        finishTiming();
        return true;
    }
    const int totalBytes = m_stride * m_h;
    const uchar *src = static_cast<const uchar *>(mapped.pData);
    const UINT pitch = mapped.RowPitch;
    bool same = (m_prevBits.size() == totalBytes);
    if (same) {
        for (int y = 0; y < m_h; ++y) {
            if (std::memcmp(m_prevBits.constData() + size_t(y) * size_t(m_stride),
                            src + size_t(y) * size_t(pitch), size_t(m_stride)) != 0) {
                same = false;
                break;
            }
        }
    }
    const bool wantCopy = (!changed) || (!same);
    if (wantCopy) {
        QImage img(m_w, m_h, QImage::Format_RGB32);
        if (!m_prevBits.isEmpty() || m_prevBits.size() != totalBytes)
            m_prevBits.resize(totalBytes);
        for (int y = 0; y < m_h; ++y) {
            std::memcpy(img.scanLine(y), src + size_t(y) * size_t(pitch), size_t(m_stride));
            std::memcpy(m_prevBits.data() + size_t(y) * size_t(m_stride),
                        src + size_t(y) * size_t(pitch), size_t(m_stride));
        }
        out = img;
        if (changed) *changed = true;
        ++m_stats.changedCount;
        m_stats.lastChanged = true;
    } else {
        ++m_stats.unchangedCount;
        m_stats.lastChanged = false;
    }
    m_dxgi->ctx->Unmap(m_dxgi->stage, 0);
    m_dxgi->dupl->ReleaseFrame();
    m_stats.windowCapture = false;
    m_stats.dxgiDuplication = true;
    m_stats.backend = QStringLiteral("dxgi-duplication");
    m_stats.lastOk = true;
    m_lastLoggedError.clear();
    finishTiming();
    return true;
}

bool BackdropSource::grab(const QPoint &screenPosPhys, QImage &out) {
    return grab(screenPosPhys, out, nullptr);
}

bool BackdropSource::grab(const QPoint &screenPosPhys, QImage &out, bool *changed) {
    m_stats.lastOk = false;
    if (changed) *changed = false;
    if (!m_dib || !m_memDc) {
        fail(QStringLiteral("sampler not initialized (ensureSize first)"));
        return false;
    }

    // 生产屏幕路径（无测试窗口 DC 钩子）：优先 DXGI Desktop Duplication。
    // 失败时记录原因并回退 GDI 屏幕 DC（hidden 隔离桌面 / DXGI 不可用场景）。
    if (!m_windowTarget) {
        if (grabDxgi(screenPosPhys, out, changed))
            return true;
        m_stats.dxgiDuplication = false;
        m_stats.backend = QStringLiteral("gdi-screen");
    } else {
        m_stats.dxgiDuplication = false;
        m_stats.backend = QStringLiteral("gdi-window");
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
    const int totalBytes = m_stride * m_h;
    if (changed) {
        const bool same = (m_prevBits.size() == totalBytes)
            && std::memcmp(m_prevBits.constData(), m_bits, size_t(totalBytes)) == 0;
        if (same) {
            if (!m_prevBits.isEmpty()) {
                ++m_stats.unchangedCount;
                m_stats.lastChanged = false;
                m_stats.lastOk = true;
                m_lastLoggedError.clear();
                return true;   // 背景无变化：不拷贝、不触发上传/模糊
            }
        }
        m_prevBits = QByteArray(static_cast<const char *>(m_bits), totalBytes);
        *changed = true;
        ++m_stats.changedCount;
        m_stats.lastChanged = true;
    } else {
        // 兼容旧调用：不启用差异检测，始终视为新帧
        ++m_stats.changedCount;
        m_stats.lastChanged = true;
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