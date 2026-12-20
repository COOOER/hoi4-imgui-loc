# 技术原理与逆向笔记

本文记录 `hoi4_imgui_loc.dll` 的实现原理、逆向得到的 `hoi4.exe` 内部地址与结构体布局、踩坑记录及限制。所有偏移均基于下列 `hoi4.exe` 实测，换版本必须重新分析。

- `hoi4.exe`：PE32+ x64，MSVC 14.42，56,600,184 字节
- SHA256：`d4584fdaf6593ca08696715c8fb773a87bde28727c92b6b7f796c9b01aab16fe`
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

> 说明：本节中的 `imgui` 控制台命令处理函数、UI 注册表槽与窗口名列表来自早期版本逆向记录，仅供了解入口原理，插件实际未读取这些地址，换版后未逐一重定位；下方 ImGui 函数表与 `AddFont` 已按当前 `hoi4.exe` 重新定位并实测。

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
| `ImGui::TextV` | `0x2261FC0` | 文本绘制主入口 `TextV(fmt, va_list)` |
| `ImGui::TextEx`（最终入口） | `0x2261B70` | `TextV` 格式化后与 `TextUnformatted` 共用的最终文本入口 |
| `TextEx` 薄包装 | `0x2261FB0` | `ImGui::TextUnformatted` 类，rcx=text, rdx=text_end；`jmp 0x2261B70` |
| `ImGui::TextWrapped` | `0x2256950` | rcx=fmt, ...；内部直接绘制，不经过 `TextEx`/`TextV`，覆盖 `%s: asked %d, unmet %d, present %d` 等包裹文本 |
| `ImGui::BeginCombo` | `0x22555A0` | rcx=label, rdx=preview, r8d=flags；组合框标签（如 `Mission`）由此绘制 |
| `ImGui::InputText` | `0x2259F00` | label 在 rcx；6 参数（含回调/用户数据） |
| `ImGui::RadioButton` | `0x225D990` | rcx=label, rdx=active |
| `ImGui::BeginTabItem` | `0x2256780` | rcx=label, rdx=p_open, r8d=flags |
| 树节点可变参数包装 1 | `0x22620C0` | rcx=str_id, rdx=fmt → `0x2262B80` 格式化后进入 `TreeNodeBehavior` |
| `ImGui::TreeNode(label)` 包装 | `0x22620F0` | rcx=label → 取 ID 后跳 `0x2262180`（flags=0） |
| 树节点可变参数包装 2 | `0x2262150` | 同上，转调 `0x2262C40` |
| `ImGui::TreeNodeBehavior`（树节点最终入口） | `0x2262180` | rcx=id, edx=flags, r8=label, r9=label_end；`TreeNode`/`TreeNodeEx`/`CollapsingHeader` 共用 |
| `ImGui::Button` | `0x2256B60` | thunk：`xor r8d,r8d; jmp 0x22570B0`，rcx=label |
| `ImGui::Checkbox` | `0x2257380` | rcx=label |
| `ImGui::Selectable` | `0x225E870` | rcx=label |
| `ImGui::CollapsingHeader` | `0x2257BA0` | rcx=label |
| `ImGui::Begin` | `0x223B300` | rcx=窗口名 |
| `ImFontAtlas::AddFontDefault` | `0x22655D0` | 创建默认 ProggyClean 字体 |
| `ImFontAtlas::AddFont` | `0x2265310` | 添加字体，参数 `(atlas, ImFontConfig*)` |
| `GImGui` | `0x3510480` | 全局 `ImGuiContext*` 指针槽（TEXTV/控件入口读取） |

> 1.20.2.1/develop（56,600,184 字节）相对上一版：除 `ImGui::Begin` 平移 `+0x67D0` 外，其余 ImGui 文本/控件函数与 `AddFont`/`AddFontDefault` 均平移 `+0x6820`。

hook 列表由 `tools/gen_hooks.py` 自动生成到 `src/hooks_gen.h`：

