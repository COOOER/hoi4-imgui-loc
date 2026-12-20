#include "loc_engine.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char* read_file(const char* path, size_t* outn) {
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    DWORD sz = GetFileSize(h, NULL);
    if (sz == INVALID_FILE_SIZE || sz > 48*1024*1024) { CloseHandle(h); return NULL; }
    char* b = (char*)malloc(sz+1);
    DWORD rd=0; ReadFile(h,b,sz,&rd,NULL); CloseHandle(h);
    b[rd]=0; if(outn)*outn=rd; return b;
}
static void write_utf8(FILE* f, const char* s) { fwrite(s,1,strlen(s),f); }

/* 递归扫描模组 localisation\simp_chinese 目录（测试用，覆盖加载顺序 overwrite=1） */
static int scan_yml_dir(const char* dir, LocMap* m, int depth) {
    char pat[1024];
    WIN32_FIND_DATAA fd;
    HANDLE fh;
    int files = 0;
    if (!dir || depth > 4) return 0;
    snprintf(pat, sizeof(pat), "%s\\*.yml", dir);
    fh = FindFirstFileA(pat, &fd);
    if (fh != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                char fp[1200];
                size_t sz = 0;
                snprintf(fp, sizeof(fp), "%s\\%s", dir, fd.cFileName);
                char* fb = read_file(fp, &sz);
                if (fb) { loc_parse_kv_yml(m, fb, sz, 1); files++; free(fb); }
            }
        } while (FindNextFileA(fh, &fd));
        FindClose(fh);
    }
    if (depth < 4) {
        snprintf(pat, sizeof(pat), "%s\\*", dir);
        fh = FindFirstFileA(pat, &fd);
        if (fh != INVALID_HANDLE_VALUE) {
            do {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                    strcmp(fd.cFileName, ".") != 0 && strcmp(fd.cFileName, "..") != 0) {
                    char sub[1200];
                    snprintf(sub, sizeof(sub), "%s\\%s", dir, fd.cFileName);
                    files += scan_yml_dir(sub, m, depth + 1);
                }
            } while (FindNextFileA(fh, &fd));
            FindClose(fh);
        }
    }
    return files;
}

