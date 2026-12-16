// d3d11on12 drop-in wrapper d3d11.dll with logging.
// D3D11 API entries implement the full D3D11 device on top of D3D12 via Microsoft D3D11On12.
// Based on the idea of doitsujin/elf-auf-zwoelf (updated swapchain: CreateSwapChainForHwnd + FLIP_DISCARD).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <stdio.h>
#include <stdarg.h>

typedef HRESULT (WINAPI *PFN_D3D11ON12_CREATE_DEVICE)(
    IUnknown *pDevice, UINT Flags,
    const D3D_FEATURE_LEVEL *pFeatureLevels, UINT FeatureLevels,
    IUnknown *const *ppCommandQueues, UINT NumQueues, UINT NodeMask,
    ID3D11Device **ppDevice, ID3D11DeviceContext **ppImmediateContext,
    D3D_FEATURE_LEVEL *pChosenFeatureLevel);

static FILE *g_log = NULL;

static void logf(const char *fmt, ...) {
    if (!g_log) {
        wchar_t path[MAX_PATH];
        HMODULE hm = NULL;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)&logf, &hm);
        GetModuleFileNameW(hm, path, MAX_PATH);
        wchar_t *slash = wcsrchr(path, L'\\');
        if (slash) *(slash + 1) = 0;
        wcscat(path, L"d3d11on12_wrapper.log");
        g_log = _wfopen(path, L"a");
    }
    if (!g_log) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(g_log, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fprintf(g_log, "\n");
    fflush(g_log);
}

static PFN_D3D11ON12_CREATE_DEVICE get_on12_fn(void) {
    static PFN_D3D11ON12_CREATE_DEVICE fptr = NULL;
    if (fptr) return fptr;
    HMODULE m = LoadLibraryA("C:\\Windows\\System32\\d3d11.dll");
    if (!m) { logf("LoadLibraryA(sys d3d11.dll) failed err=%lu", GetLastError()); return NULL; }
    fptr = (PFN_D3D11ON12_CREATE_DEVICE)GetProcAddress(m, "D3D11On12CreateDevice");
    if (!fptr) logf("GetProcAddress(D3D11On12CreateDevice) failed");
    return fptr;
}

static const char *fl_name(D3D_FEATURE_LEVEL fl) {
    switch (fl) {
        case D3D_FEATURE_LEVEL_12_1: return "12_1";
        case D3D_FEATURE_LEVEL_12_0: return "12_0";
        case D3D_FEATURE_LEVEL_11_1: return "11_1";
        case D3D_FEATURE_LEVEL_11_0: return "11_0";
        case D3D_FEATURE_LEVEL_10_1: return "10_1";
        case D3D_FEATURE_LEVEL_10_0: return "10_0";
        default: return "?";
    }
}

static void log_adapter(const char *tag, IDXGIAdapter *a) {
    if (!a) { logf("  %s adapter=NULL", tag); return; }
    DXGI_ADAPTER_DESC d = {};
    HRESULT hr = a->GetDesc(&d);
    logf("  %s adapter=%p GetDesc hr=0x%08lX vendor=0x%04X dev=0x%04X subsys=0x%08X desc=%ls vram=%lluMB",
         tag, a, (unsigned long)hr, d.VendorId, d.DeviceId, d.SubSysId, d.Description,
         (unsigned long long)(d.DedicatedVideoMemory >> 20));
}

