/* 自动生成：hooks_gen.h（gen_hooks.py） */
#ifndef HOOKS_GEN_H
#define HOOKS_GEN_H
#include <stdint.h>

typedef struct { uint16_t disp_off; int32_t orig_disp; uint32_t end_rva; } HookReloc;
typedef struct {
    uint32_t rva;            /* 函数入口 RVA */
    const uint8_t* code;     /* 被搬移的原始序言字节 */
    uint32_t code_len;
    const HookReloc* reloc;
    uint32_t reloc_cnt;
} HookDef;

/* TEXTV: RVA 0x2261fc0 ImGui::TextV(fmt, va_list) stolen=11 */
static const uint8_t hk_textv_code[] = { 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8B, 0x05, 0xB5, 0xE4, 0x2A, 0x01 };
static const HookReloc hk_textv_reloc[] = { { 7, 19588277, 0x2261fcbu } };

/* TEXTWRAP: RVA 0x2256950 ImGui::TextWrapped(fmt, ...) stolen=7 */
static const uint8_t hk_textwrap_code[] = { 0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x4B, 0x08 };
static const HookReloc hk_textwrap_reloc[] = { {0,0,0} };

/* TEXT_RAW: RVA 0x2261fb0 TextEx 薄包装 (text, text_end) stolen=6 */
static const uint8_t hk_text_raw_code[] = { 0x41, 0xB8, 0x01, 0x00, 0x00, 0x00 };
static const HookReloc hk_text_raw_reloc[] = { {0,0,0} };

/* TEXT_EX: RVA 0x2261b70 ImGui::TextEx 最终文本入口 (TextV/TextUnformatted 共用) stolen=5 */
static const uint8_t hk_text_ex_code[] = { 0x4C, 0x8B, 0xDC, 0x55, 0x53 };
static const HookReloc hk_text_ex_reloc[] = { {0,0,0} };

/* BEGINCOMBO: RVA 0x22555a0 ImGui::BeginCombo(label, preview, flags) stolen=7 */
static const uint8_t hk_begincombo_code[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x20 };
static const HookReloc hk_begincombo_reloc[] = { {0,0,0} };

/* INPUTTEXT: RVA 0x2259f00 ImGui::InputText(label, buf, size, flags, cb, data) stolen=12 */
static const uint8_t hk_inputtext_code[] = { 0x48, 0x83, 0xEC, 0x58, 0x48, 0x8B, 0x84, 0x24, 0x88, 0x00, 0x00, 0x00 };
static const HookReloc hk_inputtext_reloc[] = { {0,0,0} };

/* RADIOBUTTON: RVA 0x225d990 ImGui::RadioButton(label, active) stolen=5 */
static const uint8_t hk_radiobutton_code[] = { 0x48, 0x8B, 0xC4, 0x55, 0x53 };
static const HookReloc hk_radiobutton_reloc[] = { {0,0,0} };

/* TABITEM: RVA 0x2256780 ImGui::BeginTabItem(label, p_open, flags) stolen=5 */
static const uint8_t hk_tabitem_code[] = { 0x48, 0x89, 0x5C, 0x24, 0x10 };
static const HookReloc hk_tabitem_reloc[] = { {0,0,0} };

/* TEXT_C1: RVA 0x22620c0 (?, fmt, ...) -> 0x2262b80 stolen=5 */
static const uint8_t hk_text_c1_code[] = { 0x48, 0x89, 0x54, 0x24, 0x10 };
static const HookReloc hk_text_c1_reloc[] = { {0,0,0} };

/* TEXT_C2: RVA 0x2262150 (?, fmt, ...) -> 0x2262c40 stolen=5 */
static const uint8_t hk_text_c2_code[] = { 0x48, 0x89, 0x54, 0x24, 0x10 };
static const HookReloc hk_text_c2_reloc[] = { {0,0,0} };

/* TEXT_LBL: RVA 0x22620f0 (label) -> 0x2262180 stolen=6 */
static const uint8_t hk_text_lbl_code[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 };
static const HookReloc hk_text_lbl_reloc[] = { {0,0,0} };

