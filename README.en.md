<p align="right">
<a href="README.md">简体中文</a> | <strong>English</strong> | <a href="README.ja.md">日本語</a> | <a href="README.ko.md">한국어</a>
</p>

# hoi4-imgui-loc

A Chinese localization plugin for the **ImGui debug UI** of *Hearts of Iron IV* (HOI4).

Author: **海藻怡 (Haizaoyi)**

This plugin is injected into the game process through the `version.dll` proxy loader. It inline-hooks the hardcoded Dear ImGui text/widget entry points statically linked inside `hoi4.exe`, replaces hardcoded English strings with Chinese text from a localization yml, and injects a Chinese font (Microsoft YaHei by default) into the ImGui font atlas, so the in-game `imgui` debug UI is fully displayed in Chinese.

> For technical principles, reverse-engineering details, function RVAs, and struct layouts, see [docs/TECHNICAL.md](docs/TECHNICAL.md).

---

## Known issue

- **Fullscreen optimization**: enabling fullscreen optimization for `hoi4.exe` prevents the game from reading `version.dll`.

## Features

- **Non-invasive injection**: does not modify `hoi4.exe` and does not rely on the game's mod-loading mechanism; `version.dll` automatically loads `<game directory>\plugins\*.dll`.
- **Text localization**: looks up `hoi4_imgui_loc.yml` by the FNV1a-32 hash of the original English string and replaces the drawn text pointer on a hit; supports preserving the `##ID` suffix and handles dynamic strings on both heap and stack.
- **Chinese font injection**: hooks `ImFontAtlas::AddFontDefault` and injects a TTF/TTC/OTF Chinese font before the default font, making it the ImGui default font `Fonts[0]`; handles multiple font atlases created during game startup.
- **Standard HOI4 localization format**: `l_simp_chinese:` header, UTF-8 with BOM, LF line endings, ` IMG_<8-digit FNV1a hash>:0 "text"`.
- **Configurable**: font size, TTC index, full CJK glyph range, and custom font path are all configurable in `hoi4_imgui_loc.ini`.
- **Diagnostic logging**: `plugins\hoi4_imgui_loc.log` records whether each hook was installed successfully, the yml entry count, the font path, and the font injection result for each atlas.

## Directory structure

```text
hoi4-imgui-loc/
├─ README.md                    Project description (Chinese, default)
├─ README.en.md                 This file (English)
├─ README.ja.md                 Japanese description
├─ README.ko.md                 Korean description
├─ LICENSE                      MIT License (project code/docs)
├─ THIRD_PARTY_NOTICES.md       Source and notice for the third-party version.dll
├─ docs/
│  └─ TECHNICAL.md              Technical principles and reverse-engineering notes
├─ src/
│  ├─ hoi4_imgui_loc.c         Main plugin source (C / Win32 API)
│  └─ hooks_gen.h              Auto-generated hook prologue bytes + relocation table
├─ tools/
│  ├─ gen_hooks.py             Generates hooks_gen.h from hoi4.exe (capstone)
│  └─ gen_yml.py               Generates a yml template from a hardcoded-string list
└─ release/
   ├─ version.dll               Third-party DLL proxy loader (from the HOI4 Performance Plugin mod; see notice)
   └─ plugins/
      ├─ hoi4_imgui_loc.dll     Compiled plugin
      ├─ hoi4_imgui_loc.ini     Configuration file
      └─ hoi4_imgui_loc/
         └─ hoi4_imgui_loc.yml  Chinese localization file (most visible text pre-translated)
```

## Installation

Extract/copy the contents of `release/` into the game root directory (the same folder as `hoi4.exe`), preserving the directory structure:

```text
<game directory>\
├─ hoi4.exe
├─ version.dll
└─ plugins\
   ├─ hoi4_imgui_loc.dll
   ├─ hoi4_imgui_loc.ini
   └─ hoi4_imgui_loc\
      └─ hoi4_imgui_loc.yml
```

Notes:

- `version.dll` is a transparent DLL proxy loader that enumerates and loads `<game directory>\plugins\*.dll`.
- If you already use the "钢4性能插件 (HOI4 Performance Acceleration Plugin)", you can keep its `version.dll` (the same proxy loader) and `hoi4_perf_accel.dll`; place this plugin in the same `plugins` folder and the two coexist.
- Before installing, confirm the game version matches the `hoi4.exe` SHA256; see "Known limitations".

## Usage

