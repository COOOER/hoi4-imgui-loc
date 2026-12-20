# iterations —— 历史版本与迭代备份

本目录只用于以后改错时查阅旧版、对比差异或回滚，**不参与编译，也不会被游戏自动加载**。

## 目录清单

| 目录 | 日期 | 说明 | `hoi4_imgui_loc.dll` SHA256 |
|---|---|---|---|
| `legacy_v1.0_2026-12-16/` | 2026-12-16 | v1.0 旧版公开发行快照（由旧 Release 资产 `HOI4_ImGui.zip` 解包保留） | `33a2e56e5549bc19c82c92098ec7418789d238d4364480debf71e1be9715b895` |
| `backup_hoi4_imgui_loc_2026-12-20_v2/` | 2026-12-20 | 本地备份 v2，原样收录 | `33a2e56e5549bc19c82c92098ec7418789d238d4364480debf71e1be9715b895` |
| `backup_hoi4_imgui_loc_2026-12-20_v3/` | 2026-12-20 | 本地备份 v3，原样收录（含当时的日志与 `.yml.bak`） | `94212133792ee187b68d0217bf434ee876010401323734e935b3b9aad9ac2ce4` |
| `backup_hoi4_imgui_loc_2026-12-20_v4/` | 2026-12-20 | 本地备份 v4，原样收录（含当时的日志） | `75c87e64cd27ee0926d53b1d8cf06a42246956935fd4dc1d052bc1d2e72ed8b8` |
| 当前 `release/`（v5.1.0） | 2026-12-21 | 当前发布版，不在本目录内；新增 `TextWrapped`/`BeginCombo` 两个 Hook 与残参翻译 | `753c89b4f360f2cd75a99a99cc5cea292576f0fb61263e6bfd5d033deec78897` |
| GitHub v5.0.0（旧版） | 2026-12-21 | 上一版 Release/tag 保留在 GitHub，不删除不覆盖（Windows 本地另备份于 `plugins\backup_hoi4_imgui_loc_v5.0.0_pre_fix\`） | `926cb93f3e304f9bc4adcdc33c9ceece8c5b9da61b204a44746af82b90f8ee57` |

说明：

- GitHub 上的旧版 Release（`钢4汉化imgui插件` / v1.0）保持原样，不删除、不覆盖；本目录另保留了它的解包快照。
- v2 / v3 / v4 / v1.0 均针对当时对应的 `hoi4.exe` 版本，换用新版游戏时可能失效或闪退，仅作历史参考与回滚使用。

## 各备份文件

- `backup_hoi4_imgui_loc_2026-12-20_v2/`
  - `hoi4_imgui_loc.dll`（229,376 B）
  - `hoi4_imgui_loc.ini`（378 B）
  - `hoi4_imgui_loc.yml`（48,846 B，旧布局：平铺在插件目录）
- `backup_hoi4_imgui_loc_2026-12-20_v3/`
  - `hoi4_imgui_loc.dll`（248,320 B）
  - `hoi4_imgui_loc.ini`（489 B）
  - `hoi4_imgui_loc.log`（1,729 B）
  - `hoi4_imgui_loc/hoi4_imgui_dynamic.yml`（4,835 B）
  - `hoi4_imgui_loc/hoi4_imgui_loc.yml`（48,846 B）
  - `hoi4_imgui_loc/hoi4_imgui_loc.yml.bak`（38,280 B）
- `backup_hoi4_imgui_loc_2026-12-20_v4/`
  - `hoi4_imgui_loc.dll`（260,608 B）
  - `hoi4_imgui_loc.ini`（607 B）
  - `hoi4_imgui_loc.log`（4,823 B）

## 回滚方法

1. 关闭游戏。
2. 先备份当前 `plugins\` 下的 `hoi4_imgui_loc.dll`、`hoi4_imgui_loc.ini` 和 `hoi4_imgui_loc\` 目录。
3. 按所选版本的原始布局复制回 `plugins\`：
   - 备份里的 `hoi4_imgui_loc.dll` → `plugins\hoi4_imgui_loc.dll`
   - 备份里的 `hoi4_imgui_loc.ini` → `plugins\hoi4_imgui_loc.ini`
   - v2 的 `hoi4_imgui_loc.yml` 放到 `plugins\hoi4_imgui_loc\hoi4_imgui_loc.yml`（v2 是旧平铺布局，当前目录结构已带子目录）
   - v3 的 `hoi4_imgui_loc\*.yml` → `plugins\hoi4_imgui_loc\`
   - v4 只有 DLL/ini/log，回滚 DLL 与 ini 即可；如果当时没有配套 yml 变化，沿用当前 yml 或配合历史版本使用
4. 不要把备份文件夹整体留在 `plugins\` 根目录；`version.dll` 会加载顶层 `*.dll`，避免把旧 DLL 放到顶层造成重复加载。
5. 启动游戏后查看 `plugins\hoi4_imgui_loc.log`，确认 Hook 是否匹配当前 `hoi4.exe`。