/* BUTTON: RVA 0x2256b60 ImGui::Button(label) stolen=8 */
static const uint8_t hk_button_code[] = { 0x45, 0x33, 0xC0, 0xE9, 0x48, 0x05, 0x00, 0x00 };
static const HookReloc hk_button_reloc[] = { { 4, 1352, 0x2256b68u } };

/* CHECKBOX: RVA 0x2257380 ImGui::Checkbox(label, bool*) stolen=5 */
static const uint8_t hk_checkbox_code[] = { 0x48, 0x8B, 0xC4, 0x53, 0x55 };
static const HookReloc hk_checkbox_reloc[] = { {0,0,0} };

/* SELECTABLE: RVA 0x225e870 ImGui::Selectable(label, ...) stolen=7 */
static const uint8_t hk_selectable_code[] = { 0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, 0x18 };
static const HookReloc hk_selectable_reloc[] = { {0,0,0} };

/* COLLAPSE: RVA 0x2257ba0 CollapsingHeader(label, flags) stolen=5 */
static const uint8_t hk_collapse_code[] = { 0x48, 0x89, 0x5C, 0x24, 0x08 };
static const HookReloc hk_collapse_reloc[] = { {0,0,0} };

/* TREENODE: RVA 0x2262180 ImGui::TreeNodeBehavior(id, flags, label, label_end) stolen=5 */
static const uint8_t hk_treenode_code[] = { 0x4C, 0x89, 0x4C, 0x24, 0x20 };
static const HookReloc hk_treenode_reloc[] = { {0,0,0} };

/* BEGIN: RVA 0x223b300 ImGui::Begin(name, p_open, flags) stolen=5 */
static const uint8_t hk_begin_code[] = { 0x4C, 0x8B, 0xDC, 0x55, 0x53 };
static const HookReloc hk_begin_reloc[] = { {0,0,0} };

/* FONTDEF: RVA 0x22655d0 ImFontAtlas::AddFontDefault(cfg) stolen=5 */
static const uint8_t hk_fontdef_code[] = { 0x4C, 0x8B, 0xDC, 0x55, 0x53 };
static const HookReloc hk_fontdef_reloc[] = { {0,0,0} };

typedef struct { const char* name; HookDef def; } HookEntry;
#define HOOK_LIST(X) \
    X(TEXTV, 0x2261fc0u, hk_textv_code, hk_textv_reloc) \
    X(TEXTWRAP, 0x2256950u, hk_textwrap_code, hk_textwrap_reloc) \
    X(TEXT_RAW, 0x2261fb0u, hk_text_raw_code, hk_text_raw_reloc) \
    X(TEXT_EX, 0x2261b70u, hk_text_ex_code, hk_text_ex_reloc) \
    X(BEGINCOMBO, 0x22555a0u, hk_begincombo_code, hk_begincombo_reloc) \
    X(INPUTTEXT, 0x2259f00u, hk_inputtext_code, hk_inputtext_reloc) \
    X(RADIOBUTTON, 0x225d990u, hk_radiobutton_code, hk_radiobutton_reloc) \
    X(TABITEM, 0x2256780u, hk_tabitem_code, hk_tabitem_reloc) \
    X(TEXT_C1, 0x22620c0u, hk_text_c1_code, hk_text_c1_reloc) \
    X(TEXT_C2, 0x2262150u, hk_text_c2_code, hk_text_c2_reloc) \
    X(TEXT_LBL, 0x22620f0u, hk_text_lbl_code, hk_text_lbl_reloc) \
    X(BUTTON, 0x2256b60u, hk_button_code, hk_button_reloc) \
    X(CHECKBOX, 0x2257380u, hk_checkbox_code, hk_checkbox_reloc) \
    X(SELECTABLE, 0x225e870u, hk_selectable_code, hk_selectable_reloc) \
    X(COLLAPSE, 0x2257ba0u, hk_collapse_code, hk_collapse_reloc) \
    X(TREENODE, 0x2262180u, hk_treenode_code, hk_treenode_reloc) \
    X(BEGIN, 0x223b300u, hk_begin_code, hk_begin_reloc) \
    X(FONTDEF, 0x22655d0u, hk_fontdef_code, hk_fontdef_reloc) \

#endif
