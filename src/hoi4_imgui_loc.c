/*
 * hoi4_imgui_loc.dll —— 钢铁雄心4 ImGui 调试界面中文化插件
 * 作者：海藻怡
 * SPDX-License-Identifier: MIT
 *
 * 原理：
 *   1) 由同目录的 version.dll 代理加载器自动从 <游戏目录>\plugins\*.dll 载入
 *      （version.dll 来源于钢4性能插件模组，仅借鉴其 DLL 代理加载特性，详见 THIRD_PARTY_NOTICES.md）
 *   2) 在 hoi4.exe 中 inline hook 各 ImGui 文本/控件入口（TextV/TextEx/InputText/RadioButton/
 *      BeginTabItem 等），把文本交给 loc_engine 翻译：先查 hoi4_imgui_loc.yml 哈希词典与
 *      hoi4_imgui_dynamic.yml 显式键值表，再查游戏原版 simp_chinese 本地化，最后做国家 TAG/
 *      AI 战略/调试拼接串等动态规则替换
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
#include <shlobj.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hooks_gen.h"
#include "loc_engine.h"

/* ===================== 基础全局 ===================== */
static HMODULE   g_hmod = NULL;
static uintptr_t g_base = 0;          /* hoi4.exe 基址 */
static uint32_t  g_img_size = 0;      /* SizeOfImage */
static wchar_t   g_dll_dir[MAX_PATH]; /* 插件所在目录（含结尾反斜杠） */

/* ===================== 本地化引擎 ===================== */
static LocEngine g_eng = {0};
static int g_use_game_loc = 1;        /* 1=读取原版+模组 simp_chinese 本地化 */
static int g_only_enabled_mods = 1;   /* 1=只读取启动器 dlc_load.json 中启用的模组 */
#define MAX_ENABLED_MODS 256
static char g_enabled_mods[MAX_ENABLED_MODS][260];
static int g_enabled_mod_count = 0;
static int g_enabled_filter_active = 0;
static int g_game_loc_files = 0;
static int g_game_loc_keys = 0;
static int g_mod_loc_files = 0;
static int g_mod_loc_dirs = 0;
static int g_theater_aliases = 0;
static wchar_t g_game_dir[MAX_PATH] = {0};
static wchar_t g_scanned_dirs[128][768];
static int g_scanned_dir_count = 0;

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

static void wpath_to_utf8(const wchar_t* w, char* out, int cap)
{
    out[0] = 0;
    if (w && cap > 0) WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, NULL, NULL);
}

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
        else if (!_stricmp(key, "use_game_loc")) { g_use_game_loc = atoi(val) ? 1 : 0; }
        else if (!_stricmp(key, "only_enabled_mods")) { g_only_enabled_mods = atoi(val) ? 1 : 0; }
    }
    free(buf);
}

/* ===================== 本地化文件加载 ===================== */
static void load_plugin_yml_files(void)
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
            if (b) {
                /* 动态键值表单独用 kv 解析；IMG_ 哈希表用原解析器 */
                loc_parse_img_yml(g_eng.img_map, b, sz);
                free(b);
            }
        }
    } while (FindNextFileW(fh, &fd));
    FindClose(fh);
}

/* 读取插件附带显式键值表：AI 战略键 / AI 定位键 / 顾问子类型 / 缺失科技补译 */
static void load_dynamic_key_file(void)
{
    wchar_t fp[MAX_PATH];
    make_path(fp, g_dll_dir, L"hoi4_imgui_loc\\hoi4_imgui_dynamic.yml");
    size_t sz = 0;
    char* b = read_file_w(fp, &sz);
    if (!b) {
        char p8[MAX_PATH * 3];
        wpath_to_utf8(fp, p8, sizeof(p8));
        logmsg("dynamic yml: not found (%s)", p8);
        return;
    }
    loc_parse_kv_yml(g_eng.dyn_map, b, sz, 1);
    free(b);
}

