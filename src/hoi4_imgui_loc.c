/*
 * hoi4_imgui_loc.dll —— 钢铁雄心4 ImGui 调试界面中文化插件
 * 作者：海藻怡
 * SPDX-License-Identifier: MIT
 *
 * 原理：
 *   1) 由同目录的 version.dll 代理加载器自动从 <游戏目录>\plugins\*.dll 载入
 *      （version.dll 来源于钢4性能插件模组，仅借鉴其 DLL 代理加载特性，详见 THIRD_PARTY_NOTICES.md）
 *   2) 在 hoi4.exe 中 inline hook 各 ImGui 文本/控件入口，把英文硬编码字面量按 FNV1a-32 哈希
 *      查 hoi4_imgui_loc.yml，命中就把文本指针替换为本地化中文串后再交给原函数绘制
 *   3) hook ImFontAtlas::AddFontDefault，在调用原函数之前先 AddFont 注入中文字体，使其成为
 *      Fonts[0]（ImGui 默认字体），再把 ProggyClean 追加为 Fonts[1]；游戏启动期间会创建多个
 *      ImFontAtlas，本插件对每个新 atlas 分别注入
 *
 * yml 目录： <插件目录>\hoi4_imgui_loc\*.yml
 *   格式： l_simp_chinese:
 *            IMG_<8位十六进制 FNV1a 哈希>:0 "中文文本"
 *   支持标准 HOI4 本地化文件格式（UTF-8 BOM + LF），%s/%d/%.2f 等占位符与 ##ID 后缀须保留。
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hooks_gen.h"

/* ===================== 基础全局 ===================== */
static HMODULE   g_hmod = NULL;
static uintptr_t g_base = 0;          /* hoi4.exe 基址 */
static uint32_t  g_img_size = 0;      /* SizeOfImage */
static wchar_t   g_dll_dir[MAX_PATH]; /* 插件所在目录（含结尾反斜杠） */

/* ===================== 本地化哈希表 ===================== */
#define LOC_SLOTS 4096
typedef struct { uint32_t hash; char* val; } LocEntry;
static LocEntry g_loc[LOC_SLOTS];
static int g_loc_count = 0;

static uint32_t fnv1a(const char* s)
{
    uint32_t h = 2166136261u;
    while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; }
    return h;
}
static int fnv1a_safe(const char* s, uint32_t* out)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < 480; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (!c) { *out = h; return 1; }
        h ^= c; h *= 16777619u;
    }
    return 0;
}
static void loc_insert(uint32_t h, const char* val)
{
    if (!val || !val[0]) return;
    uint32_t i = h & (LOC_SLOTS - 1);
    for (int n = 0; n < LOC_SLOTS; ++n) {
        if (!g_loc[i].val) {
            g_loc[i].hash = h;
            g_loc[i].val = _strdup(val);
            g_loc_count++;
            return;
        }
        if (g_loc[i].hash == h) {   /* 覆盖旧值 */
            char* nv = _strdup(val);
            if (nv) { free(g_loc[i].val); g_loc[i].val = nv; }
            return;
        }
        i = (i + 1) & (LOC_SLOTS - 1);
    }
}
static char* loc_lookup(uint32_t h)
{
    uint32_t i = h & (LOC_SLOTS - 1);
    for (int n = 0; n < LOC_SLOTS; ++n) {
        if (!g_loc[i].val) return NULL;
        if (g_loc[i].hash == h) return g_loc[i].val;
        i = (i + 1) & (LOC_SLOTS - 1);
    }
    return NULL;
}

/* ===================== 配置 / 字体状态 ===================== */
static float   g_font_size = 18.0f;
static int     g_font_index = 0;      /* TTC 字体序号 */
static int     g_full_cjk = 1;        /* 1=全量 CJK 0x4E00-0x9FFF；0=仅拉丁/标点 */
static char    g_font_path[520] = {0};

