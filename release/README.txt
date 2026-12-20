============================================================
 钢铁雄心4 ImGui 调试界面中文化插件 hoi4_imgui_loc.dll
 作者：海藻怡
============================================================

【原理简述】
1) version.dll 是 DLL 代理加载器，启动时自动枚举并加载
   <游戏目录>\plugins\*.dll，本插件放在该目录即可被自动载入。
   注意：version.dll 来源于钢4性能插件模组（HOI4 性能加速插件 /
   hoi4_perf_accel），仅借鉴其 DLL 代理加载特性并原样分发，
   并非本项目原创，详见仓库 THIRD_PARTY_NOTICES.md。
2) 本插件 inline hook 了 hoi4.exe 内静态链接的 ImGui 文本/控件入口（共 18 个）：
   TextV、TextEx 最终文本入口、TextUnformatted、TextWrapped(0x2256950)、
   BeginCombo(0x22555a0，组合框标签，如 Mission -> 任务)、InputText、
   RadioButton、BeginTabItem、Button、Checkbox、Selectable、CollapsingHeader、
   TreeNodeBehavior(所有树节点的最终公共入口，覆盖 AI 定位/战略根列表/
   战区模板折叠行)、Begin(窗口标题)及树节点可变参数包装。
   被 hook 到的英文文本按 FNV1a-32 哈希查 yml，命中则把文本指针替换为中文译文；
   格式化后的动态整串文本在 TextEx 入口统一翻译，TextWrapped 在入口翻译格式串；
   格式化结果中残留的 - <小写键> 参数（如 - defense）也会查表替换为中文。
3) hook 了 ImFontAtlas::AddFontDefault：在调用原函数之前先用
   ImFontAtlas::AddFont 注入中文字体，使其成为 Fonts[0]（ImGui 默认字体），
   然后再由原 AddFontDefault 追加 ProggyClean 作为 Fonts[1]。
   游戏启动期间会创建多个 ImFontAtlas，插件会为每个新图集分别注入。
   默认自动查找 C:\Windows\Fonts\msyh.ttc，找不到再试 msyh.ttf / simhei.ttf /
   Deng.ttf / simsun.ttc；也可在 plugins\hoi4_imgui_loc\ 放 font.ttf/ttc/otf。
4) 启动时自动读取游戏原版 localisation\simp_chinese\*.yml (约 13 万键)
   与 common\ai_faction_theaters\ai_faction_theaters.txt，并自动定位用户
   “我的文档”目录（支持被重定向的路径，如 E:\AAN）；默认读取启动器写入的
   dlc_load.json 中的 enabled_mods，只扫描启动器当前启用的模组的
   localisation\simp_chinese\*.yml（模组译文优先覆盖原版）。
   科技、装备原型、舰种、国家 TAG、模组决议、AI 阵营战区模板自动使用已有
   中文名，支持 $变量$ 递归解析与 §R 等颜色码清理。缺失键由
   hoi4_imgui_dynamic.yml 补译（AI 战略/定位/顾问/特质字段/科学家专长/
   飞机型号/训练门槛 define 等）。

【安装】
把本目录内容按原结构复制到游戏根目录（与 hoi4.exe 同级）：
  version.dll
  plugins\hoi4_imgui_loc.dll
  plugins\hoi4_imgui_loc.ini
  plugins\hoi4_imgui_loc\hoi4_imgui_loc.yml
  plugins\hoi4_imgui_loc\hoi4_imgui_dynamic.yml
如果已在使用「钢4性能插件」，保留其 version.dll 与 plugins\hoi4_perf_accel.dll
即可共存（version.dll 会枚举加载 plugins 下所有 dll）。

【使用】
1. 进游戏后打开控制台（~ 键）：输入 imgui on 启用调试 UI，
   再输入 imgui show all 显示全部窗口（或 imgui show <窗口名>）。
2. 翻译文件：
   - plugins\hoi4_imgui_loc\hoi4_imgui_loc.yml：IMG_ 哈希词典（910 条）
     UTF-8 带 BOM，l_simp_chinese: 头，每行 IMG_<8位哈希>:0 "文本"；
     只改引号里的文字，%s %d %.1f 等占位符、##ID 后缀必须原样保留。
   - plugins\hoi4_imgui_loc\hoi4_imgui_dynamic.yml：显式键值表（160 条）
     含 AI 战略键(65)、AI 定位键(50)、顾问子类型(11)、特质修正字段(8)、
     科学家专长兜底(3)、科技补译/兜底(7)、历史飞机型号名(13)、
     阵营战区标题(2)、模组缺失决议兜底(1)；格式为 key: "译文"，
     键名可含空格（如 Hawker Fury），可按需增改；改完需重启游戏生效。
3. 配置文件 plugins\hoi4_imgui_loc.ini：
   font_size=18   中文字体像素大小
   font_index=0   TTC 字体集内序号（一般 0 即可）
   full_cjk=1     1=完整 CJK 0x4E00-0x9FFF（约2.1万字）；0=仅拉丁/标点
   font_path=...  可选，自定义 ttf/ttc/otf 路径（相对 plugins 或绝对路径）
   use_game_loc=1 1=读取原版与已安装模组本地化（默认）；0=关闭词典读取
   only_enabled_mods=1 1=只读取启动器当前启用的模组（默认）；0=扫描全部
4. 诊断日志：plugins\hoi4_imgui_loc.log
   记录 18 个 hook 状态、词典条目数、模组扫描目录/文件数、字体路径与各
   ImFontAtlas 的字体注入结果。

【注意事项 / 已知限制】
- 模组本地化过滤：默认只读取启动器 dlc_load.json 的 enabled_mods 中的模组，
  未启用模组不再扫描；日志出现 “mod filter: ... enabled_mods=...” 可确认。
- 本更新包（2026-12-21 v5.1.0）针对 1.20.2.1/develop 新版 hoi4.exe 重新定位了
  全部 18 个 hook 与 AddFont 地址（旧版 v5.0.0 的 GitHub Release/tag 保持保留）；安装 hook 前会校验目标函数入口字节，
  若 exe 版本不符会直接在日志中显示 FAIL，不再出现“地址已失配仍报 OK”。
- 所有 hook RVA 与 ImFontConfig/ImFontAtlas 结构偏移均按以下 hoi4.exe 逆向：
  PE32+ x64，MSVC 14.42，56,600,184 字节
  SHA256: d4584fdaf6593ca08696715c8fb773a87bde28727c92b6b7f796c9b01aab16fe
  换游戏版本/校验和不同会失效甚至闪退。
- 个别文本仍可能英文（未被对应 hook 覆盖的控件/格式化参数）；人物姓名、
  调试 ID、补给节点 Node #95 (N) 等按约定保留原样。
- 翻译后 ImGui 控件 ID 会随文字变化，若同一窗口两个不同英文译成相同中文导致
  勾选框联动/折叠异常，可在译文后加 ##唯一id 区分。
- 完整技术原理、源码与编译方法见仓库 README.md / docs/TECHNICAL.md。