/* 从 hoi4.exe 路径推导游戏根目录（带结尾反斜杠） */
static void derive_game_dir(void)
{
    wchar_t exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        int i = (int)n - 1;
        while (i > 0 && exe[i] != L'\\' && exe[i] != L'/') i--;
        if (i > 0) {
            exe[i + 1] = 0;
            lstrcpyW(g_game_dir, exe);
            return;
        }
    }
    /* 退路：插件目录上一级（plugins\ 的父目录） */
    lstrcpyW(g_game_dir, g_dll_dir);
    int len = (int)lstrlenW(g_game_dir);
    while (len > 0 && g_game_dir[len - 1] != L'\\' && g_game_dir[len - 1] != L'/') len--;
    if (len > 0) g_game_dir[len] = 0;
    len = (int)lstrlenW(g_game_dir);
    while (len > 0 && g_game_dir[len - 1] != L'\\' && g_game_dir[len - 1] != L'/') len--;
    if (len > 0) g_game_dir[len] = 0;
}

/* ===================== 本地化：原版 + 模组 simp_chinese 扫描 ===================== */
static void wcopy(wchar_t* dst, size_t cap, const wchar_t* src)
{
    size_t i = 0;
    if (!dst || cap == 0) return;
    if (src) { while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; } }
    dst[i] = 0;
}
static void wcat(wchar_t* dst, size_t cap, const wchar_t* src)
{
    size_t n;
    if (!dst || !src || cap == 0) return;
    n = (size_t)lstrlenW(dst);
    while (*src && n + 1 < cap) dst[n++] = *src++;
    dst[n] = 0;
}
static int dir_mark_seen(const wchar_t* dir)
{
    wchar_t norm[768];
    size_t i, n = 0;
    for (i = 0; dir && dir[i] && n + 1 < 768; i++) {
        wchar_t c = dir[i];
        if (c == L'/') c = L'\\';
        norm[n++] = c;
    }
    norm[n] = 0;
    while (n > 0 && norm[n - 1] == L'\\') norm[--n] = 0;
    for (i = 0; i < (size_t)g_scanned_dir_count; i++) {
        if (_wcsicmp(g_scanned_dirs[i], norm) == 0) return 1;
    }
    if (g_scanned_dir_count < 128) {
        wcopy(g_scanned_dirs[g_scanned_dir_count], 768, norm);
        g_scanned_dir_count++;
    }
    return 0;
}

/* 递归扫描目录下所有 *.yml；overwrite=1 供模组覆盖原版/旧模组条目 */
static void scan_yml_tree(const wchar_t* dir, int depth, int overwrite, int* file_counter)
{
    wchar_t base[1024], pat[1024], fp[1024];
    WIN32_FIND_DATAW fd;
    HANDLE fh;
    if (!dir || depth > 4) return;
    wcopy(base, 1024, dir);
    if (base[0] && base[lstrlenW(base) - 1] != L'\\') wcat(base, 1024, L"\\");
    wcopy(pat, 1024, base);
    wcat(pat, 1024, L"*.yml");
    fh = FindFirstFileW(pat, &fd);
    if (fh != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                wcopy(fp, 1024, base);
                wcat(fp, 1024, fd.cFileName);
                size_t sz = 0;
                char* b = read_file_w(fp, &sz);
                if (b) {
                    loc_parse_kv_yml(g_eng.auto_map, b, sz, overwrite);
                    if (file_counter) (*file_counter)++;
                    free(b);
                }
            }
        } while (FindNextFileW(fh, &fd));
        FindClose(fh);
    }
    if (depth < 4) {
        wcopy(pat, 1024, base);
        wcat(pat, 1024, L"*");
        fh = FindFirstFileW(pat, &fd);
        if (fh != INVALID_HANDLE_VALUE) {
            do {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                    lstrcmpW(fd.cFileName, L".") != 0 && lstrcmpW(fd.cFileName, L"..") != 0) {
                    wcopy(fp, 1024, base);
                    wcat(fp, 1024, fd.cFileName);
                    wcat(fp, 1024, L"\\");
                    scan_yml_tree(fp, depth + 1, overwrite, file_counter);
                }
            } while (FindNextFileW(fh, &fd));
            FindClose(fh);
        }
    }
}

