<p align="right">
<a href="README.md">简体中文</a> | <a href="README.en.md">English</a> | <a href="README.ja.md">日本語</a> | <strong>한국어</strong>
</p>

# hoi4-imgui-loc

『Hearts of Iron IV』(HOI4) **ImGui 디버그 UI 중국어 localization 플러그인**입니다.

작성자: **海藻怡 (Haizaoyi)**

이 플러그인은 `version.dll` 프록시 로더를 통해 게임 프로세스에 주입되며, `hoi4.exe` 내부에 정적으로 링크된 Dear ImGui 텍스트/위젯 진입점을 inline hook하여 하드코딩된 영어 문자열을 localization yml의 중국어로 교체하고, ImGui 폰트 아틀라스에 중국어 폰트(기본 Microsoft YaHei)를 주입하여 게임 내 `imgui` 디버그 UI가 완전히 중국어로 표시되도록 합니다.

> 기술 원리, 리버스 엔지니어링 세부 사항, 함수 RVA, 구조체 레이아웃은 [docs/TECHNICAL.md](docs/TECHNICAL.md)를 참고하세요.

---

## 알려진 문제

- **전체 화면 최적화**: `hoi4.exe`에서 전체 화면 최적화를 켜면 게임이 `version.dll`을 읽지 못합니다.

## 기능

- **비침투적 주입**: `hoi4.exe`를 수정하지 않고 게임의 모드 로딩 메커니즘에 의존하지 않습니다. `version.dll`이 `<게임 폴더>\plugins\*.dll`을 자동으로 로드합니다.
- **텍스트 localization**: 원본 영어 문자열의 FNV1a-32 해시로 `hoi4_imgui_loc.yml`을 조회하고, 일치하면 그리기 텍스트 포인터를 교체합니다. `##ID` 접미사 유지를 지원하고 힙/스택의 동적 문자열도 지원합니다.
- **컨트롤 및 동적 텍스트 확장**: 총 18개 Hook. `TextWrapped`(`0x2256950`, `TextEx`/`TextV`를 거치지 않는 래핑 텍스트, 예: AI 공역의 `%s: asked %d, unmet %d, present %d`)와 `BeginCombo`(`0x22555a0`, 콤보박스 라벨, 예: `Mission` → `任务`)를 추가했습니다. 또한 `TextEx` 최종 텍스트 진입점, `InputText`, `RadioButton`, `BeginTabItem`, `TreeNodeBehavior`(`0x2262180`, `TreeNode`/`TreeNodeEx`/`CollapsingHeader` 라벨의 공통 진입점)를 추가하고, 동적 조각, 특성 수정 필드, 과학자 전문화, 훈련 define, 항공기 모델명, 포맷 결과에 남은 ` - <소문자 키>` 인수(예: `西巴尔干 - defense，...` → `西巴尔干 - 防御，...`)도 규칙/표로 번역합니다.
- **게임/모드 localization 자동 로드**: 원본 `localisation\simp_chinese\*.yml` 외에 기본적으로 런처의 `dlc_load.json`에 있는 `enabled_mods`를 읽어 활성화된 모드의 `localisation\simp_chinese\*.yml`만 스캔(모드 항목이 원본을 덮어씀; ini의 `only_enabled_mods=0`으로 전체 모드 스캔으로 복귀), `$변수$` 재귀 해석 및 HOI4 색상 코드 제거, `hoi4_imgui_dynamic.yml`(160개)로 누락 키 보완을 지원합니다.
- **중국어 폰트 주입**: `ImFontAtlas::AddFontDefault`를 hook하여 기본 폰트 앞에 TTF/TTC/OTF 중국어 폰트를 주입해 ImGui 기본 폰트 `Fonts[0]`로 만듭니다. 게임 시작 중 여러 폰트 아틀라스가 생성되는 경우도 처리합니다.
- **표준 HOI4 localization 형식**: `l_simp_chinese:` 헤더, UTF-8 BOM, LF 줄바꿈, ` IMG_<8자리 FNV1a 해시>:0 "텍스트"`.
- **구성 가능**: 폰트 크기, TTC 인덱스, 전체 CJK 글리프 범위, 사용자 정의 폰트 경로를 모두 `hoi4_imgui_loc.ini`에서 설정할 수 있습니다.
- **진단 로그**: `plugins\hoi4_imgui_loc.log`에 각 hook 설치 성공 여부, yml 항목 수, 폰트 경로, 아틀라스별 폰트 주입 결과를 기록합니다.

## 디렉터리 구조

