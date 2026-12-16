# 《酒鬼女神的酒诡》D3D11 渲染错误修复工具（DX11Fix）

> 面向《酒鬼女神的酒诡》（PUKEY GODDESS SHOT TRICK / 酒鬼女神的酒诡）等 DX11 游戏在部分显卡/驱动上出现的 **2D 立绘阶梯状黑块/贴图错误** 的"换驱动路径"修复工具。单文件 `DX11Fix.exe`（x64，自包含），**只写游戏目录**，不改系统与驱动，可一键卸载还原。

![修复前](docs/before.jpg)
![修复后](docs/after.jpg)

> 上图：修复前（梵·醺儿对话特写立绘被阶梯状黑块吞掉肩颈/胸口，左）；修复后（同一画面正常渲染，右）。

---

## 这是什么问题

在部分显卡/驱动组合下，《酒鬼女神的酒诡》中 **梵·醺儿的 2D 大立绘**（对话特写等）会出现轴对齐的**阶梯状黑色矩形块**：脸/发/衣装的某些区域被黑色块吞掉；菜单、文字、3D 场景、静态插画则正常。

- 实测平台：Redmi K20 Pro（骁龙 855 / Adreno 640）跑 Windows 11 on ARM，驱动 26.20.1840.0（`qcdxkm8150`），UE 5.8.4 Shipping，游戏 ver 1.0.1。
- Steam 社区也有 **PC 玩家**（含 AMD R9 270X）报同款"立绘 glitch 到背景上 / 紫色贴图 / 贴图加载不全"；他们用 **DXVK 1.10.3** 把 D3D11 转到 Vulkan 后症状消失。
- 结论：这是**游戏自身 D3D11 立绘绘制方式**在某些原生 D3D11 驱动上暴露的兼容性问题（着色器/纹理更新时序等，具体未定位到单行），不是硬件损坏；同一份游戏在现代桌面驱动（如 RX 5700 XT / i5-10400F）上正常。
- 本机（Adreno WoA）没有硬件 Vulkan 驱动（驱动包只有 D3D11/D3D12），DXVK 走不通；但**Adreno 的 D3D12 驱动存在**，于是改用 **D3D11On12**：保留游戏原有 D3D11 RHI 和 SM5 着色器，只把底层调用翻译到 D3D12 驱动 —— 立绘黑块消失，性能与原生 D3D11 相当。

## 原理

`DX11Fix.exe` 自包含，内置 5 套"把 D3D11 换到另一条驱动/API 路径"的翻译材料：

| 编号（菜单） | 方法名 | 内容 | 本机状态 |
|---|---|---|---|
| 2 | `dx12` | 自编译的 **D3D11On12 透明包装 `d3d11.dll`**（实现 `D3D11CreateDevice` / `D3D11CreateDeviceAndSwapChain`，经微软 `D3D11On12CreateDevice` 转到 D3D12）+ 匹配的 **Agility SDK `D3D12Core.dll`** | ✅ 已在《酒鬼女神的酒诡》验证修复立绘黑块 |
| 3 | `dxvk` | **DXVK 1.10.3**（`d3d11.dll` + `dxgi.dll`，D3D11 → Vulkan） | ❓ 本机无 Vulkan ICD 未测 |
| 4 | `ogl` | **WineD3D 11.23-staging x64** 的 DX11 路由（`d3d11.dll` + `dxgi.dll` + `wined3d.dll`，DX11 → OpenGL） | ⚠ 仅开屏页级验证 |
| 5 | `dx10` | WineD3D 的 DX10 路由（`d3d10.dll` + `d3d10_1.dll` + `d3d10core.dll` + `wined3d.dll`，**仅 DX10 游戏**） | ❓ 未验证 |
| 6 | `dx9` | WineD3D 的 DX9 路由（`d3d9.dll` + `wined3d.dll`，**仅 DX9 游戏**） | ❓ 未验证 |
| — | `--software-gl` | **Mesa 26.3.1 软解 OpenGL**（`opengl32.dll` + `libgallium_wgl.dll`），给没有硬件 OpenGL 的机器做测试用 | ⚠ 见下 |

两个关键点（`dx12` 方法自动处理）：