```python
TARGETS = [
    ('TEXTV',      0x2261fc0, ...),  # ImGui::TextV
    ('TEXTWRAP',   0x2256950, ...),  # ImGui::TextWrapped(fmt, ...)
    ('BEGINCOMBO', 0x22555a0, ...),  # ImGui::BeginCombo(label, preview, flags)
    ('TEXT_RAW',   0x2261fb0, ...),  # TextEx 薄包装
    ('TEXT_EX',    0x2261b70, ...),  # TextEx 最终入口
    ('INPUTTEXT',  0x2259f00, ...),  # ImGui::InputText（6 参数）
    ('RADIOBUTTON',0x225d990, ...),  # ImGui::RadioButton
    ('TABITEM',    0x2256780, ...),  # ImGui::BeginTabItem
    ('TEXT_C1',    0x22620c0, ...),
    ('TEXT_C2',    0x2262150, ...),
    ('TEXT_LBL',   0x22620f0, ...),
    ('BUTTON',     0x2256b60, ...),
    ('CHECKBOX',   0x2257380, ...),
    ('SELECTABLE', 0x225e870, ...),
    ('COLLAPSE',   0x2257ba0, ...),
    ('TREENODE',   0x2262180, ...),  # TreeNodeBehavior(id, flags, label, label_end)
    ('BEGIN',      0x223b300, ...),
    ('FONTDEF',    0x22655d0, ...),
]
```

## 3. Inline Hook 实现（`hoi4_imgui_loc.c`）

### 3.1 序言搬运与重定位

1. `gen_hooks.py` 用 capstone 从函数入口反汇编，按“至少 5 字节且完整指令”原则搬运序言（如 `TextV` 搬运 11 字节）；
2. 记录序言中所有 RIP 相对内存操作数（`ModRM` 中 base=RIP）以及 `E8/E9 rel32` thunk 的相对位移；
3. 在目标函数附近 `VirtualAlloc` 一块可执行内存：
   - 前 `0x40` 字节放入口跳板：`FF 25 00 00 00 00 <detour 绝对地址>`；
   - 后面放 trampoline：搬运的原序言字节（逐条修正重定位后的 RIP 位移）+ `FF 25` 跳回 `目标函数 + 搬运长度`；
4. 写入前先用 `memcmp` 校验目标函数入口字节与生成的序言 `code` 完全一致；不一致直接返回失败并在日志打印 `FAIL`，避免换版本后旧 RVA 落到指令中间却误报 `OK`；
5. 把目标函数入口改为 `E9 rel32` + NOP 填充，`VirtualProtect` 改可写并 `FlushInstructionCache`；
6. detour 调用 `trampoline` 执行原函数逻辑，最后返回其返回值。

> 踩坑：`gen_hooks.py` 生成重定位时 `end_rva` 必须是**函数内绝对 RVA**（如 `0x2261fcb`），不能写相对入口偏移（如 `0xb`），否则 trampoline 中 RIP 相对指令算出错误地址，`imgui show all` 第一次调用 `TextV` 就崩溃。该问题已修复。

### 3.2 Detour 的文本替换

- `TextV(fmt, va_list)`：替换 rcx 指向的格式串指针；
- `TextWrapped`（`TEXTWRAP`，`0x2256950`）：在入口翻译 rcx 的格式串模板，覆盖不经过 `TextEx`/`TextV` 的包裹文本；
- `BeginCombo`（`BEGINCOMBO`，`0x22555a0`）：替换 rcx 的标签，覆盖组合框标签（如 `Mission` → `任务`）；
- `TextEx` 最终入口（`TEXT_EX`）：拦截格式化后的整串文本（`rcx=text, rdx=text_end`，按 `rdx-rcx` 切片避免越界），动态 `%s` 参数拼接后的字符串在这里统一翻译；翻译改变指针时把 `text_end` 清零，交给原函数重新计算长度；
- `InputText`（`INPUTTEXT`）：用 6 参数 detour 完整转发栈上第 5/6 参数，替换 rcx 的 label；
- `RadioButton` / `BeginTabItem`：替换 rcx 的 label；
- `TextUnformatted`（`TEXT_RAW`）：替换 rcx 指向文本，并将 `text_end`（rdx）清零避免旧指针长度截断；
- 树节点相关包装（`TEXT_C1`/`TEXT_C2`/`TEXT_LBL`）：替换对应参数寄存器里的格式串/label 指针；
- `TreeNodeBehavior`（`TREENODE`，`0x2262180`）：所有 `TreeNode` / `TreeNodeEx` / `CollapsingHeader` 绘制树节点标签的最终公共入口，参数为 `rcx=id, edx=flags, r8=label, r9=label_end`。ID 在进入该函数前已算好，detour 只替换 r8 的显示文本并把 r9 清零（翻译后重新按 NUL 求长度），因此不会改变 ImGui 折叠/选中状态 ID，也能覆盖 AI 定位、AI 战略根列表、战区模板分组等整列此前漏翻的树形列表；
- `Button` / `Checkbox` / `Selectable` / `CollapsingHeader` / `Begin`：替换 rcx 的 label/窗口名。

替换函数 `tr()` / `tr_n()` 委托给 `src/loc_engine.c` 的 `loc_tr()` / `loc_tr_n()`：

