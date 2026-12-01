# KuroCat 产品更新进度、Bug 追踪与开发铁律文档

> **所有 AI Agent 与开发者在修改代码、回退提交或发版前，必须先完整阅读本文档！**  
> 每次完成功能改动、Bug 修复或版本发布后，必须同步更新本文档对应条目。

最后更新：2026-12-02（当前最新线上版本：`v1.7.1`）

---

## 一、不可违背的产品铁律（修改 / 回退前必查红线）

> 以下条目均为用户明确确认过的核心体验规范。**任何后续重构或 `revert` 操作都绝不允许破坏或顺手回退以下任何一条！**

1. **【红线 · 视觉】被拎起时的前臂必须和坐着时的前臂保持完全一致的外观与配色**
   - 拖拽拎起状态下的前臂（`drawDragLimb` 非背侧前臂）必须严格复刻坐姿（`drawIdleFrontLeg`）的绘制顺序与材质逻辑：
     1. 肩部从透明平滑渐隐（`0.04 → 0.32`）过渡到 `palette.legs`（或胸毛底色规则一致）；
     2. 完整映射叠加皮肤自定义 `leftArm` / `rightArm` 区域与花纹（如三色柯基 `mori-corgi-sanse` 的黑段/白爪袖）；
     3. 再绘制 `palette.paws` 爪套与爪缝线条。
   - **三端（macOS / Windows / Linux）及网页工坊必须保持一致**，绝不允许出现“坐着白转黑转白、拎起来变成黑转棕”之类的割裂。
   - **回退拖拽姿态时，绝不允许把前臂配色统一修复一起回退丢掉！**

2. **【红线 · 交互】拖拽拎起姿态与交互规范**
   - **默认姿态**：保持经典**正面拎起长猫**样式（`v1.5.2` 形态，携带键盘与鼠标/数位板），不要擅自改成 3/4 侧身拱背或出现双下巴、后颈峰遮挡耳朵。
   - **原位跟手拖拽**：按住哪儿就从哪儿原位拖动窗口，**不要**每次拖拽都强制把小猫窗口跳/滑到后颈对齐光标。
   - **听歌保留耳机**：听歌触发 2.5D 耳机与飘动音符时，拖拽期间必须继续绘制 `drawMusicHeadphones`（锚定至 `headCenter` 随摆动自然贴合），不可消失。

3. **【红线 · 性能】喷枪（Airbrush）等笔刷渲染性能不可回退**
   - 喷枪笔画会沿路径密集盖章（`stepDist = max(1.4, radius * 0.34)`），严禁每帧逐点实时计算径向渐变或每帧缓存全未命中：
     - macOS：必须使用按颜色缓存的 64×64 预烘焙 `CGImage` 印章；
     - Linux：必须使用按颜色缓存的 64×64 `cairo_surface_t*` 印章；
     - Windows：使用缓存的 64×64 PARGB 印章 + `InterpolationModeBilinear`（禁止软光栅 `HighQualityBilinear`）。

4. **【红线 · 跨端一致性】四端坐标源与发版顺序**
   - `shared/rig.json` 是头部与身体坐标换算参数的唯一来源；改参数必须先改 `shared/rig.json` → 跑 `python3 scripts/gen-rig.py` → 跑 `bash scripts/check-rig.sh`。
   - 任何核心修复与交互改动必须同步覆盖 **macOS (`Sources/`)、Windows (`windows/src/`)、Linux (`linux/src/`)** 三端；修改版本号必须同步更新 6 处：`Resources/Info.plist`、`Sources/AppDelegate.swift`、`windows/resource.rc`、`windows/app.manifest`、`windows/src/main.cpp`、`linux/src/main.cpp`。
   - 若皮肤格式或上限升级（如 `formatVersion 2`、`minAppVersion`），必须**先发布桌宠新版本，再上线皮肤工坊**。

5. **【红线 · 安全】自动更新必须校验后才能安装**
   - 唯一可信来源是 GitHub Release（`chanke17/KuroCat`）：`/repos/chanke17/KuroCat/releases/latest` 为每个资源返回 `"digest": "sha256:<hex>"`。
   - 安装包可从 GitHub 或 WorkBuddy 镜像下载，但**只有 SHA-256 与 GitHub 公布的 digest 一致时才允许安装**；下载地址由常量 + 校验过的版本号拼出，**绝不使用 JSON 里返回的 URL**。
   - GitHub 不可达时，镜像 `version.json` 只能「提示有新版」，点击更新只打开下载页，**绝不安装未校验的文件**。
   - macOS 额外校验解压出的 `KuroCat.app` 代码签名（正式签名版需与当前 App 的 designated requirement 一致）；**禁止再用 `osascript … with administrator privileges` 提权替换**，目录不可写时改为打开下载页。
   - 共享实现：`shared/UpdateVerify.hpp`（Windows / Linux），测试：`tests/update-verify/update_verify_test.cpp`。

6. **【红线 · 提交前校验】**
   - macOS 本地/CI 提交前必须通过：`bash scripts/check-rig.sh`、`bash scripts/check-skins.sh`、`bash scripts/check-eye-closure.sh`、`tests/skin-format/parse_test.cpp`、`tests/update-verify/update_verify_test.cpp`、`./build.sh`。
   - 皮肤工坊提交前必须通过：`node scripts/validate-community.mjs`。

---

## 二、明确待修 Bug 与待办进度（Backlog）