1. **Agility SDK 匹配**：游戏 exe 导出了 `D3D12SDKVersion=618` 和 `D3D12SDKPath=.\D3D12\x64\`，但 `Binaries\Win64\D3D12` 是空目录、系统自带的 D3D12Core 又低于该版本，导致游戏进程内任何 `D3D12CreateDevice` 都返回 `0x887E0003`（`INVALID_REDIST`）。工具会读取这两个导出，把**匹配版本的 `D3D12Core.dll`**（内置 `Microsoft.Direct3D.D3D12 1.618.5`）放到 `D3D12SDKPath` 指定目录。
2. **交换链**：包装 DLL 按 `D3D11CreateDevice` + `D3D11CreateDeviceAndSwapChain`（Win11 下用 `IDXGIFactory2::CreateSwapChainForHwnd` + `FLIP_DISCARD`）实现，并写调试日志 `d3d11on12_wrapper.log`。

> 顺带说明：给游戏加 `-dx12` / `-vulkan` / `-opengl` **没用**——该游戏打包时只配置了 D3D11 RHI（pak 里只有 SM5 着色器、`D3D12` 目录为空），启动会直接报 `not configured to support it`。本工具走的是"保留 D3D11 RHI 的 D3D11On12 翻译"，不是引擎原生 D3D12。

---

## ⚠️ 还未经验证测试，请自行测试 的部分

> 下面这些**没有经过充分验证**，请自行测试、后果自负：

- **`dxvk`（Vulkan）方法**：测试机没有可用的硬件 Vulkan 驱动/ICD，**从未实际跑通**。需要系统装有硬件 Vulkan 驱动；无 Vulkan 时工具会警告，装了基本进不去（软 Vulkan / SwiftShader / lavapipe 极慢，不推荐）。
- **`ogl`（WineD3D DX11→OpenGL）方法**：仅在测试机上用 `--software-gl` 验证到"能启动并正常渲染开屏提示页"；**完整对局/立绘/长时间性能未验证**，会出现少量 `glTexBufferRange RGBA8_SNORM` 等 GL 警告，速度较慢。
- **`dx10` / `dx9` 方法**：仅对应 DX10 / DX9 游戏；**没有真实游戏验证**，测试机上的最小自测程序在 WineD3D + Mesa 软解栈下未通过（D3D9 初始化退出；D3D10 缺 `d3dcompiler_39.dll` 且 GL 上下文初始化失败）。
- **除《酒鬼女神的酒诡》以外的任何 DX11 游戏**：全部**未测试**。
- **除 Redmi K20 Pro（骁龙 855 / Adreno 640 / Win11 ARM 24H2 / 驱动 26.20.1840.0）以外的硬件**：未测试（不同厂商/驱动、NVIDIA/AMD/Intel/其它 ARM 设备都可能表现不同）。
- **`--software-gl` 的 Mesa 软解**：在测试机上 Mesa 自动落到了 D3D12(GLOn12) 后端；未在纯 CPU `llvmpipe` 回退路径下完整验证，也**不保证速度可用**（只建议用于验证）。
- 完整剧情流程、所有界面、游戏后续版本更新后的兼容性：未测试。

---

## 使用方法

`DX11Fix.exe`（x64，约 78MB，自包含，无需安装）。直接下载：**[Releases → DX11Fix.exe](https://github.com/OiiOiAi/PukeyGoddess-D3D11Fix/releases/latest)**（仓库源码中不含 exe，避免撑大 git 对象；也可自行按下方说明编译）。

### 交互模式（推荐）

双击 `DX11Fix.exe`，按菜单：`1 状态 / 2 D3D11On12(DX12) / 3 DXVK / 4 WineD3D OGL / 5 WineD3D DX10 / 6 WineD3D DX9 / 7 卸载 / 8 帮助 / 0 退出`，然后输入游戏 exe 或目录。选择 WineD3D 类方法时会问是否使用 Mesa 软解 OpenGL（`y/N`）。

### 命令行

```bat
:: 以 Steam 安装根目录为例（会自动递归找到真正的主程序）
DX11Fix.exe status    "D:\steam\steamapps\common\PUKEY_GODDESS_SHOT_TRICK"

:: 以 dx12（D3D11On12）方案安装（推荐）
DX11Fix.exe install   "D:\steam\steamapps\common\PUKEY_GODDESS_SHOT_TRICK" --method dx12

:: 其它方法
DX11Fix.exe install   "<游戏exe或目录>" --method dxvk
DX11Fix.exe install   "<游戏exe或目录>" --method ogl  --software-gl
DX11Fix.exe install   "<游戏exe或目录>" --method dx10 --software-gl
DX11Fix.exe install   "<游戏exe或目录>" --method dx9  --software-gl