1. **整串精确查表**：先查 `hoi4_imgui_loc.yml`（FNV1a-32 哈希表 4096 槽），再查 `hoi4_imgui_dynamic.yml`（160 条显式键值），最后查游戏本地化词典（原版约 13.2 万键 + 启动器 `dlc_load.json` 的 `enabled_mods` 所列模组的 `simp_chinese` 键；`only_enabled_mods=0` 时扫描全部已安装模组）；若含 `##` 则拆出前缀查表并拼回后缀；
2. **动态规则**：
   - 国家 TAG + 编号：`ENG (2)` → `不列颠 (2)`（查原版 `ENG:`）；
   - AI 战略折叠项：`antagonize: 40` → `对抗：40`；
   - 战区模板地区行：`western_europe - 11 个地区` → `西欧 - 11 个地区`；
   - `Detectable targets (29)`、`War (engaged > 0.1)`、`Surrender (surrender > 0)` 等动态状态串；
   - 斜杠复合角色：`Advisor/Unit leader` → `顾问/部队指挥官`；
   - 任务类型等格式化残参：` - <小写键>` 查显式表/本地化词典替换（`西巴尔干 - defense，...` → `西巴尔干 - 防御，...`）；
   - `TextWrapped` 兜底片段：`: asked ` → `：需求 `、`, unmet ` → `，缺口 `、`, present ` → `，在场 `；
   - 调试串片段替换：`Weight=`/`Score:`/`, PP cost:`/`Rule:`/`Connected With Theatre:`/`Unit:`/`FrontId:`/`Front `/`debugId=`/`state=`/`(defense)`/`Id: `/`Demand:`/`Assigned:`/`ExternalDemand:`/`Armies:`/`Divisions:`/`SectionID:`/`Enemy Provinces:`/`Cached Max Supply:`/`Actual Supply Use:`/`MAJOR - `/`DIST: ` 等；
   - 第二轮补全片段：`ai_will_do = ` → `AI 意愿 = `、`TODO` → `待办`、`Base=`/`Path=`/`NOT IMPLEMENTED` → `基础值=`/`路径=`/`未实现`、`Base value (precomputed): ` → `基础值（预计算）： `、`SUBJECT` → `附庸国`、`Theaters - ` → `战区 - `、`AI Weights - ` → `AI 权重 - `；
   - 特质修正字段 `字段名: 数值`（支持负数、小数与百分号）：查 `hoi4_imgui_dynamic.yml` 后输出 `中文：数值`，覆盖 `production_efficiency_cap_factor`/`defense`/`breakthrough`/`build_cost_ic`/`soft_attack`/`hard_attack`/`armor_value`/`reliability` 等 8 个字段；
   - 科学家专长 `Specialization: specialization_*` → `专业方向： <查表译文>`（直接查原版/模组 `specialization_nuclear`/`naval`/`air`）；
   - 训练门槛 define 名称映射：`DEPLOY_MIN_*`、`STOP_TRAINING_*`、`START_TRAINING_*`、`TRAINING_MAX_LEVEL`；
   - 补给节点 `Node #95 (N)`、括号内调试 ID 等按既有约定保留原样；
   - 方括号标签：`[advisor xxx]` 查顾问子类型表并输出 `[顾问：政治顾问]`，`[idea]` → `[理念]` 等。
3. **字符编码**：`loc_tr()` 返回线程局部缓冲区；`s == t_out` 时直接返回，避免 `TextUnformatted` 二次进入 `TextEx` 时自覆盖。

## 4. 本地化 yml

插件启动时（`DllMain`）一次性加载三类词典：

1. **插件哈希词典** `<插件目录>\hoi4_imgui_loc\*.yml`：
   - 标准 HOI4 本地化文件格式：UTF-8 **带 BOM**、LF 换行、`l_simp_chinese:` 头；
   - 每行 ` IMG_<8位十六进制 FNV1a-32>:0 "译文" # 注释`；
   - key 是**英文原文 UTF-8 字节**的 FNV1a-32（偏移 basis 2166136261，prime 16777619）；
   - 当前 `hoi4_imgui_loc.yml` 共 910 条。
