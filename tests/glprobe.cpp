// Minimal WGL probe: loads opengl32.dll from app dir (or system), prints GL_VENDOR/RENDERER/VERSION.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>

typedef HGLRC (WINAPI *PFN_wglCreateContext)(HDC);
typedef BOOL (WINAPI *PFN_wglMakeCurrent)(HDC, HGLRC);
typedef const unsigned char *(WINAPI *PFN_glGetString)(unsigned int);
typedef void (WINAPI *PFN_glClearColor)(float, float, float, float);
typedef void (WINAPI *PFN_glClear)(unsigned int);
typedef PROC (WINAPI *PFN_wglGetProcAddress)(const char *);

int wmain() {
    SetConsoleOutputCP(CP_UTF8);
    HMODULE m = LoadLibraryW(L"opengl32.dll");
    wchar_t path[MAX_PATH] = L"";
    if (m) GetModuleFileNameW(m, path, MAX_PATH);
    printf("opengl32 module=%p path=%ls\n", m, path);
    if (!m) return 1;
    auto wglCreateContextF = (PFN_wglCreateContext)GetProcAddress(m, "wglCreateContext");
    auto wglMakeCurrentF = (PFN_wglMakeCurrent)GetProcAddress(m, "wglMakeCurrent");
    auto glGetStringF = (PFN_glGetString)GetProcAddress(m, "glGetString");
    printf("procs: wglCreateContext=%p wglMakeCurrent=%p glGetString=%p\n", wglCreateContextF, wglMakeCurrentF, glGetStringF);
    if (!wglCreateContextF || !glGetStringF) return 2;
    HDC dc = GetDC(NULL);
    PIXELFORMATDESCRIPTOR pfd = { sizeof(pfd), 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 32 };
    int pf = ChoosePixelFormat(dc, &pfd);
    printf("ChoosePixelFormat=%d\n", pf);
    if (pf) SetPixelFormat(dc, pf, &pfd);
    HGLRC rc = wglCreateContextF(dc);
    printf("wglCreateContext=%p err=%lu\n", rc, GetLastError());
    if (!rc) return 3;
    if (!wglMakeCurrentF(dc, rc)) { printf("wglMakeCurrent failed err=%lu\n", GetLastError()); return 4; }
    printf("GL_VENDOR  = %s\n", glGetStringF(0x1F00));
    printf("GL_RENDERER= %s\n", glGetStringF(0x1F01));
    printf("GL_VERSION = %s\n", glGetStringF(0x1F02));
    return 0;
}