static void*   g_ttf = NULL;
static size_t  g_ttf_size = 0;
static int     g_font_added = 0;
static volatile LONG g_files_state = 0;  /* 0未加载 1加载中 2完成 */
static HANDLE  g_log = INVALID_HANDLE_VALUE;
static wchar_t g_font_file[MAX_PATH] = {0};

static void logmsg(const char* fmt, ...)
{
    if (g_log == INVALID_HANDLE_VALUE) return;
    char buf[600];
    va_list ap;
    va_start(ap, fmt);
    int n = _vsnprintf(buf, sizeof(buf) - 2, fmt, ap);
    va_end(ap);
    if (n < 0) n = 0;
    buf[n++] = '\r'; buf[n++] = '\n';
    DWORD wr = 0;
    WriteFile(g_log, buf, (DWORD)n, &wr, NULL);
}

/* ImWchar = uint16_t（已通过 AddFont 内 EllipsisChar 为 word 验证） */
static const uint16_t g_ranges_full[] = {
    0x0020,0x007E, 0x00A0,0x00FF, 0x2000,0x206F,
    0x2190,0x21FF, 0x2200,0x22FF, 0x25A0,0x25FF,
    0x3000,0x303F, 0x4E00,0x9FFF, 0xFF00,0xFFEF, 0x0000
};
static const uint16_t g_ranges_small[] = {
    0x0020,0x007E, 0x00A0,0x00FF, 0x2000,0x206F,
    0x3000,0x303F, 0xFF00,0xFFEF, 0x0000
};

/* ===================== 文件读取辅助 ===================== */
static char* read_file_w(const wchar_t* path, size_t* out_size)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 48 * 1024 * 1024) { CloseHandle(h); return NULL; }
    DWORD n = (DWORD)sz.QuadPart;
    char* b = (char*)malloc(n + 1);
    if (!b) { CloseHandle(h); return NULL; }
    DWORD rd = 0;
    if (!ReadFile(h, b, n, &rd, NULL)) { free(b); CloseHandle(h); return NULL; }
    CloseHandle(h);
    b[rd] = 0;
    if (out_size) *out_size = rd;
    return b;
}
static void make_path(wchar_t* dst, const wchar_t* a, const wchar_t* b)
{
    lstrcpyW(dst, a);
    lstrcatW(dst, b);
}

