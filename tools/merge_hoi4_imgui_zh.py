#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
merge_hoi4_imgui_zh.py — 把 jllkstea/hoi4-imgui-zh 的 ImGui 译文合并进
海藻怡的 hoi4_imgui_loc.yml（按英文原文的 FNV1a-32 哈希查表）。

规则：
  1. 已有词条全部保留，不覆盖用户现有译文；
  2. 参考词典里“我们已有但仍是英文原文”的词条，用参考译文补上；
  3. 参考词典里“我们完全没有”的词条，追加到 yml 末尾（含较新版本兼容项）；
  4. 按原英文串的首尾空白还原边界，清理参考译文里的 NUL / 对齐填充空格；
  5. 输出 UTF-8 带 BOM、LF 换行。

用法：
  python3 tools/merge_hoi4_imgui_zh.py --ref-dir /tmp/hoi4-imgui-zh \
      --yml release/plugins/hoi4_imgui_loc/hoi4_imgui_loc.yml
"""
import argparse
import json
import re
import sys

PREF_FILE_ORDER = ("postern.json", "steam.json", "sample.json")

# 同一原文在参考项目里有多个上下文译文，且我们当前没有该词条时的取舍
OVERRIDES = {
    "From": "原型号",  # 装备升级目标表（Variant / From / To / Transition）
}


def fnv_key(s: str) -> str:
    h = 2166136261
    for b in s.encode("utf-8"):
        h ^= b
        h = (h * 16777619) & 0xFFFFFFFF
    return f"IMG_{h:08X}"


def unescape(s: str) -> str:
    out, i = [], 0
    while i < len(s):
        if s[i] == "\\" and i + 1 < len(s):
            c = s[i + 1]
            out.append({"n": "\n", "t": "\t", '"': '"', "\\": "\\"}.get(c, c))
            i += 2
        else:
            out.append(s[i])
            i += 1
    return "".join(out)


def escape(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\t", "\\t")


def clean_translation(en: str, zh: str) -> str:
    """去掉 NUL 和参考工具的对齐填充空格，同时保留原文首尾空白。"""
    zh = zh.split("\x00", 1)[0]
    lead = re.match(r"^[ \t\r\n]*", en).group(0)
    trail = re.search(r"[ \t\r\n]*$", en).group(0)
    return lead + zh.strip(" \t\r\n") + trail


def load_reference(ref_dir: str) -> dict:
    trans = {}
    for fn in PREF_FILE_ORDER:
        path = f"{ref_dir}/{fn}"
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
        for rec in data["records"]:
            en, zh = rec[2], rec[3]
            if en not in trans:
                trans[en] = clean_translation(en, zh)
    trans.update(OVERRIDES)
    return trans


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ref-dir", required=True, help="hoi4-imgui-zh 源码目录")
    ap.add_argument("--yml", required=True, help="要就地更新的 hoi4_imgui_loc.yml")
    args = ap.parse_args()

    raw = open(args.yml, "rb").read()
    if not raw.startswith(b"\xef\xbb\xbf"):
        sys.exit("错误：yml 缺少 UTF-8 BOM")
    text = raw.decode("utf-8-sig").replace("\r\n", "\n")
    lines = text.split("\n")
    if lines and lines[-1] == "":
        lines.pop()

    pat = re.compile(r'^ (IMG_[0-9A-Fa-f]{8}):0 "(.*)"(?: #.*)?$')
    existing = {}
    for idx, line in enumerate(lines):
        m = pat.match(line)
        if m:
            existing[m.group(1)] = (idx, m.group(2), unescape(m.group(2)))

    ref = load_reference(args.ref_dir)
    added, filled, skipped = [], [], []
    for en, zh in ref.items():
        key = fnv_key(en)
        if key in existing:
            idx, raw_val, plain = existing[key]
            if plain == en and zh != en:
                # 已有词条当前译文就是英文原文，只替换引号里的值，保留注释
                old_line = lines[idx]
                prefix = old_line.split(':0 "', 1)[0] + ':0 "'
                suffix = old_line[old_line.rindex('"'):]
                lines[idx] = prefix + escape(zh) + suffix
                filled.append((key, en, zh))
            else:
                skipped.append((key, en, zh))
            continue
        added.append((key, en, zh))

    header = [
        " # ============================================================",
        " # 补全：参考 GitHub jllkstea/hoi4-imgui-zh v1.0.0 的 ImGui 词典",
        " # 仅追加缺失词条，已有译文未改动；# 后为英文原文备注",
        " # ============================================================",
    ]
    # 按英文原文排序，便于维护对照
    for key, en, zh in sorted(added, key=lambda x: x[1].lower()):
        note = en.replace("\\", "\\\\").replace("\n", "\\n").replace("\t", "\\t")
        lines.append(f' {key}:0 "{escape(zh)}" # hoi4-imgui-zh | {note}')
    if added:
        insert_at = len(lines) - len(added)
        lines[insert_at:insert_at] = header

    out = "\ufeff" + "\n".join(lines) + "\n"
    with open(args.yml, "wb") as f:
        f.write(out.encode("utf-8"))

    print(f"原有词条: {len(existing)}")
    print(f"参考原文: {len(ref)}")
    print(f"新增缺失词条: {len(added)}")
    print(f"补译已有英文占位词条: {len(filled)}")
    for k, en, zh in filled:
        print(f"  {k} {en!r} -> {zh!r}")
    print(f"已有译文保持不变: {len(skipped)}")
    print(f"写入完成: {args.yml}")


if __name__ == "__main__":
    main()