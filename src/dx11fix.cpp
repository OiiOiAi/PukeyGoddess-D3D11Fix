// DX11Fix.exe — "DX11 渲染异常修复器"（自包含，全部翻译文件内嵌）
// 用法:
//   DX11Fix.exe                              交互菜单
//   DX11Fix.exe status  <游戏exe或目录>
//   DX11Fix.exe install <游戏exe或目录> [--method dx12|dxvk|ogl] [--core D3D12Core.dll] [--dll d3d11.dll]
//   DX11Fix.exe uninstall <游戏exe或目录>
//   DX11Fix.exe help
// 所有安装只写游戏目录内文件；生成 dx11fix_manifest.txt 用于卸载还原。
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <algorithm>

namespace fs = std::filesystem;

extern "C" {
extern const unsigned char p_wrap_start[], p_wrap_end[];
extern const unsigned char p_dxvk11_start[], p_dxvk11_end[];
extern const unsigned char p_dxvkdxgi_start[], p_dxvkdxgi_end[];
extern const unsigned char p_core_start[], p_core_end[];
extern const unsigned char p_w11_start[], p_w11_end[];
extern const unsigned char p_wdxgi_start[], p_wdxgi_end[];
extern const unsigned char p_w9_start[], p_w9_end[];
extern const unsigned char p_w10_start[], p_w10_end[];
extern const unsigned char p_w10_1_start[], p_w10_1_end[];
extern const unsigned char p_w10core_start[], p_w10core_end[];
extern const unsigned char p_wwined3d_start[], p_wwined3d_end[];
extern const unsigned char p_mgl32_start[], p_mgl32_end[];
extern const unsigned char p_mgallium_start[], p_mgallium_end[];
}

// ---------------- encoding / console helpers ----------------
static std::wstring u8tow(const std::string &s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
    if (n <= 0) return L"";
    std::wstring r(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &r[0], n);
    return r;
}
static std::string wtou8(const std::wstring &s) {
    if (s.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0, NULL, NULL);
    if (n <= 0) return "";
    std::string r(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &r[0], n, NULL, NULL);
    return r;
}
static void out(const std::wstring &s) {
    std::string u = wtou8(s);
    fwrite(u.data(), 1, u.size(), stdout);
    fflush(stdout);
}
static void outl(const std::wstring &s = L"") { out(s + L"\n"); }
static std::wstring toLower(std::wstring s) {
    for (auto &c : s) c = (wchar_t)towlower(c);
    return s;
}
static std::wstring readline() {
    wchar_t buf[1024];
    DWORD n = 0;
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    if (!ReadConsoleW(h, buf, 1023, &n, NULL)) return L"";
    while (n > 0 && (buf[n - 1] == L'\n' || buf[n - 1] == L'\r')) n--;
    buf[n] = 0;
    return std::wstring(buf, n);
}
static fs::path tool_dir() {
    wchar_t p[MAX_PATH * 4];
    GetModuleFileNameW(NULL, p, MAX_PATH * 4);
    return fs::path(p).parent_path();
}

// ---------------- PE parsing ----------------
struct PeFile {
    std::ifstream f;
    struct Sec { uint32_t vs, va, rs, ro; };
    std::vector<Sec> secs;
    uint32_t expRva = 0, expSize = 0;
    uint64_t imageBase = 0;

