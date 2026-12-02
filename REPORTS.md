# REPORTS.md

## 2026-11-27: GitHub Issues (#1〜#7) 原因調査および修正レポート

### Issue #1: PS2 can't Loading（MMCE Game ID 切替失敗 / `launcher.cfg` 設定反映・復元問題）
- **原因**:
  1. `tools/offdisc/launcher/portable_boot.c` と `tools/offdisc/launcher/main.c` で、`PORTABLE_LAUNCHER` でも既定の Game ID が `"PIZD-00000"` に強制されており、8BitMods MemCardPro / MemCardPro 2 環境（Game ID 無効時や同一スロット利用時）で `gamecard()` の `GET_GAMEID` 読み戻し検証が失敗し `"Memory-card Game ID switch did not complete"` / `"storage handoff failed"` で停止していた。
  2. `tools/offdisc/launcher/profile_manager.h` で Game ID 編集 UI が `MMCE_BENCH` 限定になっており、`PORTABLE_LAUNCHER` の UI から `"No Game ID"` を選べなかった。
  3. `tools/offdisc/launcher/main.c` の `cfg_load()` が UTF-8 BOM や `profilegameid - ` の前後空白を許容せず、手動編集した `launcher.cfg` がエラー扱いになり初期値へ戻ることがあった。
- **修正内容**:
  - `tools/offdisc/launcher/portable_boot.c`, `portable_boot.h`: `gameid` の初期値を `""`（未変更）に変更。`gamecard()` でエラーステータス (`s & 0xff00`) の即時検出、読み戻し文字列の末尾空白トリム、詳細診断情報 (`status`, `r`, `id`) の出力を追加。
  - `tools/offdisc/launcher/main.c`: `PORTABLE_LAUNCHER` の `selected_game_id` 初期値を `""` に変更。`cfg_load()` で UTF-8 BOM の除去と `profilegameid` の前後空白トリムを追加。`bench_boot_prepare(1)` 呼び出し直前に `portable_game_id(selected_game_id)` を同期。
  - `tools/offdisc/launcher/profile_manager.h`: `PORTABLE_LAUNCHER` でも `dl_mmce_active` 時に Game ID 編集 UI を有効化。

### Issue #2: Some song title cards appear completely black（曲名タイトルカードが真っ黒になる）
- **原因**:
  - `tools/release/text_native.py` の `title_card()` が旧世代の 20 バイト `.if` ヘッダ（`struct.pack('<HH', 20, 1)`、`data_off = 20`）を出力していた一方、ランタイムの `tools/offdisc/asset_memory.c` (`asset_unpack()`) は EMPRESS 形式の 24 バイトヘッダ（`<HHI`、`data_off = 24`）を前提に `input + 8` からサイズテーブルを読んでいた。
  - これによりサイズテーブルが 4 バイトずれ、全 450 件の生成カード（3rd〜8th、`SNOW` 9th、USA）で境界外メモリを読み出し真っ黒になっていた（20,NOVEMBER や Clione は後発作品のネイティブ 24 バイトカードへ置換されていたため正常表示）。
- **修正内容**:
  - `tools/offdisc/asset_memory.c`: `asset_unpack()` でヘッダ先頭の `data_off` を参照し、20 バイト／24 バイトの両形式を正しく解釈するよう修正（既存生成済みパックもランタイム更新だけで救済可能）。
  - `tools/release/text_native.py`: `title_card()` を正規の EMPRESS 24 バイトヘッダ `struct.pack('<HHI', 24, 1, 0)` に修正。
  - `tools/release/text_cards.json`、`release-inputs/recipes/*.json`（全 450 カード）、`release-inputs/release.json` のサイズ・SHA-256・`content_id` を再計算・更新。
  - `tools/release/test_text.py`: 24 バイトヘッダ出力の回帰テストを追加。