/* ===================== ini 解析 ===================== */
static void trim_inplace(char* s)
{
    char* p = s;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n && (s[n-1] == ' ' || s[n-1] == '\t' || s[n-1] == '\r' || s[n-1] == '\n')) s[--n] = 0;
}
static void load_ini(void)
{
    wchar_t path[MAX_PATH];
    make_path(path, g_dll_dir, L"hoi4_imgui_loc.ini");
    char* buf = read_file_w(path, NULL);
    if (!buf) return;
    char* p = buf;
    while (*p) {
        char* line = p;
        while (*p && *p != '\n') p++;
        if (*p == '\n') *p++ = 0;
        trim_inplace(line);
        if (!line[0] || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char* key = line, *val = eq + 1;
        trim_inplace(key); trim_inplace(val);
        if (!_stricmp(key, "font_size")) { g_font_size = (float)atof(val); if (g_font_size < 8 || g_font_size > 64) g_font_size = 18.0f; }
        else if (!_stricmp(key, "font_index")) { g_font_index = atoi(val); if (g_font_index < 0 || g_font_index > 16) g_font_index = 0; }
        else if (!_stricmp(key, "full_cjk")) { g_full_cjk = atoi(val) ? 1 : 0; }
        else if (!_stricmp(key, "font_path")) { strncpy(g_font_path, val, sizeof(g_font_path) - 1); }
    }
    free(buf);
}

/* ===================== yml 解析 ===================== */
static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static void parse_yml(char* buf, size_t len)
{
    char* p = buf, *end = buf + len;
    if (len >= 3 && (uint8_t)p[0] == 0xEF && (uint8_t)p[1] == 0xBB && (uint8_t)p[2] == 0xBF) p += 3;
    while (p < end) {
        char* line = p;
        while (p < end && *p != '\n') p++;
        char* le = p;
        if (p < end) p++;
        if (le > line && le[-1] == '\r') le--;
        while (line < le && (*line == ' ' || *line == '\t')) line++;
        if (line >= le || *line == '#' || *line == '/') continue;
        char* colon = (char*)memchr(line, ':', (size_t)(le - line));
        if (!colon) continue;
        if (colon - line < 9 || memcmp(line, "IMG_", 4) != 0) continue;
        uint32_t h = 0; int ok = 1;
        for (char* q = line + 4; q < colon; ++q) {
            int v = hexval(*q);
            if (v < 0) { ok = 0; break; }
            h = (h << 4) | (uint32_t)v;
        }
        if (!ok) continue;
        char* q = colon + 1;
        while (q < le && *q >= '0' && *q <= '9') q++;   /* 可选 :0 版本号 */
        while (q < le && (*q == ' ' || *q == '\t')) q++;
        if (q >= le || *q != '"') continue;
        q++;
        char val[1024]; int vi = 0;
        while (q < le && *q != '"') {
            if (*q == '\\' && q + 1 < le) {
                q++;
                char c = *q;
                if (c == 'n') c = '\n';
                else if (c == 't') c = '\t';
                if (vi < (int)sizeof(val) - 1) val[vi++] = c;
                q++;
            } else {
                if (vi < (int)sizeof(val) - 1) val[vi++] = *q;
                q++;
            }
        }
        val[vi] = 0;
        if (vi > 0) loc_insert(h, val);
    }
}
static void load_yml_files(void)
{
    wchar_t pat[MAX_PATH], dir[MAX_PATH];
    make_path(dir, g_dll_dir, L"hoi4_imgui_loc\\");
    CreateDirectoryW(dir, NULL);
    lstrcpyW(pat, dir);
    lstrcatW(pat, L"*.yml");
    WIN32_FIND_DATAW fd;
    HANDLE fh = FindFirstFileW(pat, &fd);
    if (fh == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            wchar_t fp[MAX_PATH];
            lstrcpyW(fp, dir);
            lstrcatW(fp, fd.cFileName);
            size_t sz = 0;
            char* b = read_file_w(fp, &sz);
            if (b) { parse_yml(b, sz); free(b); }
        }
    } while (FindNextFileW(fh, &fd));
    FindClose(fh);
}

/* ===================== 字体文件加载 ===================== */
static int try_load_font(const wchar_t* path)
{
    size_t sz = 0;
    char* b = read_file_w(path, &sz);
    if (!b) return 0;
    /* 简单校验：TTF/OTF/TTC 文件头 */
    if (sz < 0x100) { free(b); return 0; }
    uint32_t tag = ((uint32_t)(uint8_t)b[0] << 24) | ((uint32_t)(uint8_t)b[1] << 16) |
                   ((uint32_t)(uint8_t)b[2] << 8) | (uint32_t)(uint8_t)b[3];
    if (tag != 0x00010000u && tag != 0x4F54544Fu /*OTTO*/ && tag != 0x74746366u /*ttcf*/) { free(b); return 0; }
    g_ttf = b;
    g_ttf_size = sz;
    lstrcpynW(g_font_file, path, MAX_PATH);
    return 1;
}
static void load_font_candidates(void)
{
    wchar_t path[MAX_PATH];
    /* 1) ini 指定路径（相对插件目录） */
    if (g_font_path[0]) {
        wchar_t wp[520];
        MultiByteToWideChar(CP_UTF8, 0, g_font_path, -1, wp, 520);
        if (wp[1] == L':' || wp[0] == L'\\') lstrcpyW(path, wp);
        else make_path(path, g_dll_dir, wp);
        if (try_load_font(path)) return;
    }
    /* 2) 插件目录下 hoi4_imgui_loc\font.ttf / font.ttc / font.otf */
    static const wchar_t* localnames[] = { L"hoi4_imgui_loc\\font.ttf", L"hoi4_imgui_loc\\font.ttc", L"hoi4_imgui_loc\\font.otf" };
    for (int i = 0; i < 3; ++i) {
        make_path(path, g_dll_dir, localnames[i]);
        if (try_load_font(path)) return;
    }
    /* 3) 系统字体 */
    wchar_t windir[MAX_PATH];
    if (!GetWindowsDirectoryW(windir, MAX_PATH)) return;
    lstrcatW(windir, L"\\Fonts\\");
    static const wchar_t* sysnames[] = { L"msyh.ttc", L"msyh.ttf", L"simhei.ttf", L"Deng.ttf", L"simsun.ttc" };
    for (int i = 0; i < 5; ++i) {
        make_path(path, windir, sysnames[i]);
        if (try_load_font(path)) return;
    }
}
static void load_all_files(void)
{
    if (InterlockedCompareExchange(&g_files_state, 1, 0) != 0) {
        while (g_files_state == 1) Sleep(1);
        return;
    }
    load_ini();
    load_yml_files();
    load_font_candidates();
    InterlockedExchange(&g_files_state, 2);
}