```text
hoi4-imgui-loc/
├─ README.md                    프로젝트 설명(중국어, 기본)
├─ README.en.md                 영어판
├─ README.ja.md                 일본어판
├─ README.ko.md                 이 파일(한국어)
├─ LICENSE                      MIT 라이선스(프로젝트 코드/문서)
├─ THIRD_PARTY_NOTICES.md       서드파티 version.dll의 출처와 고지
├─ docs/
│  └─ TECHNICAL.md              기술 원리와 리버스 엔지니어링 노트
├─ src/
│  ├─ hoi4_imgui_loc.c          플러그인 메인 소스(C / Win32 API)
│  └─ hooks_gen.h                자동 생성 hook 프롤로그 바이트 + 재배치 테이블
├─ tools/
│  ├─ gen_hooks.py              hoi4.exe에서 hooks_gen.h 생성(capstone)
│  └─ gen_yml.py                하드코딩 문자열 목록에서 yml 템플릿 생성
├─ iterations/                  이전 버전 및 반복 백업(v1.0 구버전 스냅샷, 2026-12-20 v2/v3/v4 백업, 참고/롤백 전용)
└─ release/
   ├─ version.dll               서드파티 DLL 프록시 로더(钢4性能插件 모드 유래, 고지 참고)
   └─ plugins/
      ├─ hoi4_imgui_loc.dll     컴파일된 플러그인
      ├─ hoi4_imgui_loc.ini     설정 파일
      └─ hoi4_imgui_loc/
         ├─ hoi4_imgui_loc.yml          IMG_ 해시 사전(910개)
         └─ hoi4_imgui_dynamic.yml      명시적 키 테이블(160개)
```

## 이전 버전 및 반복 백업

`iterations/` 디렉터리는 구버전 스냅샷과 로컬 백업을 보관하며, 참고 및 롤백 전용으로 빌드에는 포함되지 않습니다:

- `iterations/legacy_v1.0_2026-12-16/`: 구 v1.0 Release의 압축 해제 스냅샷이며, GitHub의 구 v1.0 Release도 그대로 유지됩니다.
- `iterations/backup_hoi4_imgui_loc_2026-12-20_v2/`, `v3/`, `v4/`: 2026-12-20 로컬 백업을 원본 그대로 수록.
- 현재 버전은 `release/`에 있으며, 상세 내용·해시·롤백 방법은 [iterations/README.md](iterations/README.md)(중국어)를 참고하세요.

## 설치

`release/`의 내용을 원래 디렉터리 구조 그대로 게임 루트 폴더(`hoi4.exe`와 같은 위치)에 압축 해제/복사합니다:

```text
<게임 폴더>\
├─ hoi4.exe
├─ version.dll
└─ plugins\
   ├─ hoi4_imgui_loc.dll
   ├─ hoi4_imgui_loc.ini
   └─ hoi4_imgui_loc\
      └─ hoi4_imgui_loc.yml
```

설명:

- `version.dll`은 투명한 DLL 프록시 로더로, `<게임 폴더>\plugins\*.dll`을 열거하여 로드합니다.
- 이미 「钢4性能插件(HOI4 성능 가속 플러그인)」을 사용 중이라면 해당 `version.dll`(동일한 프록시 로더)과 `hoi4_perf_accel.dll`을 유지하고, 이 플러그인을 같은 `plugins` 폴더에 넣기만 하면 공존합니다.
- 설치 전 게임 버전과 `hoi4.exe` SHA256이 일치하는지 확인하세요(「알려진 제한」 참고).

## 사용

1. 게임을 시작하고 메인 메뉴나 세이브에 들어간 뒤 콘솔(`~` 키)을 엽니다.
2. `imgui on`을 입력해 ImGui 디버그 UI를 활성화합니다.
3. `imgui show all`로 모든 창을 표시하거나 `imgui show <창 이름>`(예: `imgui show ai_navy`)으로 특정 창만 표시할 수 있습니다.
4. 텍스트는 `plugins\hoi4_imgui_loc\hoi4_imgui_loc.yml`에서 읽으며, 수정 후 게임을 재시작해야 적용됩니다.

### 구성(`plugins\hoi4_imgui_loc.ini`)

```ini
; 중국어 폰트 픽셀 크기(기본 18)
font_size=18
; TTC 폰트 컬렉션 인덱스(msyh.ttc는 0)
font_index=0
; 1=전체 CJK 범위 0x4E00-0x9FFF(약 2.1만 글자) 로드; 0=라틴/문장부호만
full_cjk=1
; 선택: 사용자 정의 폰트 경로(plugins 폴더 기준 상대 경로 또는 절대 경로)
; font_path=hoi4_imgui_loc\font.ttf
```

폰트 로드 우선순위:

