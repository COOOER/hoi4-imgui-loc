<p align="right">
<a href="README.md">简体中文</a> | <a href="README.en.md">English</a> | <strong>日本語</strong> | <a href="README.ko.md">한국어</a>
</p>

# hoi4-imgui-loc

『Hearts of Iron IV』（HOI4）の **ImGui デバッグ画面を中国語化するプラグイン**です。

作者：**海藻怡 (Haizaoyi)**

本プラグインは `version.dll` プロキシローダーを通じてゲームプロセスに注入され、`hoi4.exe` 内に静的リンクされた Dear ImGui のテキスト/ウィジェット入口を inline hook します。ハードコードされた英語テキストをローカライズ yml の中国語に置き換え、さらに ImGui フォントアトラスへ中国語フォント（デフォルトは Microsoft YaHei）を注入することで、ゲーム内の `imgui` デバッグ画面を完全に中国語表示します。

> 技術原理、リバースエンジニアリングの詳細、関数 RVA、構造体レイアウトは [docs/TECHNICAL.md](docs/TECHNICAL.md) を参照してください。

---

## 既知の問題

- **フルスクリーン最適化**：`hoi4.exe` でフルスクリーン最適化を有効にすると、ゲームが `version.dll` を読み込まなくなります。

## 機能

- **非侵入的な注入**：`hoi4.exe` を改変せず、ゲームの Mod 読み込み機構にも依存しません。`version.dll` が `<ゲームフォルダ>\plugins\*.dll` を自動読み込みします。
- **テキストローカライズ**：元の英語文字列の FNV1a-32 ハッシュで `hoi4_imgui_loc.yml` を検索し、一致したら描画テキストポインタを置き換えます。`##ID` サフィックスの保持に対応し、ヒープ/スタック上の動的文字列もサポートします。
- **コントロールと動的テキストの補完**：全 18 個の hook。`TextWrapped`（`0x2256950`、`TextEx`/`TextV` を通らないラップテキスト、例：AI 空域の `%s: asked %d, unmet %d, present %d`）と `BeginCombo`（`0x22555a0`、コンボボックスのラベル、例：`Mission` → `任务`）を追加。さらに `TextEx` 最終テキスト入口、`InputText`、`RadioButton`、`BeginTabItem`、`TreeNodeBehavior`（`0x2262180`、`TreeNode`/`TreeNodeEx`/`CollapsingHeader` の共通入口）を追加し、動的断片、特性補正フィールド、科学者専門分野、訓練閾値 define、航空機型番名、フォーマット結果に残る ` - <小文字キー>` 引数（例：`西巴尔干 - defense，...` → `西巴尔干 - 防御，...`）もルール/表で翻訳します。
- **ゲーム/Mod ローカライズの自動読み込み**：原版 `localisation\simp_chinese\*.yml` に加え、既定ではランチャーの `dlc_load.json` の `enabled_mods` を読み、有効化中の Mod の `localisation\simp_chinese\*.yml` のみを走査（Mod 译文が原版を上書き；ini の `only_enabled_mods=0` で全 Mod 走査に戻せます）。`$変数$` の再帰解決、HOI4 色コードの除去、`hoi4_imgui_dynamic.yml`（160 条）による不足キー補完に対応します。
- **中国語フォント注入**：`ImFontAtlas::AddFontDefault` を hook し、デフォルトフォントの前に TTF/TTC/OTF 中国語フォントを注入して ImGui のデフォルトフォント `Fonts[0]` にします。ゲーム起動中に複数のフォントアトラスが作成されるケースにも対応します。
- **標準 HOI4 ローカライズ形式**：`l_simp_chinese:` ヘッダ、UTF-8 BOM 付き、LF 改行、` IMG_<8桁FNV1aハッシュ>:0 "テキスト"`。
- **設定可能**：フォントサイズ、TTC インデックス、全 CJK 字形範囲、カスタムフォントパスはすべて `hoi4_imgui_loc.ini` で設定できます。
- **診断ログ**：`plugins\hoi4_imgui_loc.log` に各 hook の成否、yml エントリ数、フォントパス、各アトラスへのフォント注入結果を記録します。

## ディレクトリ構成