/* 检查一个模组根目录下的 localisation\simp_chinese，并递归读取其 yml 子目录 */
static void scan_mod_entry(const wchar_t* mod_path)
{
    wchar_t loc[1024];
    DWORD attr;
    if (!mod_path || !*mod_path) return;
    wcopy(loc, 1024, mod_path);
    while (lstrlenW(loc) > 0 && (loc[lstrlenW(loc) - 1] == L'\\' || loc[lstrlenW(loc) - 1] == L'/')) {
        loc[lstrlenW(loc) - 1] = 0;
    }
    wcat(loc, 1024, L"\\localisation\\simp_chinese\\");
    attr = GetFileAttributesW(loc);
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) return;
    if (dir_mark_seen(loc)) return;
    g_mod_loc_dirs++;
    {
        char d8[2048];
        wpath_to_utf8(loc, d8, sizeof(d8));
        logmsg("mod loc dir: %s", d8);
    }
    scan_yml_tree(loc, 0, 1, &g_mod_loc_files);
}

/* 从 .mod 描述符里取 path="..." */
static int mod_desc_path(const char* buf, wchar_t* out, int cap)
{
    const char* p = buf;
    if (!buf || !out || cap <= 0) return 0;
    while (*p) {
        const char* le = p;
        const char* q;
        while (*le && *le != '\n' && *le != '\r') le++;
        q = p;
        while (q < le && (*q == ' ' || *q == '\t')) q++;
        if (le - q >= 4 && strncmp(q, "path", 4) == 0 &&
            (q[4] == ' ' || q[4] == '\t' || q[4] == '=')) {
            const char* eq = q + 4;
            while (eq < le && *eq != '=') eq++;
            if (eq < le) {
                const char* s;
                const char* e;
                int n, m, i;
                wchar_t w[768];
                eq++;
                while (eq < le && (*eq == ' ' || *eq == '\t')) eq++;
                s = eq;
                if (s < le && *s == '"') {
                    s++;
                    e = s;
                    while (e < le && *e != '"') e++;
                } else {
                    e = s;
                    while (e < le && *e != ' ' && *e != '\t' && *e != '#' && *e != '\r') e++;
                }
                n = (int)(e - s);
                if (n > 0 && n < 700) {
                    m = MultiByteToWideChar(CP_UTF8, 0, s, n, w, 767);
                    if (m > 0) {
                        w[m] = 0;
                        for (i = 0; i < m; i++) if (w[i] == L'/') w[i] = L'\\';
                        wcopy(out, (size_t)cap, w);
                        return 1;
                    }
                }
            }
        }
        p = le;
        while (*p == '\r' || *p == '\n') p++;
    }
    return 0;
}

static void resolve_mod_path(const wchar_t* raw, const wchar_t* mod_root, wchar_t* out, int cap)
{
    wchar_t parent[1024];
    const wchar_t* rel = raw;
    int abs_path = (raw[0] && raw[1] == L':') ||
                   (raw[0] == L'\\' && raw[1] == L'\\') || raw[0] == L'\\';
    if (abs_path) { wcopy(out, (size_t)cap, raw); return; }
    if ((rel[0] == L'm' || rel[0] == L'M') && (rel[1] == L'o' || rel[1] == L'O') &&
        (rel[2] == L'd' || rel[2] == L'D') && rel[3] == L'\\') rel += 4;
    wcopy(parent, 1024, mod_root);
    while (lstrlenW(parent) > 0 && (parent[lstrlenW(parent) - 1] == L'\\' || parent[lstrlenW(parent) - 1] == L'/')) {
        parent[lstrlenW(parent) - 1] = 0;
    }
    {
        int n = (int)lstrlenW(parent);
        while (n > 0 && parent[n - 1] != L'\\' && parent[n - 1] != L'/') n--;
        parent[n] = 0; /* 保留父目录结尾反斜杠 */
    }
    wcopy(out, (size_t)cap, parent);
    wcat(out, (size_t)cap, rel);
}