/* ===================== 文本翻译入口 ===================== */
static const char* tr(const char* s)
{
    if (!s) return s;
    /* 不再限制必须位于 hoi4.exe 静态区：部分界面文本（如 Characters 表里的 Advisor /
       Country leader / Converted）是运行时拼出的堆/栈字符串，同样需要按内容哈希替换。 */
    if (g_files_state != 2) load_all_files();
    uint32_t h;
    if (!fnv1a_safe(s, &h)) return s;
    char* t = loc_lookup(h);
    if (t) return t;
    /* 支持 "文本##ID" 写法：若整串没命中，尝试只翻译 ## 前部分并保留 ## 后缀 */
    const char* pp = strstr(s, "##");
    if (pp && pp > s && (size_t)(pp - s) < 400) {
        char head[400];
        size_t n = (size_t)(pp - s);
        memcpy(head, s, n); head[n] = 0;
        uint32_t h2;
        if (fnv1a_safe(head, &h2)) {
            char* t2 = loc_lookup(h2);
            if (t2) {
                static _Thread_local char tmp[1024];
                _snprintf(tmp, sizeof(tmp) - 1, "%s%s", t2, pp);
                tmp[sizeof(tmp) - 1] = 0;
                return tmp;
            }
        }
    }
    return s;
}

/* ===================== Hook 基建 ===================== */
typedef uint64_t (*fn4_t)(uint64_t, uint64_t, uint64_t, uint64_t);

#define ENUM_HOOKS(name, rva, code, reloc) HK_##name,
typedef enum { HOOK_LIST(ENUM_HOOKS) HK_COUNT } HookId;
#undef ENUM_HOOKS

static uint8_t* g_tramp[HK_COUNT];

