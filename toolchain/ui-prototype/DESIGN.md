# WGR-ScreenInk 独立设计语言规范（WGR IDL v0.9 · Phase 6 原型基线）

> Writing Glass Realtime 的自有视觉体系。
> 气质：Apple 的精致 × Fluent 的现代 × WGR 的批注工具身份。
> 原则：不复制 macOS / Windows 11；玻璃必须真实模糊合成；动画服务交互效率。

---

## 1. 设计原则

1. **批注优先**：一切 UI 不遮挡用户笔迹；工具栏贴边药丸化，菜单即用即散。
2. **轻盈**：面板层级 ≤ 2 层，投影柔和克制，玻璃只在顶层容器使用。
3. **精致**：1.6px 统一描边图标、8px 基准网格、逐帧一致的圆角与内边距。
4. **专业**：无花哨渐变堆砌；玻璃 + 中性色 + 单一强调色。
5. **独立**：不照抄 macOS 蓝或 Fluent 蓝；强调色用 WGR 专属"玻璃青"。

## 2. 色彩系统

强调色锚点：`#FF3B30`（现有批注默认笔色，品牌血统）仅出现在危险/清除语义；
UI 强调色为独立的 **Glass Teal（玻璃青）**，与 macOS `#0A84FF`、Fluent `#0078D4` 世代区别明显。

### 2.1 浅色主题（Light）

| Token | 值 | 用途 |
|---|---|---|
| `bg` | `#F4F6F8` | 设置中心等不透明面板底 |
| `surface` | `#FFFFFF` | 卡片、输入框 |
| `glassTint` | `rgba(255,255,255,0.66)` | 玻璃面板染色 |
| `text` | `#1A1D21` | 主文字 |
| `textDim` | `#5C6470` | 次级文字 |
| `stroke` | `#E3E7EB` | 分隔线/描边 |
| `accent` | `#0E9C94` | 玻璃青（选中/激活） |
| `accentSoft` | `rgba(14,156,148,0.14)` | 选中底 |
| `danger` | `#E5484D` | 清屏等破坏性操作 |
| `hoverLayer` | `rgba(26,29,33,0.06)` | 悬停叠加 |

### 2.2 深色主题（Dark）

| Token | 值 | 用途 |
|---|---|---|
| `bg` | `#121417` | 不透明面板底 |
| `surface` | `#1B1F24` | 卡片、输入框 |
| `glassTint` | `rgba(24,28,33,0.70)` | 玻璃面板染色 |
| `text` | `#E9EDF1` | 主文字 |
| `textDim` | `#8B95A1` | 次级文字 |
| `stroke` | `#2A3138` | 分隔线/描边 |
| `accent` | `#2DD4C8` | 玻璃青（暗色提亮） |
| `accentSoft` | `rgba(45,212,200,0.16)` | 选中底 |
| `danger` | `#FF6369` | 破坏性操作 |
| `hoverLayer` | `rgba(233,237,241,0.08)` | 悬停叠加 |

### 2.3 批注色板（功能性色，两主题共用）

红 `#FF3B30` · 橙 `#FF9F0A` · 蓝 `#0A84FF` · 绿 `#30D158` · 紫 `#BF5AF2` · 墨黑 `#1A1D21`

## 3. 字体

- 族：`"Segoe UI Variable Display", "Segoe UI", "Microsoft YaHei UI"`（中文回退微软雅黑）
- 字阶：Display 28/semibold · Title 20/semibold · Body 14/regular · Caption 12/regular · IconGlyph 18
- 数字（页码/数值）用 tabular-nums 语义（QML 中 `font.preferMonospace` 不可用，等宽由 bridge 提供 UI 等宽族 `Consolas`）

## 4. 间距与圆角

- 间距基数 4px：`xs=4 sm=8 md=12 lg=16 xl=24 xxl=32`
- 圆角：`control=8` `panel=14` `glass=18` `pill=999`（工具栏容器）
- 玻璃面板内边距统一 `md=12`；图标按钮触摸目标 40×40（触屏优先）

## 5. 阴影（仅 2 层，柔和）

| 层级 | 阴影 |
|---|---|
| 悬浮面板 | `0 8 24 rgba(0,0,0,0.14)` + `0 2 8 rgba(0,0,0,0.10)` |
| 常驻工具栏 | `0 4 16 rgba(0,0,0,0.12)` |
| 深色主题 | 统一乘 1.4 不透明度 |

## 6. 图标体系（自绘，非 Fluent/macOS 复制品）

- 24×24 网格、1.6px 描边、圆帽圆角、无填充；激活态描边 2.2px + accent 色。
- 一律 `Canvas`/`Shape` 内嵌矢量路径，随主题变色，无外部资产依赖。
- 基线集：画笔 / 荧光笔 / 橡皮 / 箭头 / 撤销 / 重做 / 清屏 / 色板 / 设置 / 溢出点。

## 7. 动画（服从批注效率）

| 场景 | 时长 | 曲线 |
|---|---|---|
| 悬停层淡入 | 120ms | OutCubic |
| 按压反馈 | 80ms | OutQuad |
| 面板出现/消失 | 200ms | OutCubic + 8px 位移 |
| 玻璃染色/主题切换 | 300ms | OutCubic |
| 选中指示条滑动 | 180ms | OutBack(0.8) |

铁律：**书写路径（Overlay 笔迹、翻页）零动画**；以上动画仅作用于 UI 面板自身。

## 8. 玻璃材质（真实模糊，禁用 QSS 半透明冒充）

- **实现路径 A（原型采用）**：`ShaderEffectSource` 抓取背景层 → `MultiEffect{blur=60, blurMax=48, downsample=0.5}` → 玻璃染色层（tint）→ 噪点纹理层（noise 2%）→ 圆角裁剪。
- **实现路径 B（系统级，生产候选）**：Windows 11 `DWM_SYSTEMBACKDROP_TYPE`（Mica/Acrylic）或 `SetWindowCompositionAttribute(ACCENT_ENABLE_ACRYLICBLURBEHIND)`——由 C++ 窗口层启用，QML 仅铺 tint；Win10 降级为路径 A。
- 深浅主题玻璃 tint/噪点参数分离（见 §2）。
- 帧率纪律：玻璃面板**静止时冻结 source 更新**（live=false），展开/移动才恢复实时模糊。

## 9. 组件规格摘要

- **工具栏（常驻）**：药丸玻璃条 H=56，图标按钮 40×40，当前工具左侧竖条指示器滑动切换；收起后 8px 内缩 + 半透明。
- **主菜单**：从工具栏溢出点弹出，W=240，条目 H=40，右端快捷键 Caption 色；出现动画 200ms 上浮 8px。
- **颜色选择器**：8 色批注色板（40×40 圆点，选中外环 2px accent）+ 亮度/透明度滑条 + "最近使用"行。
- **笔刷面板**：宽度 1–60 滑条（实时笔迹预览线）+ 不透明度滑条 + 三态笔刷切换（笔/荧光笔/箭头）。
- **设置中心**：左侧 200px 导航（玻璃、浅浅色微差）+ 右侧分组卡片；条目 H=44，含开关（39×24 药丸开关）。

## 10. 与 RinUI 的关系

RinUI（MIT）作为 **Fluent 风格参考实现与工程加速候选**引入评估（AcrylicBrush 真实模糊、Theme 单例、窗口壳）；
但 WGR 原型界面本身使用 §1-§9 的独立设计语言实现，不整体套用 Fluent 视觉。