static int get_documents_dir(wchar_t* out, int cap);

/* 把模组描述符名/目录名归一化为小写比较键（去掉 .mod 后缀，只保留最后一段） */
static void norm_enabled_name(const char* src, char* dst, size_t cap)
{
    const char* base = src;
    const char* p;
    size_t n, i;
    if (!dst || cap == 0) return;
    for (p = src; *p; ++p) if (*p == '/' || *p == '\\') base = p + 1;
    n = strlen(base);
    if (n >= 4 && _stricmp(base + n - 4, ".mod") == 0) n -= 4;
    if (n >= cap) n = cap - 1;
    for (i = 0; i < n; ++i) {
        char c = base[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        dst[i] = c;
    }
    dst[n] = 0;
}

static int parse_enabled_mods_json(const char* buf)
{
    const char* p;
    if (!buf) return -1;
    p = strstr(buf, "\"enabled_mods\"");
    if (!p) return -1;
    p = strchr(p, '[');
    if (!p) return -1;
    p++;
    g_enabled_mod_count = 0;
    while (*p) {
        while (*p && *p != '"' && *p != ']') p++;
        if (*p != '"') break;
        p++;
        {
            char raw[512], norm[260];
            size_t n = 0;
            while (*p && *p != '"') {
                char c = *p++;
                if (c == '\\' && *p) {
                    c = *p++;
                    if (c == 'n') c = '\n';
                    else if (c == 't') c = '\t';
                }
                if (n < sizeof(raw) - 1) raw[n++] = c;
            }
            if (*p == '"') p++;
            raw[n] = 0;
            norm_enabled_name(raw, norm, sizeof(norm));
            if (norm[0] && g_enabled_mod_count < MAX_ENABLED_MODS) {
                strncpy(g_enabled_mods[g_enabled_mod_count], norm, sizeof(g_enabled_mods[0]) - 1);
                g_enabled_mods[g_enabled_mod_count][sizeof(g_enabled_mods[0]) - 1] = 0;
                g_enabled_mod_count++;
            }
        }
    }
    return g_enabled_mod_count;
}

/* 读取启动器写入的 dlc_load.json 中 enabled_mods 列表；成功返回条数（可为 0），失败返回 -1 */
static int load_enabled_mods_file(void)
{
    wchar_t docs[MAX_PATH], fp[2048];
    char* b = NULL;
    size_t sz = 0;
    int r;
    if (get_documents_dir(docs, MAX_PATH)) {
        wcopy(fp, 2048, docs);
        wcat(fp, 2048, L"\\Paradox Interactive\\Hearts of Iron IV\\dlc_load.json");
        b = read_file_w(fp, &sz);
    }
    if (!b && g_game_dir[0]) {
        wcopy(fp, 2048, g_game_dir);
        wcat(fp, 2048, L"dlc_load.json");
        b = read_file_w(fp, &sz);
    }
    if (!b) return -1;
    r = parse_enabled_mods_json(b);
    free(b);
    return r;
}

static int mod_name_enabled(const wchar_t* name_w)
{
    char u8[512], norm[260];
    int m, i;
    if (!g_enabled_filter_active) return 1;
    m = WideCharToMultiByte(CP_UTF8, 0, name_w, -1, u8, sizeof(u8), NULL, NULL);
    if (m <= 0) return 0;
    norm_enabled_name(u8, norm, sizeof(norm));
    for (i = 0; i < g_enabled_mod_count; ++i) {
        if (strcmp(g_enabled_mods[i], norm) == 0) return 1;
    }
    return 0;
}

/* 扫描一个 mod 根目录：直接子文件夹 + *.mod 描述符里的 path */
static void scan_mod_root(const wchar_t* mod_root)
{
    wchar_t base[1024], pat[1024];
    DWORD attr;
    WIN32_FIND_DATAW fd;
    HANDLE fh;
    if (!mod_root || !*mod_root) return;
    attr = GetFileAttributesW(mod_root);
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) return;
    wcopy(base, 1024, mod_root);
    if (base[0] && base[lstrlenW(base) - 1] != L'\\') wcat(base, 1024, L"\\");

    wcopy(pat, 1024, base);
    wcat(pat, 1024, L"*");
    fh = FindFirstFileW(pat, &fd);
    if (fh != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                lstrcmpW(fd.cFileName, L".") != 0 && lstrcmpW(fd.cFileName, L"..") != 0 &&
                mod_name_enabled(fd.cFileName)) {
                wchar_t child[1024];
                wcopy(child, 1024, base);
                wcat(child, 1024, fd.cFileName);
                scan_mod_entry(child);
            }
        } while (FindNextFileW(fh, &fd));
        FindClose(fh);
    }

    wcopy(pat, 1024, base);
    wcat(pat, 1024, L"*.mod");
    fh = FindFirstFileW(pat, &fd);
    if (fh != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && mod_name_enabled(fd.cFileName)) {
                wchar_t fp[1024];
                size_t sz = 0;
                char* b;
                wcopy(fp, 1024, base);
                wcat(fp, 1024, fd.cFileName);
                b = read_file_w(fp, &sz);
                if (b) {
                    wchar_t raw[768], resolved[1024];
                    if (mod_desc_path(b, raw, 768)) {
                        resolve_mod_path(raw, base, resolved, 1024);
                        scan_mod_entry(resolved);
                    }
                    free(b);
                }
            }
        } while (FindNextFileW(fh, &fd));
        FindClose(fh);
    }
}