static void write_abs_jmp(uint8_t* p, uint64_t target)
{
    p[0] = 0xFF; p[1] = 0x25; p[2] = p[3] = p[4] = p[5] = 0;
    memcpy(p + 6, &target, 8);
}
static uint8_t* alloc_near(uintptr_t target, size_t size)
{
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    uintptr_t start = target & ~(gran - 1);
    for (uintptr_t d = gran; d < 0x70000000ULL; d += gran) {
        for (int k = 0; k < 2; ++k) {
            uintptr_t a = k == 0 ? start + d : start - d;
            if (a < 0x10000) continue;
            MEMORY_BASIC_INFORMATION mbi;
            if (VirtualQuery((LPCVOID)a, &mbi, sizeof(mbi)) == 0) continue;
            if (mbi.State == MEM_FREE) {
                void* p = VirtualAlloc((LPVOID)a, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
                if (p) return (uint8_t*)p;
            }
        }
    }
    return NULL;
}
static int install_hook(HookId id, uint32_t rva, const uint8_t* code, uint32_t code_len,
                        const HookReloc* rel, uint32_t rel_cnt, void* detour)
{
    uintptr_t target = g_base + rva;
    uint8_t* blk = alloc_near(target, 0x1000);
    if (!blk) return 0;
    uint8_t* stub = blk;             /* 入口跳板：jmp detour */
    uint8_t* tramp = blk + 0x40;     /* 原函数序言：stolen bytes + jmp target+len */

    /* 组装 trampoline */
    memcpy(tramp, code, code_len);
    for (uint32_t i = 0; i < rel_cnt; ++i) {
        if (rel[i].disp_off == 0 && rel[i].orig_disp == 0 && rel[i].end_rva == 0) continue;
        uint64_t abs_target = (uint64_t)g_base + rel[i].end_rva + (int64_t)rel[i].orig_disp;
        uint64_t next = (uint64_t)(uintptr_t)(tramp + rel[i].disp_off + 4);
        int32_t nd = (int32_t)((int64_t)abs_target - (int64_t)next);
        memcpy(tramp + rel[i].disp_off, &nd, 4);
    }
    write_abs_jmp(tramp + code_len, (uint64_t)(target + code_len));

    /* 写入口跳板 */
    write_abs_jmp(stub, (uint64_t)(uintptr_t)detour);

    /* 打补丁：E9 rel32 + NOP */
    DWORD oldp = 0;
    if (!VirtualProtect((LPVOID)target, code_len, PAGE_EXECUTE_READWRITE, &oldp)) return 0;
    uint8_t* p = (uint8_t*)target;
    int64_t delta = (int64_t)(uintptr_t)stub - (int64_t)(target + 5);
    if (delta < -0x7FFFFFFFLL || delta > 0x7FFFFFFFLL) {
        VirtualProtect((LPVOID)target, code_len, oldp, &oldp);
        return 0;
    }
    p[0] = 0xE9;
    int32_t d32 = (int32_t)delta;
    memcpy(p + 1, &d32, 4);
    for (uint32_t i = 5; i < code_len; ++i) p[i] = 0x90;
    VirtualProtect((LPVOID)target, code_len, oldp, &oldp);
    FlushInstructionCache(GetCurrentProcess(), (LPCVOID)target, code_len);

    g_tramp[id] = tramp;
    return 1;
}

/* ===================== 字体注入 ===================== */
typedef void* (*addfont_t)(void* atlas, void* cfg);
static void* add_custom_font(void* atlas)
{
    if (!g_ttf || !g_ttf_size || !atlas) return NULL;
    uint8_t cfg[0x88];
    memset(cfg, 0, sizeof(cfg));
    *(void**)(cfg + 0x00)      = g_ttf;
    *(int*)(cfg + 0x08)        = (int)g_ttf_size;
    *(uint8_t*)(cfg + 0x0c)    = 0;            /* FontDataOwnedByAtlas=0：AddFont 会自行复制数据 */
    *(int*)(cfg + 0x10)        = g_font_index; /* FontNo */
    *(float*)(cfg + 0x14)      = g_font_size;  /* SizePixels */
    *(int*)(cfg + 0x18)        = 1;            /* OversampleH */
    *(int*)(cfg + 0x1c)        = 1;            /* OversampleV */
    *(uint8_t*)(cfg + 0x20)    = 1;            /* PixelSnapH */
    *(void**)(cfg + 0x38)      = (void*)(g_full_cjk ? g_ranges_full : g_ranges_small);
    *(float*)(cfg + 0x40)      = 0.0f;         /* GlyphMinAdvanceX */
    *(float*)(cfg + 0x44)      = 3.402823466e+38f; /* GlyphMaxAdvanceX = FLT_MAX */
    *(uint8_t*)(cfg + 0x48)    = 0;            /* MergeMode = false */
    *(uint32_t*)(cfg + 0x4c)   = 0;            /* FontBuilderFlags */
    *(float*)(cfg + 0x50)      = 1.0f;         /* RasterizerMultiply */
    *(uint16_t*)(cfg + 0x54)   = 0xffff;       /* EllipsisChar */
    addfont_t fn = (addfont_t)(g_base + 0x225eaf0u); /* ImFontAtlas::AddFont */
    void* ret = fn(atlas, cfg);
    return ret;
}

/* ===================== 各 Detour ===================== */
static uint64_t call_t(HookId id, uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    return ((fn4_t)(uintptr_t)g_tramp[id])(a, b, c, d);
}

static uint64_t det_textv(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return call_t(HK_TEXTV, a, b, c, d);
}
static uint64_t det_text_raw(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    const char* t = tr((const char*)(uintptr_t)a);
    if ((uint64_t)(uintptr_t)t != a) b = 0; /* text_end 指向原串，翻译后须置空重新 strlen */
    return call_t(HK_TEXT_RAW, (uint64_t)(uintptr_t)t, b, c, d);
}
static uint64_t det_text_c1(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    b = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)b);
    return call_t(HK_TEXT_C1, a, b, c, d);
}
static uint64_t det_text_c2(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    b = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)b);
    return call_t(HK_TEXT_C2, a, b, c, d);
}
static uint64_t det_text_lbl(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return call_t(HK_TEXT_LBL, a, b, c, d);
}
static uint64_t det_button(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return call_t(HK_BUTTON, a, b, c, d);
}
static uint64_t det_checkbox(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return call_t(HK_CHECKBOX, a, b, c, d);
}
static uint64_t det_selectable(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return call_t(HK_SELECTABLE, a, b, c, d);
}
static uint64_t det_collapse(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return call_t(HK_COLLAPSE, a, b, c, d);
}
static uint64_t det_begin(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return call_t(HK_BEGIN, a, b, c, d);
}
/* 游戏启动期间会创建多个 ImFontAtlas（日志已证实 AddFontDefault 被调用两次：先 fonts 0->1，
   随后又在一个新 atlas 上只建出 ProggyClean）。因此必须按 atlas 分别注入，而不是只做一次。 */
