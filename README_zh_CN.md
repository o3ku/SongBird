# SongBird

[English](README.md) · **简体中文**

**用 Qt/C++ 编写的轻量原生代理客户端，支持 Windows 与 macOS —— 一个 V2Ray / Xray / sing-box / Mihomo 前端，不含 Electron、不含 .NET、不含 WebView2。**

SongBird 在一个小型桌面程序里管理 V2Ray 系代理服务器 —— VMess、VLESS、Shadowsocks、Trojan、Hysteria2、TUIC、WireGuard、AnyTLS、Naive、SOCKS 与 HTTP。它可以导入订阅链接、开关 Windows 或 macOS 系统代理、执行 URL 测试与延迟（测速）测试，并驱动三个可互换的核心：**Xray**、**sing-box** 与 **Mihomo**。

它是原生程序而非内嵌浏览器，因此启动快，平时安静地待在托盘里。所有配置都放在一个 JSON 文件里，备份或换机器就是复制一个文件。界面提供英文与简体中文，支持浅色与深色主题。

![SongBird 主窗口，服务器按订阅分组，并显示每个节点的延迟结果](docs/screenshots/main-window.png)

服务器按订阅分组，结果列显示每个节点最后一次测量的数值 —— 红色的 `Timeout` 与一个高速节点同样醒目。下方的日志面板显示核心自身的输出。

<details>
<summary>设置</summary>

![设置对话框，可见常规页以及订阅、路由、核心、TUN、DNS 标签页](docs/screenshots/settings-general.png)

</details>

## 下载

