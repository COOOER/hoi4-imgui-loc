============================================================
 钢铁雄心4 ImGui 调试界面中文化插件 hoi4_imgui_loc.dll (PoC)
 作者：海藻怡电台
============================================================

【原理简述】
- version.dll（沿用你压缩包里的代理加载器，未做任何修改）会在启动时自动加载
  <游戏目录>\plugins\*.dll，本插件即放在此目录被自动载入，无需改 version.dll。
- 插件 inline hook 了 hoi4.exe 里 ImGui 的文本/控件入口：
  TextV(涵盖 Text/TextColored/TextWrapped 等)、TextUnformatted、Button、Checkbox、
  Selectable、CollapsingHeader、Begin(窗口标题) 及 3 个彩色文本包装函数。
- 被 hook 到的英文硬编码字面量（位于 exe 镜像内）会按 FNV1a-32 哈希查 yml，
  命中就把指针替换为中文翻译串，再交给原函数绘制。
- 同时 hook 了 ImFontAtlas::AddFontDefault，在默认英文字体后追加一个中文字体
  （默认自动找 C:\Windows\Fonts\msyh.ttc，找不到再试 msyh.ttf/simhei.ttf/Deng.ttf/simsun.ttc；
   也可自己在 plugins\hoi4_imgui_loc\ 下放 font.ttf / font.ttc / font.otf）。

【安装】
把本压缩包解压到游戏根目录（与 hoi4.exe 同级，覆盖/合并即可）：
  version.dll
  plugins\hoi4_imgui_loc.dll
  plugins\hoi4_imgui_loc.ini
  plugins\hoi4_imgui_loc\hoi4_imgui_loc.yml
如果你已经在用「HOI4 性能加速插件」，原版 version.dll 与 plugins\hoi4_perf_accel.dll 保持不动即可，
两者可以共存（version.dll 会枚举加载 plugins 下所有 dll）。

【使用】
1. 进游戏，打开控制台输入： imgui show
2. 打开调试 UI 后，凡是 yml 里已经翻译过的条目会显示中文。
3. 翻译文件： plugins\hoi4_imgui_loc\hoi4_imgui_loc.yml
   - UTF-8 带 BOM，l_simp_chinese: 头（标准 HOI4 本地化格式，也是本插件直接读取的目录）
   - 每行： IMG_<8位哈希>:0 "文本"   # 注释里是英文原文和 exe RVA
   - 只改引号里的文字；%s %d %.1f 等格式化占位符、##ID 后缀必须原样保留。
   - 带下划线/GFX_/全大写的条目（如 invite_countries_window、GFX_trigger_yes）
     多为内部 ID 或图标名，通常不显示，可以不管。
   - 模板默认把英文原文作为 value（等于没翻译），已预翻译了十来条做示范。
   - 改完 yml 需要重启游戏生效（启动时一次性读入）。
4. 配置文件 plugins\hoi4_imgui_loc.ini：
   font_size=18   中文字体像素大小
   font_index=0   TTC 字体集内序号（一般 0 即可）
   full_cjk=1     1=完整 CJK 0x4E00-0x9FFF（约2.1万字，启动/内存开销稍大）；0=仅拉丁/标点
   font_path=...  可选，自定义 ttf/ttc/otf 路径（相对 plugins 目录或绝对路径）
5. 诊断日志： plugins\hoi4_imgui_loc.log
   启动后会写入：yml 条目数、字体文件路径、每个 hook 是否 OK、AddFontDefault 是否成功追加字体。
   若某个 hook 显示 FAIL，或字体加载为 (none)，把日志发回即可继续排查。

【注意事项 / 已知限制】
- 所有 hook 的 RVA 是按你这份 hoi4.exe（PE32+ x64，MSVC 14.42，
  SHA256: 1beb2a38fe2d747e5b7adb9b9648e350b0b851845dd228ffb87d2d2ac1b63a9f）逆向写死的，
  换游戏版本/校验和不同会失效甚至闪退；打了版本修改器的不保证可用。
- ImGui 用控件文本当 ID，翻译后 ID 会随文字改变：同一窗口内若两个不同英文被译成完全相同中文，
  可能导致 ID 冲突（勾选框联动/折叠异常），此时可在译文后加 ##唯一id 区分
  （插件对带 ## 的串会自动只翻译前半段并保留 ##后缀）。
- 目前是 PoC：覆盖 Text/Button/Checkbox/Selectable/CollapsingHeader/窗口标题/三种彩色文本包装。
  其它控件（如 InputText 内部标签、Combo 下拉项标题、TreeNode 之外的部分控件）若发现仍是英文，
  可继续补 hook（源码在 src\ 目录，zig 交叉编译命令见下）。
- 字体注入：ImGui 默认字体仅 ASCII，插件通过 exe 内部 ImFontAtlas::AddFont(RVA 0x225EAF0)
  追加中文字体（ImWarp 16位、ImFontConfig 0x88 字节布局均按该 exe 实测）。若字体过大/失败，
  会回退为继续显示英文（不会崩游戏），日志里会有记录。

【从源码重新编译（Linux / macOS 均可）】
pip install ziglang
zig cc -target x86_64-windows-gnu -shared -O2 -o hoi4_imgui_loc.dll hoi4_imgui_loc.c
（hooks_gen.h 由 gen_hooks.py 用 capstone 从 hoi4.exe 生成；gen_yml.py 从硬编码串清单生成 yml 模板）