static void probe_adapters(void) {
    IDXGIFactory1 *f = NULL;
    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void **)&f);
    logf("  PROBE CreateDXGIFactory1 hr=0x%08lX", (unsigned long)hr);
    if (FAILED(hr) || !f) return;
    for (UINT i = 0; i < 8; i++) {
        IDXGIAdapter *a = NULL;
        hr = f->EnumAdapters(i, &a);
        if (FAILED(hr) || !a) { logf("  PROBE EnumAdapters(%u) -> hr=0x%08lX", i, (unsigned long)hr); break; }
        DXGI_ADAPTER_DESC d = {};
        a->GetDesc(&d);
        ID3D12Device *dv = NULL;
        HRESULT h2 = D3D12CreateDevice(a, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), (void **)&dv);
        logf("  PROBE[%u] vendor=0x%04X dev=0x%04X vram=%lluMB desc=%ls | D3D12CreateDevice(11_0) hr=0x%08lX dev=%p",
             i, d.VendorId, d.DeviceId, (unsigned long long)(d.DedicatedVideoMemory >> 20), d.Description, (unsigned long)h2, dv);
        if (dv) dv->Release();
        a->Release();
    }
    f->Release();
}

// internal: creates D3D11On12 device, optionally exposing the D3D12 queue used
static HRESULT create_device_internal(
    IDXGIAdapter *pAdapter, D3D_DRIVER_TYPE DriverType, HMODULE Software,
    UINT Flags, const D3D_FEATURE_LEVEL *pFeatureLevels, UINT FeatureLevels,
    UINT SDKVersion,
    ID3D11Device **ppDevice, D3D_FEATURE_LEVEL *pFeatureLevel,
    ID3D11DeviceContext **ppImmediateContext, ID3D12CommandQueue **ppQueueOut) {

    if (ppQueueOut) *ppQueueOut = NULL;

    log_adapter("CALLER", pAdapter);
    static const D3D_FEATURE_LEVEL try_fls[] = {
        D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0,
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0
    };
    ID3D12Device *d12dev = NULL;
    HRESULT hr = E_FAIL;
    for (int i = 0; i < 4 && !d12dev; i++) {
        hr = D3D12CreateDevice(pAdapter, try_fls[i], __uuidof(ID3D12Device), (void **)&d12dev);
        logf("  D3D12CreateDevice(adapter=%p minFL=%s) -> hr=0x%08lX dev=%p",
             pAdapter, fl_name(try_fls[i]), (unsigned long)hr, d12dev);
        if (SUCCEEDED(hr) && d12dev) break;
        d12dev = NULL;
    }
    if (!d12dev) {
        static int probed = 0;
        if (!probed) { probed = 1; probe_adapters(); }
        return FAILED(hr) ? hr : E_FAIL;
    }

    D3D12_COMMAND_QUEUE_DESC qd = {};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    qd.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
    qd.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
    qd.NodeMask = 0;
    ID3D12CommandQueue *queue = NULL;
    hr = d12dev->CreateCommandQueue(&qd, __uuidof(ID3D12CommandQueue), (void **)&queue);
    logf("  CreateCommandQueue -> hr=0x%08lX queue=%p", (unsigned long)hr, queue);
    if (FAILED(hr) || !queue) { d12dev->Release(); return FAILED(hr) ? hr : E_FAIL; }

    PFN_D3D11ON12_CREATE_DEVICE pfn = get_on12_fn();
    if (!pfn) { queue->Release(); d12dev->Release(); return E_FAIL; }

    UINT flags2 = Flags | D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    IUnknown *queues[1] = { (IUnknown *)queue };
    hr = pfn(d12dev, flags2, pFeatureLevels, FeatureLevels, queues, 1, 0,
             ppDevice, ppImmediateContext, pFeatureLevel);
    logf("  D3D11On12CreateDevice flags=0x%X nFL=%u -> hr=0x%08lX fl=%s dev=%p ctx=%p",
         flags2, FeatureLevels, (unsigned long)hr,
         pFeatureLevel ? fl_name(*pFeatureLevel) : "-",
         ppDevice ? (void *)*ppDevice : NULL, ppImmediateContext ? (void *)*ppImmediateContext : NULL);

    if (SUCCEEDED(hr) && ppQueueOut) {
        *ppQueueOut = queue; // keep alive for caller
        queue = NULL;
    }
    if (queue) queue->Release();
    d12dev->Release();
    return hr;
}