static void* g_atlases[16];
static int   g_atlas_count = 0;
static int atlas_register(void* a)
{
    for (int i = 0; i < g_atlas_count; ++i) if (g_atlases[i] == a) return 1;
    if (g_atlas_count < 16) g_atlases[g_atlas_count++] = a;
    return 0;
}
static uint64_t det_fontdef(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    if (g_files_state != 2) load_all_files();
    /* 关键：必须在 AddFontDefault 之前先加入中文字体，让它成为 Fonts[0]（ImGui 默认字体）。
       ImGui 的 io.FontDefault 为空时永远使用 Fonts[0]，后追加的字体不会被普通 Text 选中。
       每个新 atlas 都先加我们的字体，再执行原 AddFontDefault 追加 ProggyClean 作为 Fonts[1]。 */
    void* atlas = (void*)(uintptr_t)a;
    if (g_ttf && atlas && !atlas_register(atlas)) {
        int cnt_before = *(int*)((char*)atlas + 0x40);
        void* font = add_custom_font(atlas);
        int cnt_after = *(int*)((char*)atlas + 0x40);
        void* first = NULL;
        if (cnt_after > 0) {
            void** arr = *(void***)((char*)atlas + 0x48);
            if (arr) first = arr[0];
        }
        logmsg("AddFontDefault(pre) atlas=%p, add_custom_font -> %p (fonts %d->%d, first=%p) %s",
               atlas, font, cnt_before, cnt_after, first, font ? "OK" : "FAIL");
    }
    uint64_t r = call_t(HK_FONTDEF, a, b, c, d);
    if (atlas) {
        int cnt = *(int*)((char*)atlas + 0x40);
        void* first = NULL;
        if (cnt > 0) {
            void** arr = *(void***)((char*)atlas + 0x48);
            if (arr) first = arr[0];
        }
        logmsg("AddFontDefault(done) atlas=%p fonts=%d first=%p", atlas, cnt, first);
    }
    return r;
}