### Issue #3: METALLIC MIND freezes the game when starting the song（および BGA レイヤー欠落）
- **原因**:
  1. `tools/offdisc/launcher/main.c` の `asset_measure()` が 1 曲内の複数 `D` スロットコンテナの raw サイズを**合計ではなく最大値**で計算していた（`METALLIC MIND` は `D 0` 6,065 KB + `D 1` 2,698 KB = 8,763 KB だが、6,065 KB と誤判定され 7 MB 閾値 `0x700000` を下回り、オーディオワークスペース削減が発動せず）。
  2. `tools/offdisc/asset_memory.c` の `asset_queue()` も単体コンテナ `<= 0x700000` で即時リターンするため、合計 7 MB 超のマルチ `D` 曲（`METALLIC MIND`・`CROSSROAD`・`REMINISCENCE` 等 10 曲）がシートトリム・`ASSET_SPLIT_TEXTURE`・`asset_frames_prepare()` を全てバイパスしていた。その結果、EE ヒープ枯渇時に MPEG2 フレーム確保が `NULL` を返し `0x20000000` へ DMA 書き込みしてフリーズ、または `asset_unpack()` 失敗で BGA レイヤー非表示が発生していた。
  3. 付記: 6th style `YESTERDAY` (`a/62/3f`) は ISO から再構築・検証した結果、コンテナ・レコード・アニメーションともに正常であることを確認。
- **修正内容**:
  - `tools/offdisc/launcher/main.c`: `asset_measure()` で `D` コンテナ群の raw サイズを合計（オーバーフロー飽和付き）するよう修正（`add_song()` と `native_asset_plans()` の双方に反映）。
  - `tools/offdisc/asset_memory.c`: `asset_queue()` の条件を `if (total <= 0x700000 && !asset_workspace_trimmed) return 0;` に変更し、ワークスペース削減対象のマルチ `D` 曲が確実に `asset_queue()` と `asset_frames_prepare()` を通るよう修正。

### Issue #4: BAD BOY BASS!! (dj Remo-con MIX) が BMUS フォルダに出る / CROSSROAD が常に Left Story になる
- **原因**:
  1. `BAD BOY BASS!!`: `usa:30` (`rank: 1250`, `beatmania_usa`) が `ninth:27` (`rank: 900`, `9th_style`) にランクで勝ってしまい、`display_preferences` 未設定のため `9th_style` から `beatmania_usa` へ移っていた。
  2. `CROSSROAD`: `pb:9` (`rank: 1600`, Left Story のみ) が `gold:8` (`rank: 1400`, Left Story) とそのバリアント `gold:96` (`variant gold/gold_8 cw 20`, Right Story) を上書きして除外していた。
- **修正内容**:
  - `tools/offdisc/chart_catalog.json` および `tools/release/published_catalog.json` の `display_preferences` に `ninth:27` (SPN/SPH/SPA/DPN/DPH) と `gold:8` (SPN/SPH/SPA/SPB/DPN/DPH/DPA) を追加。
  - `catalog/charts.txt` ブロブおよび `release-inputs/recipes/id-console.json` / `id-host.json` の `selection`・`content_id` を再生成。
  - `tools/release/test_reviewed_catalog.py` に回帰テストを追加。

### Issue #5: Adjustment Timing Song (`Our Song`) が正常に再生されない
- **調査結果**:
  - `F:\Games\ISO\PS2\BEATMANIAIIDX16\EMP.ISO` の `SLPM_552.21` レコード #28 および `songs/empress/id_28/song.txt` の全 12 エクステント（譜面 8・WVB・BGM・ムービー・タイトルカード）をバイト単位・SHA-256 で照合し、すべて完全一致・破損なしを確認。
  - ランタイムで `sid == 28 (0x1c)` を特別扱いする `songdb.S` の `rec_hook` も `play_preview_record == 0` 時はネイティブ計算へ素通りする。
  - 静的データ・コード上の破損は見つからなかったため、具体的な症状（無音・音ズレ・フリーズ等）と使用環境（実機 / PCSX2、USB / MMCE / HostFS 等）の追加情報が必要。

### Issue #6: 機能要望（DistorteD / GOLD / DJ TROOPERS の 5KEYS 専用曲追加、および DJT / 8th フレームパックの 2P 対応）
- **調査結果**:
  - ローカル ISO（13/14/15）を解析し、各ディスク末尾に計 21 曲の 5KEYS 専用エントリ（DistorteD: 6 曲 `sid 97–102`、GOLD: 9 曲 `sid 97–105`、DJ TROOPERS: 6 曲 `sid 97–102`）が存在することを確認。DistorteD/GOLD の生レコードは難易度枠にダミー値 `1` が入っているため、レビュー済み難易度・タイトル画像・カタログ登録の新規設計が必要。
  - DJT / 8th フレームパックの 2P 対応には、リポジトリ外の `.if` コンテナ（`#70`）新規生成に加え、`songdb.c` / `songdb.S` / `eighth_hud.c` / `eighth_hud_assets.h` の 2P 座標・サイド分岐実装が必要。