static int get_documents_dir(wchar_t* out, int cap)
{
    if (SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, SHGFP_TYPE_CURRENT, out) == S_OK) {
        out[cap - 1] = 0;
        return 1;
    }
    {
        DWORD n = GetEnvironmentVariableW(L"USERPROFILE", out, (DWORD)cap);
        if (n > 0 && n < (DWORD)cap) {
            wcat(out, (size_t)cap, L"\\Documents");
            return 1;
        }
    }
    return 0;
}

/* Steam 创意工坊：<steamapps>\workshop\content\394360\*\localisation\simp_chinese */
static void scan_workshop_root(const wchar_t* game_dir)
{
    size_t glen, i, found = 0;
    wchar_t root[1024], pat[1024];
    WIN32_FIND_DATAW fd;
    HANDLE fh;
    if (!game_dir) return;
    glen = (size_t)lstrlenW(game_dir);
    for (i = 0; i + 8 <= glen; i++) {
        wchar_t c = game_dir[i];
        if ((c == L'\\' || c == L'/') &&
            (game_dir[i+1] == L'c' || game_dir[i+1] == L'C') &&
            (game_dir[i+2] == L'o' || game_dir[i+2] == L'O') &&
            (game_dir[i+3] == L'm' || game_dir[i+3] == L'M') &&
            (game_dir[i+4] == L'm' || game_dir[i+4] == L'M') &&
            (game_dir[i+5] == L'o' || game_dir[i+5] == L'O') &&
            (game_dir[i+6] == L'n' || game_dir[i+6] == L'N') &&
            (game_dir[i+7] == L'\\' || game_dir[i+7] == L'/')) {
            found = i;
            break;
        }
    }
    if (!found) return;
    wcopy(root, 1024, L"");
    {
        size_t n = found;
        if (n >= 1024) n = 1023;
        {
            size_t k;
            for (k = 0; k < n; k++) root[k] = game_dir[k];
            root[n] = 0;
        }
    }
    wcat(root, 1024, L"\\workshop\\content\\394360");
    {
        DWORD attr = GetFileAttributesW(root);
        if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) return;
    }
    wcopy(pat, 1024, root);
    wcat(pat, 1024, L"\\*");
    fh = FindFirstFileW(pat, &fd);
    if (fh != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                lstrcmpW(fd.cFileName, L".") != 0 && lstrcmpW(fd.cFileName, L"..") != 0 &&
                mod_name_enabled(fd.cFileName)) {
                wchar_t child[1024];
                wcopy(child, 1024, root);
                wcat(child, 1024, L"\\");
                wcat(child, 1024, fd.cFileName);
                scan_mod_entry(child);
            }
        } while (FindNextFileW(fh, &fd));
        FindClose(fh);
    }
}