    bool open(const fs::path &p) {
        f.open(p, std::ios::binary);
        if (!f) return false;
        uint8_t dos[0x40];
        f.read((char *)dos, 0x40);
        if (!f || dos[0] != 'M' || dos[1] != 'Z') return false;
        uint32_t e = *(uint32_t *)(dos + 0x3C);
        uint8_t hdr[24];
        f.seekg(e);
        f.read((char *)hdr, 24);
        if (!f || memcmp(hdr, "PE\0\0", 4) != 0) return false;
        uint16_t nsec = *(uint16_t *)(hdr + 6);
        uint16_t optSz = *(uint16_t *)(hdr + 20);
        std::vector<uint8_t> opt(optSz);
        f.read((char *)opt.data(), optSz);
        if (!f || optSz < 120) return false;
        uint16_t magic = *(uint16_t *)opt.data();
        imageBase = (magic == 0x20B) ? *(uint64_t *)(opt.data() + 24) : (uint64_t)*(uint32_t *)(opt.data() + 28);
        uint32_t ddOff = (magic == 0x20B) ? 112 : 96;
        if ((uint32_t)optSz < ddOff + 8) return false;
        expRva = *(uint32_t *)(opt.data() + ddOff);
        expSize = *(uint32_t *)(opt.data() + ddOff + 4);
        uint64_t secOff = (uint64_t)e + 24 + optSz;
        secs.clear();
        for (int i = 0; i < nsec; i++) {
            uint8_t s[40];
            f.seekg(secOff + (uint64_t)i * 40);
            f.read((char *)s, 40);
            if (!f) return false;
            Sec x;
            x.vs = *(uint32_t *)(s + 8);
            x.va = *(uint32_t *)(s + 12);
            x.rs = *(uint32_t *)(s + 16);
            x.ro = *(uint32_t *)(s + 20);
            secs.push_back(x);
        }
        return true;
    }
    bool r2o(uint32_t rva, uint32_t &off) const {
        for (auto &s : secs) {
            if (rva >= s.va) {
                uint32_t d = rva - s.va;
                if (d < s.vs && d < s.rs) { off = s.ro + d; return true; }
            }
        }
        return false;
    }
    bool rd(uint32_t rva, void *dst, size_t n) {
        uint32_t off;
        if (!r2o(rva, off)) return false;
        f.clear();
        f.seekg(off);
        f.read((char *)dst, (std::streamsize)n);
        return (size_t)f.gcount() == n;
    }
    bool getExportRva(const char *name, uint32_t &funcRva) {
        if (!expRva) return false;
        uint8_t ed[40];
        if (!rd(expRva, ed, 40)) return false;
        uint32_t nNames = *(uint32_t *)(ed + 24);
        uint32_t addrFuncs = *(uint32_t *)(ed + 28);
        uint32_t addrNames = *(uint32_t *)(ed + 32);
        uint32_t addrOrds = *(uint32_t *)(ed + 36);
        if (nNames > 20000) return false;
        for (uint32_t i = 0; i < nNames; i++) {
            uint32_t nr = 0;
            if (!rd(addrNames + i * 4, &nr, 4)) return false;
            char nb[128];
            memset(nb, 0, sizeof(nb));
            rd(nr, nb, 127);
            if (strcmp(nb, name) == 0) {
                uint16_t ord = 0;
                if (!rd(addrOrds + i * 2, &ord, 2)) return false;
                if (!rd(addrFuncs + (uint32_t)ord * 4, &funcRva, 4)) return false;
                return true;
            }
        }
        return false;
    }
};

struct SdkInfo {
    bool hasVer = false;
    uint32_t ver = 0;
    bool hasPath = false;
    std::wstring path;
    bool peOk = false;
};
static SdkInfo read_sdk(const fs::path &exe) {
    SdkInfo si;
    if (exe.empty()) return si;
    PeFile pe;
    if (!pe.open(exe)) return si;
    si.peOk = true;
    uint32_t fr = 0;
    if (pe.getExportRva("D3D12SDKVersion", fr)) {
        uint32_t v = 0;
        if (pe.rd(fr, &v, 4)) { si.ver = v; si.hasVer = true; }
    }
    if (pe.getExportRva("D3D12SDKPath", fr)) {
        char buf[260];
        memset(buf, 0, sizeof(buf));
        uint64_t ptr = 0;
        bool got = false;
        // D3D12SDKPath is normally exported as `const char*` (a pointer variable)
        if (pe.rd(fr, &ptr, 8) && ptr > pe.imageBase && (ptr - pe.imageBase) < 0x10000000ULL) {
            uint32_t srva = (uint32_t)(ptr - pe.imageBase);
            uint32_t off = 0;
            if (pe.r2o(srva, off)) {
                pe.f.clear();
                pe.f.seekg(off);
                pe.f.read(buf, 259);
                got = true;
            }
        }
        if (!got || buf[0] < 0x20 || buf[0] > 0x7e) {
            // fallback: string stored inline at the export RVA
            memset(buf, 0, sizeof(buf));
            pe.rd(fr, buf, 259);
        }
        si.hasPath = true;
        si.path = u8tow(std::string(buf));
    }
    return si;
}

// ---------------- manifest ----------------
static std::vector<std::wstring> read_manifest(const fs::path &dir) {
    std::vector<std::wstring> v;
    std::ifstream f(dir / L"dx11fix_manifest.txt", std::ios::binary);
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        v.push_back(u8tow(line));
    }
    return v;
}
static bool write_manifest(const fs::path &dir, const std::vector<std::wstring> &v) {
    std::ofstream f(dir / L"dx11fix_manifest.txt", std::ios::binary | std::ios::trunc);
    if (!f) return false;
    std::string all = "# DX11Fix manifest (do not edit)\r\n";
    for (auto &l : v) all += wtou8(l) + "\r\n";
    f.write(all.data(), (std::streamsize)all.size());
    return (bool)f;
}
static std::wstring norm_rel(std::wstring s) {
    for (auto &c : s) if (c == L'\\') c = L'/';
    while (!s.empty() && s.front() == L'/') s.erase(s.begin());
    return s;
}
static bool write_bytes(const fs::path &p, const void *data, size_t n) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write((const char *)data, (std::streamsize)n);
    return (bool)f;
}
static bool read_file_bytes(const fs::path &p, std::vector<uint8_t> &out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    std::streamoff n = f.tellg();
    if (n <= 0) return false;
    f.seekg(0);
    out.resize((size_t)n);
    f.read((char *)out.data(), n);
    return (bool)f;
}