extern "C" HRESULT __stdcall D3D11CreateDevice(
    IDXGIAdapter *pAdapter, D3D_DRIVER_TYPE DriverType, HMODULE Software,
    UINT Flags, const D3D_FEATURE_LEVEL *pFeatureLevels, UINT FeatureLevels,
    UINT SDKVersion, ID3D11Device **ppDevice, D3D_FEATURE_LEVEL *pFeatureLevel,
    ID3D11DeviceContext **ppImmediateContext) {

    logf("D3D11CreateDevice(adapter=%p drv=%d flags=0x%X nFL=%u fl0=%s)",
         pAdapter, (int)DriverType, Flags, FeatureLevels,
         (pFeatureLevels && FeatureLevels) ? fl_name(pFeatureLevels[0]) : "-");
    HRESULT hr = create_device_internal(pAdapter, DriverType, Software, Flags,
                                        pFeatureLevels, FeatureLevels, SDKVersion,
                                        ppDevice, pFeatureLevel, ppImmediateContext, NULL);
    logf("D3D11CreateDevice -> hr=0x%08lX", (unsigned long)hr);
    return hr;
}

extern "C" HRESULT __stdcall D3D11CreateDeviceAndSwapChain(
    IDXGIAdapter *pAdapter, D3D_DRIVER_TYPE DriverType, HMODULE Software,
    UINT Flags, const D3D_FEATURE_LEVEL *pFeatureLevels, UINT FeatureLevels,
    UINT SDKVersion, const DXGI_SWAP_CHAIN_DESC *pSwapChainDesc,
    IDXGISwapChain **ppSwapChain, ID3D11Device **ppDevice,
    D3D_FEATURE_LEVEL *pFeatureLevel, ID3D11DeviceContext **ppImmediateContext) {

    logf("D3D11CreateDeviceAndSwapChain(adapter=%p drv=%d flags=0x%X nFL=%u sc=%p ppSC=%p)",
         pAdapter, (int)DriverType, Flags, FeatureLevels, pSwapChainDesc, ppSwapChain);
    if (pSwapChainDesc) {
        logf("  desc: %ux%u fmt=%u count=%u windowed=%d usage=0x%x effect=%u hwnd=%p sample=%u/%u",
             pSwapChainDesc->BufferDesc.Width, pSwapChainDesc->BufferDesc.Height,
             (unsigned)pSwapChainDesc->BufferDesc.Format, pSwapChainDesc->BufferCount,
             (int)pSwapChainDesc->Windowed, pSwapChainDesc->BufferUsage,
             (unsigned)pSwapChainDesc->SwapEffect, pSwapChainDesc->OutputWindow,
             pSwapChainDesc->SampleDesc.Count, pSwapChainDesc->SampleDesc.Quality);
    }
    if (ppSwapChain && !pSwapChainDesc) return E_INVALIDARG;

    ID3D11Device *dev = NULL;
    ID3D11DeviceContext *ctx = NULL;
    ID3D12CommandQueue *queue = NULL;
    HRESULT hr = create_device_internal(pAdapter, DriverType, Software, Flags,
                                        pFeatureLevels, FeatureLevels, SDKVersion,
                                        &dev, pFeatureLevel, &ctx, &queue);
    logf("  create_device_internal -> hr=0x%08lX dev=%p ctx=%p queue=%p",
         (unsigned long)hr, dev, ctx, queue);
    if (FAILED(hr) || !dev) {
        if (queue) queue->Release();
        return FAILED(hr) ? hr : E_FAIL;
    }

    if (ppSwapChain) {
        DXGI_SWAP_CHAIN_DESC1 d1 = {};
        d1.Width = pSwapChainDesc->BufferDesc.Width;
        d1.Height = pSwapChainDesc->BufferDesc.Height;
        d1.Format = pSwapChainDesc->BufferDesc.Format;
        d1.Stereo = FALSE;
        d1.SampleDesc = pSwapChainDesc->SampleDesc;
        d1.BufferUsage = pSwapChainDesc->BufferUsage ? pSwapChainDesc->BufferUsage : DXGI_USAGE_RENDER_TARGET_OUTPUT;
        d1.BufferCount = pSwapChainDesc->BufferCount ? pSwapChainDesc->BufferCount : 2;
        d1.Scaling = DXGI_SCALING_STRETCH;
        d1.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        d1.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
        d1.Flags = 0;

        // Strategy A: device -> IDXGIDevice -> adapter -> factory4 -> CreateSwapChainForHwnd(device)
        IDXGIDevice *dxgiDev = NULL;
        hr = dev->QueryInterface(__uuidof(IDXGIDevice), (void **)&dxgiDev);
        logf("  QI(IDXGIDevice) -> hr=0x%08lX", (unsigned long)hr);
        IDXGIAdapter *adapter = NULL;
        if (SUCCEEDED(hr) && dxgiDev) {
            hr = dxgiDev->GetParent(__uuidof(IDXGIAdapter), (void **)&adapter);
            logf("  dxgiDev->GetParent(IDXGIAdapter) -> hr=0x%08lX adapter=%p", (unsigned long)hr, adapter);
        }
        IDXGIFactory2 *factory2 = NULL;
        if (adapter) {
            hr = adapter->GetParent(__uuidof(IDXGIFactory2), (void **)&factory2);
            logf("  adapter->GetParent(IDXGIFactory2) -> hr=0x%08lX factory=%p", (unsigned long)hr, factory2);
        }
        IDXGISwapChain1 *sc1 = NULL;
        if (factory2) {
            hr = factory2->CreateSwapChainForHwnd((IUnknown *)dev, pSwapChainDesc->OutputWindow,
                                                  &d1, NULL, NULL, &sc1);
            logf("  CreateSwapChainForHwnd(device) -> hr=0x%08lX sc1=%p", (unsigned long)hr, sc1);
        }

        // Strategy B: CreateSwapChainForHwnd on the D3D12 command queue
        if (!sc1 && queue) {
            IDXGIFactory2 *f2 = NULL;
            hr = CreateDXGIFactory1(__uuidof(IDXGIFactory2), (void **)&f2);
            logf("  CreateDXGIFactory1(IDXGIFactory2) -> hr=0x%08lX f2=%p", (unsigned long)hr, f2);
            if (SUCCEEDED(hr) && f2) {
                hr = f2->CreateSwapChainForHwnd((IUnknown *)queue, pSwapChainDesc->OutputWindow,
                                                &d1, NULL, NULL, &sc1);
                logf("  CreateSwapChainForHwnd(queue) -> hr=0x%08lX sc1=%p", (unsigned long)hr, sc1);
                f2->Release();
            }
        }

        if (dxgiDev) dxgiDev->Release();
        if (adapter) adapter->Release();
        if (factory2) factory2->Release();

        if (!sc1) {
            if (queue) queue->Release();
            if (ppDevice) *ppDevice = dev; else dev->Release();
            if (ppImmediateContext) *ppImmediateContext = ctx; else ctx->Release();
            return FAILED(hr) ? hr : E_FAIL;
        }
        // return as IDXGISwapChain*
        hr = sc1->QueryInterface(__uuidof(IDXGISwapChain), (void **)ppSwapChain);
        logf("  QI(IDXGISwapChain) from sc1 -> hr=0x%08lX *ppSwapChain=%p", (unsigned long)hr, ppSwapChain ? *ppSwapChain : NULL);
        sc1->Release();
        if (FAILED(hr)) {
            if (queue) queue->Release();
            if (ppDevice) *ppDevice = dev; else dev->Release();
            if (ppImmediateContext) *ppImmediateContext = ctx; else ctx->Release();
            return hr;
        }
    }

    if (queue) queue->Release();
    if (ppDevice) *ppDevice = dev; else dev->Release();
    if (ppImmediateContext) *ppImmediateContext = ctx; else ctx->Release();
    logf("D3D11CreateDeviceAndSwapChain -> S_OK dev=%p ctx=%p", dev, ctx);
    return S_OK;
}
