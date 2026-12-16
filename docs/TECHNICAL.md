# 技术原理与逆向笔记

本文记录 `hoi4_imgui_loc.dll` 的实现原理、逆向得到的 `hoi4.exe` 内部地址与结构体布局、踩坑记录及限制。所有偏移均基于下列 `hoi4.exe` 实测，换版本必须重新分析。

- `hoi4.exe`：PE32+ x64，MSVC 14.42，56,556,664 字节
- SHA256：`1beb2a38fe2d747e5b7adb9b9648e350b0b851845dd228ffb87d2d2ac1b63a9f`
- ImageBase：`0x140000000`（文档中 RVA 均相对 ImageBase）
- 节表：`.text` VA `0x1000` / Raw `0x400`，`.rdata` VA `0x2789000`，`.data` VA `0x3103000`

## 1. 目标与总体思路

游戏的 `imgui` 调试界面（控制台输入 `imgui show all` 打开）使用静态链接进 `hoi4.exe` 的 Dear ImGui：

- 所有窗口标题、标签、按钮、提示文本都以英文硬编码字符串字面量形式存在于 exe 中；
- ImGui 默认字体仅 `ProggyClean`（ASCII 点阵字体），没有 CJK 字形，也没有提供本地化/字体配置入口；
- 因此无法通过外部配置文件或游戏 Mod 汉化，需要进程内 hook。

插件由同目录的 `version.dll` 代理加载器自动载入（该文件来自钢4性能插件模组，仅借用其 DLL 代理加载特性，见 `THIRD_PARTY_NOTICES.md`），随后：

1. 对 ImGui 的文本/控件入口打 inline hook（trampoline + detour）；
2. detour 中把传入的英文文本指针按 **FNV1a-32 哈希** 查内存哈希表（由 `hoi4_imgui_loc\*.yml` 解析而来），命中则把指针改为中文译文；
3. hook `ImFontAtlas::AddFontDefault`，在默认字体之前向图集添加中文字体，使其成为 `Fonts[0]`（ImGui 默认字体）。

## 2. 控制台命令与 ImGui 入口

`imgui` 控制台命令处理函数 RVA `0x2B3220`，命令字符串 RVA `0x27AE824`；子命令：

```text
imgui help             显示帮助
imgui on               启用 ImGui 调试 UI
imgui off              关闭
imgui show <窗口名>    显示指定窗口
imgui hide <窗口名>    隐藏
imgui show all         显示全部窗口
```

UI 注册表指针槽 RVA `0x33E3DD0`，计数 `0x33E3DDC`，条目 0x48 字节（name +0x00、callback +0x20）。窗口名包括 `supply`、`air`、`event_graph`、`raid_targets`、`raid_ai`、`ai_navy`、`member_status`、`ai_fi`、`faction_theaters` 等。

### ImGui 关键函数 RVA

| 名称 | RVA | 说明 |
|---|---:|---|
| `ImGui::TextV` | `0x225B7A0` | 文本绘制主入口 `TextV(fmt, va_list)` |
| `TextEx` 薄包装 | `0x225B790` | `ImGui::TextUnformatted` 类，rcx=text, rdx=text_end |
| 彩色文本包装 1 | `0x225B8A0` | 转调 `0x225C360`，rdx=fmt |
| 彩色文本包装 2 | `0x225B8D0` | rcx=label → `0x225B960` |
| 彩色文本包装 3 | `0x225B930` | 转调 `0x225C420`，rdx=fmt |
| `ImGui::Button` | `0x2250340` | thunk：`xor r8d,r8d; jmp 0x2250890`，rcx=label |
| `ImGui::Checkbox` | `0x2250B60` | rcx=label |
| `ImGui::Selectable` | `0x2258050` | rcx=label |
| `ImGui::CollapsingHeader` | `0x2251380` | rcx=label |
| `ImGui::Begin` | `0x2234B30` | rcx=窗口名 |
| `ImFontAtlas::AddFontDefault` | `0x225EDB0` | 创建默认 ProggyClean 字体 |
| `ImFontAtlas::AddFont` | `0x225EAF0` | 添加字体，参数 `(atlas, ImFontConfig*)` |
| `GImGui` | `0x3505F50` | 全局 `ImGuiContext*` 指针槽 |

hook 列表由 `tools/gen_hooks.py` 自动生成到 `src/hooks_gen.h`：

```python
TARGETS = [
    ('TEXTV',      0x225b7a0, ...),  # ImGui::TextV
    ('TEXT_RAW',   0x225b790, ...),  # TextEx 薄包装
    ('TEXT_C1',    0x225b8a0, ...),
    ('TEXT_C2',    0x225b930, ...),
    ('TEXT_LBL',   0x225b8d0, ...),
    ('BUTTON',     0x2250340, ...),
    ('CHECKBOX',   0x2250b60, ...),
    ('SELECTABLE', 0x2258050, ...),
    ('COLLAPSE',   0x2251380, ...),
    ('BEGIN',      0x2234b30, ...),
    ('FONTDEF',    0x225edb0, ...),
]
```