struct Installer {
    fs::path dir;
    std::vector<std::wstring> man;
    std::wstring lastErr;
    fs::path toolDir;
    std::wstring method;
    Installer(const fs::path &d, const fs::path &td) : dir(d), toolDir(td) { man = read_manifest(dir); }

    bool install_bytes(const std::wstring &relIn, const void *data, size_t n) {
        std::wstring rel = norm_rel(relIn);
        fs::path full = dir / fs::path(rel);
        std::error_code ec;
        if (fs::exists(full, ec)) {
            std::wstring bakRel = rel + L".dx11fix.bak";
            fs::path bak = dir / fs::path(bakRel);
            int k = 1;
            while (fs::exists(bak, ec)) { bakRel = rel + L".dx11fix.bak" + std::to_wstring(k++); bak = dir / fs::path(bakRel); }
            fs::create_directories(full.parent_path(), ec);
            fs::rename(full, bak, ec);
            if (ec) { lastErr = L"备份已存在文件失败: " + full.wstring(); return false; }
            bool need = true;
            for (auto &l : man) if (l == L"backup=" + rel + L"|" + bakRel) need = false;
            if (need) man.push_back(L"backup=" + rel + L"|" + bakRel);
            outl(L"  [备份] " + rel + L" -> " + bakRel);
        }
        if (!write_bytes(full, data, n)) { lastErr = L"写入失败: " + full.wstring(); return false; }
        bool dup = false;
        for (auto &l : man) if (l == L"added=" + rel) dup = true;
        if (!dup) man.push_back(L"added=" + rel);
        outl(L"  [写入] " + rel + L"  (" + std::to_wstring(n) + L" 字节)");
        return true;
    }
    bool save() {
        if (!method.empty()) {
            std::vector<std::wstring> out;
            for (auto &l : man) if (l.rfind(L"method=", 0) != 0) out.push_back(l);
            out.push_back(L"method=" + method);
            man = out;
        }
        return write_manifest(dir, man);
    }
};

// ---------------- environment checks ----------------
struct VkState { bool loader = false; bool icd = false; std::wstring detail; };
static VkState check_vulkan(const fs::path &gameDir) {
    VkState s;
    std::error_code ec;
    if (fs::exists(gameDir / L"vulkan-1.dll", ec)) { s.loader = true; }
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    if (fs::exists(fs::path(sys) / L"vulkan-1.dll", ec)) s.loader = true;

    wchar_t envbuf[2048];
    DWORD n1 = GetEnvironmentVariableW(L"VK_ICD_FILENAMES", envbuf, 2048);
    DWORD n2 = GetEnvironmentVariableW(L"VK_DRIVER_FILES", envbuf, 2048);
    if (n1 > 0 || n2 > 0) { s.icd = true; s.detail = L"env VK_ICD_FILENAMES/VK_DRIVER_FILES"; }

    HKEY k;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\Vulkan\\Drivers", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        DWORD vals = 0, sub = 0;
        if (RegQueryInfoKeyW(k, NULL, NULL, NULL, &sub, NULL, NULL, &vals, NULL, NULL, NULL, NULL) == ERROR_SUCCESS && vals > 0) {
            s.icd = true;
            if (s.detail.empty()) s.detail = L"HKLM\\SOFTWARE\\Khronos\\Vulkan\\Drivers";
        }
        RegCloseKey(k);
    }
    return s;
}
static bool has_hw_opengl(std::wstring &detail) {
    detail.clear();
    HKEY k;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\OpenGLDrivers", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        DWORD sub = 0, vals = 0;
        RegQueryInfoKeyW(k, NULL, NULL, NULL, &sub, NULL, NULL, &vals, NULL, NULL, NULL, NULL);
        RegCloseKey(k);
        if (sub > 0 || vals > 0) { detail = L"OpenGLDrivers 注册项非空"; return true; }
    }
    return false;
}