| 优先级 | 状态 | 问题描述与明确要求 | 涉及端 | 备注 |
|---|---|---|---|---|
| Fork | 已接入 | 在猫头附近用圆环显示各 Codex 周期的剩余额度 | macOS / Windows / Linux | 已合并上游 v1.7.1，使用普通用户已登录的 Codex CLI |
| Fork | 已接入 | 悬停额度环查看周期重置时间、可用重置卡数和每张卡的本地到期时间 | macOS / Windows / Linux | 透明穿透时也可悬停 |
| **P2** | ✅ **已完成** | **README 与官网赞赏入口**：三语 README 加入赞赏码，官网中英文导航复用赞赏弹窗，图片宽度 260px。 | 文档 / 官网 | 使用作者提供的微信赞赏码 |
| **P1** | 🟢 已纳入 v1.7.0（待 Windows 实机复测） | **Windows 单次按键重复键帽（#75）**：按设备和来源隔离持键，关联跨源手势，释放后 Async 防重触发，清理拔除设备。 | Windows | PR [#88](https://github.com/chanke17/KuroCat/pull/88)；macOS C++17 回归、项目检查及构建、MinGW 编译通过；Windows 11 26H2 实机验证待完成 |
| **P0** | ✅ **已发布（v1.7.0）** | **macOS 使用键盘改键工具（如 Karabiner-Elements）时运行 1–2 小时后卡死**：部分键盘被独占导致 `IOHIDManagerOpen` 报错，`tryStartHID()` 每 1.5 秒新建管理器并泄漏内核 HID 连接。现复用同一个管理器，仅权限被拒视为失败。 | macOS | PR [#87](https://github.com/chanke17/KuroCat/pull/87)；Windows / Linux 无同类问题 |
| **P1** | 🟡 已纳入 v1.7.0（待 Windows 原环境复测） | **B站直播姬能选窗口但捕获空白**：Windows 绿幕改为全新普通 HWND（APPWINDOW、固定标题栏/边框），进入/退出重建并重绑输入、会话通知和定时器；客户区独立定尺，使用不透明绿幕 DIB + WM_PAINT/WM_PRINT，禁用穿透、全屏自动隐藏与 1px 移屏。 | Windows | 已通过 MinGW 交叉编译与指定源码自检；尚未在直播姬 / OBS / 抖音实机验收 |
| **P0** | ✅ **已发布（v1.6.0）** | **被拎起的手臂与坐下的手臂状态/颜色不一致（回归）**：已在 macOS / Windows / Linux 三端 `drawDragLimb` 恢复与坐姿 `drawIdleFrontLeg` 完全一致的肩部透明渐隐（`0.04→0.32`）+ `legs` + `leftArm`/`rightArm` 自定义花纹 + `paws` 爪套（`0.74→0.85`）；同时按用户要求取消了强制把窗口滑到后颈对齐光标的行为，恢复原位跟手拖拽。 | macOS / Windows / Linux | 已通过测试并渲染三色柯基坐姿 vs 拎起对比图验证 |
| **P1** | 🟡 跟进中 | **社区旧版头壳（`skull`）皮肤原文件迁移**：社区皮肤 `Dora`、`手绘侏儒兔` 仍使用 `skull` 部位（工坊打开会弹一键迁移提示，原文件暂未改，待与作者沟通）。 | KuroCat-Workshop | 见 `KuroCat-皮肤工坊修复交接.md` |
| **P1** | 🟡 长期规划 | **网页专属造型同步到桌宠端**：社区皮肤「大喵」「奶咪」使用的造型目前仅网页工坊支持，导入桌宠会退化为普通小猫（工坊已加 ⚠ 提示）。 | 三端渲染器 | 后续版本按需补齐 |
| **P0** | ✅ **已纳入 v1.6.2** | **自动更新无完整性校验**：三端此前从 `kurocat-download.app.workbuddy.host` 下载 `version.json` 与安装包，没有任何签名/哈希校验，下载地址也来自 JSON；macOS 还可通过 `osascript … with administrator privileges` 提权。镜像被攻破即可向所有点「立即更新」的用户推送任意程序（并继承输入监控权限）。现改为以 GitHub Release 的 SHA-256 为准校验后再安装，见红线第 5 条。 | macOS / Windows / Linux | 已合并至 `main`（[#64](https://github.com/chanke17/KuroCat/pull/64)） |
| **P1** | ✅ **已纳入 v1.6.2** | **完整多语言 + 俄语**：英文界面此前仍有大量中文（macOS 全部更新弹窗、`showInfoAlert`「好」、Linux GTK 对话框、换装间、皮肤导入/删除提示等）。现三端所有界面文案改为 简体中文 / English / Русский 三语，设置里可选；皮肤解析错误、Linux 安装脚本、`.desktop`、macOS 权限说明也已本地化。README 默认改为英文（`README.zh-CN.md`、`README.ru.md`），皮肤格式文档新增英文/俄文版。 | macOS / Windows / Linux / 文档 | 已合并至 `main`（[#65](https://github.com/chanke17/KuroCat/pull/65) / [#68](https://github.com/chanke17/KuroCat/pull/68)） |
| **P1** | ✅ **已纳入 v1.6.2** | **混合分辨率双屏切换焦点时桌宠消失**。全屏判断改为按前台窗口实际所在的屏幕比较。 | macOS | [#51](https://github.com/chanke17/KuroCat/issues/51) / [#53](https://github.com/chanke17/KuroCat/pull/53) |
| **P1** | 🟡 已发布签名政策，申请 SignPath Foundation 中 | **Windows 发布物签名与安全产品拦截**。CI 已接入 SignPath；[代码签名政策](CODE_SIGNING_POLICY.md) 已上线（README 三语与官网页脚均有链接），待 SignPath Foundation 审核通过后配置 `SIGNPATH_*` 凭据。之后每次发版的 Release 说明也需带上「Code signing policy」链接。Defender 隔离待 Microsoft 分析。 | Windows | [#41](https://github.com/chanke17/KuroCat/issues/41) / [#25](https://github.com/chanke17/KuroCat/issues/25) |
| **P1** | 🟡 已补恢复逻辑，待原环境复测 | **云桌面按键与自启 UAC**。登录自启使用普通权限，补齐虚拟 Delete 键映射，普通键只走回退通道时重新注册原始输入和键盘钩子。 | Windows | [#57](https://github.com/chanke17/KuroCat/issues/57) / [#67](https://github.com/chanke17/KuroCat/pull/67)，纳入 v1.6.2 |
| **P1** | 🟡 已调整检测，待原环境复测 | **实际全屏后桌宠仍然显示**。检查覆盖所在屏幕的可见窗口，包括高于普通层级的全屏窗口。 | macOS | [#59](https://github.com/chanke17/KuroCat/issues/59)，纳入 v1.6.2 |
| **P1** | ✅ **已发布（v1.7.0）** | **Linux X11 高 DPI 下视线与抚摸区域偏移**。XInput2 光标使用根窗口像素，比较前将 GTK 窗口几何换算到同一坐标系。 | Linux | PR [#74](https://github.com/chanke17/KuroCat/pull/74)；GTK 回退与 Wayland 坐标路径沿用现有逻辑 |
| **P1** | 🟡 已加鼠标位置回退，待原环境复测 | **Wayland 原生窗口中的光标无法驱动视线跟随**。XWayland 坐标停更时以现有 evdev 鼠标位移估算，收到实际坐标后重新对齐。 | Linux | [#39](https://github.com/chanke17/KuroCat/issues/39) / [#67](https://github.com/chanke17/KuroCat/pull/67)，纳入 v1.6.2 |
| **P2** | ✅ **已纳入 v1.6.2** | **无键鼠输入时听歌动画掉帧**。Windows 和 Linux 播放音乐时至少按约 30 FPS 调度，macOS 已随 v1.6.1 修复。 | Windows / Linux | [#52](https://github.com/chanke17/KuroCat/issues/52) / [#67](https://github.com/chanke17/KuroCat/pull/67) |
| **P2** | ✅ **已纳入 v1.6.2** | **身体倾斜时缓存花纹方向不一致**。Linux 缓存中立姿态下的花纹，绘制时套用身体变换，与 macOS 和 Windows 的动态花纹行为一致。 | Linux | [#56](https://github.com/chanke17/KuroCat/issues/56) / [#67](https://github.com/chanke17/KuroCat/pull/67) |
| **P2** | ⚪ 按设计保留 | **耳机杯位置与猫耳不匹配**：耳机位置为整体美观有意调整，不严格扣在猫耳上，不修复（issue 已关闭）。 | 三端渲染器 | [#60](https://github.com/chanke17/KuroCat/issues/60) |
| **P2** | ✅ **已纳入 v1.6.2** | **经典小黑猫手柄模式**：长尾绕三圈悬住面朝小猫的手柄，单键和双键实时抬爪并显示气泡。支持 Xbox、PlayStation、Nintendo Switch 首次选择和设置切换。 | macOS / Windows / Linux | [手柄设计](gamepad-mode-design.md) |
| **P2** | ✅ **已纳入 v1.6.2** | **始终保持狩猎姿态**：设置开启后保持捕猎圆眼和低伏姿势，暂停自动睡眠和摇鼠眩晕。 | macOS / Windows / Linux | [#70](https://github.com/chanke17/KuroCat/pull/70) |
| **P2** | ✅ **已纳入 v1.6.2** | **按键气泡随系统键盘布局**：气泡显示当前布局的基础字符，猫爪和键盘动画仍依据实体键位。 | macOS / Windows / Linux | [#71](https://github.com/chanke17/KuroCat/pull/71) |
| **P2** | 🟢 已建机制 | **官网桌宠与工坊 `renderer.js` / `spec.js` 保持单源同步**：通过 `scripts/sync-web-renderer.sh` 与 `scripts/sync-web-spec.sh` 由 `check-rig.sh` 自动卡点。 | 官网 / 工坊 | CI 已强制校验 |
| **P1** | ✅ **已发布（v1.6.3）** | **渐变手臂/前腿抬手抓鼠标时出现明显水平分割线**：三端 `drawLimb` 此前会在自定义 `partGradients` 或 `paws != legs` 的手臂上直接叠加 `steps * 0.72` 硬边缘爪套（`colorpoint` 下 `drawLimb` 亦未优先使用 `partGradients`，且 Windows 渐变终点落在 `1.0` 而非 `0.78`）。现已在 macOS / Windows / Linux 统一改为平滑过渡爪套（`0.70 → 0.86` 透明渐显，与 `drawDragLimb` 一致），当 `paws == partGradients.to` 时跳过叠加，坐姿与抬手完全一致。 | macOS / Windows / Linux | 已通过 `dongfeng` 与 `curve-regions-demo` 坐姿/抬手渲染对比及全部回归校验 |
| **P1** | ✅ **已发布（v1.6.3）** | **手柄模式扩展到全部普通皮肤**：按渲染风格判定，支持呆猫、狸花猫和导入皮肤。手柄尾巴沿尾根至尾尖复用渐变、色块、尾尖色、花纹和 v2 尾巴贴图。小豆泥和大比格保持各自的键鼠姿态，连接手柄时隐藏键位提示。 | macOS / Windows / Linux | [手柄设计](gamepad-mode-design.md) |
| **P1** | ✅ **已发布（v1.6.3）** | **Windows 手柄布局提示被遮挡、空闲设备抢占输入**：首次布局提示置顶且初次展示不抢焦点。按实际输入在各 XInput 槽位与 Raw Input HID 之间切换，支持旧版 XInput DLL 和带尾部填充的 HID 报告。 | Windows | 待实体手柄复测 |
| **P1** | ✅ **已发布（v1.6.3）** | **比格瞳（`beagle`）多姿态对齐源 PSD 修正**：修正皮肤工坊、官网与三端桌宠的左右耳及睡姿耳/眼眶反转问题；常态头放大并拉宽眼距、左爪收于左耳后方消除截断感；睡姿补齐露出的白色后脚；拎起态头部保持不动、补齐双后脚且四肢/尾巴/双耳围绕根部定点摆动，去除误画汗滴；生气态按 PSD 交替显示一点汗与两点汗。 | 皮肤工坊 / 官网 / macOS / Windows / Linux | 已更新图集、预览图与全部回归校验 |
| **P1** | ✅ **已发布（v1.6.3）** | **手柄尾巴外弧被右脸颊和右肩键截断**：尾根仍从臀后伸出，前后层在外弧悬空处共用同一条曲线，跨过脸颊和肩键的部分连同第一圈绘制在前景。 | macOS / Windows / Linux | [手柄设计](gamepad-mode-design.md) |
| **P2** | ✅ **已完成** | **收录社区鸿蒙 PC 移植版**：README（英 / 中 / 俄）「生态与工具」表格新增 [kurocatforharmonyos](https://github.com/544138272/kurocatforharmonyos) 入口，注明未上架官方市场、通过 DevEco Studio 安装及 Dock 图标限制。 | 文档 | [#66](https://github.com/chanke17/KuroCat/issues/66) |
| **P2** | ✅ **已发布（v1.7.0）** | **换肤过渡动画**：切换皮肤时新猫从左侧滑入、两猫顶头、旧猫从右侧滑出淡出（约 2 秒），设置可关闭（默认开启）。小豆泥、大比格及手柄姿态保持即时切换。时长与位移曲线由 `shared/SkinSwap.hpp` 统一供 Windows / Linux 使用，与 macOS 一致。 | macOS / Windows / Linux | [#76](https://github.com/chanke17/KuroCat/pull/76) |
| **P2** | ✅ **已发布（v1.7.0）** | **触控板模式（macOS）**：指针设备是触控板（MacBook 内置触控板或外接 Magic Trackpad）且没有独立鼠标时，桌上的小鼠标换成一块 Magic Trackpad 式的整面玻璃触控板，键盘不变；左爪跟随指针在玻璃上的位置，拎起时随键盘一起带走，点击和滚动不改变触控板外观。数位板连接时数位板优先。「设置 → 互动 → 触控板」可选自动检测、始终显示触控板或始终显示鼠标。 | macOS | PR [#86](https://github.com/chanke17/KuroCat/pull/86)，[触控板设计](trackpad-mode-design.md) |
| **P2** | ✅ **已发布（v1.7.0）** | **机械键盘立体键帽、机械轴音效与小猫呼噜声（白噪音）**：三端键盘改用 3D 机械键帽外观，内置实时合成红/茶/青轴敲击声与小猫呼噜声（默认「摸头与睡觉」触发，可选「常驻白噪音」，进入生气或眩晕时停止）。 | macOS / Windows / Linux | 代码实时合成（零额外音频依赖 / 资源体积） |

---

## 三、历史版本更新与 Bug 修复全量记录

### Fork（基于上游 `v1.7.1`）

- 徽章为周期标签增加留白。悬停约 350 毫秒后，显示该周期的本地重置时刻、倒计时和账号可用重置卡。每张卡按到期时间从早到晚排列，缺失日期单独标明，超过三张时持续悬停每五秒轮换一页。账号未提供卡信息时显示「暂未提供」。移开即收起。

- 额度徽章随头部位置、姿态与缩放移动。每个有效周期单独显示进度环和剩余百分比，颜色从低额度的红色经过蓝色过渡到高额度的绿色。

- 个人 Fork 接入 Codex app-server 的额度读取与变更通知，每分钟刷新。缺失 CLI、登录失效或服务未提供额度时显示灰环和「—」，有效的零额度显示「0%」。

- macOS 优先尝试 Codex 桌面端自带的 CLI。桌面端或其 CLI 不可用时，按原有规则查找独立 CLI。

### `v1.7.1`（2026-12-02）

- **专属音乐软件耳机检测重构（不再被自身呼噜/敲击音误触发）**：三端取消「全局声卡有声音即戴耳机」兜底，改为严格识别可信音乐播放器（网易云音乐、Apple Music、QQ 音乐、Spotify、酷狗、酷我、汽水音乐、YouTube Music 桌面端、Tidal、洛雪音乐、foobar2000、IINA、VLC 等）且排除 KuroCat 自身与浏览器/通讯软件：
  - macOS 14.2+ 使用 CoreAudio Process Object API（`prs#`/`ppid`/`pbid`/`piro`，零权限弹窗）逐进程校验 bundle ID（含 `.helper` 子进程）并辅以 `DistributedNotificationCenter` 暂停态否决；macOS 11–14.1 仅使用被动播放通知。
  - Windows WASAPI 逐 Session 校验 `GetProcessId()`（排除自身、系统音与 `AUDCLNT_S_NO_SINGLE_PROCESS`）匹配 `shared/MusicPlayers.hpp` 进程白名单并仅核对该 Session 音量峰值，移除 `endpointAudible` 兜底。
  - Linux 仅通过 MPRIS D-Bus 校验属主 PID、`DesktopEntry` 与进程名命中白名单且 `PlaybackStatus == "Playing"`，移除 `isAlsaPlaybackRunning()` 兜底。
- **键盘音效重写 + 新增「麻将音」**：三端（`shared/KeySound.hpp`、`Sources/KeySound.swift`）改用阻尼多模态腔体共振叠加 + 极短微瞬态，取消向上峰值归一化改为仅限幅防爆音（大幅降低吵闹感与白噪音沙声，拉开红轴沉稳闷厚与茶轴木质段落差异），新增 **麻将音（`Mahjong = 4`）** 并同步三端三语设置项与持久化上限。
- **5 项音频与渲染隐藏 Bug 修复**：
  1. Windows / Linux 音频设备临时不可用时不再永久锁定 `unavailable_` 静音，改为退避重试自动恢复；写入流失败时（两端均同步）清空过期按键并退避 500 ms 后重连，避免紧循环空转；
  2. 三端呼噜音量为 `0` 时 `PurrSynth::isActive()` 不再永久保持活跃占住声卡，macOS `KeySoundEngine.scheduleStop()` 在仍在淡出期间自动重调度定时停止（不再停留在陈旧 `stopWork` 导致引擎常驻）；
  3. macOS 熟睡 + 跑马灯分层渲染路径 `CatRenderer.canSplitLayers` 排除 `physics.skinSwap != nil`，修复熟睡切皮肤跳过换肤动画的问题；
  4. Linux ALSA 回退路径在 `snd_pcm_recover` 后重试写入并循环补写短写帧，不再丢弃 PCM 块；同步消除 Windows/Linux `preview()` 分离线程 `[this]` 悬空风险并补齐 `waveOutPrepareHeader` / `waveOutWrite` 错误恢复；
  5. **Linux 自定义皮肤头部花纹冻结**：`linux/src/CatRenderer.hpp` 为头部/头骨烘焙缓存键补齐量化 `yaw / pitch / tilt / headScale / headSurface`，并将缓存容量升级为 256 项 FIFO 淘汰，修复导入皮肤转头/点头时面部条纹滞留在首帧姿态、滑出头部轮廓的问题；同时 macOS 音乐被动通知缓存绑定播放器启动/退出生命周期，防止崩溃重启后沿用旧状态。

### `v1.7.0`（2026-12-01）

- **小猫呼噜声（白噪音合成，2026-12-01）**：在「设置 → 互动」中为三端新增**「呼噜声」**（`关闭 / 摸头与睡觉（默认）/ 常驻白噪音（生气/眩晕停止）`）与**「呼噜音量」**（默认 55%，选择/拖动可试听）。日常摸头（`petHeadIntensity`/`petBodyIntensity`）与睡觉（`sleepiness`/`lieIntensity`）时自动渐入温暖低频呼噜声与轻柔呼吸白噪音（约 25 Hz 脉动 + 2.45 秒吸/呼气包络，代码实时合成，0 音频资源体积）；「常驻白噪音」模式下平时也会轻声呼噜伴随；只要进入**生气（anger）或眩晕（dizzy / scruffDizzy）**状态立即平滑渐出停止。共享逻辑在 `shared/KeySound.hpp`（`PurrSynth` / `purrTargetLevel`）与 `Sources/KeySound.swift`，复用 macOS `AVAudioEngine`、Windows `waveOut`、Linux `dlopen` PulseAudio/ALSA 音频管线，空闲自动释放设备。

- **机械键盘：立体键帽 + 可选键盘音效（2026-12-01）**：应用户反馈，三端键盘改为机械键帽外观——键帽整块作为深色「裙边」，顶面内缩并留出约 2px 前壁，按下时只有顶面下沉约 1.4px（不再整键平移），顶面后缘加一道高光；暗色键盘顶面略提亮保证层次；机身厚度 4.5 → 6px。几何与配色参数三端一致（`keycapInset` / `keycapShades`）。新增**可选**键盘音效：设置 →「互动」→「键盘音效」可选 关闭（默认）/ 红轴 / 茶轴 / 青轴，并可调音量（macOS / Linux 滑块，Windows 5 档下拉）；选择时会试听。音效在代码中实时合成（无音频资源，`shared/KeySound.hpp` 供 Windows / Linux，`Sources/KeySound.swift` 为 macOS 同配方移植），按下 / 抬起各有声音，空格、回车、Shift、退格、大写锁定为更低沉的卫星轴音色，每次随机微调音高避免机械重复。输出：macOS `AVAudioEngine`；Windows `waveOut`（winmm，兼容 Win7）；Linux 运行时 `dlopen` PulseAudio / PipeWire（回退 ALSA），无新增编译或安装依赖，缺少音频库时静默。设备仅在有按键时打开、空闲约 1.5–2 秒后释放。三端「卡键复位」路径不再触发 `onKeyUp`，避免复位时一串抬起音。新增测试 `tests/key-sound/key_sound_test.cpp`（已接入 CI）。

- **触控板模式（macOS，#86）**：无独立鼠标且连接 Magic Trackpad / 内置触控板时，桌上的小鼠标换成整面玻璃触控板，左爪随指针位置在触控板上移动、拎起随键盘带走，点击不改变触控板外观；数位板优先，「设置 → 互动 → 触控板」可选自动检测、始终触控板或始终鼠标。

- **Windows 单次按键重复键帽 / 计数（#75 / #88）**：提取纯 C++17 `KeyboardState.hpp`，Raw 按设备与规范化键位跟踪，Hook 独立跟踪并延迟 40ms 优先让 Raw 接管；按系统事件时间（30ms 关联窗口）、接收时间（1s 历史）、扫描码与规范化 VK 一对一关联跨源手势，保留统一上升沿与同源快速连击。拔除设备释放其持键；Async 释放后 80ms 内不复活旧手势，静默 200ms 后修复漏抬键；过滤 overrun / phantom，规范化 E0/E1。

- **macOS 改键工具下长时间运行卡死（#87）**：HID 管理器改为只创建一次并复用，部分设备被独占时不再反复重建，修复内核 HID 连接泄漏与内存上涨。
- **Windows 渲染性能（#83）**：主合成从 GDI+ `CompositingQualityHighQuality` 改为 `HighSpeed`，并缓存键帽图例字体；720×640 基准 18.4ms→约4.1ms，1080×960 36.6ms→约6.7ms，视觉差平均 1.06/255，眼睛 80×80 超采样仍保留 HighQuality。
- **Windows / Linux 额外鼠标集合过滤**：忽略键盘设备附加的鼠标 HID collection 防误触；Linux X11 统一根窗口像素坐标系修复高 DPI 光标与抚摸偏移（#74）。
- **Windows 直播窗口模式重构**：绿幕模式使用从未 layered 的全新普通应用窗口，固定原生边框、复用内置缩放与 GDI+ 猫绘制；切换完整重绑窗口资源、保护进程级清理，关闭标题栏返回桌宠。标准 WM_PAINT 提交与客户区坐标适配，绿幕兜底首帧，直播豁免全屏隐藏；仅透明捕获允许后台移屏，修复恢复时移屏位置被覆盖。设置与托盘提供中英俄模式说明。MinGW SDK 音量计接口补兼容声明并显式链接 ole32；macOS/Linux 沿用各自捕获机制及文案，不套用 Windows WGC/B站推荐。交叉编译与 rig/皮肤/闭眼/皮肤格式自检通过，B站直播姬原环境捕获效果待复测。

- **代码签名政策**：新增 [`docs/CODE_SIGNING_POLICY.md`](CODE_SIGNING_POLICY.md)（签名范围、团队角色、隐私政策，中英双语），README 三语与官网页脚加入「Code signing policy」链接，为申请 SignPath Foundation 免费签名做准备（[#41](https://github.com/chanke17/KuroCat/issues/41)）。
- **换肤过渡动画**：三端切换皮肤时播放「新猫滑入 → 顶头 → 旧猫滑出」过渡，外观设置新增开关（[#76](https://github.com/chanke17/KuroCat/pull/76)）。
- Linux X11 在计算光标跟随与抚摸命中时统一窗口和 XInput2 光标的坐标单位，修复高 DPI 缩放下的位置偏差。
- **GitHub README 三语视觉重设计（2026-11-30）**：英 / 中 / 俄 README 顶部改为「主视觉 → 真实演示 GIF → 一句话介绍 → 对比表 → 工作原理 → 功能列表」；新增 `assets/readme/` 下三语 `hero*.svg`（黑猫按键盘 + 键帽弹出，配色取自 `linux/kurocat.svg`）与 `how-it-works*.svg`（三端输入 API → 原生渲染 → 透明叠加层），生成脚本见 `assets/readme/source/`。徽章统一为黑色，标题去 emoji；安装、FAQ、生态、代码签名政策等正文保持原样。仅文档改动，不涉及代码。
- **耳机黑猫新图标（2026-11-30）**：应用图标与官网 favicon 统一换成「戴耳机的小黑猫」，矢量源在 `assets/readme/source/catart.py`，`python3 scripts/gen-icons.py` 一键生成 `assets/brand/kurocat-icon.svg`、macOS `Resources/AppIcon.icns`、Windows `windows/kurocat.ico`、Linux `linux/kurocat.svg` 与 `homepage/` 下全部 favicon；官网首页（中 / 英）与 OBS 指南的导航 logo 也改用新图标。官网分享卡片 `og-cover.png` 由旧版网站截图换成耳机猫头图样式，并新增英文版 `og-cover-en.png`（英文首页 og:image / twitter:image / JSON-LD 改用英文卡片，中英 og:image:alt 同步更新）；404 页图标同步换新。分享卡片同样由 `scripts/gen-icons.py` 生成。Windows `resource.rc` 新增 `1 ICON`，exe 首次带上资源管理器 / 任务栏图标（含 256px，exe 约增 48 KB）。README 三语头图换成同款耳机猫按 Fn / F1，「工作原理」图右侧改用新图标。三端托盘 / 菜单栏小图标仍为代码绘制，未改。

### `v1.6.3`（2026-11-30）

- **README 收录社区鸿蒙 PC 移植版（2026-11-30）**：英 / 中 / 俄三份 README 的「生态与工具」表格新增 [kurocatforharmonyos](https://github.com/544138272/kurocatforharmonyos)（[#66](https://github.com/chanke17/KuroCat/issues/66)）。
- **抬手/抓鼠渐变爪套平滑过渡**：修复 macOS / Windows / Linux 三端 `drawLimb` 与 `drawIdleFrontLeg` 在带 `partGradients`（如 `dongfeng`）或 `paws != legs` 皮肤上出现 `0.72` 硬分割线的问题，统一为 `0.70 → 0.86` 平滑渐变过渡并同步修复 Windows 重点色前臂渐变终点（`1.0 → 0.78`）。

- **普通皮肤手柄模式**：三端统一开放标准与呆猫渲染风格，按皮肤尾巴数据绘制缠绕段。三端的键位选择卡优先可见，小豆泥和大比格使用普通姿态，暂缓未确认设备的键位提示。
- **手柄尾巴层级**：三端在悬空外弧交接前后层，尾巴连续越过右脸颊和右肩键，接入前景第一圈。光影从缠绕段开始，统一白描边保留在底层。
- **Windows 手柄提示与识别**：键位选择窗置顶并保持非激活展示。综合每个 XInput 槽位和 HID 设备的实际输入锁定最近使用的手柄，补充 `xinput1_3.dll` 兜底，接受尾端有额外字节的 HID 报告。
- **比格瞳（`beagle`）多姿态还原**：皮肤工坊、官网及三端桌宠同步修正左右耳/睡姿耳/眼眶反转，常态放大头部并拉宽眼距、优化左爪层级，睡姿露出白色后脚，拎起态头部保持不动并补齐双后脚、四肢/尾巴/耳朵围绕根部定点摆动，生气态支持一点汗与两点汗交替显示。
- **官网 SEO 404 修复（2026-11-30）**：将 `scripts/homepage/template.html`、`homepage/index.html`、`homepage/en/index.html` 中 `<script type="importmap">` 的目录前缀 `"three/addons/": "./vendor/three/"` 改为精确映射 `RoundedBoxGeometry.js` 与 `RoomEnvironment.js` 两个模块文件，避免 Googlebot 解析目录路径请求 `/vendor/three/` 触发 Search Console 404 告警。

### `v1.6.2`（2026-11-29）

#### 手柄模式
- 经典小黑猫用长尾绕三圈悬住朝向自己的手柄。单键抬同侧爪，双键抬双爪，按键气泡即时跟随输入，摇杆可驱动视线。
- 首次连接时可确认 Xbox、PlayStation 或 Nintendo Switch 布局，之后可在「设置 → 互动 → 手柄模式」里改选、自动询问或关闭。macOS 读取 Game Controller，Windows 读取 XInput 和 Raw Input HID，Linux 读取 evdev 或 joydev。

#### 按键气泡与多语言界面
- 按键气泡根据系统公开的当前键盘布局显示基础字符，实体键位继续驱动猫爪和键盘动画。输入法候选及组合文本沿用按键标签（#69 / #71）。
- macOS 权限提示按文案宽度调整显示和点击区域，三端缩短容易被截断的俄文设置标签（#68）。

#### 桌宠互动与 OBS
- 三端双击打开缩放编辑框后，点击框外自动退出。角点缩放和旋转仍在框内操作。
- 三端「设置 → 互动」新增「始终保持狩猎姿态」。开启时保持捕猎圆眼和低伏姿势，暂停自动睡眠和快速晃鼠触发的眩晕（#70）。
- 三端启用 OBS 绿幕时暂停键盘流光，退出绿幕后恢复原本的流光设置。
- Windows 自动戴耳机需要应用或输出设备测到音量峰值。停播后仍保留原有的短暂静音缓冲。

#### 全屏、输入和音乐动画（含 #67）
- **macOS** 检测实际覆盖窗口所在屏幕的全屏窗口，并在睡眠唤醒后恢复全屏检测（#59）。
- **Windows** 自启注册表命令改为普通权限启动。普通按键只通过回退通道到达时恢复键盘输入，支持云桌面没有扫描码的 Delete 键（#57）。
- **Linux** 在 XWayland 光标坐标停更时用已有 evdev 相对位移保持视线跟随，精确坐标恢复后重新对齐。抚摸和悬停判定仅使用精确坐标（#39）。
- **Windows / Linux** 持续播放音乐时保持约 30 FPS 的动画调度，沿用 #54 提供的修复（#52）。
- **Linux** 复杂皮肤的身体花纹保留缓存，并在显示时随身体倾斜和压缩（#56）。

#### Windows 发布签名
- 版本标签构建可使用 SignPath。配置 `SIGNPATH_API_TOKEN` 仓库 Secret 和 `SIGNPATH_ORGANIZATION_ID`、`SIGNPATH_PROJECT_SLUG`、`SIGNPATH_SIGNING_POLICY_SLUG` 三项仓库变量后，发布流程会验证签名，再用签名文件生成 EXE 和 ZIP（#41）。
- 仓库当前尚未配置 SignPath。Defender 检测结果需由 Microsoft 分析（#25）。

#### 多屏全屏判断（#53）
- macOS 以重叠面积最大的屏幕为准判断前台窗口是否全屏，解决焦点切到外接大屏后桌宠被误隐藏的问题（#51）。

#### 多语言（#65）
- **界面语言**：新增俄语，三端设置里的语言选项改为 简体中文 / English / Русский；默认仍为简体中文。
  - macOS：`AppLanguage` + `L(zh, en, ru)`（`UserDefaults` 键 `KuroCat.Language` 取值 `zh` / `en` / `ru`）；新增 `Resources/*.lproj/InfoPlist.strings`（输入监控权限说明三语）。
  - Windows：`CatSettings::language`（注册表 `Language` = 0/1/2，同时继续写 `LanguageEnglish` 兼容旧版）+ `pickLang()`。
  - Linux：`settings.language`（配置 `language=0/1/2`，继续写 `isEnglish`）+ `T()` / `TS()`；`.desktop` 加 `Name[ru]`/`Comment[ru]`，`install.sh` / `uninstall.sh` 按终端语言输出，新增 `INSTALL.en.txt` / `INSTALL.ru.txt`。
  - 共享：`shared/UiLanguage.hpp`（`kuro_i18n::tr()`），`SkinSpec.hpp` / `KeyboardSkinSpec.hpp` / 两端 `SkinLibrary.hpp` 的错误信息随界面语言切换；`parse_test` 增加英/俄抽查（默认仍断言中文）。
  - 修复英文界面残留中文：macOS 更新弹窗与 `showInfoAlert`、Linux 更新/换装间/删除对话框、Windows 换装间与托盘气泡、内置皮肤名等。
- **文档**：`README.md` 改为英文版，中文移至 `README.zh-CN.md`，新增 `README.ru.md`，三份顶部互相切换；新增 `docs/skin-format.en.md`、`docs/skin-format.ru.md`。

#### 自动更新校验（#64）
- **安全修复 · 自动更新校验**：三端改为先请求 GitHub Release API 获取版本号与资源 SHA-256，再从 GitHub（失败时回退 WorkBuddy 镜像）下载，**哈希一致才安装**；下载地址只由常量 + 校验过的 tag 拼接。GitHub 不可达时镜像只做新版提示，点击更新改为打开下载页。
- **macOS**：使用 CryptoKit 校验 SHA-256，并用 Security 框架校验新 `KuroCat.app` 代码签名（正式签名版需与当前 App 的 designated requirement 一致，本地 ad-hoc 构建仅做哈希校验）；移除 `osascript` 管理员提权路径，目录不可写时提示并打开下载页。
- **Windows**：`fetchWorkBuddyPath` 改为通用 `fetchHttpsPath`（带 GitHub `Accept` 头、256 MB 上限），保留 `MZ`/大小检查并新增 SHA-256 校验。
- **Linux**：`curl --proto '=https'` / `wget --https-only`，校验通过后才 `tar -xzf … --no-same-owner`。
- 默认下载页改为 `https://github.com/chanke17/KuroCat/releases/latest`，镜像页仅在 GitHub 不可达时使用。
- 新增共享实现 `shared/UpdateVerify.hpp` 与测试 `tests/update-verify/update_verify_test.cpp`。

### `v1.6.1`（2026-11-28）
- 修复 macOS v2 皮肤头身裁剪和音乐播放时的渲染帧率，调整拎起下巴、爪尖与暹罗猫坐姿前臂。

### `v1.6.0`（2026-11-28）
- 支持 12 拆件像素图层及头部、四肢变形，并在应用内更新提示中展示更新日志。
- 恢复三端原位跟手拖拽及坐姿与拎起前臂的配色一致性。

### `v1.5.4`（2026-11-27）
- **交互优化**：拖拽时**点击处即平滑对齐小猫后颈**（三端同步新增 `scruffPinchCanvasPoint`，按住拖拽时窗口平滑将后颈滑到光标处，惯性取纯鼠标位移，轻点/双击不跳动）。
- **性能优化**：修复**带喷枪（Airbrush）皮肤严重卡顿**问题（macOS 预烘焙 64×64 `CGImage` 印章、Linux 预烘焙 64×64 `cairo_surface_t*` 印章、Windows 降级软光栅 `HighQualityBilinear` 为 `Bilinear`）。
- **拖拽回退与保留**：将拖拽动画回退至经典正面拎起样式，完整保留**听歌拖拽保留 2.5D 耳机与飘动音符**以及 `v1.5.3` 全部皮肤工坊/Rig 升级。
- **已知回归（P0 待修）**：本次回退误带回了旧版 `drawDragLimb` 前臂配色逻辑，已在 v1.6.0 恢复前臂与坐姿统一。

### `v1.5.3`（2026-11-27）
- **皮肤格式与四端坐标统一**：
  - 引入唯一坐标源 `shared/rig.json`、`scripts/gen-rig.py`、`shared/Rig.hpp` 与 582 点跨端回归测试 `scripts/check-rig.sh`（C++ / Swift / 官网 JS / 工坊 JS 逐点一致）。
  - 支持 `formatVersion: 2`、`minAppVersion` 版本提示，皮肤花纹数量上限由 `256` 提升至 **`1024`**。
- **皮肤工坊（`workshop.kurocat.cc`）重大修复**：
  - 修复头壳（`skull`）花纹转头时与眼睛滑脱问题：钢笔工具改为「头 / 脸」，打开旧皮肤弹出一键迁移提示条。
  - 新增「转头检查」三视图（向左转 / 正脸 / 向右转）、顶部版本兼容标签（`桌宠 x.y.z+ 可用`）、拆件画板体型与眼睛参考位校准。
- **听歌拖拽修复**：修复听歌时拖拽导致 2.5D 耳机与音符消失的问题（三端同步）。
- **设置界面与历史 P0/P1 整合**：
  - Windows & Linux 设置窗口统一为与 macOS 一致的极简纯白 3 标签页 UI。
  - 修复 Windows 蓝牙/浏览器音频检测回归、主副键交换拖拽、托盘隐藏、更新弹窗崩溃（#49）、高 DPI 重命名皮肤弹窗裁切（#35）、垂尾末端沿曲线绘制（#37）及 macOS 键盘跑马灯多模式（#45）。

### `v1.5.2`（2026-11-27）
- 跨平台性能大修、内存与安装包瘦身、macOS 极简纯白设置 UI。
- 修复 Windows `CatSettings` 字段名与 `WM_HOOK_KEY_EVENT` 消息 ID 冲突。

### `v1.5.1`（2026-11-26）
- 同步 Windows / Linux / macOS / MCP 四端版本号字符串，修复自动更新弹窗死循环问题。

### `v1.5.0`（2026-11-26）
- 新增 Douni 风格（比格犬/特殊造型 `BeagleAtlas`）、`.kurokb` 自定义键盘皮肤系统、2D 拖拽物理、旋转编辑框、原生设置 UI，修复暹罗猫生气表情渲染。

### `v1.4.9`（2026-11-26）
- 新增**听歌自动戴 2.5D 耳机与节拍律动**（三端同步）。
- 修复 Win11 蓝牙音频检测、更新弹窗、macOS 坐姿喷枪渲染、倒三角打哈欠嘴型、银河麒麟 Win+D 显示桌面与 150% DPI 窗口适配。
- 官网 Three.js / GSAP 自托管移除外部 CDN 依赖；MCP 升级至 1.4.9。

### `v1.4.8`（2026-11-26）
- 三端同步支持 `soft` / `airbrush` / `smudge` 柔边笔刷花纹渲染与打哈欠嘴型优化；修复 `tailInFront` 与 Linux X11 `None` 宏编译问题。

### `v1.4.7`（2026-11-26）
- 合并性能/移植/镜像三分支：对齐坐姿前臂根部与打字肩膀、大幅降低 macOS 空闲/跑马灯/睡眠 CPU 占用（#15）、修复水平翻转文字与鼠标映射、支持自定义皮肤目录、PR #34/#28 动画与手写笔握持中点对齐、瞳色覆盖，修复 #9/#11/#30。

### `v1.4.6`（2026-11-25）
- 修复皮肤图层顺序 / `points` / `partGradients`、颈部挂件 `lieS` 钳制与后腿体型参数；上线新版 `kurocat.cc` 官网并合并整点报时 Toast（#31）。

### `v1.4.5`（2026-11-25）
- 修复皮肤眼睛/嘴巴/`headBody`/花纹/`dazed` 渲染 Bug；强化皮肤删除与重命名入口；新增可开关水平键盘、滚轮/双指缩放、跨版本持久化按键/撸猫统计；全平台支持 `hindLeg` 部位与未知未来部位向前兼容跳过。

### `v1.4.4`（2026-11-25）
- 推出正面拎起长猫拖拽动画、拖拽动画开关，修复数位板/生气/OBS 绿幕捕获问题；发布零依赖 KuroCat MCP Server 并绑定 `kurocat.cc` 与 `workshop.kurocat.cc` 域名。

### `v1.4.3`（2026-11-25）
- 优化拎起动画避开耳朵、橘白背毛与浅色毛发睡眠眼皮可见度；修复 macOS 睡眠帧率（#20）与双色猫白前腿/卷尾接缝（#22）。

### `v1.4.2`（2026-11-25）
- Windows 移除 `.bat` 更新脚本改为原生自更新、补齐 `VERSIONINFO`/`asInvoker` manifest，将皮肤工坊提升至一级菜单；补充 SignPath 代码签名与隐私政策文档。

### `v1.4.0` – `v1.4.1`（2026-11-25）
- 正式上线本地 `.kurocat` 自定义皮肤系统、换装间、饰品挂件、2.5D 数位板与压感笔自动识别、团球睡与三段晕倒动画、经典黑猫白描边（三端）、Windows 置顶看门狗与 WPS/UIPI 权限提示。

### `v1.3.0` – `v1.3.7`（2026-11-23 – 2026-11-24）
- 4 款内置毛色、重绘暹罗猫、按键徽章与键帽字符显示、悬停甩尾彩蛋、OBS 透明/绿幕直播捕获模式、应用内自更新与国内镜像检查；修复卡键/卡爪（#11）、Windows Alt 菜单闪烁（#9）。

### `v1.2.0` – `v1.2.1`（2026-11-23）
- 全平台开机自启动、修复 Windows 穿透解锁与 GDI+ 暹罗猫肩膀渐变环绕伪影。
