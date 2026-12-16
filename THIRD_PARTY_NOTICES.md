# 第三方文件声明 / Third-Party Notices

## `release/version.dll`

- **来源**：《钢铁雄心4》**钢4性能插件**模组（HOI4 性能加速插件 / `hoi4_perf_accel`）。
- **用途**：本项目仅借鉴其 `version.dll` DLL 代理加载特性——该文件作为系统 `version.dll` 的透明代理被游戏加载，并在启动时枚举、加载 `<游戏目录>\plugins\*.dll`，从而自动载入本项目插件 `plugins\hoi4_imgui_loc.dll`。
- **修改情况**：原样分发，未做修改。
- **文件信息**：PE32+ x64 DLL，140,288 字节，SHA256 `8a450eee6cc76a43848689f18a22abfdfccc53d0bd2f5aa7cfe6e2122e1784f0`。
- **权利归属**：该文件的著作权及相关权利归钢4性能插件模组原作者所有，**不适用**本项目的 MIT License。
- **备注**：如原作者认为本仓库分发不妥，请联系删除或替换为自写的代理加载器；本项目其余文件（源码、脚本、文档、配置、本地化 yml、`hoi4_imgui_loc.dll`）均为「海藻怡」原创。
