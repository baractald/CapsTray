# CapsTray 实现指南（Windows x64 零依赖大小写托盘指示器）

## 1. 目标与规格
- **功能**：在 Windows 系统托盘常驻显示当前 Caps Lock 状态（纯显示，左键无操作）。
- **视觉规范**（仿 TrayStatus 风格）：
  - **大写开启（ON）**：绿色实心填充背景 + 四周边框 + 高对比度大写字母 `A`。
  - **大写关闭（OFF）**：透明空心背景 + 单色四周边框 + 单色小写字母 `a`（自动适配任务栏深浅色：深色任务栏为白色，浅色任务栏为深灰/黑色）。
- **运行要求**：零第三方依赖（不依赖 .NET、VC++ 运行库、WebView2），单文件免安装 `x64` 可执行程序，常驻内存 < 3 MB，CPU 占用接近 0%。

## 2. 技术选型与项目结构
采用 **纯 C（C11）+ 原生 Win32 API**（仅链接系统内置 `user32`、`shell32`、`gdi32`、`advapi32`）：
- 编译产物体积约 **20–40 KB**（取决于嵌入的图标资源）。
- 可直接在 macOS/Linux 通过 `mingw-w64` 交叉编译出原生 Windows x64 `.exe`，也可在 Windows 上用 MSVC 或 MinGW 本地编译。
- **不静态依赖** `LoadIconWithScaleDown` 的导入符号：运行时动态 `GetProcAddress`（找不到则回退），避免不同工具链/系统上的链接或加载问题。

```text
capstray/
├── src/
│   └── main.c              # 主程序：窗口消息循环、托盘管理、DPI 感知图标加载、开机自启
├── res/
│   ├── app.manifest        # 声明 Per-Monitor V2 DPI 感知与通用控件样式
│   ├── app.ico             # 应用图标（可选，用于 exe 文件图标）
│   ├── caps_on_*.ico       # Caps ON 托盘图标资源（多尺寸 .ico）
│   ├── caps_off_*.ico      # Caps OFF 托盘图标资源（多尺寸 .ico）
│   └── app.rc              # 嵌入 manifest、图标与版本信息（减少杀软误报）
└── build.sh                # macOS/Linux 交叉编译脚本（生成 capstray-x64.exe）
```

## 3. 核心模块实现设计

### 3.1 单实例与隐藏消息窗口
- 启动时调用 `CreateMutexW(NULL, TRUE, L"Local\\CapsTray_SingleInstance_Mutex")`；若 `GetLastError() == ERROR_ALREADY_EXISTS`，直接静默退出。
- 注册并创建一个隐藏的顶层窗口（**不要**用 `HWND_MESSAGE` 消息专用窗口，否则无法接收 `WM_SETTINGCHANGE` 和 `TaskbarCreated` 广播消息）。

### 3.2 状态检测（低耗、零误报）
- 使用 `SetTimer(hwnd, TIMER_ID, 100, NULL)` 每 **100 ms** 轮询一次：
  ```c
  BOOL isCapsOn = (GetKeyState(VK_CAPITAL) & 0x0001) != 0;
  ```
- 维护上一次的状态缓存 `lastCapsOn`、`lastLightTheme`、`lastDpi`；**仅在任意一项发生变化时**才重新绘制并调用 `Shell_NotifyIconW(NIM_MODIFY, &nid)`，避免无意义的 GDI 分配与托盘闪烁。
- 不使用全局键盘钩子（`WH_KEYBOARD_LL`），从而规避杀毒软件启发式误报，且在管理员权限窗口、远程桌面、虚拟键盘下均能 100% 同步。

### 3.3 高 DPI 与深浅色主题适配（关键：避免 175% 缩放发糊）
> 实测要点：**仅有 manifest 不一定足够**（取决于资源嵌入/启动链路），若进程实际仍是 DPI Unaware，Windows 会把托盘图标和右键菜单整块位图拉伸，175%（28px）下会明显发糊。必须确保进程真的进入 Per-Monitor DPI 感知。

