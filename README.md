<p align="right">
<strong>简体中文</strong> | <a href="README.en.md">English</a> | <a href="README.ja.md">日本語</a> | <a href="README.ko.md">한국어</a>
</p>

# hoi4-imgui-loc

《钢铁雄心4》（Hearts of Iron IV）**ImGui 调试界面中文化插件**。

作者：**海藻怡**

本插件通过 `version.dll` 代理加载器注入游戏进程，inline hook `hoi4.exe` 内部静态链接的 Dear ImGui 文本/控件入口，将硬编码英文文本替换为本地化 yml 中的中文，并向 ImGui 字体图集注入中文字体（默认微软雅黑），使游戏内 `imgui` 调试界面完整显示中文。

> 技术原理、逆向细节、函数 RVA、结构体布局见 [docs/TECHNICAL.md](docs/TECHNICAL.md)。

---

## 已知问题
- **全屏优化**：hoi4.exe勾选全屏优化会导致游戏不读取`version.dll`。

## 功能特性

- **非侵入式注入**：不改 `hoi4.exe`，不依赖游戏 Mod 加载机制；由 `version.dll` 自动加载 `<游戏目录>\plugins\*.dll`。
- **文本本地化**：按原英文串的 FNV1a-32 哈希查 `hoi4_imgui_loc.yml`，命中后替换绘制文本指针；支持 `##ID` 后缀保留、堆/栈动态字符串，并在 `TextV`/`TextUnformatted` 共用的最终文本入口统一处理格式化后的整串文本。
- **动态文本与控件补全**：共 18 个 Hook。新增 `TextWrapped`（`0x2256950`，拦截不经过 `TextEx`/`TextV` 的包裹文本，如 AI 空域的 `%s: asked %d, unmet %d, present %d`）与 `BeginCombo`（`0x22555a0`，拦截组合框标签，如 `Mission` → `任务`）；另有 `TextEx` 最终入口、`InputText`、`RadioButton`、`BeginTabItem` 与树节点最终入口 `TreeNodeBehavior`（`0x2262180`，统一拦截 `TreeNode`/`TreeNodeEx`/`CollapsingHeader` 的标签，AI 定位、AI 战略根列表、战区模板分组等树形列表随之中文化）；补全国家 TAG、AI 战略键/定位键、顾问子类型、特质修正字段、调试拼接字段（`Base=`、`Path=`、`Front`/`FrontId`/`Score`/`Demand`/`Supply` 等）以及格式化结果中残留的 ` - <小写键>` 参数（如 `西巴尔干 - defense，...` → `西巴尔干 - 防御，...`）的中文替换。
- **自动读取游戏与模组本地化**：启动时读取 `<游戏目录>\localisation\simp_chinese\*.yml` 与 `common\ai_faction_theaters\ai_faction_theaters.txt`，并自动定位用户文档目录（支持被重定向的“我的文档”，如 `E:\AAN`）；默认读取启动器写入的 `dlc_load.json` 中 `enabled_mods`，**只扫描启动器当前启用的模组**的 `localisation\simp_chinese\*.yml`（递归子目录，模组译文优先覆盖原版；可在 ini 设 `only_enabled_mods=0` 恢复扫描全部已安装模组），科技、装备原型、舰船类型、国家 TAG、模组决议、AI 阵营战区模板自动使用已有中文名（支持 `$变量$` 递归解析与 `§R` 等颜色码清理）；缺失键由 `hoi4_imgui_dynamic.yml` 补译（含 AI 装备历史飞机型号名）。
- **中文字体注入**：hook `ImFontAtlas::AddFontDefault`，在默认字体之前注入 TTF/TTC/OTF 中文字体，使其成为 ImGui 默认字体 `Fonts[0]`；兼容游戏启动期间创建多个字体图集的情况。
- **标准 HOI4 本地化格式**：`l_simp_chinese:` 头、UTF-8 带 BOM、LF 换行，` IMG_<8位FNV1a哈希>:0 "文本"`。
- **可配置**：字号、TTC 序号、全量 CJK 字形范围、自定义字体路径、是否读取原版/模组本地化、是否只读取启动器启用的模组均在 `hoi4_imgui_loc.ini` 中配置。
- **诊断日志**：`plugins\hoi4_imgui_loc.log` 记录每个 hook 是否安装成功、yml 条目数、字体路径、各图集字体注入结果。

## 目录结构

