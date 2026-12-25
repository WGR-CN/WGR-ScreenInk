# RinUI 技术调研报告 —— WGR-ScreenInk Phase 6 UI Modernization

> 调研对象：RinUI（github.com/RinLit-233-shiroko/Rin-UI，v0.5.0，2026-11-03，MIT）
> 调研方式：vendor/rinui-wheel 全量源码静态分析（QML import 逐文件统计）+ 原型实测（rinui_page.qml 动态加载）
> 结论先行：**不直接采用 RinUI 组件库；借鉴其架构手法自研 WGR 设计令牌与组件**（原型已按此路线实现并通过渲染验证）

---

## 1. RinUI 概况（源码验证）

| 维度 | 事实 |
|---|---|
| 定位 | Qt Quick / QML 的 Fluent Design-like 组件库（接近 Windows 11 视觉复刻） |
| 许可 | **MIT**（商用/修改/再分发合规，需保留版权声明） |
| 构成 | 177 个 QML 文件 + 18 个 Python 文件（Python 仅启动器与系统集成） |
| 版本 | v0.5.0（vendor/rinui-wheel/rinui-0.5.0.dist-info） |
| 本地参考 | toolchain/ui-prototype/vendor/rinui-wheel/（完整解包，供组件级对照） |

## 2. 真实依赖（逐文件 import 统计）

QML 侧 import 全部为 Qt 官方模块：

| 模块 | 文件数 | 本地 Qt 6.8.3（aqtinstall）可用性 |
|---|---|---|
| QtQuick | 102 | ✅ |
| QtQuick.Layouts | 44 | ✅ |
| QtQuick.Controls（Basic 风格） | 41 | ✅ |
| QtQuick.Controls | 38 | ✅ |
| **Qt5Compat.GraphicalEffects** | **17 文件** | ❌ **未随 aqt 安装，实测加载失败** |
| QtQuick.Window | 7 | ✅ |
| QtQuick.Effects（MultiEffect） | 7 | ✅ |
| QtQuick.Templates / Shapes / QtQml | 4 | ✅ |

**Qt5Compat 关键结论（静态分析 + 原型双重验证）**：
- 核心 AcrylicBrush.qml（429 行）虽 import Qt5Compat，但**模糊效果全部由 MultiEffect（QtQuick.Effects）实现**，Qt5Compat import 在该文件内未实例化效果（残留代码）
- Qt5Compat 真实用途：其余文件中的 **OpacityMask（圆角裁剪）** 与 1 处 DropShadow
- **原型实测**：`rinui_page.qml` 动态加载 RinUI Button → `module "Qt5Compat.GraphicalEffects" is not installed` → 整页加载失败（对照页已做 Loader 优雅降级）
- 直接采用 RinUI 必须先 `aqt install-qt windows desktop 6.8.3 win64_mingw -m qt5compat`（**增量补装，非工具链升级**）
- **自研路线（本项目选择）零 Qt5Compat 依赖**：GlassPanel 用内联方案替代 OpacityMask/DropShadow

Python 侧仅 3 件事（QML 层可脱离 Python 运行）：
1. `engine.addImportPath(RINUI_PATH)` —— 注册 QML 模块路径
2. `setContextProperty("ThemeManager")` —— 主题持久化 / 系统主题跟随
3. `core/windows/winapi.py` —— DWM Mica / Acrylic / Tabbed backdrop

**优雅降级验证**：RinUI/themes/theme.qml（pragma Singleton）内 `if (typeof ThemeManager === "undefined")` 回落默认主题——纯 C++ 工程不提供 ThemeManager 也能渲染。

## 3. AcrylicBrush 材质管线（借鉴价值）

`RinUI/components/Styles/AcrylicBrush.qml`（429 行）：
```
sourceItem → ShaderEffectSource（live 16ms 节流 + 视口裁剪）
  → downsample 0.5 → MultiEffect blur（柔化）→ MultiEffect blur（残响）
  → tint 层（tintOpacity + tintLuminosityOpacity）→ noise.png（opacity 0.02）
  → fallbackColor 降级（GPU 不可用）
```
**已融入自研 WgrGlassPanel**：downsample 0.5、双级 blur、tint、程序化噪点 Canvas、live 开关、批注态冻结采样（效率红线）、GPU 不可用降级。

## 4. 直接采用 RinUI vs 借鉴自研