### Issue #7: Output already exists issue
- **原因**:
  - `tools/release/megamix.py` の `build()` / `_build()` が `output.exists()` を無条件に拒否していたため、ユーザーがエクスプローラー等で事前に空フォルダを作成して指定した場合でも `"Output already exists"` で失敗していた。
- **修正内容**:
  - `tools/release/megamix.py`: 指定先が既存の**空ディレクトリ**（シンボリックリンク・ドライブルートを除く）であればそのままビルド可能とし、完了時に安全に置き換えるよう修正。空でない既存ディレクトリの場合は「空でないため新規または空のディレクトリを指定すること」と明確に案内するようエラーメッセージを改善。
  - `tools/release/test_release.py`: 空ディレクトリへのビルド成功・非空ディレクトリ拒否の回帰テストを追加。

---

## 2026-11-27: ソースからのフルビルド結果（`dist/megamix.zip`）
- **ビルド環境**: WSL (`OracleLinux_9_1`) + `podman` (`ps2dev/ps2dev@sha256:5476fdfbf34d35eb644fde0a6f6533fb554a4a8171ce53dad7cd1df6077dfb05` / `python:3.13-slim`)、LLVM 23.1.3、Zig 0.17.0。
- **ランチャーテンプレート更新 (`ci/launcher-resources.json`)**:
  - `console`: template `3,492,956 B` / packed output `352,628 B`（`EMP.ISO` による補完・LZMA 圧縮検証 PASS）
  - `host`: template `2,493,404 B` / output `2,493,404 B`
- **ランタイム & キャッシュエンジン**:
  - 全 6 ターゲット（`console-{quiet,prep,debug}`, `host-{quiet,prep,debug}`）およびオフライン WASM キャッシュエンジンのビルド PASS。
- **生成物**:
  - `dist/megamix.zip`: `16,078,722 B` (`sha256: fa93dd6c6deb8337e7df8fde159e7db8b2603a0e536505341045c257de116885`, `id-console.json` / `id-host.json` の `package.asset_map` 327 件同期後)
  - `dist/build-receipt.json`