/* 读取原版 + 模组 simp_chinese 目录中的 yml（UTF-8 BOM，key:0 "值" 格式） */
static void load_game_loc(void)
{
    wchar_t dir[1024];
    DWORD attr;
    if (!g_use_game_loc) {
        logmsg("game loc: disabled by ini");
        return;
    }
    if (g_only_enabled_mods) {
        int n = load_enabled_mods_file();
        if (n >= 0) {
            g_enabled_filter_active = 1;
            logmsg("mod filter: only_enabled_mods=1, dlc_load.json enabled_mods=%d", n);
        } else {
            g_enabled_filter_active = 0;
            logmsg("mod filter: dlc_load.json not found, fallback scan all mods");
        }
    } else {
        g_enabled_filter_active = 0;
        logmsg("mod filter: only_enabled_mods=0, scan all mods");
    }
    wcopy(dir, 1024, g_game_dir);
    wcat(dir, 1024, L"localisation\\simp_chinese\\");
    attr = GetFileAttributesW(dir);
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        scan_yml_tree(dir, 0, 0, &g_game_loc_files);
    } else {
        char d8[2048];
        wpath_to_utf8(dir, d8, sizeof(d8));
        logmsg("game loc: dir not found: %s", d8);
    }
    g_game_loc_keys = loc_map_count(g_eng.auto_map);
    {
        char d8[2048];
        wpath_to_utf8(dir, d8, sizeof(d8));
        logmsg("game loc: vanilla files=%d keys=%d dir=%s", g_game_loc_files, g_game_loc_keys, d8);
    }

    /* 用户文档目录下的本地模组（Documents 可能被重定向到其他盘，必须走 Shell API） */
    {
        wchar_t docs[MAX_PATH];
        if (get_documents_dir(docs, MAX_PATH)) {
            wchar_t moddir[1024];
            wcopy(moddir, 1024, docs);
            wcat(moddir, 1024, L"\\Paradox Interactive\\Hearts of Iron IV\\mod");
            if (GetFileAttributesW(moddir) != INVALID_FILE_ATTRIBUTES) {
                char d8[2048];
                wpath_to_utf8(moddir, d8, sizeof(d8));
                logmsg("mod loc: scanning user mod dir %s", d8);
                scan_mod_root(moddir);
            } else {
                char d8[2048];
                wpath_to_utf8(moddir, d8, sizeof(d8));
                logmsg("mod loc: user mod dir not found: %s", d8);
            }
        }
    }
    /* 游戏根目录下的 mod/（部分整合包/便携版） */
    {
        wchar_t gmod[1024];
        wcopy(gmod, 1024, g_game_dir);
        wcat(gmod, 1024, L"mod");
        if (GetFileAttributesW(gmod) != INVALID_FILE_ATTRIBUTES) scan_mod_root(gmod);
    }
    /* Steam 工坊目录 */
    scan_workshop_root(g_game_dir);

    g_game_loc_keys = loc_map_count(g_eng.auto_map);
    logmsg("game loc: total files=%d mod_files=%d mod_dirs=%d keys=%d",
           g_game_loc_files + g_mod_loc_files, g_mod_loc_files, g_mod_loc_dirs, g_game_loc_keys);
}