| 维度 | 直接采用 RinUI | 借鉴自研（本项目路线） |
|---|---|---|
| 视觉独立性 | ❌ Fluent-like，接近 Win11 复刻，**违反「不复制 Win11」红线** | ✅ WGR 独立设计令牌（玻璃青/独立圆角/独立动效） |
| Qt5Compat | ❌ 需增量补装或改写 17 文件 | ✅ 零依赖 |
| Python 运行时 | ⚠️ 官方启动器 Python；C++ 集成需自建 ThemeManager 等价物 | ✅ 纯 C++（WgrBridge） |
| 迁移成本 | 组件现成但需大改去 Fluent 化（改完≈重写） | 原型 12 组件从零写但完全受控（已完成并渲染验证） |
| 维护 | 上游 v0.5.0 活跃期，迭代不可控 | 全部自有 |
| 品牌辨识 | 低（与系统 UI 混淆） | 高（墨色玻璃 + 玻璃青焦点色） |

**决策**：借鉴自研。RinUI 的价值在「工程手法」（材质管线/主题模式），不在其视觉成品；原型 12 组件成本可控；避开 Qt5Compat 与 Python 两个依赖面。

## 5. 两种集成架构（原型双入口实测）

原型同时实现两种架构（proto_quickwindow.exe / proto_quickwidget.exe），**不预设孰优**：

### A. 独立 QQuickWindow（无边框透明顶层窗口）
- 优点：GPU RHI 直渲（MultiEffect 全速）；透明窗口原生支持；笔迹层零改动（P0–P4 raster 管线不动）；窗口级玻璃可接 DWM backdrop（衔接 Phase 2 GlassBackdropWindow 经验）
- 缺点：多窗口 Z 序/贴边/失焦自管理；跨窗口焦点链（放映 Esc 补发敏感点需回归）
- 原型实测：`main_quickwindow.cpp` 已含 DWM systembackdrop 实验分支（DwmSetWindowAttribute，MinGW 常量缺失手动 #define）

### B. QQuickWidget 嵌入（Widgets 宿主内嵌 QML）
- 优点：与现有 Widgets 布局无缝；单窗口生命周期简单；**GPU 帧读回可用 `grabFramebuffer()`**（离屏截图路径的事实标准）
- 缺点：每实例一个渲染目标，多层嵌套成本高；QML 内部模糊无法覆盖窗口外背景（窗口级玻璃仍需 DWM）；Widgets↔QML 事件翻译层
- 原型实测：`main_quickwidget.cpp` 展示 Widgets 按钮行驱动 QML（C++→QML 属性推送 + QML→C++ 槽调用）双世界共存

**离屏截图管道结论（重要工程发现）**：
- `QQuickWindow::grabWindow()` 在 RHI 后端**强制走软件栅格化**，ShaderEffect/MultiEffect 全部静默失效——不能用做玻璃截图
- `QT_QPA_PLATFORM=offscreen` 平台下 **MultiEffect 渲染整节点失效**（连 tint 之外的模糊层都空）
- **正确路径：QQuickWidget（WA_DontShowOnScreen 隐藏宿主）+ `grabFramebuffer()`**——完整 GPU 管线读回，零弹窗
- `QQuickRenderControl` 在 Qt 6.8.3 无公开帧读回 API（grabFramebuffer 仅 QQuickWidget 有）

## 6. WgrGlassPanel 渲染陷阱（调试实录，正式迁移必读）

原型调试过程中确认的三个 Qt 6.8.3 陷阱（全部以像素级验证）：

1. **mapToItem() 绑定陷阱**：`readonly property point p: root.mapToItem(t, 0, 0)` —— mapToItem 是 JS 调用，**QML 绑定不跟踪其结果**，初值在布局前求值后永不刷新 → snapshot 永久采样错位区域（均匀色），玻璃"看起来无模糊"。**修复**：绑定内引用被跟踪的几何代理属性（`_geoX: root.x`）强制重求值；且 `mapToItem(item, 0, 0)` 的参数是**调用者局部坐标**（原点即传 0,0），不可传场景坐标。
2. **ShaderEffectSource sourceItem null→Item**：跨组件属性链（backdropSource: demoSlideBody）使 snapshot 初建时 sourceItem 为 null、随后变非 null，纹理可能不重建。**修复**：onBackdropSourceChanged 命令式赋值。
3. **薄面板 autoPadding**：blur 半径（~30px）接近面板高度（56px pill）时 autoPadding 计算可能异常，显式 `autoPaddingEnabled: false` 并以 tint/outline 软化边缘。

