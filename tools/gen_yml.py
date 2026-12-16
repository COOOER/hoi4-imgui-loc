# -*- coding: utf-8 -*-
# 从“hardcoded strings 清单”生成 hoi4_imgui_loc.yml 初始模板（UTF-8 BOM, LF）
# 用法: python gen_yml.py <hardcoded_strings.txt> [out.yml]
# 清单格式: 每行 "<RVA>\t<英文原文>"，可由逆向工具从对应 hoi4.exe 的 .rdata 字符串区导出。
# 注意：如果 out.yml 已存在，脚本会保留其中已有的译文，只补充新 key。
import sys, os, re

if len(sys.argv) < 2:
    raise SystemExit('usage: python gen_yml.py <hardcoded_strings.txt> [out.yml]')
SRC = sys.argv[1]
OUT = sys.argv[2] if len(sys.argv) > 2 else 'hoi4_imgui_loc.yml'

def fnv1a(s: bytes) -> int:
    h = 2166136261
    for b in s:
        h ^= b
        h = (h * 16777619) & 0xFFFFFFFF
    return h

def esc(s: str) -> str:
    return s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\t', '\\t')

seen = {}
order = []
for line in open(SRC, encoding='utf-8'):
    line = line.rstrip('\n')
    if '\t' not in line:
        continue
    rva, s = line.split('\t', 1)
    if not s:
        continue
    if s not in seen:
        seen[s] = rva
        order.append(s)

# 少量示例翻译（用户可自行补全）
AUTO = {
    'Search': '搜索',
    'Clear cache': '清除缓存',
    'Calculate Targets': '计算目标',
    'Enable AI view to show details': '启用 AI 视图显示详细信息',
    'Show equipment with zero factories': '显示无工厂装备',
    'Toggle full graph': '切换完整图表',
    'Enable AI View': '启用 AI 视图',
    'Game Info debug UI': '游戏信息调试界面',
    'AI Division Production': 'AI 师生产',
    'Controls ImGui UIs': '控制 ImGui 界面',
}

existing = {}
if os.path.exists(OUT):
    for ln in open(OUT, encoding='utf-8-sig').read().splitlines():
        m = re.match(r' IMG_[0-9A-Fa-f]{8}:0 "(.*?)"', ln)
        if m:
            pass
    # 按 hash 保留已有译文
    for ln in open(OUT, encoding='utf-8-sig').read().splitlines():
        m = re.match(r' IMG_([0-9A-Fa-f]{8}):0 "(.*?)"', ln)
        if m:
            existing[int(m.group(1), 16)] = m.group(2)

out = []
out.append('l_simp_chinese:')
out.append(' # ============================================================')
out.append(' # 海藻怡 —— 钢铁雄心4 ImGui 调试界面中文化 本地化文件')
out.append(' # 用法：直接修改引号内的文字；%s / %d / %.2f / ##ID 等占位符须原样保留。')
out.append(' # key 为原英文串的 FNV1a-32 哈希（IMG_xxxxxxxx），不要改 key。')
out.append(' # 带下划线 / GFX_ / 全大写的条目多为内部 ID，不一定显示，可不用翻译。')
out.append(' # ============================================================')
for s in order:
    h = fnv1a(s.encode('utf-8'))
    if h in existing:
        val = existing[h]
    else:
        val = AUTO.get(s, s)
    out.append(f' IMG_{h:08X}:0 "{esc(val)}" # {seen[s]} {s if s in AUTO else ""}'.rstrip())

data = ('\n'.join(out) + '\n').encode('utf-8-sig')
with open(OUT, 'wb') as f:
    f.write(data)
print('entries:', len(order), '->', OUT)