从 [最新发布](https://github.com/o3ku/SongBird/releases/latest) 下载对应平台的版本。三个都是绿色版 —— 无安装程序、无运行时依赖、不写注册表。

| 平台 | 文件 |
|---|---|
| Windows | `songbird.exe` |
| Windows 离线包 | `SongBird-<version>-offline-win-x64.zip` |
| macOS | `SongBird-macos-universal.dmg` |

- 离线包还包含全部三个核心（sing-box、Xray、Mihomo）、各自的地理数据以及 sing-box 规则集数据库，切换核心类型也不需要再下载。`songbird.exe` 本身不捆绑核心，首次启动会提示下载一个；离线包是给无法访问 GitHub 的机器准备的 —— 解压到 **`SongBird.exe` 旁边**，所需文件就已就位，之后仍可通过设置更新。
- macOS 的 DMG 是 **通用包**，同一个文件在 Apple 芯片与 Intel 机器上都能运行。
- 两个包都由 CI 从打标签的那个提交构建。它们都不发送遥测：唯一的对外流量是代理本身，加上订阅、核心、地理数据下载以及手动检查更新。

## 功能

**服务器与订阅**

- 添加、编辑、删除、排序与筛选服务器，按订阅分组显示。
- 拖动标签页即可调整订阅顺序；内置的「未分组」标签固定在最后。
- 也可以按出口位置分组浏览服务器 —— 国旗标签实时显示各地区节点数，两种视图随时切换。
- **整个位置分组可作为按延迟自动切换的自动选择组连接**（sing-box `urltest` / Mihomo `url-test`）：核心自行挑选最快成员、切换不断连接；标题栏、状态栏、托盘与列表高亮行实时跟随核心当前使用的节点。点击其他分组的节点会把自动选择切到该分组；点击自定义配置节点或从停止状态激活仍保持单节点行为。Xray 没有原生自动选择组，因此分组激活只支持 sing-box 与 Mihomo。
- 从剪贴板或分享链接导入服务器；复制分享链接并预览其二维码。
- 更新订阅，执行 URL 测试与延迟（测速）测试。
- 显示运行中的代理实际出口位置，因此「节点在线但不工作」这种情况会直接暴露出来。

**运行代理**

- 一个开关即可启动与停止核心，主窗口内实时显示日志。
- 托盘菜单同样可以启动与停止代理；常用操作都有键盘快捷键（`Alt+P` 开关代理、`Ctrl+Shift+T` 开关 TUN、`Shift+?` 打开快捷键速查表；macOS 上分别为 `⌥P`、`⌘⇧T`、`⇧?`）。
- 首次启动时若找不到任何核心，SongBird 会提示下载一个。
- 开关 **Windows** 或 **macOS** 系统代理、开机自启、最小化到托盘、启动时隐藏。
- Windows 上支持 **TUN 模式**（可按网段排除路由）与 UWP 回环豁免。
- **网络检查**（帮助 → 网络检查）实测代理出口、直连基线、UDP 出网地址以及 DNS 解析器对外声明的网段，指出其中哪一条意味着泄露、哪一条无法判定。它从不改动任何设置。
- 配置路由规则与 DNS 行为：分别设置远端、直连与引导 DNS（含 DNS-over-HTTPS 端点）、直连与代理流量的域名策略、hosts 表以及期望的直连 IP。
- 单实例保护，以及在需要特权的功能上提示提权。

**日常维护**

- 下载、切换与更新核心程序（Xray、sing-box、Mihomo）及其所需的地理数据。
- 检查程序更新。
- 备份与恢复配置。

## 核心与协议

三个核心可互换，SongBird 按协议选择默认核心。并非每个协议都能在每个核心上运行：

| 协议 | Xray | sing-box | Mihomo |
|---|:---:|:---:|:---:|
| VMess、VLESS、Trojan、Shadowsocks、Socks、HTTP、Hysteria2 | ✓ | ✓ | ✓ |
| WireGuard | ✓ | ✓ | — |
| TUIC、AnyTLS、Naive | — | ✓ | — |
| 自定义 | ✓ | ✓ | ✓ |

- AnyTLS、Naive 与 TUIC 只有 sing-box 支持，因此使用这些协议的服务器需要 sing-box 核心。
- Mihomo 不支持 WireGuard。
- 当多个核心都能运行某个协议时，优先 sing-box，其次 Mihomo，最后 Xray。
- 位置分组自动选择激活使用核心原生分组（sing-box `urltest`、Mihomo `url-test`），因此 Xray 不支持；协议属于其他核心的成员会被剔出分组配置，自定义配置节点则完全无法加入分组。
- 生成的 sing-box 配置在 **sing-box 1.13.x 与 1.14.x** 上都能加载。sing-box 1.14 移除了 DNS 规则动作里的 `strategy` 选项并引入 `preferred_by` 取而代之，因此生成器两者都不输出：每条规则的策略折叠进全局 `dns.strategy`，hosts 表则通过一条普通的精确域名规则列表实现。`independent_cache` 同样被去掉，因为 1.14 已弃用它，而 1.16 将移除它。

## macOS

macOS 支持是新增的。CI 会在 macOS 上构建、签名、启动程序并运行测试套件，因此构建损坏或启动失败无法发布出去 —— 但 CI 无法确认系统代理或登录项在某台具体的 Mac 上真的生效了。如果那里有问题，请附上「关于」对话框中的版本号提交 issue。

## 从源码构建

SongBird 需要 CMake、C++20 编译器与 Qt 5.15。CI 工作流是可用配置的参考：`.github/workflows/release.yml` 里 Windows 用钉死版本的预编译静态 Qt5（一个 vcpkg 安装根，产物是单个 exe），macOS 用 Homebrew 的 `qt@5`。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

加上 `-DBUILD_TEST=ON` 可构建测试套件，用 `ctest --test-dir build` 运行。

## Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

- 作者（Authors）、评审者（Reviewers）与批准者（Approvers）：[o3ku](https://github.com/o3ku)（单人维护；每次签名请求都由维护者本人批准）。
- 只有 `songbird.exe` 被签名。离线 zip 中的 sing-box 核心与规则集数据库是未签名的上游二进制，按上游项目发布原样包含。
- 隐私政策：This program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it. 实际行为上，SongBird 只连接用户配置的代理节点与订阅地址、从 GitHub 下载核心与地理数据、向 GitHub 检查应用更新；不收集任何遥测数据。

## 许可证

SongBird 采用 GNU 通用公共许可证第 3 版，与上游 v2rayN 项目的许可条款相同。完整文本见 [LICENSE](LICENSE)。

## 致谢

- [v2rayN](https://github.com/2dust/v2rayN) —— SongBird 沿用的模式：一个原生客户端驱动多个核心。
- [sing-box](https://github.com/SagerNet/sing-box)
- [Xray](https://github.com/XTLS/Xray-core)
- [Mihomo](https://github.com/MetaCubeX/mihomo)
