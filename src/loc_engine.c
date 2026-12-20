/*
 * loc_engine.c —— ImGui 本地化翻译引擎实现（纯 C，无平台依赖）
 * 作者：海藻怡
 * SPDX-License-Identifier: MIT
 */
#include "loc_engine.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VAL_BUF 1024
#define OUT_BUF 2048

typedef struct {
    uint32_t hash;
    char* key;
    char* val;
} LocEntry;

struct LocMap {
    LocEntry* entries;
    unsigned int slots;
    unsigned int count;
    int hash_only;
};

static char* loc_strdup(const char* s) {
    size_t n;
    char* p;
    if (!s) return NULL;
    n = strlen(s) + 1;
    p = (char*)malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

uint32_t loc_fnv1a_n(const char* s, size_t n) {
    uint32_t h = 2166136261u;
    size_t i;
    if (!s) return 0;
    for (i = 0; i < n; i++) {
        h ^= (unsigned char)s[i];
        h *= 16777619u;
    }
    return h;
}

uint32_t loc_fnv1a(const char* s) {
    return loc_fnv1a_n(s, s ? strlen(s) : 0);
}

LocMap* loc_map_create(unsigned int slots, int hash_only) {
    LocMap* m;
    unsigned int p = 1;
    while (p < slots) p <<= 1;
    if (p < 16) p = 16;
    m = (LocMap*)calloc(1, sizeof(LocMap));
    if (!m) return NULL;
    m->entries = (LocEntry*)calloc(p, sizeof(LocEntry));
    if (!m->entries) { free(m); return NULL; }
    m->slots = p;
    m->hash_only = hash_only;
    return m;
}

void loc_map_free(LocMap* m) {
    unsigned int i;
    if (!m) return;
    if (m->entries) {
        for (i = 0; i < m->slots; i++) {
            free(m->entries[i].key);
            free(m->entries[i].val);
        }
        free(m->entries);
    }
    free(m);
}

void loc_map_insert_hash(LocMap* m, uint32_t hash, const char* val) {
    unsigned int i, start;
    if (!m || !m->entries || !val) return;
    if ((m->count + 1) * 10 >= m->slots * 7) return; /* 防止装满死循环 */
    start = hash & (m->slots - 1);
    for (i = 0; i < m->slots; i++) {
        LocEntry* e = &m->entries[(start + i) & (m->slots - 1)];
        if (!e->val) {
            e->hash = hash;
            e->key = NULL;
            e->val = loc_strdup(val);
            if (e->val) m->count++;
            return;
        }
        if (e->hash == hash && e->key == NULL) {
            return; /* 同 hash 保留先加载项 */
        }
    }
}

void loc_map_insert(LocMap* m, const char* key, const char* val, int overwrite) {
    unsigned int i, start;
    uint32_t hash;
    if (!m || !m->entries || !key || !*key || !val) return;
    if (m->hash_only) {
        loc_map_insert_hash(m, loc_fnv1a(key), val);
        return;
    }
    if ((m->count + 1) * 10 >= m->slots * 7) return;
    hash = loc_fnv1a(key);
    start = hash & (m->slots - 1);
    for (i = 0; i < m->slots; i++) {
        LocEntry* e = &m->entries[(start + i) & (m->slots - 1)];
        if (!e->val) {
            e->hash = hash;
            e->key = loc_strdup(key);
            e->val = loc_strdup(val);
            if (e->key && e->val) {
                m->count++;
            } else {
                free(e->key); free(e->val);
                e->key = e->val = NULL;
            }
            return;
        }
        if (e->hash == hash && e->key && strcmp(e->key, key) == 0) {
            if (overwrite) {
                char* nv = loc_strdup(val);
                if (nv) { free(e->val); e->val = nv; }
            }
            return;
        }
    }
}

const char* loc_map_lookup_hash(LocMap* m, uint32_t hash) {
    unsigned int i, start;
    if (!m || !m->entries) return NULL;
    start = hash & (m->slots - 1);
    for (i = 0; i < m->slots; i++) {
        LocEntry* e = &m->entries[(start + i) & (m->slots - 1)];
        if (!e->val) return NULL;
        if (e->hash == hash) return e->val;
    }
    return NULL;
}

const char* loc_map_lookup(LocMap* m, const char* key) {
    unsigned int i, start;
    uint32_t hash;
    if (!m || !m->entries || !key) return NULL;
    if (m->hash_only) return loc_map_lookup_hash(m, loc_fnv1a(key));
    hash = loc_fnv1a(key);
    start = hash & (m->slots - 1);
    for (i = 0; i < m->slots; i++) {
        LocEntry* e = &m->entries[(start + i) & (m->slots - 1)];
        if (!e->val) return NULL;
        if (e->hash == hash && e->key && strcmp(e->key, key) == 0) return e->val;
    }
    return NULL;
}

int loc_map_count(const LocMap* m) {
    return m ? (int)m->count : 0;
}

/* ---------------- yml 解析 ---------------- */

/* 从 p 开始解析带引号的字符串；遇到转义按 HOI4 常见规则还原 */
static int parse_quoted(const char* p, const char* end, char* out, size_t cap, int* truncated) {
    size_t n = 0;
    if (truncated) *truncated = 0;
    while (p < end && (*p == ' ' || *p == '\t')) p++;
    if (p >= end || *p != '"') return 0;
    p++;
    while (p < end && *p != '"') {
        char c = *p++;
        if (c == '\\' && p < end) {
            char e = *p++;
            if (e == 'n') c = '\n';
            else if (e == 't') c = '\t';
            else if (e == 'r') c = '\r';
            else if (e == '"') c = '"';
            else if (e == '\\') c = '\\';
            else c = e;
        }
        if (n + 1 < cap) out[n++] = c;
        else if (truncated) *truncated = 1;
    }
    if (p >= end || *p != '"') return 0;
    out[n] = 0;
    return 1;
}

static const char* line_end(const char* p, const char* end) {
    while (p < end && *p != '\n' && *p != '\r') p++;
    return p;
}

int loc_parse_img_yml(LocMap* img, const char* buf, size_t len) {
    const char* p = buf;
    const char* end = buf + len;
    int added = 0;
    int first = 1;
    if (!img || !buf) return 0;
    while (p < end) {
        const char* le = line_end(p, end);
        const char* q = p;
        char val[VAL_BUF];
        int trunc = 0;
        if (first) {
            first = 0;
            if ((size_t)(end - p) >= 3 && (unsigned char)p[0] == 0xEF &&
                (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) {
                q += 3;
            }
        }
        while (q < le && (*q == ' ' || *q == '\t')) q++;
        if (le - q > 8 && strncmp(q, "IMG_", 4) == 0) {
            char hex[9];
            const char* c;
            memcpy(hex, q + 4, 8);
            hex[8] = 0;
            for (c = hex; *c; c++) {
                if (!isxdigit((unsigned char)*c)) break;
            }
            if (!*c) {
                const char* colon = q + 12;
                const char* vp;
                while (colon < le && *colon != ':') colon++;
                vp = colon + 1;
                while (vp < le && (*vp == ' ' || *vp == '\t')) vp++;
                while (vp < le && isdigit((unsigned char)*vp)) vp++; /* 跳过 :0 版本号 */
                if (colon < le && parse_quoted(vp, le, val, sizeof(val), &trunc) && !trunc) {
                    uint32_t h = (uint32_t)strtoul(hex, NULL, 16);
                    loc_map_insert_hash(img, h, val);
                    added++;
                }
            }
        }
        p = (le < end && *le == '\r') ? le + 1 : ((le < end) ? le + 1 : le);
        if (p < end && *le == '\r' && *p == '\n') p++;
    }
    return added;
}

int loc_parse_kv_yml(LocMap* m, const char* buf, size_t len, int overwrite) {
    const char* p = buf;
    const char* end = buf + len;
    int added = 0;
    int first = 1;
    if (!m || !buf) return 0;
    while (p < end) {
        const char* le = line_end(p, end);
        const char* q = p;
        const char* colon;
        char key[160];
        char val[VAL_BUF];
        size_t klen;
        const char* k;
        const char* r;
        int trunc = 0;

        if (first) {
            first = 0;
            if ((size_t)(end - p) >= 3 && (unsigned char)p[0] == 0xEF &&
                (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) {
                q += 3;
            }
        }
        while (q < le && (*q == ' ' || *q == '\t')) q++;
        if (q < le && *q != '#' && *q != '\r' && *q != '\n') {
            /* 找第一个 ASCII 冒号 */
            colon = q;
            while (colon < le && *colon != ':') colon++;
            if (colon < le) {
                /* 去掉 key 尾部空白；key 内不允许空白 */
                k = q;
                klen = (size_t)(colon - k);
                while (klen > 0 && (k[klen - 1] == ' ' || k[klen - 1] == '\t')) klen--;
                if (klen > 0 && klen < sizeof(key)) {
                    size_t i;
                    int ok = 1;
                    for (i = 0; i < klen; i++) {
                        unsigned char ch = (unsigned char)k[i];
                        /* 允许键名包含空格（动态表里的飞机型号如 "Hawker Fury"），仅排除控制字符和引号 */
                        if (ch == '\t' || ch == '"' || ch < 0x20) { ok = 0; break; }
                    }
                    if (ok) {
                        memcpy(key, k, klen);
                        key[klen] = 0;
                        r = colon + 1;
                        while (r < le && (*r == ' ' || *r == '\t')) r++;
                        /* 跳过可选 :0 / :1 版本号 */
                        while (r < le && isdigit((unsigned char)*r)) r++;
                        while (r < le && (*r == ' ' || *r == '\t')) r++;
                        if (r < le && *r == '"' &&
                            parse_quoted(r, le, val, sizeof(val), &trunc) && !trunc) {
                            /* 跳过明显是占位/过长条目没问题；全部入表便于查科技名 */
                            loc_map_insert(m, key, val, overwrite);
                            added++;
                        }
                    }
                }
            }
        }
        p = (le < end) ? le + 1 : le;
        if (p < end && *le == '\r' && *p == '\n') p++;
    }
    return added;
}

/* ---------------- 原版 loc 的 $变量$ 递归解析 ---------------- */

static int resolve_auto_raw(LocMap* auto_map, const char* raw, char* out, size_t cap, int depth);

static void append_str(char* out, size_t* pos, size_t cap, const char* s) {
    while (s && *s && *pos + 1 < cap) out[(*pos)++] = *s++;
    if (cap) out[*pos < cap ? *pos : cap - 1] = 0;
}

static int resolve_auto_key(LocMap* auto_map, const char* key, char* out, size_t cap, int depth) {
    const char* raw;
    if (!auto_map || !key || !*key || !out || cap == 0) return 0;
    raw = loc_map_lookup(auto_map, key);
    if (!raw) return 0;
    return resolve_auto_raw(auto_map, raw, out, cap, depth);
}

static int resolve_auto_raw(LocMap* auto_map, const char* raw, char* out, size_t cap, int depth) {
    size_t n = 0;
    const char* p = raw;
    if (!out || cap == 0) return 0;
    out[0] = 0;
    if (!raw) return 0;
    while (*p) {
        /* 去掉 HOI4 颜色/格式控制码：§R、§! 等（UTF-8 为 C2 A7 + 单字节控制符） */
        if ((unsigned char)p[0] == 0xC2 && (unsigned char)p[1] == 0xA7 && p[2]) {
            p += 3;
            continue;
        }
        if (*p == '$' && depth < 7) {
            const char* q = p + 1;
            while (*q && (isalnum((unsigned char)*q) || *q == '_' || *q == '.' || *q == '-')) q++;
            if (q > p + 1 && *q == '$') {
                char vk[160];
                size_t klen = (size_t)(q - (p + 1));
                if (klen < sizeof(vk)) {
                    char sub[OUT_BUF];
                    memcpy(vk, p + 1, klen);
                    vk[klen] = 0;
                    if (resolve_auto_key(auto_map, vk, sub, sizeof(sub), depth + 1)) {
                        append_str(out, &n, cap, sub);
                        p = q + 1;
                        continue;
                    }
                }
            }
        }
        if (n + 1 < cap) out[n++] = *p;
        p++;
    }
    out[n < cap ? n : cap - 1] = 0;
    return 1;
}

void loc_add_fallback_aliases(LocMap* auto_map) {
    static const char* const k_regions[][2] = {
        { "western_europe", "西欧" },
        { "eastern_europe", "东欧" },
        { "barbarossa_north", "巴巴罗萨北部" },
        { "barbarossa_center", "巴巴罗萨中部" },
        { "barbarossa_south", "巴巴罗萨南部" },
        { "north_sea_region", "北海地区" },
        { "southern_europe", "南欧" },
        { "black_sea_region", "黑海地区" },
        { "scandinavia", "斯堪的纳维亚" },
        { "north_africa", "北非" },
        { "north_africa_uk", "北非（英）" },
        { "east_africa", "东非" },
        { "west_africa", "西非" },
        { "south_africa", "南非" },
        { "middle_east", "中东" },
        { "persia", "波斯" },
        { "chinese_coastline", "中国海岸" },
        { "chinese_mainland", "中国大陆" },
        { "south_east_asia", "东南亚" },
        { "bengal", "孟加拉" },
        { "northern_india", "印度北部" },
        { "central_pacific", "中太平洋" },
        { "us_west_coast", "美国西海岸" },
        { NULL, NULL }
    };
    int i;
    if (!auto_map) return;
    /* 原版中文 yml 中缺键/旧拼写，按原版近似条目补译 */
    loc_map_insert(auto_map, "photo_reconnaissance", "摄像侦察", 0);
    loc_map_insert(auto_map, "improved_ship_hull_light", "改良型驱逐舰", 0);
    loc_map_insert(auto_map, "improved_ship_hull_cruiser", "改良型巡洋舰", 0);
    loc_map_insert(auto_map, "bba_improved_transport_plane", "改进型运输机", 0);
    loc_map_insert(auto_map, "wartime_train", "战时列车", 0);
    /* 阵营战区模板地区键兜底（已有真实本家/模组翻译时不覆盖） */
    for (i = 0; k_regions[i][0]; i++) {
        loc_map_insert(auto_map, k_regions[i][0], k_regions[i][1], 0);
    }
}

int loc_parse_ai_theaters(const char* buf, size_t len, LocMap* auto_map) {
    const char* p = buf;
    const char* end = buf + len;
    int added = 0;
    char stack[32][160];
    int sp = 0;
    if (!buf || !auto_map) return 0;
    while (p < end) {
        const char* le = line_end(p, end);
        const char* q = p;
        char line[512];
        size_t llen;
        while (q < le && (*q == ' ' || *q == '\t')) q++;
        llen = (size_t)(le - q);
        if (llen >= sizeof(line)) llen = sizeof(line) - 1;
        memcpy(line, q, llen);
        line[llen] = 0;

        if (line[0] == '}') {
            while (line[0] == '}') {
                if (sp > 0) sp--;
                line[0] = ' ';
                memmove(line, line + 1, strlen(line));
                while (line[0] == ' ' || line[0] == '\t') memmove(line, line + 1, strlen(line));
            }
            if (!line[0]) {
                p = (le < end) ? le + 1 : le;
                if (p < end && *le == '\r' && *p == '\n') p++;
                continue;
            }
        }
        if (line[0] && line[0] != '#') {
            /* 块内 name = xxx：归属于当前最内层 block */
            if (strncmp(line, "name", 4) == 0 &&
                (line[4] == ' ' || line[4] == '\t' || line[4] == '=')) {
                char* eq = strchr(line, '=');
                if (eq && sp > 0 && stack[sp - 1][0]) {
                    char* s = eq + 1;
                    char* e;
                    while (*s == ' ' || *s == '\t') s++;
                    e = s;
                    while (*e && *e != ' ' && *e != '\t' && *e != '\r' && *e != '#' && *e != '}') e++;
                    if (e > s) {
                        char block_key[160];
                        char name_key[160];
                        char loc[OUT_BUF];
                        size_t n = (size_t)(e - s);
                        if (n >= sizeof(name_key)) n = sizeof(name_key) - 1;
                        memcpy(name_key, s, n); name_key[n] = 0;
                        memcpy(block_key, stack[sp - 1], sizeof(block_key));
                        if (strcmp(block_key, "north_africa_uk") == 0) {
                            loc_map_insert(auto_map, block_key, "北非（英）", 1);
                            added++;
                        } else if (resolve_auto_key(auto_map, name_key, loc, sizeof(loc), 0) && loc[0]) {
                            if (!loc_map_lookup(auto_map, block_key)) {
                                loc_map_insert(auto_map, block_key, loc, 0);
                                added++;
                            }
                        }
                    }
                }
            }
            /* 新块：key = { 或 key = { ...（单行时也压栈，处理 } 时会弹） */
            {
                char* brace = strchr(line, '{');
                if (brace && !(line[0] == 'n' && strncmp(line, "name", 4) == 0 &&
                               (line[4] == ' ' || line[4] == '\t' || line[4] == '='))) {
                    char* eq = strchr(line, '=');
                    char* s = line;
                    char* e;
                    char keybuf[160] = {0};
                    if (eq && eq < brace) e = eq;
                    else e = brace;
                    while (e > s && (e[-1] == ' ' || e[-1] == '\t')) e--;
                    if (e > s && (size_t)(e - s) < sizeof(keybuf)) {
                        memcpy(keybuf, s, (size_t)(e - s));
                        keybuf[e - s] = 0;
                    }
                    if (sp < 32) {
                        memcpy(stack[sp], keybuf, sizeof(stack[sp]));
                        sp++;
                    }
                }
            }
        }
        p = (le < end) ? le + 1 : le;
        if (p < end && *le == '\r' && *p == '\n') p++;
    }
    return added;
}

/* ---------------- 查表与动态翻译 ---------------- */

static int copy_val(const char* v, char* out, size_t cap) {
    size_t n;
    if (!v || !out || cap == 0) return 0;
    n = strlen(v);
    if (n >= cap) n = cap - 1;
    memcpy(out, v, n);
    out[n] = 0;
    return 1;
}

/* 按 原插件哈希 -> 动态键值表 -> 原版中文本地化 的顺序精确查找 */
static int lookup_exact(LocEngine* e, const char* key, char* out, size_t cap) {
    const char* v;
    if (!e || !key || !*key || !out || cap == 0) return 0;
    if (e->img_map) {
        v = loc_map_lookup_hash(e->img_map, loc_fnv1a(key));
        if (v) return copy_val(v, out, cap);
    }
    if (e->dyn_map) {
        v = loc_map_lookup(e->dyn_map, key);
        if (v) return copy_val(v, out, cap);
    }
    if (e->auto_map) {
        v = loc_map_lookup(e->auto_map, key);
        if (v) {
            resolve_auto_raw(e->auto_map, v, out, cap, 0);
            return 1;
        }
    }
    return 0;
}

static int is_tag_char(char c) {
    return (c >= 'A' && c <= 'Z');
}

static int is_lower_key_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

static int starts_with(const char* s, const char* p) {
    return strncmp(s, p, strlen(p)) == 0;
}

/* 动态片段替换表：按当前扫描位置匹配，长串放前面即可 */
typedef struct { const char* en; const char* zh; } FragTok;
static const FragTok k_frags[] = {
    { "Base value (precomputed): ", "基础值（预计算）： " },
    { "Base value (precomputed):", "基础值（预计算）：" },
    { "production_efficiency_cap_factor: ", "生产效率上限系数： " },
    { "STOP_TRAINING_TOOLTIP_WILL_STOP_AT_MAX_INFO", "停止训练提示：达到最高等级时停止" },
    { "STOP_TRAINING_ACTIVE_COMBAT_RATIO", "停止训练：交战比例" },
    { "STOP_TRAINING_FULLY_TRAINED_FACTOR", "停止训练：完全训练系数" },
    { "STOP_TRAINING_EQUIPMENT_LEVEL", "停止训练：装备水平" },
    { "STOP_TRAINING_SUPPLY_LEVEL", "停止训练：补给水平" },
    { "STOP_TRAINING_TOOLTIP", "停止训练提示" },
    { "STOP_TRAINING_DESC", "停止训练说明" },
    { "START_TRAINING_EQUIPMENT_LEVEL", "开始训练：装备水平" },
    { "START_TRAINING_SUPPLY_LEVEL", "开始训练：补给水平" },
    { "START_TRAINING_DESC", "开始训练说明" },
    { "TRAINING_MAX_LEVEL", "训练最高等级" },
    { "DEPLOY_MIN_EQUIPMENT_CAP_DEPLOY_FACTOR", "部署最低装备上限比例" },
    { "DEPLOY_MIN_EQUIPMENT_SURRENDER_FACTOR", "部署最低装备比例（投降后）" },
    { "DEPLOY_MIN_EQUIPMENT_WAR_FACTOR", "部署最低装备比例（战时）" },
    { "DEPLOY_MIN_EQUIPMENT_PEACE_FACTOR", "部署最低装备比例（平时）" },
    { "DEPLOY_MIN_TRAINING_SURRENDER_FACTOR", "部署最低训练比例（投降后）" },
    { "DEPLOY_MIN_TRAINING_WAR_FACTOR", "部署最低训练比例（战时）" },
    { "DEPLOY_MIN_TRAINING_PEACE_FACTOR", "部署最低训练比例（平时）" },
    { "DEPLOY_MIN_*", "部署最低阈值" },
    { "DEPLOY_MIN_", "部署最低阈值_" },
    { "build_cost_ic: ", "建造花费（工业产能）： " },
    { "armor_value: ", "装甲值： " },
    { "soft_attack: ", "软攻： " },
    { "hard_attack: ", "硬攻： " },
    { "breakthrough: ", "突破： " },
    { "reliability: ", "可靠性： " },
    { "defense: ", "防御： " },
    { " Path= NOT IMPLEMENTED", " 路径= 未实现" },
    { "Path= NOT IMPLEMENTED", "路径= 未实现" },
    { " Path=", " 路径=" },
    { "Path=", "路径=" },
    { " Base=", " 基础值=" },
    { "Base=", "基础值=" },
    { "NOT IMPLEMENTED", "未实现" },
    { "ai_will_do = ", "AI 意愿 = " },
    { "ai_will_do=", "AI 意愿=" },
    { ": asked ", "：需求 " },
    { ", unmet ", "，缺口 " },
    { ", present ", "，在场 " },
    { "TODO", "待办" },
    { "SUBJECT", "附庸国" },
    { "Theaters - ", "战区 - " },
    { "AI Weights - ", "AI 权重 - " },
    { "Connected With Theatre: ", "关联战区： " },
    { "Cached Max Supply: ", "缓存最大补给： " },
    { "Actual Supply Use: ", "实际补给消耗： " },
    { "ExternalDemand: ", "外部需求： " },
    { "Enemy Provinces: ", "敌方省份： " },
    { "Theatre Id: ", "战区ID： " },
    { "SectionID: ", "区段ID： " },
    { "rawFrontId=", "原始战线ID=" },
    { "debugId=", "调试ID=" },
    { "sectionId=", "分区ID=" },
    { "state=", "地区=" },
    { "MAJOR - ", "主要国家 - " },
    { "DIST: ", "距离： " },
    { "Weight: ", "权重： " },
    { "Weight=", "权重=" },
    { ", PP cost: ", "，政治点数消耗： " },
    { "PP cost: ", "政治点数消耗： " },
    { "Rule:", "规则：" },
    { "Score: ", "评分： " },
    { "FrontId: ", "战线ID： " },
    { "SectionID:", "区段ID：" },
    { "Armies: ", "集团军： " },
    { "Divisions: ", "师： " },
    { "Unit: ", "单位： " },
    { "Demand:", "需求：" },
    { "Assigned:", "已分配：" },
    { "Id: ", "ID： " },
    { "Front ", "战线 " },
    { "(defense)", "（防御）" },
    { "(buffer)", "（缓冲）" },
    { " X:", " X：" },
    { " Y:", " Y：" },
    { "小型海军：no", "小型海军：否" },
    { "[Recruit scientist]", "[招募科学家]" },
    { "[targeted decision]", "[定向决议]" },
    { "[mio policy]", "[军工组织政策]" },
    { "[decision]", "[决议]" },
    { "[idea]", "[理念]" },
    { NULL, NULL }
};

static int append_bounded(char* out, size_t* pos, size_t cap, const char* s, size_t n) {
    if (*pos >= cap) return 0;
    if (*pos + n >= cap) n = cap - 1 - *pos;
    memcpy(out + *pos, s, n);
    *pos += n;
    out[*pos] = 0;
    return 1;
}

static int append_cstr(char* out, size_t* pos, size_t cap, const char* s) {
    return append_bounded(out, pos, cap, s, strlen(s));
}

/* 把 s 做动态规则翻译；有变化返回 1，结果写入 out */
static int translate_dynamic(LocEngine* e, const char* s, char* out, size_t cap) {
    size_t len, i, pos = 0;
    int changed = 0;
    char tmp[OUT_BUF];
    if (!s || !out || cap == 0) return 0;
    len = strlen(s);
    if (len == 0 || len > 1500) return 0;
    if (s == out) return 0;
    out[0] = 0;

    /* 1) 国家 TAG + 数字：ENG (2) -> 不列颠 (2) */
    if (len >= 7 && is_tag_char(s[0]) && is_tag_char(s[1]) && is_tag_char(s[2]) &&
        s[3] == ' ' && s[4] == '(' && s[len - 1] == ')') {
        size_t k;
        int digits = 1;
        for (k = 5; k + 1 < len; k++) {
            if (!isdigit((unsigned char)s[k])) { digits = 0; break; }
        }
        if (digits && k > 5) {
            char tag[4];
            memcpy(tag, s, 3); tag[3] = 0;
            if (lookup_exact(e, tag, tmp, sizeof(tmp))) {
                append_cstr(out, &pos, cap, tmp);
                append_cstr(out, &pos, cap, s + 3);
                return 1;
            }
        }
    }

    /* 2) 科学家/项目专业方向：Specialization: specialization_nuclear -> 专业方向： 核研究 */
    if (starts_with(s, "Specialization: ")) {
        const char* key = s + strlen("Specialization: ");
        append_cstr(out, &pos, cap, "专业方向： ");
        if (lookup_exact(e, key, tmp, sizeof(tmp))) append_cstr(out, &pos, cap, tmp);
        else append_cstr(out, &pos, cap, key);
        return 1;
    }

    /* 3) AI 战略/特质修正字段：antagonize: 40 / defense: 0.02 -> 对抗：40 / 防御：0.02 */
    {
        size_t colon = 0;
        while (colon < len && is_lower_key_char(s[colon])) colon++;
        if (colon > 0 && colon + 2 < len && s[0] >= 'a' && s[0] <= 'z' &&
            s[colon] == ':' && s[colon + 1] == ' ') {
            size_t k = colon + 2;
            size_t nd = 0;
            int digits = 1;
            if (k < len && s[k] == '-') k++;
            while (k < len) {
                unsigned char c = (unsigned char)s[k];
                if (c == '.') { k++; continue; }
                if (!isdigit(c)) break;
                nd++;
                k++;
            }
            if (k < len && s[k] == '%') k++;
            (void)digits;
            if (nd > 0) {
                char key[160];
                if (colon < sizeof(key)) {
                    memcpy(key, s, colon); key[colon] = 0;
                    if (lookup_exact(e, key, tmp, sizeof(tmp))) {
                        append_cstr(out, &pos, cap, tmp);
                        append_bounded(out, &pos, cap, "：", strlen("："));
                        append_bounded(out, &pos, cap, s + colon + 2, len - (colon + 2));
                        return 1;
                    }
                }
            }
        }
    }

    /* 3) 阵营战区模板地区分组：western_europe - 11 个地区 */
    {
        size_t dash = 0;
        while (dash + 1 < len && is_lower_key_char(s[dash])) dash++;
        if (dash > 0 && s[0] >= 'a' && s[0] <= 'z' &&
            dash + 3 < len && s[dash] == ' ' && s[dash + 1] == '-' && s[dash + 2] == ' ') {
            size_t k = dash + 3;
            char key[160];
            if (k < len && isdigit((unsigned char)s[k]) && dash < sizeof(key)) {
                memcpy(key, s, dash); key[dash] = 0;
                if (lookup_exact(e, key, tmp, sizeof(tmp))) {
                    append_cstr(out, &pos, cap, tmp);
                    append_bounded(out, &pos, cap, s + dash, len - dash);
                    return 1;
                }
            }
        }
    }

    /* 4) 突袭目标：Detectable targets (29) */
    if (starts_with(s, "Detectable targets (") && s[len - 1] == ')') {
        append_cstr(out, &pos, cap, "可探测目标（");
        append_bounded(out, &pos, cap, s + strlen("Detectable targets ("),
                       len - strlen("Detectable targets (") - 1);
        append_cstr(out, &pos, cap, "）");
        return 1;
    }

    /* 5) 战争/投降概率状态 */
    if (starts_with(s, "War (engaged > ") && s[len - 1] == ')') {
        append_cstr(out, &pos, cap, "战争（交战 > ");
        append_bounded(out, &pos, cap, s + strlen("War (engaged > "),
                       len - strlen("War (engaged > ") - 1);
        append_cstr(out, &pos, cap, "）");
        return 1;
    }
    if (starts_with(s, "Surrender (surrender > ") && s[len - 1] == ')') {
        append_cstr(out, &pos, cap, "投降（投降度 > ");
        append_bounded(out, &pos, cap, s + strlen("Surrender (surrender > "),
                       len - strlen("Surrender (surrender > ") - 1);
        append_cstr(out, &pos, cap, "）");
        return 1;
    }
    /* 已经被局部翻译成中文开头、只差结尾半括号的情况 */
    if ((starts_with(s, "战争（交战 > ") || starts_with(s, "投降（投降度 > ")) && s[len - 1] == ')') {
        copy_val(s, out, cap);
        out[len - 1] = 0;
        pos = len - 1;
        append_cstr(out, &pos, cap, "）");
        return 1;
    }

    /* 6) 斜杠复合角色：Advisor/Unit leader -> 顾问/部队指挥官 */
    if (strchr(s, '/') != NULL && s[0] != '/' && s[len - 1] != '/') {
        char joined[OUT_BUF];
        size_t jp = 0;
        const char* seg = s;
        const char* slash;
        int all_ok = 1;
        int segs = 0;
        joined[0] = 0;
        while (1) {
            size_t slen;
            char segbuf[200];
            char trbuf[400];
            slash = strchr(seg, '/');
            slen = slash ? (size_t)(slash - seg) : strlen(seg);
            if (slen == 0 || slen >= sizeof(segbuf) || segs >= 5) { all_ok = 0; break; }
            memcpy(segbuf, seg, slen); segbuf[slen] = 0;
            if (!lookup_exact(e, segbuf, trbuf, sizeof(trbuf))) { all_ok = 0; break; }
            if (segs > 0) append_cstr(joined, &jp, sizeof(joined), "/");
            append_cstr(joined, &jp, sizeof(joined), trbuf);
            segs++;
            if (!slash) break;
            seg = slash + 1;
        }
        if (all_ok && segs > 0) return copy_val(joined, out, cap);
    }

    /* 7) 通用片段扫描替换 */
    i = 0;
    while (i < len) {
        /* 任务类型参数：西巴尔干 - defense，评分 ... -> 西巴尔干 - 防御，评分 ... */
        if (len - i >= 4 && s[i] == ' ' && s[i + 1] == '-' && s[i + 2] == ' ') {
            size_t ks = i + 3, ke = ks;
            while (ke < len && is_lower_key_char(s[ke]) && ke - ks < 64) ke++;
            if (ke > ks) {
                char key[65], tv[160];
                memcpy(key, s + ks, ke - ks); key[ke - ks] = 0;
                if (lookup_exact(e, key, tv, sizeof(tv))) {
                    append_cstr(out, &pos, cap, " - ");
                    append_cstr(out, &pos, cap, tv);
                    changed = 1;
                    i = ke;
                    continue;
                }
            }
        }
        /* [advisor xxx] -> [顾问：译文] */
        if (len - i > 10 && strncmp(s + i, "[advisor ", 9) == 0) {
            const char* close = strchr(s + i + 9, ']');
            if (close) {
                size_t klen = (size_t)(close - (s + i + 9));
                if (klen > 0 && klen < 100) {
                    char k[100], tv[256];
                    memcpy(k, s + i + 9, klen); k[klen] = 0;
                    if (lookup_exact(e, k, tv, sizeof(tv))) {
                        append_cstr(out, &pos, cap, "[顾问：");
                        append_cstr(out, &pos, cap, tv);
                        append_cstr(out, &pos, cap, "]");
                        changed = 1;
                        i = (size_t)(close - s) + 1;
                        continue;
                    }
                }
            }
        }
        {
            int t;
            for (t = 0; k_frags[t].en; t++) {
                size_t fl = strlen(k_frags[t].en);
                if (len - i >= fl && strncmp(s + i, k_frags[t].en, fl) == 0) {
                    append_cstr(out, &pos, cap, k_frags[t].zh);
                    changed = 1;
                    i += fl;
                    break;
                }
            }
            if (k_frags[t].en) continue;
        }
        if (pos + 1 < cap) out[pos++] = s[i];
        i++;
    }
    out[pos < cap ? pos : cap - 1] = 0;
    return changed;
}

static _Thread_local char t_out[OUT_BUF];
static _Thread_local char t_inbuf[OUT_BUF];

const char* loc_tr(LocEngine* e, const char* s) {
    char tmp[OUT_BUF];
    if (!e || !s || !*s) return s;
    if (s == t_out) return s; /* 防止自己把自己的输入覆盖 */

    /* 精确整串（含 ## 隐藏 ID 后缀） */
    {
        const char* dd = strstr(s, "##");
        if (dd && dd != s) {
            size_t headlen = (size_t)(dd - s);
            if (headlen < sizeof(tmp)) {
                memcpy(tmp, s, headlen);
                tmp[headlen] = 0;
                if (lookup_exact(e, tmp, t_out, sizeof(t_out))) {
                    size_t n = strlen(t_out);
                    size_t suffix = strlen(dd);
                    if (n + suffix + 1 < sizeof(t_out)) {
                        memcpy(t_out + n, dd, suffix + 1);
                        return t_out;
                    }
                }
            }
        } else if (lookup_exact(e, s, t_out, sizeof(t_out))) {
            return t_out;
        }
    }

    /* 动态规则 */
    if (translate_dynamic(e, s, t_out, sizeof(t_out))) return t_out;
    return s;
}

const char* loc_tr_n(LocEngine* e, const char* s, size_t len) {
    const char* r;
    if (!e || !s) return s;
    if (len > 0 && len < sizeof(t_inbuf)) {
        if (s == t_inbuf) return s;
        memcpy(t_inbuf, s, len);
        t_inbuf[len] = 0;
        r = loc_tr(e, t_inbuf);
        /* 没命中翻译时返回原指针，避免 TextEx 每帧无谓拷贝/改指针 */
        return (r == t_inbuf) ? s : r;
    }
    return loc_tr(e, s);
}