## 3. Inline Hook 实现（`hoi4_imgui_loc.c`）

### 3.1 序言搬运与重定位

1. `gen_hooks.py` 用 capstone 从函数入口反汇编，按“至少 5 字节且完整指令”原则搬运序言（如 `TextV` 搬运 11 字节）；
2. 记录序言中所有 RIP 相对内存操作数（`ModRM` 中 base=RIP）以及 `E8/E9 rel32` thunk 的相对位移；
3. 在目标函数附近 `VirtualAlloc` 一块可执行内存：
   - 前 `0x40` 字节放入口跳板：`FF 25 00 00 00 00 <detour 绝对地址>`；
   - 后面放 trampoline：搬运的原序言字节（逐条修正重定位后的 RIP 位移）+ `FF 25` 跳回 `目标函数 + 搬运长度`；
4. 把目标函数入口改为 `E9 rel32` + NOP 填充，`VirtualProtect` 改可写并 `FlushInstructionCache`；
5. detour 调用 `trampoline` 执行原函数逻辑，最后返回其返回值。

> 踩坑：`gen_hooks.py` 生成重定位时 `end_rva` 必须是**函数内绝对 RVA**（如 `0x225b7ab`），不能写相对入口偏移（如 `0xb`），否则 trampoline 中 RIP 相对指令算出错误地址，`imgui show all` 第一次调用 `TextV` 就崩溃。该问题已修复。

### 3.2 Detour 的文本替换

- `TextV(fmt, va_list)`：替换 rcx 指向的格式串指针；
- `TextUnformatted`（`TEXT_RAW`）：替换 rcx 指向文本，并将 `text_end`（rdx）清零避免旧指针长度截断；
- `TextColored` 等 3 个包装：替换对应参数寄存器里的格式串/label 指针；
- `Button` / `Checkbox` / `Selectable` / `CollapsingHeader` / `Begin`：替换 rcx 的 label/窗口名。

替换函数 `tr(const char* s)`：

- 不再限制指针必须位于 `hoi4.exe` 镜像内：部分界面文本（如 Characters 窗口表里的 `Advisor`、`Country leader`、`Converted`）是运行时拼出的堆/栈字符串，放开后同样能按内容哈希匹配；
- 计算 FNV1a-32 哈希查 4096 槽开放寻址哈希表；
- 若整串未命中且包含 `##`，则只对 `##` 前半部分查表，命中后拼回 `##ID` 后缀（ImGui 靠 label 文本生成控件 ID，翻译后可通过 `##ID` 避免 ID 冲突）。

## 4. 本地化 yml

插件启动时（`DllMain`）一次性扫描 `<插件目录>\hoi4_imgui_loc\*.yml`：

- 标准 HOI4 本地化文件格式：UTF-8 **带 BOM**、LF 换行、`l_simp_chinese:` 头；
- 每行 ` IMG_<8位十六进制 FNV1a-32>:0 "译文" # 注释`；
- key 是**英文原文 UTF-8 字节**的 FNV1a-32（偏移 basis 2166136261，prime 16777619）；
- 解析器支持 `\"`、`\n`、`\t` 转义；忽略 `#` 注释行和非 `IMG_` 行；
- 当前仓库自带 yml 共 778 条，已翻译 588 条可见文本；剩余多为内部 ID、字符串碎片或纯格式串。

`gen_yml.py` 可从硬编码字符串清单（每行 `RVA\t英文原文`）生成初始模板；重新运行会保留已有译文。

## 5. 中文字体注入（核心难点）

### 5.1 逆向得到的结构体布局（该版本 exe 实测）

`ImFontConfig` 共 **0x88 字节**：

| 偏移 | 字段 | 取值 |
|---:|---|---|
| +0x00 | `FontData` | 字体文件内存指针 |
| +0x08 | `FontDataSize` | 文件大小（int） |
| +0x0C | `FontDataOwnedByAtlas` | 0（AddFont 会自行 malloc 并复制数据） |
| +0x10 | `FontNo` | TTC 字体序号（msyh.ttc 用 0） |
| +0x14 | `SizePixels` | 字号（默认 18.0f） |
| +0x18 / +0x1C | `OversampleH/V` | 1 / 1 |
| +0x20 | `PixelSnapH` | 1 |
| +0x38 | `GlyphRanges` | `uint16_t[]` 区间表，0 结束 |
| +0x40 | `GlyphMinAdvanceX` | 0.0f |
| +0x44 | `GlyphMaxAdvanceX` | FLT_MAX |
| +0x48 | `MergeMode` | 0（独立字体） |
| +0x4C | `FontBuilderFlags` | 0 |
| +0x50 | `RasterizerMultiply` | 1.0f |
| +0x54 | `EllipsisChar` | 0xFFFF |
| +0x80 | （内部）`SrcFont` 指针 | AddFont 自行填写 |

`ImFontAtlas` 相关偏移：

