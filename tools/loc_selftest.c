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

int main(int argc, char** argv) {
    if (argc < 5) return 2;
    const char* image = argv[1];
    const char* game = argv[2];
    const char* dynp = argv[3];
    const char* outp = argv[4];
    LocEngine e={0};
    e.img_map=loc_map_create(4096,1);
    e.auto_map=loc_map_create(1u<<19,0);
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
    snprintf(pat,sizeof(pat),"%s\\common\\ai_faction_theaters\\ai_faction_theaters.txt",game);
    int aliases=0; b=read_file(pat,&n); if(b){aliases=loc_parse_ai_theaters(b,n,e.auto_map);free(b);}
    loc_add_fallback_aliases(e.auto_map);
    FILE* out=fopen(outp,"wb");
    if(!out) return 3;
    fprintf(out,"counts\timg=%d\tauto=%d\tdyn=%d\tfiles=%d\taliases=%d\n",loc_map_count(e.img_map),loc_map_count(e.auto_map),loc_map_count(e.dyn_map),nfiles,aliases);
    static const char* cases[] = {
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
