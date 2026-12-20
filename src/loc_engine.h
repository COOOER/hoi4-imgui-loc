/*
 * loc_engine.h —— ImGui 本地化翻译引擎（纯 C，无平台依赖）
 * 作者：海藻怡
 * SPDX-License-Identifier: MIT
 *
 * 负责：
 *   1) 插件原有 IMG_<FNV1a> 哈希词典解析；
 *   2) 游戏原版 simp_chinese 目录下 yml 键值词典解析与 $变量$ 递归解析；
 *   3) 额外动态键值表（AI 战略键 / AI 定位键等）；
 *   4) AI 阵营战区模板键 -> 原版战区名映射；
 *   5) 静态/动态文本翻译：整串查表、国家 TAG、战略键前缀、复合角色、
 *      调试字符串片段替换等。
 */
#ifndef HOI4_LOC_ENGINE_H
#define HOI4_LOC_ENGINE_H

#include <stddef.h>
#include <stdint.h>

typedef struct LocMap LocMap;

typedef struct {
    LocMap* img_map;   /* 原有 IMG_<FNV> 哈希词典 */
    LocMap* auto_map;  /* 游戏原版本地化 + 动态别名 */
    LocMap* dyn_map;   /* 插件额外显式键值表 */
} LocEngine;

LocMap* loc_map_create(unsigned int slots, int hash_only);
void    loc_map_free(LocMap* m);
void    loc_map_insert(LocMap* m, const char* key, const char* val, int overwrite);
void    loc_map_insert_hash(LocMap* m, uint32_t hash, const char* val);
const char* loc_map_lookup(LocMap* m, const char* key);
const char* loc_map_lookup_hash(LocMap* m, uint32_t hash);
int     loc_map_count(const LocMap* m);

uint32_t loc_fnv1a(const char* s);
uint32_t loc_fnv1a_n(const char* s, size_t n);

/* 解析原来的 IMG_<8位hex>:0 "中文" yml；返回新增/覆盖条目数 */
int loc_parse_img_yml(LocMap* img, const char* buf, size_t len);

/* 解析普通 key:0 "中文" yml（游戏原版本地化 / 额外动态键值表） */
int loc_parse_kv_yml(LocMap* m, const char* buf, size_t len, int overwrite);

/* 解析 common/ai_faction_theaters/ai_faction_theaters.txt：把模板块键映射为 name 对应的中文 */
int loc_parse_ai_theaters(const char* buf, size_t len, LocMap* auto_map);

/* 补上原版中文 yml 中缺失、但截图里确实存在的 5 个科技键 */
void loc_add_fallback_aliases(LocMap* auto_map);

/* 翻译入口：返回原指针或线程局部缓冲区中的译文；线程安全（每线程独立缓冲） */
const char* loc_tr(LocEngine* e, const char* s);
const char* loc_tr_n(LocEngine* e, const char* s, size_t len);

#endif /* HOI4_LOC_ENGINE_H */