- **DPI 感知（双保险）**：
  - 在 `app.manifest` 中声明 `PerMonitorV2`（`dpiAwareness=PerMonitorV2` + `dpiAware=true/pm`）。
  - 在 `wWinMain` 启动时**程序内显式设置**（作为 manifest 失效时的兜底，动态调用，避免硬依赖）：
    1. `user32!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 / V1)`
    2. 回退 `shcore!SetProcessDpiAwareness(PROCESS_PER_MONITOR_DPI_AWARE)`
    3. 最后回退 `user32!SetProcessDPIAware()`
  - 可用 `GetProcessDpiAwareness`/任务管理器“DPI 感知”列确认进程为 Per-Monitor。
- **按精确 DPI 尺寸加载托盘图标（不要“取最近原生帧再被系统缩放”）**：
  - 用 `GetSystemMetricsForDpi(SM_CXSMICON/SM_CYSMICON, dpi)` 获取**精确**像素尺寸（如 175% = 28px，不是 32px）。
  - 优先 `comctl32!LoadIconWithScaleDown`（运行时 `GetProcAddress` 动态调用）按精确 `cx,cy` 从 `.ico` 资源加载；失败再回退 `LoadImageW(..., cx, cy, ...)`，最后回退选最近原生帧。
  - 这样避免了“32px 资源被缩到 28px”的二次重采样发糊问题；右键菜单也会随进程 DPI 感知正确渲染。
- **深浅色主题检测（决定用哪套字形，不是切换 Windows 主题）**：读取注册表
  `HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize` 下的 `SystemUsesLightTheme`（`DWORD`：`1` 为浅色任务栏，`0` 为深色任务栏）。
  - 浅色任务栏 → 深色字形图标（TrayStatus `Dark Icons ...`，OFF 为黑 `a`）
  - 深色任务栏 → 浅色字形图标（TrayStatus `Light Icons ...`，OFF 为白 `a`）
  - ON 图标是镂空字形，大小写两套素材中 ON 文件相同，靠任务栏底色透出区分。
  - 支持右键菜单手动覆盖（`ThemeOverride`：0=自动/1=浅色任务栏/2=深色任务栏），覆盖优先于系统值。
- 监听 `WM_SETTINGCHANGE` / `WM_THEMECHANGED` / `WM_DPICHANGED` / `TaskbarCreated`，在 DPI、主题或任务栏重建时重载图标并刷新托盘。

### 3.4 图标资源与加载（推荐：使用同一套多尺寸 `.ico`）
为获得与 TrayStatus 一致的观感，**直接使用多尺寸 `.ico` 资源**（同一套素材，包含 16/20/24/32/48/64 等帧）：

1. 将 ON/OFF（以及按主题所需的浅底/深底变体，如需）作为 `.ico` 资源嵌入 `app.rc`。
2. 运行时根据 `capsOn + lightTheme` 选择对应资源 ID。
3. 按 3.3 的方式以**精确 DPI 尺寸**加载 `HICON`（`LoadIconWithScaleDown` 动态调用优先，失败回退 `LoadImageW`）。
4. 仅在状态/DPI/主题变化时重载并 `Shell_NotifyIconW(NIM_MODIFY, ...)`；旧图标 `DestroyIcon`，避免句柄泄漏。

> 备选方案（无需外置 `.ico`）：用 32 位 ARGB `CreateDIBSection` + GDI 绘制 + `CreateIconIndirect` 在内存生成 `HICON`。注意 OFF 状态要用亮度作为 alpha 处理抗锯齿边缘，避免黑边；且 175% 这类非整数缩放下，手绘字体/描边要做像素级对齐，否则容易不如原生 `.ico` 清晰。