- **実機 ISO フルビルド検証（PCSX2 HostFS: `F:\Games\ISO\PS2\MEGAMIX`）**:
  - 手元 13 ディスク（EMPRESS ベース + 3rd〜9th, 11 RED, 13 DistorteD, 14 GOLD, 15 DJ TROOPERS, 16 PREMIUM BEST の 12 追加パック）をすべてビルド・インストールし、`megamix.py verify` で完全検証 PASS。
  - 追加パックは `F:\Games\ISO\PS2\MEGAMIX-packs\` に保持。

---

## 2026-11-29: 2P BATTLE 難易度別プレイ機能の実装
- **概要**:
  - 既存の EMPRESS / MEGAMIX の 2P BATTLE モードはグローバル難易度 1 つのみで P1 の SP 譜面を P2 へミラーする仕様だったため、P1・P2 で異なる難易度を選択・同時プレイできる機能を追加。
  - **対象外ルール**: P1 難易度と P2 難易度で BGM ストリーム (`0x1e3f30`) または WVB キー音バンク (`0x1e4050`) が異なる楽曲（難易度別で曲・音源が変わる曲）は自動的に対象外とし、従来の同一難易度 BATTLE へ安全にフォールバックする。
- **実装内容**:
  - `tools/offdisc/battle_diff.c`:
    - `bd_enabled` (`0=OFF, 1=ON`, MOD MENU で切替)、`bd_p2_diff`（EMPRESS 実難易度インデックス `0=NORMAL, 1=HYPER, 2=ANOTHER, 4=BLACK`）、`bd_live` 状態を管理。
    - `bd_select_btn()` (`0x18c994`, `0x18d1bc`, `0x18e28c`, `0x18ea80`, `0x18ef28` の `jal 0x130350` フック): ON かつ 2P BATTLE 時、1P SELECT (`0x13ad60(0)`) と 2P SELECT (`0x13ad60(1)`) を分離。2P SELECT 押下時はネイティブの 1P 難易度を変更せず `bd_p2_diff` を曲の存在 SP 譜面（フォルダ画面では N/H/A/B）で循環し、ネイティブ難易度切替 SE (`0x140260(0x1000b)`) を再生。
    - `bd_decide_draw_call()` (`0x1942b0` フック): ネイティブの難易度六角形グロー枠 (`0x25d860`) および `DECIDE?` スプライト (`0x25d870`) を、1P 描画直後に 2P の選択スロット位置 (`0x25d880`, `[0, 75, 150, 150]`) へ同一フォント・同一サイズで描画。
    - `bd_eligible()`: P1/P2 双方の通常 SP 譜面 (`0x1e4170(song, 0, diff)`) の存在・相違を確認し、BGM (`0x1e3f30`) と WVB (`0x1e4050`) が完全一致する場合のみ有効化。
    - `bd_chart_parse()` (`0x13cdf0` フック): P2 側 SP 譜面を `vd_pread()` で同期読み込み、Blowfish 復号 (`0x13d050`/`0x227210`/`0x226ea0`)・LZSS 展開 (`0x13cf50`) の上、`bd_merge_charts()` で P1 譜面とタイムスタンプ順にマージ（P2 側 `0x0→0x1`, `0x2→0x3`, `0xc^=0x10`、共有イベントは P1 優先、終端 `0x6` は `max(end1, end2)`）。
    - `bd_mode_flags_call()` (`0x1ead00` フック): `bd_live` 時に BATTLE ミラービット (`gp[-0x77a4]` bit `0x10`) をクリアし、ノーツ生成 (`0x1e75e0`) とキー音切替 (`0x1ea210`) の双方で P1/P2 独立処理を有効化。
    - `bd_notes_linked()` (`0x1e69dc` フック) & `bd_pacemaker_call()` (`0x1e5040` フック): P2 残りノーツ数 (`gp[-0x778c]`) およびペースメーカー／スコアグラフ総ノーツ数 (`obj+0xe6` / `obj+0x196`) を各サイド独立に設定。
  - `tools/offdisc/lane_options.c`: `lq_note_link()` で `bd_live` 時に S-RANDOM の P1/P2 リンクを解除。
  - `tools/offdisc/mod_menu.c`: `GAME OPTIONS` に `SPLIT BATTLE DIFF: ON/OFF` 行を追加。選曲画面の難易度六角形枠の下側 (`y=334`, BPM 表示と重ならない位置) に `1P` / `2P` バッジおよび音源不一致・譜面不在の対象外曲向け `2P:SAME` を描画。
  - `tools/offdisc/songdb.S`, `songdb.c`, `build_vdisc.py`, `reference-words.json`: 全 10 フック定義・参照ワードを登録。
- **検証・ビルド結果**:
  - `bd_merge_charts()` の C 単体テスト（`-UNDEBUG`、マージ順・イベント変換・バッファ溢れ・終端欠落拒否）PASS。
  - 全 6 R5900 ランタイム (`console/host` × `quiet/prep/debug`) ビルド PASS、`dist/megamix.zip` (`16,094,426 B`, `sha256: 7de526b2a26ff690b41dcc92ef91fb5add0571c661a9886ed14b3adddd027fbc`) 再生成（右上の冗長な `DIFF:` 表示を削除済み）。
  - `F:\Games\ISO\PS2\MEGAMIX` の HostFS ランタイムも最新版へ更新。
  - 追加 ISO 組み込み: `10th style` (`1,421` files) および `12 HAPPY SKY` (`1,523` files) の追加パックを `F:\Games\ISO\PS2\MEGAMIX-packs\{10th,12th}` へビルドし、`F:\Games\ISO\PS2\MEGAMIX` へインストール。全 15 ディスク構成で `megamix.py verify` (`Installation verified`) PASS。

---

## 2026-11-29: 選曲リストの難易度フォールバック表示（`progre/iidx-cs-archive` 機能の取り込み）
- **概要**:
  - `progre/iidx-cs-archive` (v0.3.0) で追加された「選択中の難易度（NORMAL / HYPER / ANOTHER / BLACK）の譜面が存在しない曲も、代替譜面で曲リストに表示する仕組み」を EMPRESS (SLPM_552.21) + MEGAMIX アーキテクチャ向けに移植・統合。
  - **フォールバック規則**: 順位 `NORMAL (0) < HYPER (1) < ANOTHER (2) < BLACK (4)` とし、選択難易度の譜面が無い場合は下方向で最も近い譜面、下にも無ければ上方向で最も近い譜面を表示する（`BEGINNER (3)` は除外）。
  - **対象フォルダ**: 1 楽曲ごとに並ぶ難易度別フォルダすべて（`ALL VERSION (0)`, `EMPRESS (1)`, `OLD VERSION (2)`, `A-Z (15..21)`, `FAVORITE (37..38)`, MEGAMIX 独自フォルダ `59..77`）。`LEVEL 1-12` や `NO PLAY` のような全難易度混在 1 本リストは従来通り。
- **実装内容**:
  - `tools/offdisc/song_fallback.c`:
    - `sf_fallback_diff()`: 曲の所持譜面ビットマスクと選択難易度から表示すべき実譜面難易度を決定。
    - `sf_is_song_category()`: 1 楽曲ごとフォルダ判定。
    - `sf_rebuild_native()` / `sf_rebuild_native_group()`: EMPRESS ネイティブ曲のフォルダリスト（`ALL`, `EMPRESS`, `OLD`, `A-Z`, `FAVORITE`）を `record 0` 順を保ったまま 4 難易度分再構築し、フォルダランプマスクも再集計。
    - `sf_close_body()` (`0x18c7b4`, `0x18c920` フック): フォルダを閉じるとき、フォールバック曲にカーソルを合わせていても開いたときの元難易度枠 (`sf_saved[1]`) へ復元。
    - `sf_cursor_body()` (`0x19012c` フック): 演奏復帰時に `(song, folder_diff)` で照合できなかった場合、曲 ID のみでフォールバック行を探してカーソルと現在難易度枠を同期。
    - `sf_select_body()` (`0x194e4c` フック): SELECT で難易度切替時、途中の難易度が欠けた曲（N+A のみ等）でも曲が実際に持つ次の難易度枠へ正しく巡回。
  - `tools/offdisc/songdb.c`, `tools/offdisc/song_window.c`:
    - `fold_build()`, `fold_copy()`, `fold_stats()` にフォールバック規則を統合し、MEGAMIX 追加曲（ローリングウィンドウ含む）と EMPRESS ネイティブ曲の双方で曲数・フォルダランプ・フォルダ統計・曲リスト表示・ソート順を完全に整合。
  - `tools/offdisc/songdb.S`, `tools/offdisc/build_vdisc.py`, `tools/offdisc/reference-words.json`:
    - `sf_build_entry_hook` (`0x18fd40`), `sf_resume_hook` (`0x19229c`), `sf_close_hook` (`0x18c7b4`, `0x18c920`), `sf_cursor_hook` (`0x19012c`), `sf_select_hook` (`0x194e4c`) の全 5 フック（18 参照ワード、すべて `EMP.ISO` の `SLPM_552.21` と照合済み）を登録。
- **検証・ビルド結果**:
  - `song_fallback.c` の C 単体テスト（`-Wall -Wextra -Werror -UNDEBUG`、`sf_fallback_diff` / `sf_is_song_category` / `sf_rebuild_native_group` の曲順・フォールバック・ランプ集計）PASS。
  - `ci/seal_source.py` / `ci/audit.py` / `ci/render_guides.py --check` PASS。
  - 全 6 ターゲット R5900 ランタイム (`console/host` × `quiet/prep/debug`) およびオフラインキャッシュエンジンビルド PASS、`dist/megamix.zip` (`16,107,611 B`, `sha256: a3f78b72554a0182f92306cfece09da54381abc3d742291b32514ea461bc0e5f`) を再生成。
  - `F:\Games\ISO\PS2\MEGAMIX\launcher\vdisc*.{bin,txt}` の HostFS ランタイムも最新版へ更新済み。


---

## 2026-12-02: ReMOD（PS2 IIDX ReMOD 0.5 / EMPRESS）の取り込みと重複 MOD MENU 項目の削除
- **概要**: R.G.Matsu 氏の ReMOD（EX-HARD, ASSIST EASY, LIFT, R-RANDOM, DJ LEVEL VIEW, DETAIL OPTION）を MEGAMIX 上で動作させる。ReMOD は機械語のみの配布で再配布許諾が確認できないため、リポジトリ・ZIP には一切同梱せず、ユーザー手元の pnach を変換して取り込む方式とした。
- **ビルダー**: `megamix.py remod PNACH_OR_PATCHER_FOLDER DIRECTORY` / `remod --remove DIRECTORY`。`tools/release/remod.py` が pnach の SHA-256（0.5 のみ）・セクション・元値を検証し `launcher/remod.bin`（テキスト 394 語 + `0xD0000..0x100000` のイメージ, CRC32 付き）を生成。
- **ランチャー**: `remod.h` がコールドビルド／キャッシュ復元の後に適用。`vdisc*.txt` の `remod 1`（`remod_state`）、`K`（両者が触る 11 箇所・ReMOD 優先）、`X`（未適用 35 語）、`L`（イメージ内の語: ネイティブ継続先 → MEGAMIX フック）を全照合後に一括書き込み。
- **連鎖**: `draw_hook`, `gsm_background_hard_hook`, `beam_hook`, `beam_scratch_hook`, `eighth_bomb_hook`, `pve_options_hook` を ReMOD の継続先へ接続。レーン色 `cur_tint` は ReMOD の `0xFF000` にも同期。DJ LEVEL の行判定を追加曲 ID（104..122, 128..254）へ拡張（`remod_row_{a,b}_hook`）。R-RANDOM は ReMOD のネイティブ値 5 を使用（`lane` 設定値 6 と対応）。
- **削除した MOD MENU 項目**: FLOATING HI-SPEED / LOCK COVER、LIFT、R-RAN、ADJUSTMENT TIMING、（CUSTOMIZE PLAY SCENE の）FAST/SLOW、F/S COUNTERS、GHOST。旧実装（FHS / LIFT / FAST/SLOW）は素通しまたは常時 OFF。GAS は EX-HARD / A-EASY / HAZARD 選択時は非作動。
- **制限**: EX-HARD CLEAR フォルダ（ID 59 が CUSTOM フォルダと衝突）は未対応。判定タイミングは両プレイヤー共通。ReMOD 未導入時は上記機能は使えない。
- **検証**:
  - ホスト側で `remod_bind()` を再現し、6 ランタイム × 480i / 480p / 480p480 の 18 構成で全期待値一致。
  - PCSX2（HostFS・作業コピー、873 曲構成）で起動〜選曲〜プレイ〜リザルト〜セーブを実行し、オプション画面（R-RAN / EX-HARD / LIFT）、DETAIL OPTION、LIFT 調整（白/緑数字）、FAST/SLOW、EX-HARD（黄ゲージ・POOR -18%）、TIMING STATUS、追加曲の DJ LEVEL プレートと EX-HARD ランプ（レコード値をメモリへ書き込んで表示確認）、MOD MENU・プレビュー編集の項目削除を確認。
  - 未確認: 実機（USB / MMCE）、2P BATTLE / DP、8th フレームパック併用、ASSIST EASY / FLOATING の実プレイ、EX-HARD クリア記録のセーブ→再読込。

---

## 2026-12-02: 2P BATTLE 別難易度の常時有効化・カーソル連動・README 更新
- **変更**: `SPLIT BATTLE DIFF` を MOD MENU から削除し常時有効化。`bd_want`（2P の希望難易度）と `bd_p2_diff`（その曲での実効難易度）を分離し、毎フレーム `bd_sync()` で解決。組み合わせ可能な別難易度が無い曲では、どちらの SELECT でもネイティブの難易度変更を行い両カーソルを連動。
- **STANDARD 対応**: STANDARD は SELECT 判定が `0x130010`（FREE は `0x130350`）のため、対応する 5 箇所もフック。ステージ制限は `chart_listed()` で判定。
- **表示**: 1P / 2P タグを難易度ダイヤの左上 / 右上へ移動。ANOTHER / BLACK が同じダイヤに重なる場合は `1P:A` / `2P:B`。旧 `2P:SAME` 表示は廃止。
- **修正した従来の不具合**: 譜面の無い難易度（例: 5.1.1. の HYPER はファイルだけ存在）を 2P が選べた／追加曲（負の ID）で判定が効かない／2 PLAYERS（DP 譜面を 2 人で分担）にも適用されうる／コース等の譜面読込に影響しうる。
- **検証 (PCSX2)**: FREE で EMPRESS 曲・追加曲の独立選択とプレイ（1P NORMAL / 2P HYPER の別譜面）、ANOTHER のみ音源が異なる One More Lovely と単一譜面の 5.1.1. の連動、STANDARD のステージ制限下の連動を確認。未確認: BLACK の同時選択、RANDOM SELECT、Quick Retry、実機。
- **参考**: One More Lovely の BGA ノイズは ReMOD なし・1P でも発生（PCSX2）。今回の変更とは無関係、原因未調査。