```text
hoi4-imgui-loc/
├─ README.md                    项目说明（中文，默认）
├─ README.en.md                 English 说明
├─ README.ja.md                 日本語说明
├─ README.ko.md                 한국어说明
├─ LICENSE                      MIT 许可证（本项目代码/文档）
├─ THIRD_PARTY_NOTICES.md       第三方文件 version.dll 的来源与声明
├─ docs/
│  └─ TECHNICAL.md              技术原理与逆向笔记
├─ src/
│  ├─ hoi4_imgui_loc.c          插件主源码（C / Win32 API）
│  ├─ loc_engine.c / .h         本地化词典解析与动态文本翻译引擎
│  └─ hooks_gen.h               自动生成的 hook 序言字节 + 重定位表
├─ tools/
│  ├─ gen_hooks.py              从 hoi4.exe 生成 hooks_gen.h（capstone）
│  └─ gen_yml.py                从硬编码字符串清单生成 yml 模板
├─ iterations/                  历史版本与迭代备份（v1.0 旧版快照、2026-12-20 v2/v3/v4 备份，仅供回滚查阅）
└─ release/
   ├─ version.dll               第三方 DLL 代理加载器（来自钢4性能插件模组，见声明）
   └─ plugins/
      ├─ hoi4_imgui_loc.dll     编译好的插件
      ├─ hoi4_imgui_loc.ini     配置文件
      └─ hoi4_imgui_loc/
         ├─ hoi4_imgui_loc.yml          IMG_ 哈希中文本地化词典（910 条）
         └─ hoi4_imgui_dynamic.yml      AI 战略/定位/顾问/修饰符/装备型号等显式键值表（160 条）
```

## 历史版本与迭代备份

仓库的 `iterations/` 目录保存旧版快照和本地备份，仅用于以后改错时查阅/回滚，不参与构建：

- `iterations/legacy_v1.0_2026-12-16/`：v1.0 旧版 Release 快照；GitHub 上的 v1.0 Release 也保持原样保留。
- `iterations/backup_hoi4_imgui_loc_2026-12-20_v2/`、`v3/`、`v4/`：2026-12-20 本地插件备份原样收录。
- 当前发布版仍位于 `release/`；各版本差异、文件清单和回滚方法见 [iterations/README.md](iterations/README.md)。

## 安装

把 `release/` 里的内容按原目录结构解压/复制到游戏根目录（与 `hoi4.exe` 同级）：

```text
<游戏目录>\
├─ hoi4.exe
├─ version.dll
└─ plugins\
   ├─ hoi4_imgui_loc.dll
   ├─ hoi4_imgui_loc.ini
   └─ hoi4_imgui_loc\
      ├─ hoi4_imgui_loc.yml
      └─ hoi4_imgui_dynamic.yml
```

说明：

- `version.dll` 是一个透明的 DLL 代理加载器，会枚举并加载 `<游戏目录>\plugins\*.dll`。
- 如果你已经在使用「钢4性能插件（HOI4 性能加速插件）」，可以保留其 `version.dll`（两者是同一个代理加载器）与 `hoi4_perf_accel.dll`，本插件放同一 `plugins` 目录即可共存。
- 安装前请确认游戏版本与 `hoi4.exe` SHA256 匹配，见「已知限制」。

## 使用

1. 启动游戏，进入主界面/存档后打开控制台（`~` 键）。
2. 输入 `imgui on` 启用 ImGui 调试 UI。
3. 输入 `imgui show all` 显示全部窗口；也可以 `imgui show <窗口名>`（如 `imgui show ai_navy`）。
4. 文本从 `plugins\hoi4_imgui_loc\hoi4_imgui_loc.yml` 读取，修改后需重启游戏生效。

### 配置（`plugins\hoi4_imgui_loc.ini`）

```ini
; 中文字体像素大小（默认 18）
font_size=18
; TTC 字体集序号（msyh.ttc 用 0）
font_index=0
; 1=加载完整 CJK 0x4E00-0x9FFF（约 2.1 万字）；0=只加载拉丁/标点
full_cjk=1
; 可选：自定义字体路径（相对 plugins 目录或绝对路径）
; font_path=hoi4_imgui_loc\font.ttf
; 1=读取原版与已安装模组的 simp_chinese 本地化（科技/装备/舰种/国家名/战区模板/决议，默认 1）
use_game_loc=1
; 1=只读取启动器当前启用的模组（dlc_load.json enabled_mods，默认）；0=扫描全部已安装模组
only_enabled_mods=1
```

字体加载优先级：

1. ini 中 `font_path` 指定的字体；
2. `<插件目录>\hoi4_imgui_loc\font.ttf|font.ttc|font.otf`；
3. 系统字体 `C:\Windows\Fonts\msyh.ttc`、`msyh.ttf`、`simhei.ttf`、`Deng.ttf`、`simsun.ttc`。

### 本地化 yml 格式

```yaml
l_simp_chinese:
 IMG_F9F00A99:0 "%s：%i" # 0x2ab9514
 IMG_3A355BD2:0 "令牌" # 0x2ab951c
```