### 3.5 交互与容错
- **纯显示**：忽略 `WM_LBUTTONDOWN` / `WM_LBUTTONUP` / `WM_LBUTTONDBLCLK`。
- **Tooltip 悬停提示**：更新 `nid.szTip` 为 `Caps Lock: ON` 或 `Caps Lock: OFF`。
- **右键菜单**（`WM_RBUTTONUP` / `WM_CONTEXTMENU`）：
  - 调用 `SetForegroundWindow(hwnd)` 后弹出 `TrackPopupMenu`，菜单项：
    1. `开机自启`（带勾选状态，读写 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` 下的 `CapsTray`，值为当前 `GetModuleFileNameW` 路径，无需管理员权限）。
    2. `图标配色：自动 / 浅色任务栏 / 深色任务栏`（单选，写 `HKCU\Software\CapsTray` 的 `ThemeOverride`：0=自动跟随系统、1=强制浅色任务栏字形、2=强制深色任务栏字形）。
    3. `退出`（调用 `Shell_NotifyIconW(NIM_DELETE, &nid)` 并 `PostQuitMessage(0)`）。
- **资源管理器重启恢复**：初始化时调用 `UINT msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated")`，在 `WndProc` 中捕获该消息并重新 `NIM_ADD`。

### 3.6 非中文系统上的菜单字形（重要）
在日文/韩文等非简体中文 Windows 上，默认菜单字体（如 `Yu Gothic UI`）不含「启」「栏」等简体专用字，GDI 会逐字回退到其他字体，导致同一条菜单文字字号/笔画不一致。

Win32 标准菜单**不支持指定字体**（没有 `SetMenuFont` 之类 API，`SetMenuInfo` 也不提供字体），因此采用**自绘菜单项**：

1. 所有菜单项用 `MF_OWNERDRAW` 创建，处理 `WM_MEASUREITEM` / `WM_DRAWITEM`。
2. 字体基准取 `SystemParametersInfo(SPI_GETNONCLIENTMETRICS).lfMenuFont`（保留系统菜单的字号/字重，Per-Monitor 进程下已按 DPI 缩放，如 175% 时高度为 -21），仅把字体名替换为简体中文字体：
   - `Microsoft YaHei UI` → `Microsoft YaHei` → `Microsoft JhengHei UI` → 系统默认
   - 用 `CreateFontIndirectW` + `GetTextFaceW` 回读实际字体名来判断字体是否真实存在（不存在则跳过，避免静默替换）。
   - 同时把 `lfCharSet` 设为 `DEFAULT_CHARSET`，避免继承日文 `SHIFTJIS_CHARSET` 后映射到日文字形。
3. 自绘项内容：背景（`COLOR_MENU` / `COLOR_HIGHLIGHT`）、文字（`DrawTextW` + `DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX`）、勾选（勾）与单选（圆点）标记、禁用态 `COLOR_GRAYTEXT`。
4. 尺寸由 `WM_MEASUREITEM` 用同一字体实测（`GetTextMetricsW` / `GetTextExtentPoint32W`），高度 = 字高 + 内边距，宽度 = 勾选列 + 文字宽 + 内边距，随字号自动缩放。
5. 注意：`MF_OWNERDRAW` **不能用于带子菜单的弹出项**，因此「图标配色」不做二级菜单，而是三项带前缀的单选项；菜单项 ID 仍走正常 `WM_COMMAND`。

> 实测（175% 缩放、日文系统）：系统菜单字体为 `Yu Gothic UI`；替换后实际使用 `Microsoft YaHei UI`，所有菜单文字字形覆盖完整、无逐字回退；连续打开/关闭菜单 20 次，GDI 对象 28→28、USER 对象 18→19（稳定）、进程句柄不变。

### 3.7 多语言（英 / 中 / 日）
- **语言检测**：`GetUserDefaultUILanguage()`（失败回退 `GetSystemDefaultUILanguage()`），取 `PRIMARYLANGID`：
  - `LANG_CHINESE` → 中文（简体文案）
  - `LANG_JAPANESE` → 日文
  - 其他全部 → 英文（默认/回退）
