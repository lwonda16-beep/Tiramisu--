<div align="center">

<img src="docs/banner-chrome.png" alt="Tiramisu UWP — 在 Xbox Series X|S 上运行 PC 游戏" width="100%"/>

# Tiramisu UWP

### 在 Xbox Series X|S 开发者模式下原生运行 PC 游戏

面向 Xbox 开发者模式的 Windows PE64 应用运行环境。64 位游戏无需 CPU 指令模拟，直接利用主机 x64 处理器执行，Tiramisu 提供所需的 Windows API 兼容层。

[下载原版](https://github.com/xanstomper/Tiramisu/releases/latest) · [兼容性列表](docs/title-matrix.md) · [安装指南](docs/BEGINNER-INSTALL.md)

</div>

> 当前上游版本：v0.2.71.0。已有 9 款游戏在主机上成功渲染，其中 3 款可玩。该版本本身尚未经过主机验证。

![主机仪表板](docs/images/dashboard-ui.jpg)

## 功能介绍

- 主机仪表板：主页、游戏库、游戏搜索、详情、快捷菜单和设置。
- 支持季节主题、动态背景、游戏封面及自定义外观。
- 支持 Xbox 手柄及部分第三方手柄、自定义按键映射。
- 提供启动前兼容性评估、安全模式、游戏日志及存档备份。
- Windows API 兼容层覆盖 31,744 个导出符号；这不代表所有 API 均已完整实现。
- 图形支持包括 D3D11、D3D9/8 转 D3D11、OpenGL 和 Vulkan 兼容路径；FSR 1 与 CAS 缩放。
- 音频兼容层包括 XAudio2、DirectSound、WASAPI 等。
- 支持使用自己的 Steam 账户登录、查看游戏库及下载游戏，不绕过 DRM。
- 支持局域网传输、USB 导入、ZIP 文件及磁盘镜像。
- 内存预算为 5120 MB，包含 GPU 分配；不支持以 SSD 作为匿名堆或 GPU 内存交换空间。

## 主机实测

| 游戏 | 结果 |
|---|---|
| Cuphead（茶杯头） | 可玩 |
| Celeste（蔚蓝） | 旧版本可玩，音频静默 |
| RACCOIN | 可玩 |
| God of War（战神） | 可启动并渲染，尚未达到可玩状态 |
| Ultra Pool | 可完成启动至退出流程 |
| Go Next（试玩版） | 可启动至 UNITYMAIN2 |
| OrTMM | 可完成运行流程 |
| BotW-Native | 可加载二进制文件 |

![茶杯头实机画面](docs/proof/cuphead-gameplay.webp)

## 安装方法

1. 启用 Xbox 开发者模式并打开开发者主页。
2. 在设置中启用默认将 UWP 应用视为游戏，以获得约 5 GB 内存预算。
3. 下载标准版 Tiramisu.msix 与 dev.cer，或实验性键鼠版 Tiramisu-EdgeSpoof.msix 与 edge-dev.cer。
4. 打开 Xbox 设备门户（HTTPS，端口 11443），通过应用管理页面安装 MSIX。遇到签名错误时参照安装指南。
5. 更新前备份存档；卸载应用会清除 LocalState。

启动应用后，可通过局域网端口 9127 上传游戏，或通过 USB 导入。仅使用自己拥有的游戏。

游戏内按 F9 或手柄 View + Menu 打开快捷菜单。

## 已知限制

- v0.2.71.0 存在 Mono 依赖打包回归，源码中的修复仍需实机验证。
- TFX 帧生成尚未经过主机验证，不保证 120 FPS。
- D3D12、Vulkan 游戏和部分录制功能仍需验证。
- 部分 Unity 游戏及 Celeste 存在音频问题。
- 部分在线服务仅提供离线兼容响应，不支持实际在线多人游戏。
- 不支持 ARM64 客体程序；32 位 x86 JIT 仍处于实验阶段。
- 不绕过 DRM 或反作弊机制。

## 从源码构建（Linux）

详细依赖与步骤参见[构建指南](docs/build-from-source.md)。

```sh
third_party/build-fna-stack.sh
tools/build-test.sh
tools/build-host.sh
tools/release.sh
```

需要 LLVM 19、uwp-crossbuild、xwin Windows SDK 缓存、Mono 6.8、makemsix、osslsigncode、CMake、SDL2、Vulkan 和 Python/Pillow。默认分支为 master。

## 隐私与开源许可

崩溃报告为自愿开启，仅发送崩溃与运行阶段诊断信息。提交问题时不要包含游戏文件或账户凭据。

本项目采用 [MIT 许可证](LICENSE)，© 2026 Tiramisu UWP 贡献者。第三方组件保留各自许可证。项目独立于 Microsoft、Valve 和 WineHQ。

## 文档

[安装指南](docs/BEGINNER-INSTALL.md) · [兼容性矩阵](docs/title-matrix.md) · [支持的游戏](docs/SUPPORTED_GAMES.md) · [架构](docs/00-architecture.md) · [路线图](docs/01-roadmap.md) · [故障排查](docs/troubleshooting.md)

---

<details>
<summary>原版英文完整说明（保留上游技术细节）</summary>

<div align="center">

<img src="docs/banner-chrome.png" alt="Tiramisu UWP — PC games on Xbox Series X|S" width="100%"/>

# Tiramisu UWP

### Run PC games on Xbox Series X|S — natively, in Dev Mode.

**A Windows PE64 application runtime for Xbox Dev Mode.**
Wine's job, targeting UWP instead of POSIX. No CPU emulation for 64-bit
games: the console is x64, so guests run at native speed in-process —
Tiramisu is the operating system around them.

[![Latest release](https://img.shields.io/github/v/release/xanstomper/Tiramisu?style=for-the-badge&logo=github&label=Latest&color=brightgreen)](https://github.com/xanstomper/Tiramisu/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/xanstomper/Tiramisu/total?style=for-the-badge&logo=github&label=Downloads&color=blue)](https://github.com/xanstomper/Tiramisu/releases)
![Platform](https://img.shields.io/badge/platform-Xbox%20Series%20X%7CS%20Dev%20Mode-107C10?style=for-the-badge&logo=xbox&logoColor=white)
![License](https://img.shields.io/badge/license-MIT-green?style=for-the-badge)
![DRM](https://img.shields.io/badge/DRM%20bypass-none%2C%20ever-red?style=for-the-badge)

[Install](#-install-xbox-dev-mode) · [What's new in v0.2.71.0](#-whats-new-in-v02710) · [Console proof](#-console-proof) · [What boots](#-what-boots-today) · [Controllers](#-controllers) · [Limitations](#-honest-limitations) · [Build](#-build-from-source-linux)

**[⬇ Download v0.2.71.0](https://github.com/xanstomper/Tiramisu/releases/tag/v0.2.71.0)** · **[🎮 Compatibility Matrix](docs/title-matrix.md)** · **[📋 Supported Games](docs/SUPPORTED_GAMES.md)** · **[🛠 Setup Guide](docs/BEGINNER-INSTALL.md)**

</div>

> [!IMPORTANT]
> **Latest release: [v0.2.71.0](https://github.com/xanstomper/Tiramisu/releases/tag/v0.2.71.0)** — 314 commits since v0.2.54.0. New console dashboard with seasonal themes, controller fixes for Celeste/SDL/FNA and third-party pads like the GameSir T7, and a giant compatibility pass across almost every Windows subsystem a game can touch.
>
> **Honest status:** 9 games have rendered on console, 3 are playable (RACCOIN, Celeste, Cuphead). v0.2.71.0 itself is not console-tested yet — wider coverage means games should get further, only running them proves it. No boot claims are made from patches alone.

![Tiramisu console dashboard — Home, Library, Find games, game detail, Quick menu, Settings](docs/images/dashboard-ui.jpg)

<table>
<tr>
<td width="50%"><img src="docs/images/dashboard-home.jpg" width="100%" alt="Home — Hollow Knight"/><br/><sub><b>Home.</b> Full-width artwork, Play front and center.</sub></td>
<td width="50%"><img src="docs/images/dashboard-library.jpg" width="100%" alt="Library cover grid"/><br/><sub><b>Library.</b> Cover grid, searchable collections.</sub></td>
</tr>
<tr>
<td width="50%"><img src="docs/images/dashboard-detail.jpg" width="100%" alt="Game detail"/><br/><sub><b>Game detail.</b> Play, Manage, frame artwork, gallery.</sub></td>
<td width="50%"><img src="docs/images/dashboard-settings.jpg" width="100%" alt="Settings — Display"/><br/><sub><b>Settings → Display.</b> Frame cap, resolution scale, TFX/FSR 1.</sub></td>
</tr>
<tr>
<td width="50%"><img src="docs/images/dashboard-find.jpg" width="100%" alt="Find games"/><br/><sub><b>Find games.</b> Controller-first search.</sub></td>
<td width="50%"><img src="docs/images/dashboard-quickmenu.jpg" width="100%" alt="Quick menu"/><br/><sub><b>Quick menu.</b> Friends, downloads, audio, performance, appearance.</sub></td>
</tr>
</table>

---

## ✨ What's new in v0.2.71.0

314 commits, 331 files changed, +215,816 / −11,643 lines since v0.2.54.0.
Full grouped list below; the release notes carry the same detail.

### 🖥 Console dashboard & seasonal themes
- Whole dashboard reworked: full-width game artwork, Fluent icons, controller-first controls, footer-free Home shelf, two recent-game rows, focus restored from Library.
- Library: full-width cover grid (no cropped covers), searchable collections, preview artwork on hover, per-game background modes and artwork framing, idle gallery, game activity view, controller quick menu.
- **Seasonal themes:** selectable Christmas dashboard with optional snow, animated alpine Christmas scene around Settings, Halloween theme.
- Settings on a controller grid with live previews, full-width tiles; Tools gained storage, history and audio actions; exitable "Launch Failed" modal; responsive D-pad/stick repeater.
- Bounded logo/art caches so artwork can't eat the memory budget; shelf-label contrast preserved over bright animated backgrounds; both Steam rows stay visible; per-Xbox-profile art limits.

| Steam | Mods | Theme / animations editor |
|---|---|---|
| ![Steam](docs/showcase/steam.jpg) | ![Mods](docs/showcase/mods-picker.jpg) | ![Animations editor](docs/showcase/animations-editor.gif) |

### 🎮 Controllers — works out of the box
- **Celeste / SDL / FNA fix:** RawInput enumeration only reported mouse + keyboard, so SDL/FNA engines saw no pad despite complete XInput. Now a HID gamepad is reported (`VID_045E&PID_02FF&IG_00`) with `WM_INPUT` HID reports on pad change, plus regression tests.
- **Third-party pad fix (GameSir T7 etc.):** the host feed was XInput-only, and Dev Mode's XInputUAP misses some licensed third-party Xbox pads. When XInput sees zero pads, slots now fill from `Windows.Gaming.Input` Gamepad, then RawGameController. Both packages (normal + EdgeSpoof) get both fixes.
- Per-title controller remap profiles, XInput keystroke + guide-button handling, controller navigation across the whole dashboard.
- Caveat: if a Microsoft pad is on XInput and a GameSir is also connected, the GameSir is not added (avoids double-counting). Boot log line `RawGameControllers count=` tells whether Dev Mode enumerates a pad at all.

### 🧭 Per-game verdict, safe mode, logs
- Pre-launch verdict before first launch: **SUPPORTED / PROBABLY SUPPORTED / NOT SUPPORTED**, with a staleness stamp, widened anti-cheat / DRM / DirectPlay detection, and honest Steam invite/stats/cloud reporting.
- Crash-loop safe mode, per-game logs, save-restore guard, disc overlays kept on the same mounted image.

### 🪟 Win32 / Wine coverage — 0 ABI gaps
- Export completion lane by lane, all ending at **0 ABI gaps** (31,744 exports): kernel32/kernelbase +101, ntdll +125, msvcrt/ucrtbase +293 with legacy msvcr70–120 forwarding, shell32/shlwapi/comctl32 +155, gdi32/gdiplus +180, user32/imm32, advapi32/bcrypt/crypt32/ktmw32 +62, ole32/oleaut32/msi/dbghelp/psapi/version +135, networking, API-set + WinRT/combase, ABI arity for 375 more symbols.
- **Fake-success synthesis killed:** missing APIs fail honestly with a named thunk instead of pretending to work and crashing later.
- COM unified routing + real in-process marshaling; true lazy delay-load binding; loader hardened (PE64/PE32 bounds, TLS, W^X, Unity DLLs found in subdirs, LuaJIT low-2GB, x86 variadic expansion).
- Registry/FS: atomic hive, WOW64 redirection, long-path retry, VFS-consistent remove/unlink. Kernel: real pipes/mailslots, job objects with enforced limits, vectored handlers, user32 hooks that actually fire, dialog host, common controls with real ListView/TreeView state, common dialogs, shell IShellItem/PIDL depth.
- GDI exact region algebra + real WMF/EMF metafiles; GDI+ dash/gradient/matrix; MFC/ATL depth; oleaut32 Variant/SafeArray; rpcrt4 real NDR marshalling; msxml real XML parser + XSLT 1.0; setupapi/cfgmgr32; httpapi is now a real HTTP/1.1 server.
- Queued telemetry clusters fixed: 14 clusters / 262+ bad launches.

### 🎨 Graphics
- D3D10/10.1 bridge onto host D3D11; D3D8 state-backed surfaces/textures/shaders; D3D9 queries, state blocks, BC4/BC5 + DXT2/DXT4, D3DX9 `CompileShader` through host D3DCompile, binary `.fxo` effects parser.
- D3D12 feature queries, alloc/footprint/tiling, multi-fence (still not "D3D12 games playable" — see limitations).
- DXGI waitable swapchain + frame latency, governor-honest adapter VRAM, honest 60Hz SDR output instead of advertising undeliverable modes.
- Vulkan truthful extensions + real present counting; full Vulkan/GL sampler state translated to D3D11; OpenGL legacy/immediate/FBO depth, RGTC/BPTC + native BC DDS; DirectDraw flip chain, palette present, blt/colorkey/format conversion, clipper, gamma.
- Shader cache with entry+version key and prune; **TFX frame generation kernels precompiled to DXBC** (built, unproven on console). **FSR 1 + CAS is the real upscaling stack today.**

### 🔊 Audio
- Miles Sound System and Bink (real prefix layout, audit-tested) support; DirectMusic DLS synth + SMF playback; DirectShow real AVI/WAV/MP3/Ogg; FMOD Ex/EventSystem and Wwise mangled tables with callbacks; CRIWARE honest shell; XAudio2 channel matrices + effects validation; WASAPI spatial audio; honest Media Foundation SourceReader.

### 🌐 Networking, Steam, online services
- HTTPS over OS TLS with streaming bodies and honest truncation; WinHTTP real WebSocket (RFC 6455); urlmon real downloads + async moniker binding; dnsapi `.invalid` → NXDOMAIN; SSPI real NTLMv2; crypto depth (SHA-384/512, RSA/ECDSA verify, AES-GCM, ECDH).
- Steam: honest local identity, stats/cloud persistence integrity, SteamInput layout hardening, callback delivery tests. QR sign-in to **your** account, library/store/download — buying finishes in the Steam app on your phone. **No DRM bypass, ever.**
- Vivox / PlayFab / EOS honest-offline bridges: clean offline answers instead of crashes or fake success. That means no working online multiplayer through them — yet.

### 💾 Memory, fonts, telemetry
- Coherent shared section views (two views see the same bytes); **5120MB governor now charges GPU allocations**, with shader-cache eviction. Honest, not bigger: no SSD swap for anonymous heap/GPU memory.
- Real font registry, IME composition, locale/codepage honesty, real DBCS/SBCS conversion.
- Telemetry funnel (boot/render/playable/crash), hang heartbeat, perf instrumentation, fault registers — and **exit-127 instrumentation** so the parked cluster finally produces evidence. Crash reports are opt-in, crash data only, nothing personal.
- Gate: parallel section runner, Wine inverse ratchet (coverage can only go up), 90 test files touched.

---

## 🎮 Console proof

Real captures from a signed Tiramisu MSIX running Windows game code on an
Xbox Series S in Dev Mode. Nothing here is a mockup.

### Cuphead — playable
Windows x64 Unity build, main menu through opening Forest Follies gameplay at 1280×720, median 47.9 D3D11 presents/sec in the capture take.

![Cuphead gameplay on Xbox Series S](docs/proof/cuphead-gameplay.webp)
![Cuphead main menu on Xbox Series S](docs/proof/cuphead-main-menu.jpg)

### Celeste — playable (≤ v0.2.54.0; see limitations for the 0.2.71.0 packaging regression)
v1.4.0.0 (XNA/Mono, FNA stack) — first managed .NET game on Tiramisu. Title, menu, Chapter 1 gameplay in full color at 50–60 fps on console (capture assembled at ~2 fps). 476 presents proven on v0.2.54.0. Audio silent: FMOD sample decode disabled on console pending verification.

<table><tr>
<td width="50%"><img src="docs/proof/celeste-title.jpg" width="100%" alt="Celeste title screen on Xbox"/></td>
<td width="50%"><img src="docs/proof/celeste-menu.jpg" width="100%" alt="Celeste main menu on Xbox"/></td>
</tr></table>

[![Celeste Chapter 1 gameplay](docs/proof/celeste-gameplay.gif)](docs/proof/celeste-gameplay.mp4)

### RACCOIN — playable
Unity 6 IL2CPP, D3D11. Menu and live runs with coin physics and HUD progression.

<table><tr>
<td width="50%"><img src="docs/proof/raccoin-main-menu.png" width="100%" alt="RACCOIN main menu on Xbox"/></td>
<td width="50%"><img src="docs/proof/raccoin-gameplay.png" width="100%" alt="RACCOIN gameplay on Xbox"/></td>
</tr></table>

### God of War — boots and renders
PC build on the D3D11 path; opening forest across four boots, materials and composite resolving boot by boot. Renders ≠ playable.

<table><tr>
<td width="50%"><img src="docs/proof/gow-forest-01.webp" width="100%" alt="God of War forest, boot 1"/></td>
<td width="50%"><img src="docs/proof/gow-forest-04.webp" width="100%" alt="God of War forest, boot 4"/></td>
</tr></table>

---

## 📋 What boots today

| Game | Type | Result |
|---|---|---|
| **Cuphead** | Unity, x64, D3D11 | ✅ **Playable** — menu, tutorial, overworld, Forest Follies |
| **Celeste** v1.4.0.0 | XNA/Mono + FNA | ✅ **Playable** — title, menu, Chapter 1 (audio silent) |
| **RACCOIN** | Unity 6 IL2CPP, D3D11 | ✅ **Playable** — menu, live runs |
| **God of War** (PC) | AAA in-house, D3D11 | 🟡 **Renders** — opening forest, not yet playable |
| Ultra Pool | Godot 4.3 + Vulkan | 🟡 Full lifecycle boot → clean exit |
| Go Next (demo) | Unity IL2CPP | 🟡 Boots to `UNITYMAIN2` |
| OrTMM | PyInstaller | 🟡 Full lifecycle |
| BotW-Native | Static recomp | 🟡 Binary set loads clean |

**Proven tally: 9 rendered, 3 playable.** Engine classes covered: Unity IL2CPP + mono, XNA/Mono via FNA, AAA D3D11, Godot 4.x/Vulkan, PyInstaller/Python, static-recomp ports, Win32 launchers, GDI+ apps, FMOD-audio games. PE32 (x86-32) runs via the host JIT — experimental. ARM64 guests not supported. See the [compatibility matrix](docs/title-matrix.md) and [supported games](docs/SUPPORTED_GAMES.md).

---

## 🚀 Install (Xbox Dev Mode)

No Linux or coding tools needed. New here? The **[setup guide](docs/BEGINNER-INSTALL.md)** walks every step.

1. Enable **Xbox Dev Mode**, open **Dev Home**.
2. **Settings → Dev Home → "Treat UWP apps as games by default" ON** *(gives Tiramisu 5 GB RAM instead of 1 GB — required)*.
3. Download from the [latest release](https://github.com/xanstomper/Tiramisu/releases/latest):
   - **Normal build (start here):** `Tiramisu.msix` + `dev.cer`
   - **KBM edition (experimental keyboard/mouse):** `Tiramisu-EdgeSpoof.msix` + `edge-dev.cer` — install *instead*, not alongside; separate package family, fresh saves. Read [XBOX-MOUSE.md](XBOX-MOUSE.md) first.
4. Open **Device Portal** (`https://<your-xbox-ip>:11443`) → **My games & apps → Add** → upload **only the `.msix`**. The `.cer` is just the signing certificate — don't open it, don't upload it, leave it next to the `.msix`. Signature error? Use the command-line installer in the setup guide, which sends the certificate automatically.
5. **Back up saves before updating:** LAN dashboard → Saves & Support → Backup Saves (.zip). Removing a package wipes LocalState.

**Transfer games:** launch Tiramisu, scan the QR code (or open `http://<xbox-ip>:9127`) and drag & drop a game folder/`.zip` from PC, upload a `.zip` from phone, paste a direct ZIP/disc-image URL for on-Xbox download, use a USB drive with a `Games`/`TiramisuGames` folder, or download from your own Steam account in the Steam tab. On Xbox Dev Mode, installs use the internal Developer Scratch drive (`D:\DevelopmentFiles\TiramisuGames`) when available and fall back to LocalState (`U:`); the Settings page has an **Install on Dev Drive** toggle and the LAN dashboard shows the active install target. Games you **own** only — DRM-free builds or your Steam auth. **No DRM bypass, ever.**

**In-game menu:** F9, or View+Menu on the controller — resume, switch game, check Steam, go home without closing the game.

Install trouble (0 MB app, instant close, `0x8007000B`): [troubleshooting](docs/troubleshooting.md).

---

## ⚙️ How it works

```text
Tiramisu UWP host (CoreWindow + D3D11 flip + XInput/GameInput, 5 GB as a Game package)
  └── trt — Tiramisu runtime
        ├── PE64 loader      map → sections → relocate → bind imports → TLS → delay imports
        ├── Win64 EH         .pdata personality, RtlUnwindEx, funclets, VEH
        ├── module table     every import routed: SYSTEM | BUILTIN | STUB (31,744 exports, 0 ABI gaps)
        ├── bridges          Win32 families implemented on UWP
        │   ├── graphics     D3D11/DXGI passthrough, D3D12, D3D9/8/DDraw→D3D11,
        │   │                OpenGL→D3D11, Vulkan ICD (SPIR-V→HLSL→D3D11), GDI/GDI+
        │   ├── audio        XAudio2/DirectSound/WASAPI/OpenAL/winmm/FMOD/Wwise/Miles/Bink
        │   ├── system       kernel32, ntdll, registry, COM/OLEAUT, shell, crypto, networking
        │   └── steam        QR sign-in to YOUR account, library + depot download
        ├── VFS              C:\ → LocalState\drive_c, D:\ → mounted .iso, Z:\ → package
        ├── budget governor  one 5120MB ledger: heap + mapped views + GPU allocations
        └── forensics        crash bundles + watchdog that names a wedged guest
```

Two ideas carry the design:

- **Fail visible, never silently.** Unimplemented imports bind to a thunk that logs and names the gap; over-budget allocations are refused with a name; missing APIs fail honestly instead of fake-succeeding. A game that can't do something should say so.
- **The console already has the hardware.** D3D11, D3D12, XAudio2 and the CPU are real. Tiramisu translates API *semantics*, not instructions. Wine LGPL code is welcome and stays open source — the goal is Xbox as basically a PC, through legit paths only.

Mods load at launch (manage in Tools → Mods or the dashboard Mod Manager). Theme creator lives in Settings → Appearance, with an Animations editor, eight color themes, animated backgrounds and saveable presets.

---

## ⚠️ Honest limitations

- **v0.2.71.0 is not console-tested, and it shipped a packaging regression.** `mono/4.5/System.dll` and seven sibling facades were absent from the MSIX (Debian symlinks dropped by `makemsix`), so Celeste — Tier S on 0.2.54.0 — now dies with `BadImageFormatException: Could not load 'System, Version=4.0.0.0'`. Fixed in tree (`cp -rL` + package asserts); a rebuilt 0.2.72.x needs a console pass before the tally moves. Proven tally stays 9 rendered / 3 playable on ≤0.2.54.0 until that run.
- **Frame generation (TFX)** is built and precompiled, unproven on console. FSR 1 + CAS is the real stack; no 120 fps promise.
- **Recorder in OBS, Vulkan games, D3D12 beyond existing proof:** unproven.
- **Exit-127 cluster** (~624 bad launches) is instrumented, not fixed — waiting on the evidence the new diagnostics capture.
- **Unity game audio silence** remains parked; Celeste audio silent on console.
- **Honest-offline services** (Vivox/PlayFab/EOS/CRI) = clean offline behavior, not online multiplayer.
- **5120MB governor** caps everything; GPU charging makes it honest, not bigger. No SSD swap for anonymous heap/GPU memory.
- Anti-cheat/DRM titles will refuse — the pre-launch verdict names them instead of failing mysteriously.

---

## 🔨 Build from source (Linux)

Step-by-step setup, including every external dependency, is in
[docs/build-from-source.md](docs/build-from-source.md).

```sh
third_party/build-fna-stack.sh   # vendored FNA/FNA3D/FAudio sources + bridges
tools/build-test.sh              # full offline gate: real PE guests executed
tools/build-host.sh              # UWP host cross-build (clang-cl + lld-link)
tools/release.sh                 # BOTH packages: Tiramisu.msix + dev.cer,
                                 # Tiramisu-EdgeSpoof.msix + edge-dev.cer
```

Prerequisites: LLVM 19 (`clang-cl`, `lld-link`), the external `uwp-crossbuild`
wrapper (`../gow-uwp/ref/uwp-crossbuild` or `$UWP_CROSSBUILD`), the xwin Windows
SDK cache at `~/.cache/uwp-crossbuild/xwin`, Mono 6.8 + `mcs`/`monodis`,
`makemsix`, `osslsigncode`, CMake + SDL2, Vulkan headers + the Lavapipe
runtime, and Python + Pillow.
The gate is the contract: a failure is a red gate, never a skipped test.
Default branch is **`master`**.

## 🔒 Telemetry & privacy

Crash reports are **opt-in**; first launch explains exactly what is sent — crash/funnel data only (boot/render/playable/crash stages, fault info), nothing personal. Telemetry drives the fix queue: realistic crash patterns get whole-pattern fixes, proven offline, parked with reasons when evidence is missing — never invented fixes.

## 🤝 Contributing

Issues and PRs welcome — see [CONTRIBUTING.md](CONTRIBUTING.md). Crash reports with logs are the most useful thing you can send: per-game logs live in the dashboard, and the pre-launch verdict + boot log (`RawGameControllers count=`, named stub hits) usually name the gap. Never include game files or credentials in a report.

## 📚 Documentation

[Setup guide](docs/BEGINNER-INSTALL.md) · [Compatibility matrix](docs/title-matrix.md) · [Supported games](docs/SUPPORTED_GAMES.md) · [Architecture](docs/00-architecture.md) · [Roadmap](docs/01-roadmap.md) · [Known issues](docs/known-issues.md) · [Work log](docs/work-log.md) · [Troubleshooting](docs/troubleshooting.md) · [Console dashboard](docs/console-dashboard.md)

## 📄 License

[MIT](LICENSE) © 2026 Tiramisu UWP contributors. Vendored components (mojoshader, d3d8to9, gl4es, stb, Wine-derived code) keep their own licenses — see the tree.

<div align="center">
<sub>Tiramisu is an independent open-source project, not affiliated with Microsoft, Valve, or WineHQ. Xbox is a trademark of Microsoft. Play games you own.</sub>
</div>


</details>