- key 为英文原文的 FNV1a-32 哈希，格式 `IMG_<8位大写十六进制>`，不要修改。
- 只修改引号内的译文；`%s`、`%d`、`%.2f`、`%3i%%`、`##ID` 等必须原样保留。
- 带下划线 / `GFX_` / 全大写的条目多为内部 ID，通常不显示，可忽略。
- 若两个不同的英文原文译成同一段中文，可能造成 ImGui 控件 ID 冲突（勾选框联动等），可在译文后加 `##唯一id`；插件会只翻译 `##` 前部分并保留后缀。

`hoi4_imgui_dynamic.yml` 使用普通 `key:0 "译文"`（或 `key: "译文"`）格式，供原版无本地化的内部键使用（键名可包含空格，例如飞机型号名）：

- 65 个 AI 战略键（`conquer`、`antagonize`、`recruit_scientist` 等）；
- 50 个 AI 定位键（`naval_capital_bb`、`land_modern_tank_aa` 等）；
- 顾问子类型（`political_advisor`、`army_chief`、`high_command` 等）；
- 8 个特质修正字段（`defense`、`soft_attack`、`armor_value` 等）、科学家专长兜底（`specialization_nuclear`/`naval`/`air`）；
- 原版/模组中文缺失的科技键（`photo_reconnaissance`、`mechanised_infantry2`、`improved_ship_hull_heavy` 等 7 个）；
- 模组历史飞机型号名（`Hawker Fury`、`Gloster Gladiator A`、`Bristol Blenheim` 等 13 条，含 A/B/C 改型后缀）；
- 其他动态键兜底（`Theaters`、`AI Weights`、`YYI_refresh_huopao_design`）。

## 从源码编译

源码为纯 C + Win32 API，可在 Linux/macOS 用 zig 交叉编译：

```bash
pip install ziglang
zig cc -target x86_64-windows-gnu -shared -O2 -o hoi4_imgui_loc.dll src/hoi4_imgui_loc.c src/loc_engine.c -lshell32
```

`src/hooks_gen.h` 已随仓库提供；如需从 `hoi4.exe` 重新生成（需要 `pip install capstone`）：

```bash
python tools/gen_hooks.py <path/to/hoi4.exe> src/hooks_gen.h
python tools/gen_yml.py <hardcoded_strings.txt> release/plugins/hoi4_imgui_loc/hoi4_imgui_loc.yml
```

## 已知限制

- **版本绑定**：所有 hook RVA、`ImFontConfig`/`ImFontAtlas` 偏移均按以下 `hoi4.exe` 逆向得到，其他游戏版本/校验和不同会失效甚至崩溃：
  - PE32+ x64，MSVC 14.42，56,600,184 字节
  - SHA256：`d4584fdaf6593ca08696715c8fb773a87bde28727c92b6b7f796c9b01aab16fe`
- **个别文本仍可能为英文**：已覆盖 `TextV`/`TextUnformatted`/`TextEx` 最终文本、`TextWrapped`、`BeginCombo`、`InputText`、`RadioButton`、`BeginTabItem`、`TreeNodeBehavior`、`Button`/`Checkbox`/`Selectable`/`CollapsingHeader`/`Begin` 及树节点包装函数，并对常见动态拼接串做规则翻译；未在截图中出现的其他控件（如 Combo 弹出列表项）或新版本新增字符串仍可能需要继续补规则/映射。
- **调试 ID 保留原样**：人物姓名、单位编制内部 ID（`FrontId` 前/`ya` 后）、括号内调试 ID 及补给浮窗的 `Node #95 (N)` 等调试节点编号按既有约定不翻译；训练门槛 define 标识符（`STOP_TRAINING_*`、`DEPLOY_MIN_*` 等）已映射为中文说明。
- **全量 CJK 开销**：`full_cjk=1` 会栅格化约 2.1 万汉字，启动稍慢、显存占用略高；可改 `full_cjk=0` 仅保留拉丁/标点。
- 打了版本修改器或使用其他语言 exe 不保证可用。
- 日志 `plugins\hoi4_imgui_loc.log` 每次启动覆盖写入，排查问题时请保留最新日志。

## 第三方文件声明

`release/version.dll` **并非本项目原创**，来源于《钢铁雄心4》**钢4性能插件**（HOI4 性能加速插件 / `hoi4_perf_accel`）模组，本项目仅借鉴其 `version.dll` DLL 代理加载特性并原样分发该文件；详见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。除 `version.dll` 外，本仓库其余源码、脚本、文档、本地化 yml、`hoi4_imgui_loc.dll` 均为本项目原创内容。

## 许可证

本项目原创部分以 [MIT License](LICENSE) 开源；第三方文件 `version.dll` 不在 MIT 许可范围内，其权利归原模组作者所有。
