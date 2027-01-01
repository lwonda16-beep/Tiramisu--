<div align="center">

<img src="docs/banner-chrome.png" alt="Tiramisu UWP — 在 Xbox Series X|S 上运行 PC 游戏" width="100%"/>

# Tiramisu UWP 简体中文版

### 在 Xbox Series X|S 开发者模式下原生运行 PC 游戏

面向 Xbox 开发者模式的 Windows PE64 应用运行环境。64 位游戏无需 CPU 指令模拟，直接利用主机 x64 处理器执行，Tiramisu 提供所需的 Windows API 兼容层。

[下载中文构建](https://github.com/lwonda16-beep/Tiramisu--/actions/workflows/xbox.yml) · [兼容性列表](docs/title-matrix.md) · [安装指南](docs/BEGINNER-INSTALL.md)

</div>

> 本仓库的简体中文测试版为 **0.2.72.0**，基于上游 0.2.71.0。下方图片和游戏运行记录来自上游，中文版尚未在 Xbox 实机上验证。
>
> 简体中文界面覆盖主机主页、游戏库、设置、Steam 面板、游戏内快捷菜单及局域网管理和串流网页。游戏本身、账户名称、路径和原始诊断日志保留原文。Steam 商店的中文内容取决于游戏发行方。
>
> 内置更新检查连接上游项目。安装上游版本可能使界面恢复英文。获取中文更新请使用本仓库的构建页。

![主机仪表板](docs/images/dashboard-ui.jpg)

## 功能介绍

- 主机仪表板：主页、游戏库、游戏搜索、详情、快捷菜单和设置。
- 支持季节主题、动态背景、游戏封面及自定义外观。
- 支持 Xbox 手柄及部分第三方手柄、自定义按键映射。
- 提供启动前兼容性评估、安全模式、游戏日志及存档备份。
- Windows API 兼容层覆盖 31,744 个导出符号，这不代表所有 API 均已完整实现。
- 图形支持包括 D3D11、D3D9/8 转 D3D11、OpenGL 和 Vulkan 兼容路径，FSR 1 与 CAS 缩放。
- 音频兼容层包括 XAudio2、DirectSound、WASAPI 等。
- 支持使用自己的 Steam 账户登录、查看游戏库及下载游戏，不绕过 DRM。
- 支持局域网传输、USB 导入、ZIP 文件及磁盘镜像。
- 内存预算为 5120 MB，包含 GPU 分配，不支持以 SSD 作为匿名堆或 GPU 内存交换空间。

## 上游主机测试记录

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
3. 登录 GitHub，在[中文版构建页](https://github.com/lwonda16-beep/Tiramisu--/actions/workflows/xbox.yml)打开打包成功的运行记录。下载底部的 `Tiramisu-zh-CN-x64`，解压后可见 `Tiramisu-zh-CN-x64.msix` 和 `dev.cer`。请使用同一次构建的安装包和证书。
4. 打开 Xbox 设备门户（HTTPS，端口 11443），通过应用管理页面安装 MSIX。遇到签名错误时参照安装指南。
5. 每次构建会生成有效期为 365 天的自签名测试证书。更新前请先备份存档，卸载应用会清除 LocalState。

启动应用后，可通过局域网端口 9127 上传游戏，或通过 USB 导入。仅使用自己拥有的游戏。

游戏内按 F9 或手柄 View + Menu 打开快捷菜单。

## 已知限制

- v0.2.71.0 存在 Mono 依赖打包回归，源码中的修复仍需实机验证。
- TFX 帧生成尚未经过主机验证，不保证 120 FPS。
- D3D12、Vulkan 游戏和部分录制功能仍需验证。
- 部分 Unity 游戏及 Celeste 存在音频问题。
- 部分在线服务仅提供离线兼容响应，不支持实际在线多人游戏。
- 不支持 ARM64 客体程序，32 位 x86 JIT 仍处于实验阶段。
- 不绕过 DRM 或反作弊机制。

## 使用 GitHub Actions 构建

在 Actions 中选择 **Xbox 简体中文版**，点击 **Run workflow** 后选择 master 分支。工作流使用 Linux 交叉编译 x64 客户端和 Mono，使用 Windows SDK 的 MakeAppx 与 SignTool 打包、签名和验证。请同时检查独立的离线回归测试结果。`layout-x64` 是打包用的临时目录，`engine-replay-report` 是引擎测试报告。

## 从源码构建（Linux）

详细依赖与步骤参见[构建指南](docs/build-from-source.md)。

```sh
export UWP_CROSSBUILD="$PWD/tools/uwp"
third_party/build-fna-stack.sh
tools/build-test.sh
tools/build-host.sh
tools/release.sh
```

需要 LLVM 19、uwp-crossbuild、xwin Windows SDK 缓存、Mono 6.8、makemsix、osslsigncode、CMake、SDL2、Vulkan 和 Python/Pillow。默认分支为 master。

## 隐私与开源许可

崩溃报告为自愿开启，可能包含游戏名称、主机型号、启动阶段、崩溃代码、部分设置和运行诊断信息。提交问题时不要包含游戏文件或账户凭据。

本项目采用 [MIT 许可证](LICENSE)，© 2026 Tiramisu UWP 贡献者。第三方组件保留各自许可证。项目独立于 Microsoft、Valve 和 WineHQ。

## 文档

[安装指南](docs/BEGINNER-INSTALL.md) · [兼容性矩阵](docs/title-matrix.md) · [支持的游戏](docs/SUPPORTED_GAMES.md) · [架构](docs/00-architecture.md) · [路线图](docs/01-roadmap.md) · [故障排查](docs/troubleshooting.md)

[上游英文说明及历史技术细节](README.upstream.md)