/* ===================== 安装全部 Hook ===================== */
static void* detour_table[HK_COUNT];
static const char* hook_name[HK_COUNT];

static void install_all_hooks(void)
{
#define FILL_HOOK(name, rva, code, reloc) \
    detour_table[HK_##name] = (void*)det_##name; \
    hook_name[HK_##name] = #name;
    /* 逐个显式映射（名称不一一对应，避免宏拼接出错） */
    detour_table[HK_TEXTV]      = (void*)det_textv;
    detour_table[HK_TEXT_RAW]   = (void*)det_text_raw;
    detour_table[HK_TEXT_C1]    = (void*)det_text_c1;
    detour_table[HK_TEXT_C2]    = (void*)det_text_c2;
    detour_table[HK_TEXT_LBL]   = (void*)det_text_lbl;
    detour_table[HK_BUTTON]     = (void*)det_button;
    detour_table[HK_CHECKBOX]   = (void*)det_checkbox;
    detour_table[HK_SELECTABLE] = (void*)det_selectable;
    detour_table[HK_COLLAPSE]   = (void*)det_collapse;
    detour_table[HK_BEGIN]      = (void*)det_begin;
    detour_table[HK_FONTDEF]    = (void*)det_fontdef;

    uint32_t rva; const uint8_t* code; uint32_t clen; const HookReloc* rel; uint32_t rcnt;
#define DO_INSTALL(name, RVA, CODE, RELOC) \
    rva = (uint32_t)(RVA); code = (CODE); clen = (uint32_t)sizeof(CODE); \
    rel = (RELOC); rcnt = (uint32_t)(sizeof(RELOC)/sizeof(HookReloc)); \
    { int _ok = install_hook(HK_##name, rva, code, clen, rel, rcnt, detour_table[HK_##name]); \
      logmsg("hook %-10s rva=0x%x -> %s", #name, rva, _ok ? "OK" : "FAIL"); }
    HOOK_LIST(DO_INSTALL)
#undef DO_INSTALL
}
#undef FILL_HOOK

/* ===================== 初始化 ===================== */
static void init_base_and_dirs(HINSTANCE hinst)
{
    g_hmod = hinst;
    g_base = (uintptr_t)GetModuleHandleW(NULL);
    if (g_base) {
        IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)g_base;
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(g_base + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE) g_img_size = nt->OptionalHeader.SizeOfImage;
        }
    }
    if (!g_img_size) g_img_size = 0x4000000;
    wchar_t p[MAX_PATH];
    DWORD n = GetModuleFileNameW(hinst, p, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        int i = (int)n - 1;
        while (i > 0 && p[i] != L'\\' && p[i] != L'/') i--;
        if (i > 0) { p[i + 1] = 0; lstrcpyW(g_dll_dir, p); }
    }
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst);
        init_base_and_dirs(hinst);
        if (!g_base) return FALSE;
        {
            wchar_t lp[MAX_PATH];
            make_path(lp, g_dll_dir, L"hoi4_imgui_loc.log");
            g_log = CreateFileW(lp, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        }
        logmsg("hoi4_imgui_loc start: base=0x%llx size=0x%x", (unsigned long long)g_base, g_img_size);
        load_all_files();       /* 读取 ini / yml / 字体文件（均为 kernel32 文件 API） */
        {
            char fpath[520]; fpath[0] = 0;
            if (g_font_file[0]) WideCharToMultiByte(CP_ACP, 0, g_font_file, -1, fpath, sizeof(fpath), NULL, NULL);
            logmsg("files: loc_entries=%d font=%s size=%u font_size=%.1f font_index=%d full_cjk=%d",
                   g_loc_count, fpath[0] ? fpath : "(none)", (unsigned)g_ttf_size, g_font_size, g_font_index, g_full_cjk);
        }
        install_all_hooks();    /* 安装 ImGui 文本/控件/字体 Hook */
        logmsg("init done");
    }
    return TRUE;
}