// ---------------- target resolution ----------------
static bool resolve_target(const std::wstring &in, fs::path &exe, fs::path &dir, std::wstring &err) {
    std::error_code ec;
    fs::path p(in);
    if (!fs::exists(p, ec)) { err = L"路径不存在: " + in; return false; }
    if (!fs::is_directory(p, ec)) {
        exe = fs::absolute(p, ec);
        dir = exe.parent_path();
        return true;
    }
    fs::path root = fs::absolute(p, ec);
    struct Cand { fs::path path; uintmax_t size; int cat; };
    std::vector<Cand> cands;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
    if (ec) { err = L"无法遍历目录: " + root.wstring(); return false; }
    for (; it != end; it.increment(ec)) {
        if (ec) { ec.clear(); continue; }
        std::error_code ec2;
        if (!it->is_regular_file(ec2)) continue;
        std::wstring ext = toLower(it->path().extension().wstring());
        if (ext != L".exe") continue;
        // depth limit (<= 6 levels below root)
        std::wstring rel = it->path().wstring();
        if (rel.size() > root.wstring().size()) rel = rel.substr(root.wstring().size());
        int depth = 0;
        for (auto c : rel) if (c == L'\\' || c == L'/') depth++;
        if (depth > 6) continue;
        std::wstring lp = toLower(it->path().wstring());
        std::wstring fn = toLower(it->path().filename().wstring());
        int cat = 2;
        if (lp.find(L"\\binaries\\win64\\") != std::wstring::npos || lp.find(L"/binaries/win64/") != std::wstring::npos ||
            lp.find(L"\\binaries\\x64\\") != std::wstring::npos || lp.find(L"/binaries/x64/") != std::wstring::npos)
            cat = 0;
        else if (fn.find(L"-shipping") != std::wstring::npos || fn.find(L"-win64") != std::wstring::npos)
            cat = 1;
        uintmax_t sz = it->file_size(ec2);
        if (ec2) sz = 0;
        cands.push_back({ it->path(), sz, cat });
    }
    if (cands.empty()) { err = L"目录及其子目录中未找到 .exe，请直接指定游戏主程序 exe 路径"; return false; }
    // pick best: lowest cat first, then largest file
    Cand best = cands[0];
    for (auto &c : cands) {
        if (c.cat < best.cat || (c.cat == best.cat && c.size > best.size)) best = c;
    }
    exe = best.path;
    dir = exe.parent_path();
    if (cands.size() > 1) outl(L"[定位] 找到 " + std::to_wstring(cands.size()) + L" 个 exe，已选: " + exe.filename().wstring() + L" (目录 " + dir.wstring() + L")");
    return true;
}

static std::wstring join_list(const std::vector<std::wstring> &v, const std::wstring &sep) {
    std::wstring r;
    for (size_t i = 0; i < v.size(); i++) { if (i) r += sep; r += v[i]; }
    return r;
}

// ---------------- methods ----------------
static bool method_d3d11on12(const fs::path &exe, const fs::path &dir, const fs::path &toolDir,
                             const std::wstring &coreOpt) {
    SdkInfo si = read_sdk(exe);
    outl(L"[D3D11On12] 游戏主程序: " + exe.wstring());
    if (!si.peOk) outl(L"  (读取 PE 头失败，按“无 Agility SDK 声明”处理)");
    else if (si.hasVer) {
        outl(L"  检测到 D3D12SDKVersion = " + std::to_wstring(si.ver));
        if (si.hasPath) outl(L"  检测到 D3D12SDKPath    = " + si.path);
        else outl(L"  (未导出 D3D12SDKPath，默认按 exe 同目录处理)");
    } else {
        outl(L"  exe 未声明 D3D12SDKVersion（无需 Agility SDK 匹配，直接用系统 D3D12Core）");
    }

    std::vector<uint8_t> coreData;
    std::wstring coreRel;
    bool needCore = si.hasVer;

    // compute target rel path for D3D12Core.dll from D3D12SDKPath
    if (needCore) {
        std::wstring rel = L"";
        if (si.hasPath && !si.path.empty()) {
            std::wstring p = si.path;
            for (auto &c : p) if (c == L'/') c = L'\\';
            if (p.rfind(L".\\", 0) == 0) p = p.substr(2);
            else if (p.rfind(L".", 0) == 0) p = p.substr(1);
            while (!p.empty() && (p.front() == L'\\' || p.front() == L'/')) p.erase(p.begin());
            if (!p.empty() && p.back() != L'\\') p += L'\\';
            rel = p + L"D3D12Core.dll";
        } else {
            rel = L"D3D12Core.dll";
        }
        coreRel = rel;

        // 1) explicit --core
        if (!coreOpt.empty()) {
            if (!read_file_bytes(fs::path(coreOpt), coreData)) {
                outl(L"  [错误] 读取 --core 指定的文件失败: " + coreOpt);
                return false;
            }
        }
        // 2) bundled Agility SDK (D3D12Core 1.618.5 -> SDKVersion 618)
        if (coreData.empty() && si.ver == 618) {
            coreData.assign(p_core_start, p_core_end);
            outl(L"  使用内置 D3D12Core.dll (Agility SDK 1.618.5)");
        }
        // 3) redist folder next to tool
        if (coreData.empty()) {
            std::vector<fs::path> cands = {
                toolDir / L"redist" / L"D3D12" / (L"1." + std::to_wstring(si.ver)) / L"x64" / L"D3D12Core.dll",
                toolDir / L"redist" / L"D3D12" / (L"1." + std::to_wstring(si.ver)) / L"D3D12Core.dll",
                toolDir / L"redist" / L"D3D12" / std::to_wstring(si.ver) / L"D3D12Core.dll",
                toolDir / L"redist" / (L"1." + std::to_wstring(si.ver)) / L"x64" / L"D3D12Core.dll",
            };
            for (auto &c : cands) {
                if (read_file_bytes(c, coreData)) { outl(L"  从 redist 取到 D3D12Core.dll: " + c.wstring()); break; }
                coreData.clear();
            }
        }
        if (coreData.empty()) {
            outl(L"  [需要匹配的 D3D12Core.dll] 该游戏声明 Agility SDK 版本 " + std::to_wstring(si.ver) +
                 L"，本工具仅内置 618 版。");
            outl(L"  请下载 NuGet 包 Microsoft.Direct3D.D3D12 版本 1." + std::to_wstring(si.ver) +
                 L".x，解出 build/native/bin/x64/D3D12Core.dll，然后：");
            outl(L"    DX11Fix.exe install <游戏> --method dx12 --core <D3D12Core.dll路径>");
            outl(L"  或把它放到工具旁 redist\\D3D12\\1." + std::to_wstring(si.ver) + L"\\x64\\D3D12Core.dll 后重试。");
            return false;
        }
    }

    Installer inst(dir, toolDir);
    inst.method = L"dx12";
    if (needCore) {
        if (!inst.install_bytes(coreRel, coreData.data(), coreData.size())) { outl(L"  [错误] " + inst.lastErr); return false; }
    }
    if (!inst.install_bytes(L"d3d11.dll", p_wrap_start, (size_t)(p_wrap_end - p_wrap_start))) {
        outl(L"  [错误] " + inst.lastErr); return false;
    }
    if (!inst.save()) { outl(L"  [错误] 写 manifest 失败"); return false; }
    outl(L"  [完成] 已安装 D3D11On12 包装 (D3D11 -> D3D12)。");
    outl(L"  说明: 游戏照常启动即可；首次运行会在游戏目录生成 d3d11on12_wrapper.log。");
    return true;
}

