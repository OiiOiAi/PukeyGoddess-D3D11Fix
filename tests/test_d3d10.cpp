// Minimal D3D10 test: create device via d3d10.dll/d3d10core.dll (WineD3D -> OpenGL), render target clear.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d10.h>
#include <dxgi.h>
#include <cstdio>

int wmain() {
    SetConsoleOutputCP(CP_UTF8);
    ID3D10Device *dev = NULL;
    HRESULT hr = D3D10CreateDevice(NULL, D3D10_DRIVER_TYPE_HARDWARE, NULL, 0, D3D10_SDK_VERSION, &dev);
    printf("D3D10CreateDevice(HARDWARE) hr=0x%08lX dev=%p\n", (unsigned long)hr, dev);
    if (FAILED(hr) || !dev) {
        hr = D3D10CreateDevice(NULL, D3D10_DRIVER_TYPE_WARP, NULL, 0, D3D10_SDK_VERSION, &dev);
        printf("D3D10CreateDevice(WARP) hr=0x%08lX dev=%p\n", (unsigned long)hr, dev);
    }
    if (FAILED(hr) || !dev) return 2;
    IDXGIDevice *xg = NULL;
    hr = dev->QueryInterface(__uuidof(IDXGIDevice), (void **)&xg);
    printf("QI(IDXGIDevice) hr=0x%08lX\n", (unsigned long)hr);
    if (xg) {
        IDXGIAdapter *ad = NULL;
        hr = xg->GetAdapter(&ad);
        if (SUCCEEDED(hr) && ad) {
            DXGI_ADAPTER_DESC d = {};
            ad->GetDesc(&d);
            printf("adapter desc='%ls' vendor=0x%04X\n", d.Description, d.VendorId);
            ad->Release();
        }
        xg->Release();
    }
    D3D10_TEXTURE2D_DESC td = {};
    td.Width = 320; td.Height = 240; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D10_USAGE_DEFAULT;
    td.BindFlags = D3D10_BIND_RENDER_TARGET;
    ID3D10Texture2D *tex = NULL;
    hr = dev->CreateTexture2D(&td, NULL, &tex);
    printf("CreateTexture2D hr=0x%08lX tex=%p\n", (unsigned long)hr, tex);
    if (tex) {
        ID3D10RenderTargetView *rtv = NULL;
        hr = dev->CreateRenderTargetView(tex, NULL, &rtv);
        printf("CreateRenderTargetView hr=0x%08lX rtv=%p\n", (unsigned long)hr, rtv);
        if (rtv) {
            float c[4] = {0.78f, 0.16f, 0.47f, 1.0f};
            dev->ClearRenderTargetView(rtv, c);
            printf("ClearRenderTargetView done\n");
            rtv->Release();
        }
        tex->Release();
    }
    dev->Release();
    printf("D3D10_TEST_OK\n");
    return 0;
}