```text
hoi4-imgui-loc/
├─ README.md                    プロジェクト説明（中国語、デフォルト）
├─ README.en.md                 英語版
├─ README.ja.md                 このファイル（日本語）
├─ README.ko.md                 韓国語版
├─ LICENSE                      MIT ライセンス（プロジェクトのコード/ドキュメント）
├─ THIRD_PARTY_NOTICES.md       サードパーティ version.dll の出典と声明
├─ docs/
│  └─ TECHNICAL.md              技術原理とリバースエンジニアリングノート
├─ src/
│  ├─ hoi4_imgui_loc.c          プラグイン主ソース（C / Win32 API）
│  └─ hooks_gen.h               自動生成された hook プロローグバイト + リロケーションテーブル
├─ tools/
│  ├─ gen_hooks.py             hoi4.exe から hooks_gen.h を生成（capstone）
│  └─ gen_yml.py               ハードコード文字列リストから yml テンプレートを生成
├─ iterations/                  過去バージョンとイテレーションバックアップ（v1.0 旧版スナップショット、2026-12-20 v2/v3/v4 バックアップ、参照・ロールバック用）
└─ release/
   ├─ version.dll               サードパーティ DLL プロキシローダー（鋼4性能プラグイン MOD 由来、声明参照）
   └─ plugins/
      ├─ hoi4_imgui_loc.dll     ビルド済みプラグイン
      ├─ hoi4_imgui_loc.ini     設定ファイル
      └─ hoi4_imgui_loc/
         ├─ hoi4_imgui_loc.yml          IMG_ ハッシュ辞書（910 条）
         └─ hoi4_imgui_dynamic.yml      明示キー表（160 条）
```

## 過去バージョンとイテレーションバックアップ

`iterations/` ディレクトリには旧版スナップショットとローカルバックアップを保存しています（参照・ロールバック専用で、ビルドには含まれません）：

- `iterations/legacy_v1.0_2026-12-16/`：旧 v1.0 Release の展開スナップショット。GitHub 上の旧 v1.0 Release もそのまま残しています。
- `iterations/backup_hoi4_imgui_loc_2026-12-20_v2/`、`v3/`、`v4/`：2026-12-20 のローカルバックアップを原状のまま収録。
- 現行版は `release/` にあります。詳細・ハッシュ・ロールバック手順は [iterations/README.md](iterations/README.md)（中国語）を参照してください。

## インストール

`release/` の中身を元のディレクトリ構造のままゲームのルートフォルダ（`hoi4.exe` と同じ階層）に解凍/コピーします：

```text
<ゲームフォルダ>\
├─ hoi4.exe
├─ version.dll
└─ plugins\
   ├─ hoi4_imgui_loc.dll
   ├─ hoi4_imgui_loc.ini
   └─ hoi4_imgui_loc\
      └─ hoi4_imgui_loc.yml
```

説明：

- `version.dll` は透過的な DLL プロキシローダーで、`<ゲームフォルダ>\plugins\*.dll` を列挙して読み込みます。
- すでに「钢4性能插件（HOI4 性能加速プラグイン）」を使用している場合は、その `version.dll`（同じプロキシローダー）と `hoi4_perf_accel.dll` を残し、本プラグインを同じ `plugins` フォルダに入れるだけで共存できます。
- インストール前にゲームバージョンと `hoi4.exe` の SHA256 が一致することを確認してください（「既知の制限」を参照）。

## 使い方

1. ゲームを起動し、メインメニューまたはセーブに入ったらコンソール（`~` キー）を開きます。
2. `imgui on` と入力して ImGui デバッグ UI を有効化します。
3. `imgui show all` ですべてのウィンドウを表示。`imgui show <ウィンドウ名>`（例：`imgui show ai_navy`）で特定のウィンドウだけ表示できます。
4. テキストは `plugins\hoi4_imgui_loc\hoi4_imgui_loc.yml` から読み込まれます。変更後はゲームを再起動してください。

### 設定（`plugins\hoi4_imgui_loc.ini`）

```ini
; 中国語フォントのピクセルサイズ（デフォルト 18）
font_size=18
; TTC フォントコレクションのインデックス（msyh.ttc は 0）
font_index=0
; 1=完全な CJK 範囲 0x4E00-0x9FFF（約 2.1 万字）を読み込み；0=ラテン/句読点のみ
full_cjk=1
; 任意：カスタムフォントパス（plugins フォルダ基準の相対パス、または絶対パス）
; font_path=hoi4_imgui_loc\font.ttf
```