static bool method_dxvk(const fs::path &exe, const fs::path &dir, const fs::path &toolDir) {
    (void)exe;
    outl(L"[DXVK] 安装 D3D11 -> Vulkan 翻译层 (DXVK 1.10.3)");
    VkState vk = check_vulkan(dir);
    outl(L"  Vulkan 加载器 vulkan-1.dll: " + std::wstring(vk.loader ? L"有" : L"无"));
    outl(L"  Vulkan ICD 驱动: " + std::wstring(vk.icd ? (L"有 (" + vk.detail + L")").c_str() : L"未检测到"));
    if (!vk.loader || !vk.icd) {
        outl(L"  [警告] 未检测到可用的硬件 Vulkan 驱动；DXVK 依赖 Vulkan，继续安装大概率无法进游戏！");
        outl(L"  [警告] （软 Vulkan/SwiftShader/lavapipe 性能极差，不建议）");
    }
    Installer inst(dir, toolDir);
    inst.method = L"dxvk";
    if (!inst.install_bytes(L"d3d11.dll", p_dxvk11_start, (size_t)(p_dxvk11_end - p_dxvk11_start))) {
        outl(L"  [错误] " + inst.lastErr); return false;
    }
    if (!inst.install_bytes(L"dxgi.dll", p_dxvkdxgi_start, (size_t)(p_dxvkdxgi_end - p_dxvkdxgi_start))) {
        outl(L"  [错误] " + inst.lastErr); return false;
    }
    if (!inst.save()) { outl(L"  [错误] 写 manifest 失败"); return false; }
    outl(L"  [完成] 已安装 DXVK。");
    return true;
}

