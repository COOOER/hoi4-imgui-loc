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
2) 本插件 inline hook 了 hoi4.exe 内静态链接的 ImGui 文本/控件入口：
   TextV(涵盖 Text/TextColored/TextWrapped 等)、TextUnformatted、Button、
   Checkbox、Selectable、CollapsingHeader、Begin(窗口标题) 及 3 个彩色文本
   包装函数。被 hook 到的英文文本按 FNV1a-32 哈希查 yml，命中则把文本指针
   替换为中文译文再交给原函数绘制；运行时堆/栈上的动态字符串也支持。
3) hook 了 ImFontAtlas::AddFontDefault：在调用原函数之前先用
   ImFontAtlas::AddFont 注入中文字体，使其成为 Fonts[0]（ImGui 默认字体），
   然后再由原 AddFontDefault 追加 ProggyClean 作为 Fonts[1]。
   游戏启动期间会创建多个 ImFontAtlas，插件会为每个新图集分别注入。
   默认自动查找 C:\Windows\Fonts\msyh.ttc，找不到再试 msyh.ttf / simhei.ttf /
   Deng.ttf / simsun.ttc；也可在 plugins\hoi4_imgui_loc\ 放 font.ttf/ttc/otf。

【安装】
把本目录内容按原结构复制到游戏根目录（与 hoi4.exe 同级）：
  version.dll
  plugins\hoi4_imgui_loc.dll
  plugins\hoi4_imgui_loc.ini
  plugins\hoi4_imgui_loc\hoi4_imgui_loc.yml
如果已在使用「钢4性能插件」，保留其 version.dll 与 plugins\hoi4_perf_accel.dll
即可共存（version.dll 会枚举加载 plugins 下所有 dll）。

【使用】
1. 进游戏后打开控制台（~ 键）：输入 imgui on 启用调试 UI，
   再输入 imgui show all 显示全部窗口（或 imgui show <窗口名>）。
2. 翻译文件：plugins\hoi4_imgui_loc\hoi4_imgui_loc.yml
   - UTF-8 带 BOM，l_simp_chinese: 头（标准 HOI4 本地化格式）
   - 每行： IMG_<8位哈希>:0 "文本"   # 注释里是英文原文和 exe RVA
   - 只改引号里的文字；%s %d %.1f 等占位符、##ID 后缀必须原样保留。
   - 内置 yml 共 778 条，已预翻译 588 条可见文本；其余多为内部 ID、
     字符串碎片或纯格式串，一般不需处理。
   - 改完 yml 需重启游戏生效（启动时一次性读入）。
3. 配置文件 plugins\hoi4_imgui_loc.ini：
   font_size=18   中文字体像素大小
   font_index=0   TTC 字体集内序号（一般 0 即可）
   full_cjk=1     1=完整 CJK 0x4E00-0x9FFF（约2.1万字）；0=仅拉丁/标点
   font_path=...  可选，自定义 ttf/ttc/otf 路径（相对 plugins 或绝对路径）
4. 诊断日志：plugins\hoi4_imgui_loc.log
   记录 yml 条目数、字体路径、各 hook 状态与每个 ImFontAtlas 的字体注入结果。

【注意事项 / 已知限制】
- 所有 hook RVA 与 ImFontConfig/ImFontAtlas 结构偏移均按以下 hoi4.exe 逆向：
  PE32+ x64，MSVC 14.42，56,556,664 字节
  SHA256: 1beb2a38fe2d747e5b7adb9b9648e350b0b851845dd228ffb87d2d2ac1b63a9f
  换游戏版本/校验和不同会失效甚至闪退。
- 个别文本仍可能英文（未被对应 hook 覆盖的控件/格式化参数），后续可继续补 hook。
- 翻译后 ImGui 控件 ID 会随文字变化，若同一窗口两个不同英文译成相同中文导致
  勾选框联动/折叠异常，可在译文后加 ##唯一id 区分。
- 完整技术原理、源码与编译方法见仓库 README.md / docs/TECHNICAL.md。