int main(int argc, char** argv) {
    if (argc < 5) return 2;
    const char* image = argv[1];
    const char* game = argv[2];
    const char* dynp = argv[3];
    const char* outp = argv[4];
    LocEngine e={0};
    e.img_map=loc_map_create(4096,1);
    e.auto_map=loc_map_create(1u<<20,0);
    e.dyn_map=loc_map_create(2048,0);
    size_t n=0; char* b=read_file(image,&n);
    if(b){loc_parse_img_yml(e.img_map,b,n);free(b);}
    b=read_file(dynp,&n); if(b){loc_parse_kv_yml(e.dyn_map,b,n,1);free(b);}
    char pat[1024]; snprintf(pat,sizeof(pat),"%s\\localisation\\simp_chinese\\*.yml",game);
    WIN32_FIND_DATAA fd; HANDLE fh=FindFirstFileA(pat,&fd); int nfiles=0;
    if(fh!=INVALID_HANDLE_VALUE){
        do{
            if(!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)){
                char fp[1200]; snprintf(fp,sizeof(fp),"%s\\localisation\\simp_chinese\\%s",game,fd.cFileName);
                size_t sz=0; char* fb=read_file(fp,&sz);
                if(fb){loc_parse_kv_yml(e.auto_map,fb,sz,0); nfiles++; free(fb);}
            }
        }while(FindNextFileA(fh,&fd));
        FindClose(fh);
    }
    int mfiles=0;
    if(argc>6){
        snprintf(pat,sizeof(pat),"%s",argv[6]);
        mfiles=scan_yml_dir(pat,e.auto_map,0);
    }
    snprintf(pat,sizeof(pat),"%s\\common\\ai_faction_theaters\\ai_faction_theaters.txt",game);
    int aliases=0; b=read_file(pat,&n); if(b){aliases=loc_parse_ai_theaters(b,n,e.auto_map);free(b);}
    loc_add_fallback_aliases(e.auto_map);
    FILE* out=fopen(outp,"wb");
    if(!out) return 3;
    fprintf(out,"counts\timg=%d\tauto=%d\tdyn=%d\tfiles=%d\tmfiles=%d\taliases=%d\n",loc_map_count(e.img_map),loc_map_count(e.auto_map),loc_map_count(e.dyn_map),nfiles,mfiles,aliases);
    static const char* cases[] = {
      "西巴尔干 - defense，评分 8095（脚本 0），基地距离 0",
      "地对空: asked 382, unmet 382, present 0",
      "地对空：需求 382，缺口 382，在场 0",
      "Mission",
      "Tag","Search","ENG (2)","SOV (3)","antagonize: 40","western_europe - 11 个地区",
      "Advisor/Unit leader","Advisor/Country leader","Peace (default)","War (engaged > 0.1)","Surrender (surrender > 0)",
      "Detectable targets (29)","Weight=6226.024 - [advisor political_advisor] 尼古拉 (SOV_nikolay)",
      "Score: 6226.0245, PP cost: 150","Weight: 10","Rule:成员国在兵力上超过阵营领袖",
      "Connected With Theatre: 1","Unit: 52ya FrontId: 11 Score: 67",
      "Front 25 debugId=30. (defense) state='斯大林格勒' 25[21",
      "Theatre Id: 7 堪察加 X:5282 Y:1840","Id: 25 Demand:3 Assigned:3 ExternalDemand: 0",
      "Armies: 0","Divisions: 3","SectionID: 0","Enemy Provinces: 0",
      "Cached Max Supply: 441.09335 Actual Supply Use: 2.4148",
      "苏维埃社会主义共和国联盟 - MAJOR - DIST: 537.767","小型海军：no",
      "construction1","anti_air_equipment","explosive_ammo_equipment","photo_reconnaissance",
      "wartime_train","carrier","battleship","ENG","SOV","AST",
      "western_europe","north_africa_uk","barbarossa_north","chinese_coastline","japanese_home_islands",
      /* 第二轮：动态拼接、树节点标签、特质修正、科学家专长、决议键、飞机型号 */
      "TODO","ai_will_do = 1","Base=-0.027 Path= NOT IMPLEMENTED","Base=0.5 Path= NOT IMPLEMENTED",
      " Base=0.5 Path= NOT IMPLEMENTED","Base value (precomputed): 1.5","Base value (precomputed): -0.115",
      "Theaters - 女帝","AI Weights - 莉维妮娅","western_europe - 11 个地区",
      "莉维妮娅禁卫 - SUBJECT - DIST: 378.868",
      "Specialization: specialization_nuclear","Specialization: specialization_naval","Specialization: specialization_air",
      "production_efficiency_cap_factor: 0.5","defense: 0.02","breakthrough: 0.1","build_cost_ic: 0.385",
      "soft_attack: -0.125","hard_attack: -0.1","armor_value: -0.25","reliability: -0.025",
      "STOP_TRAINING_ACTIVE_COMBAT_RATIO","STOP_TRAINING_SUPPLY_LEVEL","STOP_TRAINING_EQUIPMENT_LEVEL",
      "START_TRAINING_SUPPLY_LEVEL","START_TRAINING_EQUIPMENT_LEVEL","STOP_TRAINING_FULLY_TRAINED_FACTOR",
      "TRAINING_MAX_LEVEL","DEPLOY_MIN_*","DEPLOY_MIN_EQUIPMENT_CAP_DEPLOY_FACTOR","DEPLOY_MIN_EQUIPMENT_PEACE_FACTOR",
      "DEPLOY_MIN_EQUIPMENT_SURRENDER_FACTOR","DEPLOY_MIN_EQUIPMENT_WAR_FACTOR","DEPLOY_MIN_TRAINING_PEACE_FACTOR",
      "DEPLOY_MIN_TRAINING_SURRENDER_FACTOR","DEPLOY_MIN_TRAINING_WAR_FACTOR","STOP_TRAINING_TOOLTIP_WILL_STOP_AT_MAX_INFO",
      "land_super_heavy_tank_anti_air","land_modern_tank_artillery","land_modern_tank_aa","land_modern_heavy_breakthrough",
      "protect: 10","recruit_scientist: 5","mechanised_infantry2","improved_ship_hull_heavy",
      "Hawker Fury","Gloster Gladiator A","Fairey Gordon","Hawker Nimrod","Blackburn Shark","Vickers Vildebeest",
      "Handley Page Heyford","Hawker Fury B","Hawker Nimrod A","Gloster Gladiator C","Handley Page Heyford A","Bristol Blenheim",
      "YYI_bop_empress_centralize","YYI_refresh_mec_design","YYI_guns_before_butter","YYI_arbeit_und_brot",
      "YYI_start_limited_war","YYI_import_tariffs","YYI_implement_rations","YYI_implement_wage_controls",
      "YYI_bingmban_3","YYI_bingmban_5","YYI_border_war_stage_1",
      NULL
    };
    for(int i=0;cases[i];i++){
        const char* got=loc_tr(&e,cases[i]);
        write_utf8(out,cases[i]); fputs("\t=>\t",out); write_utf8(out,got); fputs("\n",out);
    }
    if(argc>5){
        FILE* kf=fopen(argv[5],"rb");
        if(kf){
            char line[512];
            while(fgets(line,sizeof(line),kf)){
                size_t l=strlen(line);
                while(l && (line[l-1]=='\n'||line[l-1]=='\r'||line[l-1]==' '||line[l-1]=='\t')) line[--l]=0;
                if(!l) continue;
                const char* got=loc_tr(&e,line);
                fputs("KEY\t",out); write_utf8(out,line); fputs("\t=>\t",out); write_utf8(out,got); fputs("\n",out);
            }
            fclose(kf);
        }
    }
    fclose(out);
    return 0;
}