// soft OpenGL = Mesa llvmpipe (software rendering) for machines without hardware GL
static bool install_soft_gl(Installer &inst, bool soft, std::wstring &err) {
    if (!soft) return true;
    outl(L"  [软解] 复制 Mesa llvmpipe 软件 OpenGL (opengl32.dll + libgallium_wgl.dll)");
    if (!inst.install_bytes(L"opengl32.dll", p_mgl32_start, (size_t)(p_mgl32_end - p_mgl32_start))) { err = inst.lastErr; return false; }
    if (!inst.install_bytes(L"libgallium_wgl.dll", p_mgallium_start, (size_t)(p_mgallium_end - p_mgallium_start))) { err = inst.lastErr; return false; }
    return true;
}
static bool method_wine_gl(const fs::path &exe, const fs::path &dir, const fs::path &toolDir,
                           const std::wstring &api, bool softGL) {
    (void)exe;
    outl(L"[WineD3D/" + api + L"] D3D -> OpenGL 翻译层 (WineD3D 11.23-staging x64)");
    std::wstring glDetail;
    bool hwgl = has_hw_opengl(glDetail);
    outl(L"  系统硬件 OpenGL 驱动: " + std::wstring(hwgl ? (L"有 (" + glDetail + L")").c_str()
                                                   : L"未检测到（Windows 默认只有 GDI Generic 1.1 软件版）"));
    if (!hwgl && !softGL) {
        outl(L"  [提示] 本机无硬件 OpenGL：加 --software-gl 可用 Mesa llvmpipe 软解运行（很慢，仅用于验证/测试）。");
    }
    if (hwgl && softGL) outl(L"  [提示] 已指定 --software-gl，将优先使用 Mesa 软解 OpenGL。");

    struct Item { const wchar_t *name; const unsigned char *b, *e; };
    std::vector<Item> items;
    if (api == L"dx11") {
        items = { {L"d3d11.dll", p_w11_start, p_w11_end},
                  {L"dxgi.dll", p_wdxgi_start, p_wdxgi_end},
                  {L"wined3d.dll", p_wwined3d_start, p_wwined3d_end} };
        outl(L"  方法: 仅对 DX11 游戏有效（保留游戏 D3D11，经 WineD3D 转到 OpenGL）");
    } else if (api == L"dx10") {
        items = { {L"d3d10.dll", p_w10_start, p_w10_end},
                  {L"d3d10_1.dll", p_w10_1_start, p_w10_1_end},
                  {L"d3d10core.dll", p_w10core_start, p_w10core_end},
                  {L"wined3d.dll", p_wwined3d_start, p_wwined3d_end} };
        outl(L"  方法: 仅对 DX10 游戏有效（DX11 游戏请用 --method ogl / dx12 / dxvk）");
    } else { // dx9
        items = { {L"d3d9.dll", p_w9_start, p_w9_end},
                  {L"wined3d.dll", p_wwined3d_start, p_wwined3d_end} };
        outl(L"  方法: 仅对 DX9 游戏有效（DX11 游戏请用 --method ogl / dx12 / dxvk）");
    }
    Installer inst(dir, toolDir);
    inst.method = api;
    for (auto &it : items) {
        if (!inst.install_bytes(it.name, it.b, (size_t)(it.e - it.b))) { outl(L"  [错误] " + inst.lastErr); return false; }
    }
    std::wstring err;
    if (!install_soft_gl(inst, softGL, err)) { outl(L"  [错误] " + err); return false; }
    if (!inst.save()) { outl(L"  [错误] 写 manifest 失败"); return false; }
    outl(L"  [完成] 已安装 WineD3D (" + api + L" -> OpenGL)" + std::wstring(softGL ? L" + Mesa 软解 OpenGL" : L""));
    outl(L"  说明: 游戏照常启动即可；WineD3D 需要 OpenGL 3.x+（硬件或 Mesa 软解）。");
    return true;
}

static bool method_uninstall(const fs::path &dir) {
    auto man = read_manifest(dir);
    if (man.empty()) {
        outl(L"未找到 dx11fix_manifest.txt —— 该目录不是用本工具安装的状态。");
        outl(L"手动排查：查看 " + (dir / L"d3d11.dll").wstring() + L" 是否存在等。");
        return false;
    }
    std::error_code ec;
    int removed = 0, restored = 0;
    for (auto &l : man) {
        if (l.rfind(L"added=", 0) == 0) {
            fs::path p = dir / fs::path(norm_rel(l.substr(6)));
            if (fs::exists(p, ec)) { fs::remove(p, ec); if (!ec) { removed++; outl(L"  [删除] " + l.substr(6)); } }
        }
    }
    for (auto it = man.rbegin(); it != man.rend(); ++it) {
        const std::wstring &l = *it;
        if (l.rfind(L"backup=", 0) == 0) {
            std::wstring rest = l.substr(7);
            auto pos = rest.find(L'|');
            if (pos == std::wstring::npos) continue;
            fs::path orig = dir / fs::path(norm_rel(rest.substr(0, pos)));
            fs::path bak = dir / fs::path(norm_rel(rest.substr(pos + 1)));
            if (fs::exists(bak, ec)) {
                if (fs::exists(orig, ec)) fs::remove(orig, ec);
                fs::rename(bak, orig, ec);
                if (!ec) { restored++; outl(L"  [还原] " + rest.substr(0, pos)); }
            }
        }
    }
    fs::remove(dir / L"dx11fix_manifest.txt", ec);
    outl(L"卸载完成：删除 " + std::to_wstring(removed) + L" 个文件，还原 " + std::to_wstring(restored) + L" 个备份。");
    return true;
}