:: 卸载（按 manifest 删除新增文件并逆序还原备份）
DX11Fix.exe uninstall "D:\steam\steamapps\common\PUKEY_GODDESS_SHOT_TRICK"
```

说明：

- `<游戏exe或目录>`：可给主程序 exe；或给游戏目录 / Steam 安装根目录——工具会**递归查找**真正主程序（优先 `Binaries\Win64\*-Shipping.exe`，否则选最大的 exe），并把安装/状态目录设为该 exe 所在目录。
- `status` 的最后一行会标明当前方案编号，例如：`当前属于 2 方案（D3D11On12 / DX12）`；未安装时为 `当前未安装任何方案（原生状态）`。
- `dx12` 若游戏声明的 `D3D12SDKVersion` 不是内置的 618，会提示用 `--core <D3D12Core.dll>` 指定，或放到工具旁 `redist\D3D12\1.<版本号>\x64\D3D12Core.dll`。
- 装完照常从 Steam 启动游戏即可（`dx12` 方法下游戏目录会生成 `d3d11on12_wrapper.log` 记录设备创建结果）。

### 备份与还原

- 安装前会把同名原文件改名为 `<文件名>.dx11fix.bak`（多次覆盖依次 `.bak1`、`.bak2`…），并在游戏目录写 `dx11fix_manifest.txt`（含 `method=` 记录当前方案）。
- 卸载按 manifest：删除新增文件 → **逆序还原**备份 → 删除 manifest，回到安装前状态。
- **建议安装前自行备份游戏存档**（例如 `%USERPROFILE%\AppData\LocalLow\AllianceArts\PUKEY_GODDESS_SHOT_TRICK\`）。

---

## 从源码构建

工具主体是 C++17，用 MinGW-w64（x64）静态编译；payload 通过 GAS `.incbin` 嵌入。

```
:: 1) 准备 payload（见下方表格，放到 src/payload/ 下，文件名如下）
:: 2) 汇编 payload
gcc -c src/payload.S -o payload.o
:: 3) 编译主程序（工作目录：src/，payload/ 与 payload.S 同级）
g++ -O2 -s -municode -static -static-libgcc -static-libstdc++ -o DX11Fix.exe dx11fix.cpp payload.o -lshell32 -ladvapi32
```

测试机使用：MinGW-w64 16.2.0（x86_64-posix-seh-ucrt，niXman mingw-builds-binaries）。

`src/` 内文件：

- `dx11fix.cpp`：主程序（PE 导出解析、目录定位、manifest/备份/卸载、各方法安装、状态）。
- `payload.S`：用 `.incbin` 内嵌 payload 列表。
- `d3d11on12_wrap.cpp`：`dx12` 方法用的 `d3d11.dll` 包装（基于 D3D11On12，带日志；导出 `D3D11CreateDevice` / `D3D11CreateDeviceAndSwapChain`）。参考了 doitsujin/elf-auf-zwoelf（MIT）的思路并修正了现代 Windows 的交换链创建。
- `tests/`：`test_d3d9.cpp`、`test_d3d10.cpp`、`glprobe.cpp` 最小验证程序。

`payload/` 需要的文件：

| 文件名 | 来源 | 许可 |
|---|---|---|
| `wrap_d3d11.dll` | 由 `d3d11on12_wrap.cpp` 编译得到 | MIT（本仓库） |
| `dxvk_d3d11.dll`、`dxvk_dxgi.dll` | [DXVK 1.10.3 x64](https://github.com/doitsujin/dxvk/releases/tag/v1.10.3) | zlib |
| `core_1.618.5.dll` | NuGet 包 `Microsoft.Direct3D.D3D12` 1.618.5 → `build/native/bin/x64/D3D12Core.dll` | Microsoft |
| `wine_d3d11.dll`、`wine_dxgi.dll`、`wine_wined3d.dll`、`wine_d3d9.dll`、`wine_d3d10.dll`、`wine_d3d10_1.dll`、`wine_d3d10core.dll` | [WineD3D For Windows 11.23-staging x64](https://fdossena.com/?p=wined3d/index.frag) | LGPL-2.1+ |
| `mesa_opengl32.dll`、`mesa_libgallium_wgl.dll` | [mesa-dist-win 26.3.1 (msvc) x64](https://github.com/pal1000/mesa-dist-win/releases/tag/26.3.1) → `x64/opengl32.dll`、`x64/libgallium_wgl.dll` | MIT |

---

## 已知限制与注意事项

- 工具只往游戏目录写文件，不改系统/驱动；但任何修改游戏目录/替换系统 API 的行为都可能被杀毒软件误报，请自行判断。
- 翻译层会带来少量开销/兼容差异；`dx12` 方法在测试机上性能与原生相当，其它方法未保证。
- 不同游戏可能依赖不同的 Agility SDK 版本、或不是 UE 的打包结构，需自行适配（`--core`、目录定位规则）。
- 本工具**非官方**，与 Alliance Arts / WHO YOU 无关；《酒鬼女神的酒诡》及相关商标/资产归其各自所有者。若官方后续补丁修复了该问题，优先使用官方版本。

## 致谢

- [doitsujin/elf-auf-zwoelf](https://github.com/doitsujin/elf-auf-zwoelf)（D3D11On12 包装思路）与 [DXVK](https://github.com/doitsujin/dxvk)
- [WineD3D For Windows](https://fdossena.com/?p=wined3d/index.frag)（Federico Dossena）
- [mesa-dist-win](https://github.com/pal1000/mesa-dist-win)（Mesa Windows 构建）
- 微软 D3D11On12 / Direct3D12 Agility SDK
- Steam 社区同症状讨论帖（DXVK 绕过方案）

## 贡献者

- [OiiOiAi](https://github.com/OiiOiAi) — 项目发起、真机测试与发布

## License

[MIT](LICENSE) © 2026 OiiOiAi

---

喜欢请给个star吧！