2. **插件显式键值表** `hoi4_imgui_dynamic.yml`：160 条（65 AI 战略 + 50 AI 定位 + 11 顾问子类型 + 8 特质修正字段 + 3 科学家专长兜底 + 7 缺失/兜底科技键 + 13 历史飞机型号名 + 2 阵营战区标题 + 1 模组缺失决议兜底），使用 `key:0 "译文"` / `key: "译文"`；键名允许包含空格（如 `Hawker Fury`）。
3. **原版游戏本地化**（`use_game_loc=1` 时）：
   - 从 `GetModuleFileNameW(NULL)` 推导游戏根目录；
   - 扫描 `localisation\simp_chinese\*.yml`（本机 216 个文件、12.72 MB、约 13.2 万键，本版日志 131785 键），`key:0 "文本"` 格式解析入开放寻址表（1048576 槽，即 `1<<20`）；
   - **模组本地化自动读取**：通过 `SHGetFolderPathW(CSIDL_PERSONAL)` 获取真实“我的文档”目录（本机被重定向到 `E:\AAN`，不能硬编码 `%USERPROFILE%\Documents`），扫描 `Paradox Interactive\Hearts of Iron IV\mod` 下每个直接子模组的 `localisation\simp_chinese\*.yml`（递归子目录，最多 4 层），并解析 `*.mod` 描述符里的 `path=` 以及 `<steamapps>\workshop\content\394360\*` 工坊模组；模组条目 `overwrite=1` 优先覆盖原版。本机实测扫描 32 个模组目录、328 个 yml，最终 `auto_keys=161002`（含原版与模组覆盖后的总键数），模组决议键（如 `YYI_bop_empress_centralize` → `女帝集权`）可直接命中；
   - 解析模组 yml 时允许键名包含空格（供动态表的飞机型号使用），并在 `$变量$` 递归解析时清理 HOI4 颜色/格式控制码（`§R`、`§!` 等 UTF-8 `C2 A7 xx` 三字节序列）；
   - 值中的 `$变量$` 在查表时递归解析（最多 7 层），如 `explosive_ammo_equipment` → `$mega_gun_emplacement$` → `多级加速大口径火炮`；
   - 解析 `common\ai_faction_theaters\ai_faction_theaters.txt`：按 `name = theater_xxx` 把 30 个模板块键映射到原版战区中文名（`east_africa`/`middle_east` 原版已有同名键，实际新增 28 个别名；`north_africa_uk` 特判为「北非（英）」）；
   - 对原版中文 yml 缺失的 7 个科技键补译：`photo_reconnaissance`、`improved_ship_hull_light`、`improved_ship_hull_cruiser`、`bba_improved_transport_plane`、`wartime_train`、`mechanised_infantry2`、`improved_ship_hull_heavy`；
   - 对 AI 战区模板地区键补齐兜底中文别名（`western_europe`、`east_africa`、`central_pacific` 等 23 个，已有真实别名时不覆盖）。

解析器支持 `\"`、`\n`、`\t` 转义与 `:0` 版本号跳过；忽略 `#` 注释行。ini 中 `use_game_loc=0` 可关闭原版词典读取（此时科技/装备/国家/战区模板等动态键仍可用 `hoi4_imgui_dynamic.yml` 查询）。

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
zig cc -target x86_64-windows-gnu -shared -O2 -o hoi4_imgui_loc.dll src/hoi4_imgui_loc.c src/loc_engine.c
```

- C 源码为纯 C（`WIN32_LEAN_AND_MEAN` + `<windows.h>`），无第三方运行时依赖；
- `src/hooks_gen.h` 为生成文件，已包含序言字节与重定位表。

## 7. 诊断日志

`plugins\hoi4_imgui_loc.log`（每次启动覆盖）示例：

```text
hoi4_imgui_loc start: base=0x7ff6eea70000 size=0x38b5000
game loc: files=216 keys=131785 dir=C:\SteamLibrary\steamapps\common\Hearts of Iron IV\localisation\simp_chinese\
ai theaters: aliases=28
files: loc_entries=910 auto_keys=161002 dyn_keys=160 theater_aliases=28 game_loc_files=216 mod_loc_files=328 mod_loc_dirs=32 font=C:\Windows\Fonts\msyh.ttc size=19704352 font_size=18.0 font_index=0 full_cjk=1
hook TEXTV      rva=0x2261fc0 -> OK
hook TEXTWRAP   rva=0x2256950 -> OK
hook BEGINCOMBO rva=0x22555a0 -> OK
...
hook BEGIN      rva=0x223b300 -> OK
hook FONTDEF    rva=0x22655d0 -> OK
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
- 未覆盖全部 ImGui 控件文本路径（如未出现在截图中的 Combo 弹出列表项等），少量遗漏仍可能英文；
- 翻译后控件 ID 会变化，译文冲突时用 `##ID` 后缀区分；
- `full_cjk=1` 字体图集约 2.1 万汉字，首次启动/显存开销略高。