/* 读取 common\ai_faction_theaters\ai_faction_theaters.txt，把战区模板键映射到原版战区中文名 */
static void load_ai_theater_aliases(void)
{
    if (!g_use_game_loc) return;
    wchar_t fp[MAX_PATH];
    lstrcpyW(fp, g_game_dir);
    lstrcatW(fp, L"common\\ai_faction_theaters\\ai_faction_theaters.txt");
    size_t sz = 0;
    char* b = read_file_w(fp, &sz);
    if (!b) {
        char p8[MAX_PATH * 3];
        wpath_to_utf8(fp, p8, sizeof(p8));
        logmsg("ai theaters: not found: %s", p8);
        return;
    }
    g_theater_aliases = loc_parse_ai_theaters(b, sz, g_eng.auto_map);
    loc_add_fallback_aliases(g_eng.auto_map);
    free(b);
    logmsg("ai theaters: aliases=%d", g_theater_aliases);
}

static void init_loc_engine(void)
{
    if (!g_eng.img_map) g_eng.img_map = loc_map_create(4096, 1);
    if (!g_eng.auto_map) g_eng.auto_map = loc_map_create(1u << 20, 0);
    if (!g_eng.dyn_map) g_eng.dyn_map = loc_map_create(2048, 0);
    derive_game_dir();
    load_plugin_yml_files();
    load_dynamic_key_file();
    load_game_loc();
    load_ai_theater_aliases();
    loc_add_fallback_aliases(g_eng.auto_map);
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
    init_loc_engine();
    load_font_candidates();
    InterlockedExchange(&g_files_state, 2);
}

/* ===================== 文本翻译入口 ===================== */
static const char* tr_n(const char* s, size_t len)
{
    if (!s) return s;
    if (g_files_state != 2) load_all_files();
    return loc_tr_n(&g_eng, s, len);
}
static const char* tr(const char* s)
{
    return tr_n(s, 0);
}

/* ===================== Hook 基建 ===================== */
typedef uint64_t (*fn4_t)(uint64_t, uint64_t, uint64_t, uint64_t);
typedef uint64_t (*fn6_t)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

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
    /* 版本校验：目标地址必须确实是指定的函数序言，避免换版本后误报 OK 并破坏无关指令 */
    if (memcmp((const void*)target, code, code_len) != 0) return 0;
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
    addfont_t fn = (addfont_t)(g_base + 0x2265310u); /* ImFontAtlas::AddFont（1.20.2.1 新版） */
    void* ret = fn(atlas, cfg);
    return ret;
}

/* ===================== 各 Detour ===================== */
static uint64_t call_t(HookId id, uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    return ((fn4_t)(uintptr_t)g_tramp[id])(a, b, c, d);
}