static bool method_status(const fs::path &exe, const fs::path &dir) {
    outl(L"游戏目录: " + dir.wstring());
    outl(L"主程序  : " + exe.wstring());
    SdkInfo si = read_sdk(exe);
    if (si.peOk) {
        outl(L"PE 解析 : OK");
        outl(L"D3D12SDKVersion: " + std::wstring(si.hasVer ? std::to_wstring(si.ver).c_str() : L"(无导出)"));
        outl(L"D3D12SDKPath   : " + (si.hasPath ? si.path : L"(无导出)"));
    } else outl(L"PE 解析 : 失败");
    VkState vk = check_vulkan(dir);
    outl(L"Vulkan: loader=" + std::wstring(vk.loader ? L"有" : L"无") + L", icd=" + std::wstring(vk.icd ? L"有" : L"无"));
    std::wstring glDetail;
    outl(L"硬件OpenGL: " + std::wstring(has_hw_opengl(glDetail) ? L"有" : L"无"));
    auto man = read_manifest(dir);
    if (man.empty()) outl(L"manifest: 无（未用本工具安装，或已卸载）");
    else {
        outl(L"manifest:");
        for (auto &l : man) outl(L"  " + l);
    }
    std::error_code ec;
    auto pr = [&](const std::wstring &rel) {
        fs::path p = dir / rel;
        if (fs::exists(p, ec)) {
            uintmax_t sz = fs::file_size(p, ec);
            outl(L"  " + rel + L": 存在 (" + std::to_wstring(sz) + L" 字节)");
        } else outl(L"  " + rel + L": 不存在");
    };
    pr(L"d3d11.dll");
    pr(L"dxgi.dll");
    pr(L"D3D12/x64/D3D12Core.dll");
    pr(L"d3d11.dll.dx11fix.bak");

    // ---- current scheme (menu numbering 2..6) ----
    std::wstring mm;
    for (auto &l : man) if (l.rfind(L"method=", 0) == 0) mm = toLower(l.substr(7));
    std::vector<std::wstring> added;
    for (auto &l : man) if (l.rfind(L"added=", 0) == 0) added.push_back(toLower(l.substr(6)));
    auto has = [&](const std::wstring &name) {
        for (auto &a : added) if (a == name || a.size() > name.size() + 1 && a.substr(a.size() - name.size() - 1) == L"/" + name) return true;
        return false;
    };
    int scheme = 0;
    if (mm == L"dx12") scheme = 2;
    else if (mm == L"dxvk") scheme = 3;
    else if (mm == L"dx11" || mm == L"ogl" || mm == L"wined3d") scheme = 4;
    else if (mm == L"dx10") scheme = 5;
    else if (mm == L"dx9") scheme = 6;
    else if (!added.empty()) {
        if (has(L"wined3d.dll")) {
            if (has(L"d3d9.dll")) scheme = 6;
            else if (has(L"d3d10.dll") || has(L"d3d10_1.dll") || has(L"d3d10core.dll")) scheme = 5;
            else if (has(L"d3d11.dll")) scheme = 4;
        } else if (has(L"dxgi.dll") && has(L"d3d11.dll")) scheme = 3;
        else if (has(L"d3d11.dll")) scheme = 2;
    }
    if (scheme == 2) outl(L"当前属于 2 方案（D3D11On12 / DX12）");
    else if (scheme == 3) outl(L"当前属于 3 方案（DXVK / Vulkan）");
    else if (scheme == 4) outl(L"当前属于 4 方案（WineD3D / OpenGL, DX11）");
    else if (scheme == 5) outl(L"当前属于 5 方案（WineD3D / OpenGL, DX10）");
    else if (scheme == 6) outl(L"当前属于 6 方案（WineD3D / OpenGL, DX9）");
    else outl(L"当前未安装任何方案（原生状态）");
    return true;
}

static void print_help() {
    outl(L"DX11Fix — DX11 渲染异常通用修复器 (D3D11On12 / DXVK / WineD3D)");
    outl(L"用法:");
    outl(L"  DX11Fix.exe                              交互菜单");
    outl(L"  DX11Fix.exe status  <游戏exe或目录>");
    outl(L"  DX11Fix.exe install <游戏exe或目录> [--method dx12|dxvk|ogl|dx9|dx10] [--software-gl]");
    outl(L"                                      [--core D3D12Core.dll]");
    outl(L"  DX11Fix.exe uninstall <游戏exe或目录>");
    outl(L"方法:");
    outl(L"  dx12  D3D11On12 包装: D3D11 调用转到 D3D12 驱动（推荐; 本机已验证修复立绘黑块）");
    outl(L"        自动读取主程序导出的 D3D12SDKVersion/D3D12SDKPath 并放置匹配的 D3D12Core.dll");
    outl(L"        (内置 Agility SDK 1.618.5 = SDKVersion 618；其它版本用 --core 指定)");
    outl(L"  dxvk  DXVK 1.10.3: D3D11 -> Vulkan（需要系统有硬件 Vulkan 驱动/ICD）");
    outl(L"  ogl   WineD3D:  DX11 -> OpenGL（d3d11.dll+dxgi.dll+wined3d.dll）");
    outl(L"  dx10  WineD3D:  DX10 游戏 -> OpenGL（d3d10.dll+d3d10_1.dll+d3d10core.dll+wined3d.dll）");
    outl(L"  dx9   WineD3D:  DX9  游戏 -> OpenGL（d3d9.dll+wined3d.dll）");
    outl(L"  说明: WineD3D 方法需要 OpenGL 3.x+；无硬件 OpenGL 的机器加 --software-gl");
    outl(L"        使用内置 Mesa llvmpipe 软解 OpenGL（opengl32.dll+libgallium_wgl.dll，很慢，仅供测试）");
}