1. Start the game, enter the main menu or a save, then open the console (the `~` key).
2. Type `imgui on` to enable the ImGui debug UI.
3. Type `imgui show all` to show all windows; you can also use `imgui show <window name>` (e.g. `imgui show ai_navy`).
4. Text is read from `plugins\hoi4_imgui_loc\hoi4_imgui_loc.yml`; restart the game for changes to take effect.

### Configuration (`plugins\hoi4_imgui_loc.ini`)

```ini
; Chinese font pixel size (default 18)
font_size=18
; TTC font collection index (use 0 for msyh.ttc)
font_index=0
; 1 = load the full CJK range 0x4E00-0x9FFF (~21,000 glyphs); 0 = Latin/punctuation only
full_cjk=1
; Optional: custom font path (relative to the plugins folder or absolute)
; font_path=hoi4_imgui_loc\font.ttf
```

Font loading priority:

1. The font specified by `font_path` in the ini;
2. `<plugin directory>\hoi4_imgui_loc\font.ttf|font.ttc|font.otf`;
3. System fonts `C:\Windows\Fonts\msyh.ttc`, `msyh.ttf`, `simhei.ttf`, `Deng.ttf`, `simsun.ttc`.

### Localization yml format

```yaml
l_simp_chinese:
 IMG_F9F00A99:0 "%s：%i" # 0x2ab9514
 IMG_3A355BD2:0 "令牌" # 0x2ab951c
```

- The key is the FNV1a-32 hash of the original English string, formatted `IMG_<8 uppercase hex digits>`; do not modify it.
- Only edit the translation inside the quotes; placeholders such as `%s`, `%d`, `%.2f`, `%3i%%`, and the `##ID` suffix must be kept as-is.
- Entries with underscores / `GFX_` / all-uppercase names are usually internal IDs and are often not displayed; they can be ignored.
- If two different English strings translate to the same Chinese text, ImGui control ID conflicts may occur (e.g. checkbox linkage); append `##unique-id` to the translation. The plugin translates only the part before `##` and keeps the suffix.

## Building from source

The source is pure C + Win32 API and can be cross-compiled with zig on Linux/macOS:

```bash
pip install ziglang
zig cc -target x86_64-windows-gnu -shared -O2 -o hoi4_imgui_loc.dll src/hoi4_imgui_loc.c
```

`src/hooks_gen.h` is provided with the repository. To regenerate it from `hoi4.exe` (requires `pip install capstone`):

```bash
python tools/gen_hooks.py <path/to/hoi4.exe> src/hooks_gen.h
python tools/gen_yml.py <hardcoded_strings.txt> release/plugins/hoi4_imgui_loc/hoi4_imgui_loc.yml
```

## Known limitations

- **Version binding**: all hook RVAs and `ImFontConfig`/`ImFontAtlas` offsets were reverse-engineered from the `hoi4.exe` below; other game versions or checksums differ and may fail or crash:
  - PE32+ x64, MSVC 14.42, 56,556,664 bytes
  - SHA256: `1beb2a38fe2d747e5b7adb9b9648e350b0b851845dd228ffb87d2d2ac1b63a9f`
- **Some text remains English**: currently covers `TextV`/`TextUnformatted`/`Button`/`Checkbox`/`Selectable`/`CollapsingHeader`/`Begin` and colored-text wrapper functions; a few dynamic strings passed via other widgets or `ImGui::Text("%s", ...)` parameters may not be replaced yet. More hooks or translation entries can be added later.
- **Full CJK overhead**: `full_cjk=1` rasterizes ~21,000 Chinese glyphs, so startup is slightly slower and VRAM usage a bit higher; set `full_cjk=0` to keep only Latin/punctuation.
- Not guaranteed to work with version modifiers/trainers or non-English exes.
- The log `plugins\hoi4_imgui_loc.log` is overwritten on every startup; keep the latest log when troubleshooting.

## Third-party file notice

`release/version.dll` **is not original work of this project**. It comes from the "钢4性能插件" (HOI4 Performance Acceleration Plugin / `hoi4_perf_accel`) mod for *Hearts of Iron IV*. This project only borrows its `version.dll` DLL proxy loading feature and redistributes that file as-is; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Apart from `version.dll`, all other source code, scripts, documentation, localization yml, and `hoi4_imgui_loc.dll` in this repository are original content of this project.

## License

The original parts of this project are open-sourced under the [MIT License](LICENSE); the third-party file `version.dll` is not covered by MIT, and its rights belong to the original mod author.