static uint64_t det_text_ex(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    /* TextV / TextUnformatted 的公共最终入口：格式化后的动态整串在这里统一拦截 */
    size_t len = 0;
    if (b > a && (uint64_t)(b - a) < 2047) len = (size_t)(b - a);
    const char* t = tr_n((const char*)(uintptr_t)a, len);
    if ((uint64_t)(uintptr_t)t != a) b = 0; /* 翻译后重新按 NUL 计算结尾 */
    return call_t(HK_TEXT_EX, (uint64_t)(uintptr_t)t, b, c, d);
}
static uint64_t det_treenode(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    /* ImGui::TreeNodeBehavior(id, flags, label, label_end)：所有 TreeNode/TreeNodeEx/
       CollapsingHeader 绘制树节点标签的最终公共入口。ID 已在进入前算好，这里只替换
       显示文本，不改变 ImGui 状态 ID；翻译后须清空 label_end 防止指向旧串。 */
    size_t len = 0;
    if (d > c && (uint64_t)(d - c) < 2047) len = (size_t)(d - c);
    const char* t = tr_n((const char*)(uintptr_t)c, len);
    if ((uint64_t)(uintptr_t)t != c) d = 0;
    return call_t(HK_TREENODE, a, b, (uint64_t)(uintptr_t)t, d);
}
static uint64_t det_inputtext(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f)
{
    /* ImGui::InputText(label, buf, size, flags, callback, user_data) */
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return ((fn6_t)(uintptr_t)g_tramp[HK_INPUTTEXT])(a, b, c, d, e, f);
}
static uint64_t det_radiobutton(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    /* ImGui::RadioButton(label, active) */
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return call_t(HK_RADIOBUTTON, a, b, c, d);
}
static uint64_t det_tabitem(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    /* ImGui::BeginTabItem(label, p_open, flags) */
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return call_t(HK_TABITEM, a, b, c, d);
}

static uint64_t det_textv(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return call_t(HK_TEXTV, a, b, c, d);
}
static uint64_t det_textwrap(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    /* ImGui::TextWrapped(fmt, ...)：内部直接走 RenderTextWrapped，不经过 TextEx/TextV，
       因此在入口先翻译格式串模板，解决 %s: asked ... 这类整段漏翻。 */
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return call_t(HK_TEXTWRAP, a, b, c, d);
}
static uint64_t det_begincombo(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
    /* ImGui::BeginCombo(label, preview, flags)：标签由组合框内部绘制，不经过 Text 系列 Hook */
    a = (uint64_t)(uintptr_t)tr((const char*)(uintptr_t)a);
    return call_t(HK_BEGINCOMBO, a, b, c, d);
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
    detour_table[HK_TEXTWRAP]   = (void*)det_textwrap;
    detour_table[HK_BEGINCOMBO] = (void*)det_begincombo;
    detour_table[HK_TEXT_RAW]   = (void*)det_text_raw;
    detour_table[HK_TEXT_C1]    = (void*)det_text_c1;
    detour_table[HK_TEXT_C2]    = (void*)det_text_c2;
    detour_table[HK_TEXT_LBL]   = (void*)det_text_lbl;
    detour_table[HK_BUTTON]     = (void*)det_button;
    detour_table[HK_CHECKBOX]   = (void*)det_checkbox;
    detour_table[HK_SELECTABLE] = (void*)det_selectable;
    detour_table[HK_COLLAPSE]   = (void*)det_collapse;
    detour_table[HK_BEGIN]      = (void*)det_begin;
    detour_table[HK_TEXT_EX]    = (void*)det_text_ex;
    detour_table[HK_INPUTTEXT]  = (void*)det_inputtext;
    detour_table[HK_RADIOBUTTON]= (void*)det_radiobutton;
    detour_table[HK_TABITEM]    = (void*)det_tabitem;
    detour_table[HK_TREENODE]   = (void*)det_treenode;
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
            logmsg("files: loc_entries=%d auto_keys=%d dyn_keys=%d theater_aliases=%d game_loc_files=%d mod_loc_files=%d mod_loc_dirs=%d font=%s size=%u font_size=%.1f font_index=%d full_cjk=%d",
                   loc_map_count(g_eng.img_map), loc_map_count(g_eng.auto_map), loc_map_count(g_eng.dyn_map),
                   g_theater_aliases, g_game_loc_files, g_mod_loc_files, g_mod_loc_dirs, fpath[0] ? fpath : "(none)",
                   (unsigned)g_ttf_size, g_font_size, g_font_index, g_full_cjk);
        }
        install_all_hooks();    /* 安装 ImGui 文本/控件/字体 Hook */
        logmsg("init done");
    }
    return TRUE;
}