// ---------------- interactive ----------------
static void interactive() {
    const fs::path td = tool_dir();
    outl(L"============ DX11Fix — DX11 渲染异常修复器 ============");
    outl(L"  1) 查看状态");
    outl(L"  2) 安装 D3D11On12 (DX12, 推荐)");
    outl(L"  3) 安装 DXVK (Vulkan)");
    outl(L"  4) 安装 WineD3D OGL  (DX11 -> OpenGL)");
    outl(L"  5) 安装 WineD3D DX10 (DX10 游戏 -> OpenGL)");
    outl(L"  6) 安装 WineD3D DX9  (DX9 游戏 -> OpenGL)");
    outl(L"  7) 卸载 (按 manifest 还原)");
    outl(L"  8) 查看帮助");
    outl(L"  0) 退出");
    while (true) {
        out(L"\n选择 [0-8]: ");
        std::wstring c = readline();
        if (c == L"0" || c.empty()) break;
        if (c < L"1" || c > L"8") { outl(L"无效选择"); continue; }
        if (c == L"8") { print_help(); continue; }
        out(L"请输入游戏主程序 exe 或游戏目录路径: ");
        std::wstring path = readline();
        if (!path.empty() && path.front() == L'"' && path.back() == L'"') path = path.substr(1, path.size() - 2);
        fs::path exe, dir;
        std::wstring err;
        if (!resolve_target(path, exe, dir, err)) { outl(L"[错误] " + err); continue; }
        if (c == L"1") method_status(exe, dir);
        else if (c == L"2") method_d3d11on12(exe, dir, td, L"");
        else if (c == L"3") method_dxvk(exe, dir, td);
        else if (c == L"7") method_uninstall(dir);
        else {
            out(L"是否使用 Mesa 软解 OpenGL（无硬件 OpenGL 时用它测试）? [y/N]: ");
            std::wstring yn = toLower(readline());
            bool soft = (!yn.empty() && yn[0] == L'y');
            if (c == L"4") method_wine_gl(exe, dir, td, L"dx11", soft);
            else if (c == L"5") method_wine_gl(exe, dir, td, L"dx10", soft);
            else if (c == L"6") method_wine_gl(exe, dir, td, L"dx9", soft);
        }
    }
    outl(L"再见。");
}

int wmain(int argc, wchar_t **argv) {
    SetConsoleOutputCP(CP_UTF8);
    if (argc <= 1) { interactive(); return 0; }
    std::wstring cmd = toLower(argv[1]);
    if (cmd == L"help" || cmd == L"-h" || cmd == L"--help" || cmd == L"/?") { print_help(); return 0; }
    if (argc < 3) { print_help(); return 1; }
    std::wstring target = argv[2];
    std::wstring method = L"dx12", coreOpt, dllOpt;
    bool softGL = false;
    for (int i = 3; i < argc; i++) {
        std::wstring a = toLower(argv[i]);
        if (a == L"--method" && i + 1 < argc) method = toLower(argv[++i]);
        else if (a == L"--core" && i + 1 < argc) coreOpt = argv[++i];
        else if (a == L"--dll" && i + 1 < argc) dllOpt = argv[++i];
        else if (a == L"--software-gl") softGL = true;
    }
    fs::path exe, dir;
    std::wstring err;
    if (!resolve_target(target, exe, dir, err)) { outl(L"[错误] " + err); return 1; }
    const fs::path td = tool_dir();
    if (cmd == L"status") return method_status(exe, dir) ? 0 : 1;
    if (cmd == L"uninstall") return method_uninstall(dir) ? 0 : 1;
    if (cmd == L"install") {
        if (method == L"dx12" || method == L"d3d11on12") return method_d3d11on12(exe, dir, td, coreOpt) ? 0 : 1;
        if (method == L"dxvk" || method == L"vulkan") return method_dxvk(exe, dir, td) ? 0 : 1;
        if (method == L"ogl" || method == L"opengl" || method == L"wined3d") return method_wine_gl(exe, dir, td, L"dx11", softGL) ? 0 : 1;
        if (method == L"dx10") return method_wine_gl(exe, dir, td, L"dx10", softGL) ? 0 : 1;
        if (method == L"dx9") return method_wine_gl(exe, dir, td, L"dx9", softGL) ? 0 : 1;
        outl(L"未知方法: " + method); return 1;
    }
    print_help();
    return 1;
}