- **字符串表**：`UiStrings` 结构体（菜单 5 项 + tooltip 2 条），`g_ui_en` / `g_ui_zh` / `g_ui_ja` 三份静态表，启动时选一份赋给 `g_ui`。源码中的中文/日文文案用 `\xXXXX` 转义，避免源文件编码与编译器假设不一致。
- **字体随语言切换**（与 3.6 的自绘菜单配合）：
  - 中文 → `Microsoft YaHei UI` → `Microsoft YaHei` → `Microsoft JhengHei UI`
  - 日文 → `Yu Gothic UI` → `Meiryo UI` → `MS UI Gothic`
  - 英文 → 保留系统菜单字体（通常已是 `Segoe UI` / `Segoe UI Variable`）
- **增减语言**：在 `UiStrings` 加字段、三份表补条目、`detect_ui_language()` 加 `PRIMARYLANGID` 分支即可；缺失语言自动落到英文。
- 注意：zh-TW/zh-HK 目前也使用简体文案；若需要繁体，可按 `SUBLANGID` 再细分一份表。
- 测试钩子：以 `-DCAPSTRAY_TEST_LANG` 编译时支持环境变量 `CAPSTRAY_UI_LANG=en|zh|ja` 强制语言，便于不切换系统语言验证各语言菜单；正式构建不包含该分支。

> 实测：三语言菜单均可正常弹出（175% 下英文 194×147、中文 185×142、日文 185×147），字符串转义解码与源文案逐字一致，`GetGlyphIndicesW` 检查三语言用字在对应字体中缺失数为 0。

## 4. 编译方式（目标：Windows x64）

### 方式 A：macOS / Linux 交叉编译（推荐，直接产出 `.exe`）
安装 `mingw-w64` 后执行：
```bash
x86_64-w64-mingw32-windres res/app.rc -O coff -o app.res
x86_64-w64-mingw32-gcc -O2 -Os -s -Wall -Wextra -municode -DUNICODE -D_UNICODE \
  src/main.c app.res -o capstray-x64.exe \
  -mwindows -luser32 -lshell32 -lgdi32 -ladvapi32
```
> 注意：MinGW 下使用 `wWinMain` 入口时需要 `-municode`。

### 方式 B：Windows 本地 MSVC 编译
在 x64 Native Tools Command Prompt 中执行：
```cmd
rc /fo app.res res\app.rc
cl /O2 /Os /DUNICODE /D_UNICODE src\main.c app.res /Fe:capstray-x64.exe ^
  /link /SUBSYSTEM:WINDOWS user32.lib shell32.lib gdi32.lib advapi32.lib
```

### 资源编译注意（windres）
- `RT_MANIFEST` 在 `windres` 的某些头文件组合下可能未定义；为兼容可在 `.rc` 中用数值类型 `24`：
  ```rc
  1 24 "app.manifest"
  ```

## 5. 验证清单
- [ ] 双击运行无黑框，任务栏托盘出现清晰图标，无任何运行时弹窗（启动后立即可见）。
- [ ] 切换 Caps Lock，100ms 内在 ON/OFF 图标间准确切换。
- [ ] 左键点击图标无任何状态改变；悬停提示文案正确。
- [ ] 切换 Windows 深色 / 浅色任务栏主题，图标对比度正确且清晰可见。
- [ ] 175%/200% 等非整数缩放下，图标与右键菜单仍清晰（进程应为 Per-Monitor DPI aware）。
- [ ] 在日文/韩文等非简体中文系统上，菜单中的简体汉字字形统一（不出现逐字回退导致的粗细/大小不一）。
- [ ] 系统 UI 语言为英/中/日时，菜单与 tooltip 自动使用对应语言（其他语言回退英文）。
- [ ] 任务管理器重启 `explorer.exe` 后，托盘图标自动恢复。
- [ ] 在任务管理器观察 10 分钟：内存稳定且 GDI 句柄数不递增。
- [ ] 勾选/取消右键菜单「开机自启」，检查注册表 `HKCU\...\Run` 同步增删。
- [ ] 在“设置 -> 个性化 -> 任务栏 -> 其他系统托盘图标”中能找到并可控制显示（首次出现后可能需刷新/重启 explorer）。