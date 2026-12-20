# -*- coding: utf-8 -*-
# 生成 hooks_gen.h：从 hoi4.exe 提取各 Hook 目标的函数序言字节 + RIP 相对重定位信息
# -*- coding: utf-8 -*-
# 用法: python gen_hooks.py <hoi4.exe 路径> [输出 hooks_gen.h 路径]
# 依赖: pip install capstone
from capstone import *
from capstone.x86 import *
import sys

if len(sys.argv) < 2:
    raise SystemExit('usage: python gen_hooks.py <hoi4.exe> [out_hooks_gen.h]')
EXE = sys.argv[1]
OUT = sys.argv[2] if len(sys.argv) > 2 else 'hooks_gen.h'
data = open(EXE, 'rb').read()
# 本工具仅针对下面这一版 hoi4.exe（.text 节 VA=0x1000, Raw=0x400）的 RVA 偏移换算
def rva2off(r): return 0x400 + (r - 0x1000)

TARGETS = [
    ('TEXTV',      0x225b7a0, 'ImGui::TextV(fmt, va_list)'),
    ('TEXT_RAW',   0x225b790, 'TextEx 薄包装 (text, text_end)'),
    ('TEXT_EX',    0x225b350, 'ImGui::TextEx 最终文本入口 (TextV/TextUnformatted 共用)'),
    ('INPUTTEXT',  0x22536e0, 'ImGui::InputText(label, buf, size, flags, cb, data)'),
    ('RADIOBUTTON',0x2257170, 'ImGui::RadioButton(label, active)'),
    ('TABITEM',    0x224ff60, 'ImGui::BeginTabItem(label, p_open, flags)'),
    ('TEXT_C1',    0x225b8a0, '(?, fmt, ...) -> 0x225c360'),
    ('TEXT_C2',    0x225b930, '(?, fmt, ...) -> 0x225c420'),
    ('TEXT_LBL',   0x225b8d0, '(label) -> 0x225b960'),
    ('BUTTON',     0x2250340, 'ImGui::Button(label)'),
    ('CHECKBOX',   0x2250b60, 'ImGui::Checkbox(label, bool*)'),
    ('SELECTABLE', 0x2258050, 'ImGui::Selectable(label, ...)'),
    ('COLLAPSE',   0x2251380, 'CollapsingHeader(label, flags)'),
    ('TREENODE',   0x225b960, 'ImGui::TreeNodeBehavior(id, flags, label, label_end)'),
    ('BEGIN',      0x2234b30, 'ImGui::Begin(name, p_open, flags)'),
    ('FONTDEF',    0x225edb0, 'ImFontAtlas::AddFontDefault(cfg)'),
]

md = Cs(CS_ARCH_X86, CS_MODE_64)
md.detail = True

out = []
out.append('/* 自动生成：hooks_gen.h（gen_hooks.py） */')
out.append('#ifndef HOOKS_GEN_H')
out.append('#define HOOKS_GEN_H')
out.append('#include <stdint.h>')
out.append('')
out.append('typedef struct { uint16_t disp_off; int32_t orig_disp; uint32_t end_rva; } HookReloc;')
out.append('typedef struct {')
out.append('    uint32_t rva;            /* 函数入口 RVA */')
out.append('    const uint8_t* code;     /* 被搬移的原始序言字节 */')
out.append('    uint32_t code_len;')
out.append('    const HookReloc* reloc;')
out.append('    uint32_t reloc_cnt;')
out.append('} HookDef;')
out.append('')

for name, rva, desc in TARGETS:
    o = rva2off(rva)
    stolen = []
    total = 0
    relocs = []
    for ins in md.disasm(data[o:o+64], rva):
        stolen.append(ins)
        total += ins.size
        if ins.mnemonic == 'mov' or True:
            pass
        # 检测 RIP 相对内存操作数
        for op in ins.operands:
            if op.type == X86_OP_MEM and op.mem.base == X86_REG_RIP:
                relocs.append((ins.address - rva + ins.disp_offset, ins.disp, ins.address + ins.size))
        # 检测 E8/E9 相对跳转（thunk 函数）
        ib = data[o + (ins.address - rva)]
        if ins.mnemonic in ('jmp', 'call') and ib in (0xE8, 0xE9) and ins.size == 5:
            tgt = int(ins.op_str, 16)
            relocs.append((ins.address - rva + 1, tgt - (ins.address + ins.size), ins.address + ins.size))
        if total >= 5:
            break
    code = data[o:o+total]
    out.append(f'/* {name}: RVA 0x{rva:x} {desc} stolen={total} */')
    out.append(f'static const uint8_t hk_{name.lower()}_code[] = {{ ' + ', '.join(f'0x{b:02X}' for b in code) + ' };')
    if relocs:
        out.append(f'static const HookReloc hk_{name.lower()}_reloc[] = {{ ' + ', '.join(f'{{ {off}, {disp}, 0x{end:x}u }}' for off, disp, end in relocs) + ' };')
    else:
        out.append(f'static const HookReloc hk_{name.lower()}_reloc[] = {{ {{0,0,0}} }};')
    out.append('')
    print(f'{name:10s} {rva:#x} stolen={total} relocs={len(relocs)}')

out.append('typedef struct { const char* name; HookDef def; } HookEntry;')
out.append('#define HOOK_LIST(X) \\')
for i, (name, rva, desc) in enumerate(TARGETS):
    out.append(f'    X({name}, 0x{rva:x}u, hk_{name.lower()}_code, hk_{name.lower()}_reloc) \\')
out.append('')
out.append('#endif')
open(OUT, 'w', encoding='utf-8').write('\n'.join(out) + '\n')
print('written', OUT)
