// Temporary probe: DXGI Desktop Duplication availability on the current real desktop
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <cstdio>
#include <cstring>

template <typename T> static void safeRelease(T *&p) { if (p) { p->Release(); p = nullptr; } }

int main() {
    IDXGIFactory1 *factory = nullptr;
    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void **)&factory);
    if (FAILED(hr)) { printf("CreateDXGIFactory1 failed hr=0x%08lx\n", hr); return 1; }
    IDXGIAdapter1 *adapter = nullptr;
    for (UINT ai = 0; factory->EnumAdapters1(ai, &adapter) != DXGI_ERROR_NOT_FOUND; ++ai) {
        DXGI_ADAPTER_DESC1 ad{};
        adapter->GetDesc1(&ad);
        printf("adapter[%u]: %ls flags=0x%x\n", ai, ad.Description, ad.Flags);
        IDXGIOutput *out = nullptr;
        for (UINT oi = 0; adapter->EnumOutputs(oi, &out) != DXGI_ERROR_NOT_FOUND; ++oi) {
            DXGI_OUTPUT_DESC od{};
            out->GetDesc(&od);
            printf("  output[%u]: %ls rect=(%ld,%ld %ldx%ld) attached=%d rot=%d\n", oi,
                   od.DeviceName, od.DesktopCoordinates.left, od.DesktopCoordinates.top,
                   od.DesktopCoordinates.right - od.DesktopCoordinates.left,
                   od.DesktopCoordinates.bottom - od.DesktopCoordinates.top,
                   od.AttachedToDesktop, int(od.Rotation));
            safeRelease(out);
        }
        safeRelease(adapter);
    }
    // Primary adapter/device test
    D3D_FEATURE_LEVEL lv[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL got{};
    ID3D11Device *dev = nullptr;
    ID3D11DeviceContext *ctx = nullptr;
    hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, lv, 3,
                           D3D11_SDK_VERSION, &dev, &got, &ctx);
    printf("D3D11CreateDevice: hr=0x%08lx fl=0x%x\n", hr, unsigned(got));
    if (FAILED(hr)) return 2;
    IDXGIDevice *dxgiDev = nullptr;
    dev->QueryInterface(__uuidof(IDXGIDevice), (void **)&dxgiDev);
    IDXGIAdapter *ad = nullptr;
    dxgiDev->GetAdapter(&ad);
    IDXGIOutput *out = nullptr;
    hr = ad->EnumOutputs(0, &out);
    printf("EnumOutputs(0): hr=0x%08lx out=%p\n", hr, (void *)out);
    if (FAILED(hr)) return 3;
    IDXGIOutput1 *out1 = nullptr;
    hr = out->QueryInterface(__uuidof(IDXGIOutput1), (void **)&out1);
    printf("QI IDXGIOutput1: hr=0x%08lx\n", hr);
    if (FAILED(hr)) return 4;
    IDXGIOutputDuplication *dupl = nullptr;
    hr = out1->DuplicateOutput(dev, &dupl);
    printf("DuplicateOutput: hr=0x%08lx dupl=%p\n", hr, (void *)dupl);
    if (FAILED(hr)) return 5;

    LARGE_INTEGER f{}, t0{}, t1{};
    QueryPerformanceFrequency(&f);
    int acquired = 0, timeout = 0, other = 0;
    double sumMs = 0, maxMs = 0;
    QueryPerformanceCounter(&t0);
    for (int i = 0; i < 90; ++i) {
        IDXGIResource *res = nullptr;
        DXGI_OUTDUPL_FRAME_INFO info{};
        HRESULT ahr = dupl->AcquireNextFrame(1000, &info, &res);
        if (ahr == S_OK) {
            ++acquired;
            ID3D11Texture2D *tex = nullptr;
            res->QueryInterface(__uuidof(ID3D11Texture2D), (void **)&tex);
            D3D11_TEXTURE2D_DESC td{};
            if (tex) tex->GetDesc(&td);
            if (tex) tex->Release();
            res->Release();
            dupl->ReleaseFrame();
            if (i == 0) printf("first frame tex=%ux%u fmt=%u\n", td.Width, td.Height, unsigned(td.Format));
        } else if (ahr == DXGI_ERROR_WAIT_TIMEOUT) {
            ++timeout;
        } else {
            ++other;
            printf("AcquireNextFrame i=%d hr=0x%08lx\n", i, ahr);
            if (ahr == DXGI_ERROR_ACCESS_LOST) break;
        }
    }
    QueryPerformanceCounter(&t1);
    double total = double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(f.QuadPart);
    printf("90 acquires: ok=%d timeout=%d other=%d totalMs=%.1f avgMs=%.2f\n",
           acquired, timeout, other, total, total / 90.0);
    safeRelease(dupl); safeRelease(out1); safeRelease(out); safeRelease(ad);
    safeRelease(dxgiDev); safeRelease(ctx); safeRelease(dev); safeRelease(factory);
    return 0;
}