- `+0x40`：`Fonts` 向量（count/cap/ptr 在 +0x40/+0x44/+0x48，元素 `ImFont*`）；
- `+0x60`：`ConfigData` 向量（count/cap/ptr 在 +0x60/+0x64/+0x68，元素大小 0x88）。

`AddFont(atlas, cfg)` 行为：`MergeMode==0` 时分配 `ImFont` 并 push 到 `Fonts`，复制 cfg 到 `ConfigData`，若 `FontDataOwnedByAtlas==0` 则复制字体数据；返回指向新建 `ImFont` 的指针。

### 5.2 为什么必须做 `Fonts[0]`

ImGui 在 `io.FontDefault` 为空时始终使用 `Fonts[0]`。第一版实现先调用原 `AddFontDefault()` 再 `AddFont()`，中文字体被追加为 `Fonts[1]`，普通 `ImGui::Text` 仍用 `Fonts[0]` 的 ProggyClean → 没有 CJK 字形，所有中文渲染成 `?`。

正确做法是在 `det_fontdef` 中**先**用 `AddFont` 添加中文字体，**再**调用原 `AddFontDefault()`：

- 中文字体成为 `Fonts[0]`（默认字体），所有未显式 `PushFont` 的文本都用它渲染（ASCII 也由微软雅黑渲染，界面统一）；
- 原 `AddFontDefault()` 把 ProggyClean 追加为 `Fonts[1]`，作为其他代码显式选择的备用字体。

### 5.3 多图集问题

日志实测游戏启动期间 `AddFontDefault` 被调用两次：

```text
AddFontDefault(pre) atlas=0000021E46CFFB80, add_custom_font -> ... (fonts 0->1, first=...) OK
AddFontDefault(done) atlas=0000021E46CFFB80 fonts=2 first=......
AddFontDefault(done) atlas=0000021E47177780 fonts=1 first=......
```

即游戏创建了**第二个全新的 `ImFontAtlas`**，第一版仅靠全局 `g_font_added` 只给第一个图集注入了中文字体，实际显示 UI 的第二个图集里仍只有 ProggyClean → 中文又全变 `?`。修复：用 `g_atlases[16]` 记录已注入过的 atlas 指针，每次 `AddFontDefault` 进来时若 atlas 未见过，就先注入中文字体；因此每个图集都会得到 `Fonts[0]=中文字体, Fonts[1]=ProggyClean`。

### 5.4 字形范围与字体选择

`full_cjk=1` 时 `GlyphRanges` 包含：

```text
0x0020-0x007E, 0x00A0-0x00FF, 0x2000-0x206F, 0x2190-0x21FF,
0x2200-0x22FF, 0x25A0-0x25FF, 0x3000-0x303F, 0x4E00-0x9FFF, 0xFF00-0xFFEF
```

字体查找优先级：ini `font_path` → 插件目录 `font.ttf/ttc/otf` → 系统 `msyh.ttc` / `msyh.ttf` / `simhei.ttf` / `Deng.ttf` / `simsun.ttc`。字体文件一次性读入内存后交给 `AddFont` 复制。

## 6. 编译

```bash
pip install ziglang
zig cc -target x86_64-windows-gnu -shared -O2 -o hoi4_imgui_loc.dll src/hoi4_imgui_loc.c
```

- C 源码为纯 C（`WIN32_LEAN_AND_MEAN` + `<windows.h>`），无第三方运行时依赖；
- `src/hooks_gen.h` 为生成文件，已包含序言字节与重定位表。

## 7. 诊断日志

`plugins\hoi4_imgui_loc.log`（每次启动覆盖）示例：

```text
hoi4_imgui_loc start: base=0x7ff6eea70000 size=0x38a9000
files: loc_entries=778 font=C:\Windows\Fonts\msyh.ttc size=19704352 font_size=18.0 font_index=0 full_cjk=1
hook TEXTV      rva=0x225b7a0 -> OK
...
hook FONTDEF    rva=0x225edb0 -> OK
init done
AddFontDefault(pre) atlas=... add_custom_font -> ... (fonts 0->1, first=...) OK
AddFontDefault(done) atlas=... fonts=2 first=...
```

排查要点：

- 任一 hook `FAIL`：exe 版本/RVA 不匹配；
- `font=(none)`：字体文件未找到或格式校验失败；
- `AddFontDefault(pre) ... FAIL`：字体结构/内存问题；
- 若个别文本仍是英文：可能未被上述 hook 覆盖（其他控件或格式化参数），可继续补 hook。

## 8. 已知限制

- RVA/结构体偏移与 `hoi4.exe` 版本强绑定（校验和见 README），换版本需重新逆向并生成 `hooks_gen.h`；
- 未覆盖全部 ImGui 控件文本路径（如 `ImGui::Text("%s", dynamic_str)` 的参数、Combo 内部项等），少量遗漏仍可能英文；
- 翻译后控件 ID 会变化，译文冲突时用 `##ID` 后缀区分；
- `full_cjk=1` 字体图集约 2.1 万汉字，首次启动/显存开销略高。