フォント読み込みの優先順位：

1. ini の `font_path` で指定されたフォント；
2. `<プラグインフォルダ>\hoi4_imgui_loc\font.ttf|font.ttc|font.otf`；
3. システムフォント `C:\Windows\Fonts\msyh.ttc`、`msyh.ttf`、`simhei.ttf`、`Deng.ttf`、`simsun.ttc`。

### ローカライズ yml の形式

```yaml
l_simp_chinese:
 IMG_F9F00A99:0 "%s：%i" # 0x2ab9514
 IMG_3A355BD2:0 "令牌" # 0x2ab951c
```

- key は元の英語文字列の FNV1a-32 ハッシュで、形式は `IMG_<8桁大文字16進数>`。変更しないでください。
- 引用符内の訳文だけを編集してください。`%s`、`%d`、`%.2f`、`%3i%%`、`##ID` などはそのまま残してください。
- アンダースコア / `GFX_` / 全大文字のエントリは内部 ID であることが多く、通常は表示されないため無視して構いません。
- 異なる 2 つの英語原文が同じ中国語訳になると、ImGui コントロール ID の衝突（チェックボックスの連動など）が起きる可能性があります。訳文の後ろに `##一意id` を追加してください。プラグインは `##` より前の部分だけを翻訳し、サフィックスを保持します。

## ソースからのビルド

ソースは純粋な C + Win32 API で、Linux/macOS から zig でクロスコンパイルできます：

```bash
pip install ziglang
zig cc -target x86_64-windows-gnu -shared -O2 -o hoi4_imgui_loc.dll src/hoi4_imgui_loc.c src/loc_engine.c -lshell32
```

`src/hooks_gen.h` はリポジトリに同梱されています。`hoi4.exe` から再生成する場合（`pip install capstone` が必要）：

```bash
python tools/gen_hooks.py <hoi4.exe のパス> src/hooks_gen.h
python tools/gen_yml.py <hardcoded_strings.txt> release/plugins/hoi4_imgui_loc/hoi4_imgui_loc.yml
```

## 既知の制限

- **バージョン固定**：すべての hook RVA と `ImFontConfig`/`ImFontAtlas` オフセットは以下の `hoi4.exe` を逆解析したものです。他のゲームバージョンやチェックサムでは異なり、失敗やクラッシュの原因になります：
  - PE32+ x64、MSVC 14.42、56,600,184 バイト
  - SHA256：`d4584fdaf6593ca08696715c8fb773a87bde28727c92b6b7f796c9b01aab16fe`
- **一部テキストは英語のまま**：現在 `TextV`/`TextUnformatted`/`Button`/`Checkbox`/`Selectable`/`CollapsingHeader`/`Begin` および色付きテキストラッパー関数をカバーしています。他のウィジェットや `ImGui::Text("%s", ...)` パラメータ経由の動的テキストは置き換えられない場合があります。今後 hook や翻訳エントリを追加して対応できます。
- **全 CJK のオーバーヘッド**：`full_cjk=1` は約 2.1 万字をラスタライズするため、起動がやや遅く、VRAM 使用量が少し増えます。`full_cjk=0` にするとラテン/句読点のみになります。
- バージョン改造ツール（トレーナー）や他言語版 exe での動作は保証されません。
- ログ `plugins\hoi4_imgui_loc.log` は起動ごとに上書きされます。トラブルシューティング時は最新のログを保持してください。

## サードパーティファイルの声明

`release/version.dll` は**本プロジェクトのオリジナルではありません**。『Hearts of Iron IV』の**钢4性能插件**（HOI4 性能加速プラグイン / `hoi4_perf_accel`）MOD 由来です。本プロジェクトはその `version.dll` の DLL プロキシローダー機能を借用してそのファイルをそのまま再配布しているだけです。詳細は [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) を参照してください。`version.dll` 以外の本リポジトリのソースコード、スクリプト、ドキュメント、ローカライズ yml、`hoi4_imgui_loc.dll` はすべて本プロジェクトのオリジナルコンテンツです。

## ライセンス

本プロジェクトのオリジナル部分は [MIT License](LICENSE) で公開されています。サードパーティファイル `version.dll` は MIT の対象外であり、権利は元の MOD 作者に帰属します。