1. ini의 `font_path`로 지정된 폰트;
2. `<플러그인 폴더>\hoi4_imgui_loc\font.ttf|font.ttc|font.otf`;
3. 시스템 폰트 `C:\Windows\Fonts\msyh.ttc`, `msyh.ttf`, `simhei.ttf`, `Deng.ttf`, `simsun.ttc`.

### localization yml 형식

```yaml
l_simp_chinese:
 IMG_F9F00A99:0 "%s：%i" # 0x2ab9514
 IMG_3A355BD2:0 "令牌" # 0x2ab951c
```

- key는 원본 영어 문자열의 FNV1a-32 해시이며 `IMG_<8자리 대문자 16진수>` 형식입니다. 수정하지 마세요.
- 따옴표 안의 번역만 수정하세요. `%s`, `%d`, `%.2f`, `%3i%%`, `##ID` 등은 그대로 유지해야 합니다.
- 밑줄 / `GFX_` / 전부 대문자인 항목은 내부 ID인 경우가 많아 보이지 않으므로 무시해도 됩니다.
- 서로 다른 두 영어 원문이 같은 중국어로 번역되면 ImGui 컨트롤 ID 충돌(체크박스 연동 등)이 발생할 수 있습니다. 번역 뒤에 `##고유id`를 추가하세요. 플러그인은 `##` 앞부분만 번역하고 접미사는 유지합니다.

## 소스에서 컴파일

소스는 순수 C + Win32 API이며 Linux/macOS에서 zig로 크로스 컴파일할 수 있습니다:

```bash
pip install ziglang
zig cc -target x86_64-windows-gnu -shared -O2 -o hoi4_imgui_loc.dll src/hoi4_imgui_loc.c src/loc_engine.c -lshell32
```

`src/hooks_gen.h`는 저장소에 포함되어 있습니다. `hoi4.exe`에서 다시 생성하려면(`pip install capstone` 필요):

```bash
python tools/gen_hooks.py <hoi4.exe 경로> src/hooks_gen.h
python tools/gen_yml.py <hardcoded_strings.txt> release/plugins/hoi4_imgui_loc/hoi4_imgui_loc.yml
```

## 알려진 제한

- **버전 고정**: 모든 hook RVA와 `ImFontConfig`/`ImFontAtlas` 오프셋은 아래 `hoi4.exe`를 리버스 엔지니어링한 것입니다. 다른 게임 버전이나 체크섬은 다르며 실패하거나 크래시할 수 있습니다:
  - PE32+ x64, MSVC 14.42, 56,600,184바이트
  - SHA256: `d4584fdaf6593ca08696715c8fb773a87bde28727c92b6b7f796c9b01aab16fe`
- **일부 텍스트는 여전히 영어**: 현재 `TextV`/`TextUnformatted`/`Button`/`Checkbox`/`Selectable`/`CollapsingHeader`/`Begin` 및 색상 텍스트 래퍼 함수를 커버합니다. 다른 위젯이나 `ImGui::Text("%s", ...)` 매개변수를 통해 전달되는 일부 동적 텍스트는 교체되지 않을 수 있으며, 나중에 hook이나 번역 항목을 추가할 수 있습니다.
- **전체 CJK 오버헤드**: `full_cjk=1`은 약 2.1만 한자를 래스터화하므로 시작이 약간 느리고 VRAM 사용량이 조금 늘어납니다. `full_cjk=0`으로 설정하면 라틴/문장부호만 유지됩니다.
- 버전 수정기(트레이너)나 다른 언어 exe에서는 동작을 보장하지 않습니다.
- 로그 `plugins\hoi4_imgui_loc.log`는 시작할 때마다 덮어쓰기됩니다. 문제 해결 시 최신 로그를 보관하세요.

## 서드파티 파일 고지

`release/version.dll`은 **본 프로젝트의 오리지널이 아닙니다**. 『Hearts of Iron IV』의 **钢4性能插件**(HOI4 성능 가속 플러그인 / `hoi4_perf_accel`) 모드에서 유래했습니다. 본 프로젝트는 해당 `version.dll`의 DLL 프록시 로더 기능을 빌려 그 파일을 그대로 재배포할 뿐입니다. 자세한 내용은 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)를 참고하세요. `version.dll`을 제외한 이 저장소의 나머지 소스 코드, 스크립트, 문서, localization yml, `hoi4_imgui_loc.dll`은 모두 본 프로젝트의 오리지널 콘텐츠입니다.

## 라이선스

본 프로젝트의 오리지널 부분은 [MIT License](LICENSE)로 공개되어 있습니다. 서드파티 파일 `version.dll`은 MIT 범위에 포함되지 않으며, 권리는 원본 모드 작성자에게 귀속됩니다.
