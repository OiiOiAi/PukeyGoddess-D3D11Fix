// Minimal D3D9 test: create device via d3d9.dll (WineD3D d3d9 -> OpenGL), print results.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <cstdio>

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    return DefWindowProcW(h, m, w, l);
}

int wmain() {
    SetConsoleOutputCP(CP_UTF8);
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"DX9FixTest";
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"t", WS_OVERLAPPEDWINDOW, 0, 0, 320, 240, NULL, NULL, wc.hInstance, NULL);
    printf("hwnd=%p\n", hwnd);
    IDirect3D9 *d3d = Direct3DCreate9(D3D_SDK_VERSION);
    printf("Direct3DCreate9=%p\n", d3d);
    if (!d3d) return 1;
    UINT n = d3d->GetAdapterCount();
    printf("adapterCount=%u\n", n);
    for (UINT i = 0; i < n; i++) {
        D3DADAPTER_IDENTIFIER9 id = {};
        HRESULT hr = d3d->GetAdapterIdentifier(i, 0, &id);
        printf("adapter[%u] hr=0x%08lX desc='%s' driver='%s'\n", i, (unsigned long)hr, id.Description, id.Driver);
    }
    D3DPRESENT_PARAMETERS pp = {};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferFormat = D3DFMT_UNKNOWN;
    pp.BackBufferWidth = 320;
    pp.BackBufferHeight = 240;
    pp.hDeviceWindow = hwnd;
    IDirect3DDevice9 *dev = NULL;
    HRESULT hr = d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd,
                                   D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &dev);
    printf("CreateDevice(HAL) hr=0x%08lX dev=%p\n", (unsigned long)hr, dev);
    if (FAILED(hr) || !dev) { d3d->Release(); return 2; }
    hr = dev->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 200, 40, 120), 1.0f, 0);
    printf("Clear hr=0x%08lX\n", (unsigned long)hr);
    hr = dev->BeginScene();
    printf("BeginScene hr=0x%08lX\n", (unsigned long)hr);
    dev->EndScene();
    hr = dev->Present(NULL, NULL, NULL, NULL);
    printf("Present hr=0x%08lX\n", (unsigned long)hr);
    D3DDEVICE_CREATION_PARAMETERS cp = {};
    dev->GetCreationParameters(&cp);
    printf("createdAdapter=%u\n", cp.AdapterOrdinal);
    dev->Release(); d3d->Release();
    printf("D3D9_TEST_OK\n");
    return 0;
}