**像素级验证标准**（已建立，回归可复用）：玻璃下强色块边缘在玻璃内的梯度应跨越 ≥30px（blur 30px 半径）；软件栅格化/失效路径下梯度仅 1–5px。

## 7. 风险清单

| 风险 | 等级 | 缓解 |
|---|---|---|
| 玻璃模糊 GPU 成本（低端核显） | 中 | downsample 0.5 + 批注态冻结采样 + ui/glass=off 降级链（Phase 3 配置点） |
| offscreen/软件渲染环境玻璃失效 | 低（截图环境特有） | 正式运行用 RHI 直渲；截图走 grabFramebuffer 管道 |
| 透明窗口 + DPI 缩放 | 中 | QML 逻辑坐标天然 DPI 无关；窗口定位用 devicePixelRatio 换算（Phase 3 坐标修复同源经验） |
| 多显示器跨屏 | 中 | QQuickWindow.setScreen 显式绑定；贴边逻辑按当前屏重算 |
| raster/RHI 双路径显存 | 低 | 两窗口独立 surface，预估增量 <100MB；生产后实测 |
| QML↔C++ 状态同步遗漏 | 中 | WgrBridge 为单一事实源（Q_PROPERTY/signal/invokable 全链路已演示） |
| 键盘焦点（放映 Esc 补发） | 中 | 迁移期焦点策略逐项回归（Phase 5 全量覆盖） |
| Qt 6.8.3 工具链 | 无 | 自研路线只用现有模块，**不升级不替换 Qt**（用户红线） |

## 8. 推荐迁移路径（正式实施分期）

1. **M1（组件库）**：原型 12 组件正式化 → `src/ui-qml/`；WgrBridge 接真 Overlay/Action/翻页桶（只读笔迹元数据，不暴露缓存结构）
2. **M2（工具栏灰度）**：新工具栏（QQuickWindow）与旧 QSS 工具栏并存，`ui/modern=true|false` 配置；触控/焦点全量回归
3. **M3（浮层迁移）**：菜单/颜色/笔刷面板迁 QML；设置中心最后迁（体量最大）
4. **M4（清理）**：移除旧 QSS 工具栏路径（保留 glass=off 硬降级）

每期独立 commit、独立回退点，不动 P0–P4 渲染管线。**不执行 Phase 5，不进行正式 UI 迁移**（Phase 6 范围边界）。

## 9. 原型产物清单（全部渲染验证）

- `qml/WgrTheme.qml` —— 设计令牌 singleton（玻璃青 #0E9C94/#2DD4C8、圆角 8/14/18/pill、4px 网格、动效 80/120/200ms）
- `qml/WgrGlassPanel.qml` —— 真实模糊玻璃（snapshot→MultiEffect→tint→噪点→outline，含三大陷阱修复）
- `qml/WgrToolbar.qml` —— pill 工具栏（画笔/荧光笔/箭头/橡皮/撤销/重做/清屏/颜色/笔刷/菜单）
- `qml/WgrMenu.qml` —— 主菜单（快捷键右对齐、危险项红色）
- `qml/WgrColorPicker.qml` —— 色板 + 最近使用 + 透明度滑条
- `qml/WgrBrushPanel.qml` / `WgrSlider.qml` —— 笔刷面板（宽度/模式切换）
- `qml/WgrSettings.qml` —— 设置中心（分类栏 + 分组卡片 + 版本条）
- `qml/WgrIcon.qml` / `WgrToolButton.qml` / `WgrSwitch.qml` —— 基础控件
- `qml/rinui_demo.qml` —— RinUI 对照页壳（Loader 降级 + 依赖缺失说明）；`rinui_page.qml` —— 原生 RinUI 加载页
- `qml/minimal_blur.qml` —— 渲染诊断最小复现（五框二分实验，保留作回归工具）
- `cpp/main_quickwindow.cpp` —— 集成架构 A + DWM 实验
- `cpp/main_quickwidget.cpp` —— 集成架构 B + 离屏 GPU 截图（--shot）
- `cpp/WgrBridge.h/.cpp` —— QML↔C++ 接口形状（Q_PROPERTY/槽/信号 + 页码推送定时器）
- `build_prototype.ps1` / `capture_shots.ps1` —— 独立构建/截图（零桌面交互）
- `shots/` —— 11 张截图（5 场景 × 双主题 + RinUI 对照页，GPU blur 版）
- `DESIGN.md` —— WGR 独立设计语言规范 v0.9
