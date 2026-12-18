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

---

## 2026-12-03: EX-HARD CLEAR フォルダーの追加
- **背景**: ReMOD の EX-HARD CLEAR フォルダー（元 ID 59）は MEGAMIX の CUSTOM フォルダーと ID が衝突するため、取り込み時は外していた。
- **実装**: フォルダー ID 78（`EXH_FOLDER`）として MEGAMIX の仮想フォルダー `VF_EXH` に追加。ランチャーのメニュー順で FULL COMBO と HARD CLEAR の間に置き、表示は ReMOD 有効時のみ（`vis_hook` / `shown()`）。
  - EMPRESS 曲は ReMOD 自身が作るリスト（`0xFB000` の 4 枠）を、追加曲は保存レコード（ランプ 5 + `+0x1b` bit7）を MEGAMIX が集計し、曲数・フォルダーランプ・統計・曲リストを統合。
  - ReMOD のフォルダー描画（バー・タイトル・ランプ）は残し、ID を 78 へ付け替え。リスト構築・メニュー挿入・可視判定のパッチは引き続き不適用（`REMOD_SKIP`）。ReMOD のフォルダー行ランプ判定が使う旧行 ID（100/101, `+0x468`）を ceiling 後の値（125/126, `+0x404`）へ補正。
- **ランプ**: 黄・赤の点滅ランプは ReMOD 既存の機能で、追加曲でも表示されることを確認。ASSIST EASY でのクリアは ReMOD の仕様どおり ASSIST CLEAR（ランプ値 2）。
- **検証 (PCSX2)**: 追加曲（Attack the music）と EMPRESS 曲（DOMINION）を EX-HARD でクリアし、セーブ後に EX-HARD CLEAR フォルダーへ 2 曲表示、フォルダー位置、点滅ランプを確認。ASSIST EASY の実プレイは未確認（コード上で確認）。

---

## 2026-12-03: フォルダ内ソートと SORT MENU
- **操作**: 選曲画面で SELECT を押している間、曲リストの左に SORT MENU（10 項目、選択中を黄色）を表示。押したまま 2/4 鍵で次、6 鍵で前（DualShock は L1/R1 で次、L2/R2 で前。MOD MENU の 1/3/5 = □/×/○ に合わせた割り当て）。SELECT 単押しの難易度変更は従来どおり（ユーザー指定）。SELECT + 該当鍵の間はネイティブ更新を止め、鍵盤で曲が決定されないようにした。
- **ソート**: DEFAULT / MUSIC NAME / DIFFICULTY / VERSION / MAX BPM / DIFFICULTY TYPE / CLEAR LAMP / SCORE RATE / MISS COUNT / MY BEST（CLEAR RATE は PS2 にデータが無いため除外、ユーザー確認済み）。同値は曲名順。セッション中のみ保持。
- **実装**: MEGAMIX の仮想フォルダは行キーで並べ替え、ゲーム本来のフォルダ（クリアランプ別・お気に入り等）は `g_open` 後のリストを並べ替え。ソート変更時はネイティブの難易度変更と同じ再オープン手順を呼ぶ。
- **検証 (PCSX2)**: ALL VERSION で 10 種類すべての並び（名前順、レベル順、バージョン古い順、BPM、ランプで未プレイ先頭・プレイ済み末尾、ミス数で未プレイ先頭など）と SORT MENU 表示を確認。未確認: IIDX コントローラーでの 2/4/6 鍵、実機、DP / BATTLE、ゲーム本来のフォルダでの並び。

---

## 2026-12-03: ソート表示の INFINITAS 風変更と保存
- **表示**: 参考画像（beatmania IIDX INFINITAS）に合わせ、曲リストの右上に現在のソート名を常時表示。SELECT を押している間は同じ位置に 10 項目の一覧を開き、選択中をオレンジで強調。旧 SORT MENU（曲リスト左の大きな一覧）と「SORT: …」表示は廃止。
- **保存**: `launcher.cfg` に `sort <0-9>` を追加（DEFAULT のときは書かない）。SELECT を離したときに既存の復旧付き設定書き込み（`menu_save()`）で 1 回だけ保存し、起動時に復元。ランチャー側の所有キー・`menu_settings.h`（ランタイム／ランチャー共通）も更新。
- **検証 (PCSX2)**: 右上表示・一覧表示、VERSION に変えて `launcher.cfg` に `sort 3` が書かれること、再起動後に VERSION が復元されてフォルダがその順で開くことを確認。

---

## 2026-12-03: ソート表示の中央寄せ・EX-HARD CLEAR フォルダの色
- ソート名（右上の枠・一覧）を枠内で中央寄せ。
- EX-HARD CLEAR フォルダのバーを INFINITAS に合わせて赤に固定（点滅なし）。ReMOD は DJ LEVEL の黄色いバーと HARD 由来のオレンジを交互に描き、フォルダランプ用の黄/赤点滅色もバーに掛けていたため、①フォルダ行の点滅色設定（`0xfc160`）を無効化、②交互表示の分岐（`0xfc218`）を無効化、③バー本体の描画だけを `remod_exh_bar_hook` / `remod_exh_bar_done`（songdb.S）で赤く着色（文字は先に描かれるので白のまま）。HARD CLEAR はオレンジのまま。
- 検証 (PCSX2): フォルダ一覧で EX-HARD CLEAR が赤・HARD CLEAR がオレンジで静止表示、ソート名の中央寄せを確認。

---

## 2026-12-03: ReMOD DETAIL OPTION の値を鍵盤で操作
- **仕様（ユーザー指定）**: 項目はターンテーブルで選択（従来どおり）。値は黒鍵（2/4/6）で上、白鍵（1/3/5/7）で下へ 1 段ずつ移動し、両端でループしない。DualShock など鍵盤番号の無い入力は従来の決定（1 段下・端で停止）。
- **実装**: ReMOD の決定処理（`0xe0a18`, `lbu v1,0x164(s2)`）を `L` 行で `remod_detail_value_hook`（songdb.S）へ差し替え、`remod_detail_value()`（mod_menu.c）が ReMOD の値読み出し `0xe06c0`・書き込み `0xe07c4`・項目表 `0xe1da0`（+2 = 値の数）で範囲内のみ更新し、効果音を鳴らす。押下の立ち上がりは pad ごとに判定し、鍵盤を押している間の決定フラグは無視（二重送り防止）。
- **検証 (PCSX2)**: 判定タイミング表示位置（OFF/TYPE A/TYPE B）で白鍵 → 下、黒鍵 → 上、両端で停止を 8 操作確認。PINE で `+0x170` を直接書く方法はゲームの毎フレーム更新と競合して 2 段送りに見えるため、テスト時のみ `0x13b56c`（`sw v0,0x170(s0)`）を無効化して入力した。実コントローラーでは未確認。

---

## 2026-12-04: 最新作風オプション画面
- **仕様（ユーザー指定）**: 選曲画面のオプションパネルを、プレイヤーごとに 4 列（STYLE / GAUGE / ASSIST / RANGE）の最新作風レイアウトで表示。列の操作は 1/2・3/4・5/6・7 鍵（白鍵=次、黒鍵=前、全列ループ、7 鍵は次のみ）。HI-SPEED / DOUBLE / DP FLIP / BATTLE は SELECT で旧パネルに切り替えて操作。SELECT は 新画面 → 旧パネル → DETAIL（ReMOD）→ 新画面。表示エリアの候補は現行作に合わせ、通常の SUDDEN / HIDDEN は含めない。
- **実装**（`tools/offdisc/option_modern.c`）:
  - ネイティブのパネルごとの鍵盤処理呼び出し（`0x2076ac` → `0x207df0`、`0x2076bc` → `0x2086a0`）を `om_dispatch` 経由にし、押下ビット（`gp-0x7be8`、1P 側 bit0-6 / 2P 側 bit23-29、get `0x130950` / set `0x130940`）を一時的に差し替える。実際の鍵盤押下は取り除き、列の目標値に届くまでネイティブの鍵盤（RANDOM=2、ゲージ=4、アシスト=6、SUDDEN/HIDDEN=5）を 1 フレーム 1 回押す。1 周して戻ったらその値は選べないとみなして暗く表示し、次の候補へ進む。排他・解禁条件や ReMOD の R-RAN / EX-HARD / A-EASY / LIFT はネイティブ（と ReMOD のフック）がそのまま処理する。
  - 値の解釈（オプションブロック 1 サイド 0x38 バイト）: +4 RANDOM 種別（1 RANDOM / 3 S-RANDOM / 5 R-RAN）、+8 MIRROR、+0xc HIDDEN 系（2 HID+ / 3 LIFT）、+0x10 SUDDEN 系（2 SUD+）、+0x14 EASY・+0x18 HARD（ReMOD は +0x37 bit0 = A-EASY、bit1 = EX-HARD）、+0x1c AUTO SCRATCH、+0x20 5KEYS。
  - 描画は選曲画面の描画フック（`menu_draw_call`）から、パネル枠オブジェクト（`0x7a9808+0x90i` の +8 x / +0xa y）に合わせて矩形とネイティブフォントで描く。パネル表示中は右上のソート表示を隠す。ReMOD の DETAIL 開閉は `0xe5e00+4i` を見て SELECT の順番を管理（新画面中に開いたら閉じて旧パネルへ）。
- **検証 (PCSX2)**: SP で全列の次/前（RANDOM → R-RANDOM → S-RANDOM → MIRROR、OFF ↔ A-EASY、OFF → EX-HARD のループ、OFF → SUD+ → HID+）、LIFT&SUD など現在値の表示、SELECT の 3 段切り替え、DP で左右パネルそれぞれに表示されることを確認。PINE で押下を入れるときは `0x13b56c` を一時的に nop にして 1 フレームだけ書く（押しっぱなしにすると毎フレーム押下として扱われる）。未確認: 実機、2P プレイ、DualShock（鍵盤番号が無いので新画面では操作できない。SELECT で旧パネルへ）。

## 2026-12-04（続き）: オプション画面の DP 1 画面化・MOD MENU 切り替え
- **仕様（ユーザー指定）**:
  - DP は左右パネルをまとめた 1 画面 6 列（STYLE L / STYLE R、GAUGE、ASSIST、FLIP、RANGE）。左右どちらの鍵盤も 1/2 = その側の配置、3/4 = GAUGE、5 = ASSIST、6 = FLIP、7 = RANGE。
  - 一度は最新作の英語表記にしたが、ユーザー指定で元の表記（STYLE / GAUGE / ASSIST / RANGE / FLIP、R-RAN / A-EASY / EX-HARD / A-SCR / 5KEYS など）に戻した。
  - MOD MENU の PLAYER に MODERN OPTION SCREEN（ON/OFF、既定 ON）。`launcher.cfg` の `modernopt`（`menu_settings.h` の 46 番目のキー、既定値 1 は書き出さない）。
  - 新画面 ON のときは旧パネルを表示しない。SELECT は 新画面 ⇔ DETAIL OPTION（ReMOD）。ReMOD なしでは SELECT は何もしない。旧パネル（HI-SPEED、BATTLE など）を使うときは MODERN OPTION SCREEN を OFF にする。
- **実装メモ**:
  - 選曲画面では `fs_dp()`（0x205d50）が DP を返さないため、`nm_style()` が 2（DOUBLE）/ 3（DOUBLE BATTLE）で判定する。
  - SELECT の状態は ReMOD の DETAIL 開閉（`0xe5e00+4i`）から毎フレーム決める。DP は左右の DETAIL フラグを揃える（片側だけ旧パネルが残らないように）。
  - フォルダ階層のカーソルバーがこちらの矩形より前面に描かれるため、上端をパネル枠 +10 まで下げた。

## 2026-12-04（続き）: オプション画面の文字をゲーム内スプライトで描画・最新作風レイアウト
- **仕様（ユーザー指定）**:
  - 値の文字は DETAIL OPTION（ReMOD）と同じくゲーム内の文字で描く。オプションパネルの文字画像（スプライトバンク 0x129）から切り抜いて並べ、画像に無い単語（OFF / R-RAN / A-EASY / EX-HARD / LIFT）は他の単語の文字を切り抜いて組み立てる（X は 5KEYS の K の右半分を左右反転して 2 つ並べる）。
  - 最新作のように、スコアグラフ（ターゲットスコア）選択を画面下ではなく左に置き、レイアウト全体を変更。最初はゲームの枠をそのまま左へ移したが、「左にそのまま置くのではなく UI を一から作成」「文字サイズなどレイアウトを意識」との指定で、左パネル TARGET SCORE を自前で描く形にした。
- **実装メモ**:
  - 画面: 左パネル（x=6, 幅 150）＋右の列（x=160..634）。全体の背景と見出し「GAME OPTION SETTING」は `om_frame`、左パネルは `om_left`、列は `om_draw_cols`。
  - TARGET SCORE の中身（項目・ライバル名・DJ LEVEL・スクロール）はゲームの描画 0x20ee70（状態 0x7a9cf0）をそのまま使う。中の描画呼び出し 12 か所（0x12fdd0 ×9、0x1e1730 ×3）をすべて `songdb.S` の `om_gb_hook` → `om_gb_call`（C）に通し、左パネル表示中はラベル（0x20f4bc のスプライトと 3 か所の文字）だけを残して座標を変換、枠・アイコン・矢印・DETAIL 枠は描かない。元の行間 17px を 30px（右の列と同じ）へ、中央の行（選択中）をオレンジで固定。
  - 座標変換の基準はグラフ枠の上端 = 呼び出し側スタック +0x100（スライドイン中も追従）。中央の行のラベルは上端 +43、文字はラベルの 8 下。切り抜き（スタック +0x10 / 文字は t3）は左パネルの一覧領域に、手前・奥の段（スタック +0x18 / 文字はスタック +0）は 0（最前面）にする。
  - 一覧は `WORDS` で 5 行 → 7 行（0x20f24c / 0x20f284 / 0x20f288 / 0x20f298 / 0x20f4ec）。元の配置では増えた行は切り抜きの外なので見た目は変わらない。
  - 0x20f088（DETAIL 枠）は ReMOD も書き換える（0xe19e8）ので `REMOD_SKIP`。ゲーム本来の枠を出すとき（DETAIL 表示中など）は `om_gb_call` が ReMOD ありなら 0xe19e8 へ渡す。
  - `menu_native_rect`（0x137ec0）の第 3 引数は不透明度、第 4 引数は奥行きの段（小さいほど手前）。
  - 旧パネル本体（見出し文字を含む）は左パネル表示中は描かない（次節）。
  - 文字サイズ: 値は画面内で同じ拡大率（`om_fit_scale`: 1 段の値がすべてセルに収まる最小値。SP 100%、DP 約 70%）。2 段の値はさらに縮小。
  - DP の STYLE: ネイティブは片側の鍵盤で左右とも同じ RANDOM / MIRROR にするため、配置の操作中は反対側の +4 / +8 を押下の前後で戻す。
  - 2 人とも開いているとき（2 PLAYERS / BATTLE）と DETAIL 表示中はゲーム本来のグラフ選択枠（画面下）。
- **確認（PCSX2 + PINE）**: SP / DP の左パネル・列、鍵盤操作（DP は STYLE L のみ変更を含む）、SELECT で 新画面 → DETAIL → 新画面、MODERN OPTION SCREEN OFF で旧パネル＋画面下の枠。ターンテーブルでのスクロール、2P 鍵盤での DP 操作、2 PLAYERS / BATTLE、実機は未確認。

## 2026-12-04（続き）: オプション画面の選択枠・背景の透過・ソート表示の重なり
- **要望**: 選択中のセルで白文字の黒い地が見える／「GAME OPTION SETTING」の背景を DETAIL OPTION と同じく透過／DETAIL OPTION の手前にソート表示がかぶる。
- **選択枠**: 0x12fdd0 の第 8 引数（t3）と第 9 引数（stack+0）の和が 100 を超えると加算合成になる（0x135540 が +0x18 / +0x1c から合成の種類を決める。ネイティブのカーソル 0x209a24 は 100,100）。オレンジのスプライト 0x1290026 を 100,100 で文字より先に（= 手前に）描き、白文字はそのまま、文字画像の黒い地はオレンジにした。同じ段では先に描いたものが手前。
- **背景**: `om_frame` の背景を不透明度 70（`OM_BG_ALPHA`）に。奥の旧パネルが透けるので、左レイアウト中は旧パネル本体を描かない: パネル 2 枚のループ 0x2091d0 の呼び出し 0x209230（SP, 0x209330）/ 0x209244（DP, 0x20a030）を `om_panel_sp_hook` / `om_panel_dp_hook` に。ReMOD も同じ 2 か所を 0xe19d0 / 0xe19dc（t9 = 本来の関数、`j 0xe1888`）へ向けるので `REMOD_KEEP` に入れ、ReMOD 内の `j 0xe1888`（0xe19d4 / 0xe19e0）を `REMOD_CHAIN` で `om_panel_remod_hook` へつなぐ。旧パネルの見出しだけを消していた `om_panel_head_hook`（0x2094fc / 0x20a244）は廃止。
- **ソート表示**: オプションパネルの状態 0x7a97d8+4i は 1 = 閉じている、3 = 開く途中、4 = 開いている、6 = 閉じる途中。（ユーザー指定で）ソート表示はパネルを開いている間も描き、パネルより奥の段に置く: ネイティブのパネル 0x2091d0 は選曲画面から段 11 で呼ばれ部品は 8〜11、新画面は 3 / 0 なので、ソート表示（文字・矩形とも）を `MS_SORT_Z` = 12 に。選曲リストより手前のまま。
- **背景の高さ**: DETAIL OPTION（ネイティブのパネル）の背景と上端・下端を揃えた（PCSX2 の画面で上端 160・下端 488 px が一致）。上の帯を 48 → 34、値の行の高さ `OM_RH` を 30 → 28。
- **SORT MENU の展開アニメーション**: SELECT で一覧を出すとき、現在のソートの枠（高さ 18）から一覧の高さまで 10 フレーム（`MS_SORT_OPEN`）で下へ広げる（減速、1-(1-t)^2）。中身は枠の高さで切り抜く（文字は `fs_text_sized` の切り抜き矩形、選択行の帯は高さを詰める）。カウンタ `ms_sort_open` は 1 フレームに 1 回進む（PINE で 60/秒を確認）。SELECT を離すと 0 に戻る。

## 2026-12-05: オプション画面の 2 人表示・1P/2P タグの重なり・開くときの旧パネル
- **要望**: 2 人とも開いたとき（2 PLAYERS / BATTLE）に 1P と 2P の列が重なる → それぞれ見えるサイズに／難易度マーカーの 1P/2P タグがオプションより前面に出る → レイヤー調整／オプションを開く瞬間に旧オプションが一瞬見える → 一切出さない。
- **2 人表示**: 画面を左右半分（各 312px）に分け、1P 側（`OM_PANEL_MASK(i)&1`）を左、2P 側を右に列だけ描く。パネルの枠の x はどちらも左寄りのことがあるので位置ではなく側で決める。PCSX2 の 2 PLAYERS で 1P/2P の 4 列ずつが重ならず並び、旧パネルが出ないことを確認。
- **旧パネルを開く瞬間から出さない**: パネルの描画（0x2091d0）は `om_draw` より先に呼ばれ、以前は状態 4（開いている）を見てから消していたので開き始めのフレームに旧パネルが出ていた。旧パネル本体を消すかどうかをパネル単位のビット `om_body_off`（bit i = パネル i）にして、開閉の状態によらず新画面を使う間は立てたままにする（DETAIL 表示中のパネルだけ落とす）。`om_panel_sp_hook` / `om_panel_dp_hook` / `om_panel_remod_hook` は a0（0x2091d0 のループ変数 = パネル番号。ReMOD の 0xe19d0 / 0xe19dc も a0 を変えない）でビットを見る。新画面の列は状態 3 / 6（開閉中）もパネルの位置に合わせて描く。DETAIL の状態（`om[i].mode`）は閉じ終わったとき（状態 1）に戻すので、DETAIL を閉じる途中は旧パネル（DETAIL）のまま。
- **1P/2P タグ**: `bd_draw_tag` の文字・矩形をソート表示と同じ段 `MS_SORT_Z`（12、オプションパネル 8〜11 の奥・選曲リストの手前）に。同じ段では先に描いたものが手前なので文字を先に描く。（画面での確認はまだ。2 PLAYERS で難易度が同じ間はタグが出ないため）

## 2026-12-05（続き）: オプション画面の背景・スライドイン・点滅・1 押下 1 移動・ソートを閉じる動き

- 依頼: 後ろのバーは残す / DETAIL を 1P・2P それぞれで / 初回だけ上に寄る / DETAIL と同じ画面外からのスライドイン / 背景を DETAIL と同じに・選択ランプを画面の点滅に合わせる / 内部で選択を何度も動かさず画面上の 1 つの移動に / SORT MENU を閉じるときも逆方向のアニメーション。
- 原因（初回だけ上に寄る）: 旧パネル本体（0x209330）を丸ごと描かないため、その中の 0x209e40（毎フレーム枠・背景のスプライトを設定）が走らず、枠オブジェクトの y が未設定のまま読まれていた。位置は固定値にした。
- 背景: ネイティブのパネル背景 0x1290000 と点滅する光 0x1290001（|sin 2t|×100 の加算＋80 の 2 回）、見出し 0x129004a/b を自前で描く。画面の左右半分に置き、全幅レイアウトでは見出しは 1 つ。
- スライド: ネイティブと同じ 0x7a97c0+4i − 0x124（パネル 1 は符号反転）を列・左パネル・背景の x に足す。
- ランプ: 選択中のオレンジの明るさを 50+|sin t|×50（ネイティブのカーソルと同じ、t = 0x7a9ce8）。
- 1 押下 1 移動: 押下ビットは押している間立つ（1 回のタップで 2 フレーム分反応して 2 つ進んでいた）ので押した瞬間だけ扱う。目的の候補に着くまでネイティブの切り替えを同じフレーム内で繰り返すので、途中の値（通常の SUDDEN など）は画面に出ない。
- 後ろのバー: グラフ選択（TARGET SCORE）と SELECT 切替の枠を残し、ラベルは元の位置と左パネルの両方に描く。
- DETAIL の 1P/2P: 2 PLAYERS で 1P・2P の SELECT がそれぞれのパネルだけを DETAIL ⇔ 新画面に切り替えることを PCSX2 で確認した。ReMOD の DETAIL 項目のうち判定タイミング系など一部はゲーム全体の設定（側ごとではない）。
- 2 人表示の幅: 2 人とも開いているときの新画面は DETAIL OPTION と同じ幅・位置（左 x 0..287 / 右 353..640、背景もネイティブと同じ大きさ）にした（ユーザー指定）。
- 選曲バー: オプションを開くとゲームが選曲バー（曲・フォルダの一覧）を畳んでいた（0x18b830 → 0x1dedc0 / 0x21bed0、wheel+0x604 = 2）。新画面を使う間はこの畳む呼び出しと閉じるときの展開を飛ばして、選曲バーを出したままにした（PCSX2 で開閉とも確認）。
- SORT MENU: SELECT を離すと開くときと同じ 10 フレームで畳む。
- 確認（PCSX2）: 1 PLAYER / 2 PLAYERS で背景・見出し・スライドイン後の配置、1 押下で 1 つ移動（白鍵=次・黒鍵=前）、ランプの明るさの変化、2P の DETAIL 個別切り替え。未確認: スライドの途中の見え方の細部、SORT MENU を閉じる動き、DP・2P BATTLE、実機。

## 2026-12-05（続き 2）: オプション中の SELECT・画面下の表示・値の文字の切り抜き・新 ReMOD の調査
- オプションを開いている間の SELECT（新画面 ⇔ DETAIL OPTION の切り替え）で、裏のソート一覧（SORT MENU）と難易度（＝左下のプレイデータ）が変わらないようにした（`mod_menu.c` の `ms_sort_input`、`battle_diff.c` の `bd_select_btn`）。閉じた後の SELECT（難易度・ソート）は従来どおり。
- 新画面を使っている間は画面下のグラフ選択（TARGET SCORE）を描かない（左パネルと重複）。「セレクトボタンで切替」の枠は画面下の中央へ移した（`OM_SEL_DX`）。DETAIL OPTION 表示中も同じ（ユーザー指定で追加）。2 人とも開いた表示は元の配置。
- 値の文字（OFF・A-EASY・LIFT など）に隣の文字の縦線が 1px 見えていたのを修正（切り抜きの幅の切り上げをやめ、文字の内側に収める）。
- 新しい ReMOD（MEGAMIX の mods 形式）を調査: ReMOD v0.5 ＋ 当時の MEGAMIX の連携パッチを適用した状態のメモリに、約 1,600 語の追加コード（0xC0000〜、0xEE800〜0xEFBE8、0xFE0BC〜0xFE870 の書き換え、ランタイム内の命令を書き換える表）を加えたもの。12/4 頃のランタイムのアドレスに固定されていて、現在のビルドではそのまま動かない（期待値の照合で読み込みが止まる）。変更内容を MEGAMIX 側へ移植する方針。
- 開発用: 基本セットのビルドが「同じハッシュのファイルは作らない」ことを使い、既存インストールの変わっていないファイルをハードリンクしたステージでビルドして、変わったファイルだけ差し替える手順で再インストールを数分に短縮（ローカルのスクリプト、リポジトリ外）。
- 確認: スクラッチの PCSX2 で、オプション中の SELECT で DETAIL へ切り替わり裏の難易度・ソート一覧が変わらないこと、閉じた後は難易度・ソートが従来どおり動くこと、画面下のグラフ選択が消え切替の枠が中央に出ること、値の文字に余分な線が無いことを確認。DP・2P BATTLE・実機は未確認。

## 2026-12-05（続き 3）: ReMOD 導入時のゲージオートシフト
- 不具合: ReMOD を入れるとゲージオートシフトが動かない。原因は、シフトが EASY/NORMAL/HARD の 3 種しか知らず、ReMOD の EX-HARD（ゲージ種 5・hard 値 3）や ASSIST EASY（easy 値 2）で始めるとシフト自体を無効にしていたこと。リザルトの ReMOD 側判定（hard 値 == 3）にも合わなかった。
- 修正（`gauge_shift.c`）: 段を A-EASY < EASY < NORMAL < HARD < EX-HARD の 5 種に拡張。開始ゲージから下の段を同時に計算し、EX-HARD/HARD は 0 になったら、それ以外は 80% 未満で 1 つ下へ。各段の計算ではオプションの easy/hard 値をその段のものに切り替えて ReMOD の固定ダメージ等が効くようにした。ReMOD ありは A-EASY が最下段（ReMOD なしは従来どおり EASY）。HAZARD はシフトしない。リザルト用の hard 値フック（`songdb.S`）は最終ゲージの値を返す `gsm_hard_raw` に変更。
- 確認: スクラッチの PCSX2（ReMOD v0.5）で EX-HARD 開始・無入力で、EX-HARD → HARD → A-EASY と落ち、ゲーム側のゲージも A-EASY に切り替わることを PINE で確認。NORMAL 開始も動作。未確認: A-EASY 開始、リザルト・クリアランプの記録、DP・2P BATTLE、実機。

## 2026-12-05（続き 4）: ゲージオートシフトの下限を MOD MENU で設定
- 要望: シフトで落ちる一番下のゲージを MOD MENU で選べるように。
- 実装: PLAYER OPTIONS に SHIFT FLOOR（ASSIST EASY / EASY / NORMAL / HARD）をプレイヤーごとに追加。`launcher.cfg` のキー `gasfloor1` / `gasfloor2`（既定 0 = ASSIST EASY は書き出さない）。ASSIST EASY は ReMOD ありのときだけ選べ、ReMOD なしでは EASY として扱う。開始ゲージより上を選ぶとシフトしない（下限 = 開始）。`gauge_shift.c` の `gsm_floor()` が `gsm_low` を決める。BATTLE 等で 1P の設定を共有するのは GAUGE AUTO SHIFT と同じ（0x205d50）。
- ランチャーの所有キー一覧にも追加し、`ci/launcher-resources.json` を更新。ガイドの「EX-HARD・ASSIST EASY・HAZARD では働かない」を前回の修正に合わせて「HAZARD のみ」に訂正。
- 確認: ビルドのみ（ユーザーの PCSX2 が起動中でスクラッチの PCSX2 を起動できなかったため、画面での確認は未実施）。

## 2026-12-08: 新オプション画面の 2P 側の鍵盤
- 不具合: 2P 側（SP の 2P サイド、2 人プレイの 2P、DP の右側）の鍵盤でオプションを操作すると挙動がおかしい。
- 原因: 押下ビット `gp-0x7be8` の 2P 側を bit 23〜29 と思い込んでいた。ネイティブの鍵盤表（0x2826b0、各鍵盤の 1P/2P のビットを半語で持つ）と押下ビットの設定（0x1cc930、`&0x3fff`）から、2P 側は bit 7〜13。2P 側の鍵盤を新画面が拾えず、ネイティブの処理にそのまま渡っていた（旧パネルの割り当てで値が変わる）。
- 修正（`option_modern.c` の `om_dispatch`）: パネルの鍵盤の組から受け持つビット（1P 側 0x7f / 2P 側 0x3f80）を決め、押した鍵盤の側で値を読むオプションの側とネイティブへ送るビットを決める。DP の配置は押した側（L/R）、ほかの列は左の値。押し続け判定も 14 ビットに。
- 確認: ビルドのみ。画面での確認はユーザーが実施。

## 2026-12-08（続き）: DP の FLIP 列・SYNCHRONIZED / SYMMETRIC RANDOM・起動時の ERRORS
- 不具合: DP で FLIP（6 鍵）を切り替えると全部 OFF になる。原因はネイティブの 3 鍵が FLIP の次に DOUBLE BATTLE（スタイル 3）へ切り替え、別のオプションブロックを読むようになるため。新画面は元のブロックのまま判定して「1 周した」と誤認していた。押すたびにブロックを読み直し、FLIP 列を OFF / FLIP / DOUBLE BATTLE の 3 候補に（ユーザー指定）。
- 追加: DOUBLE BATTLE だけ、STYLE L/R の下に横長の SYNCHRONIZED RANDOM（両乱両鏡）と SYMMETRIC RANDOM（両乱片鏡、2P 側 MIRROR）。ネイティブの巡回で両側 RANDOM＋MIRROR に到達できることを確認し、SYNC はそこへ送る、SYM はその後 1P 側の MIRROR を外す。この行に入る・出るときは左右とも切り替わる。
- 修正: 2 人表示（縮小）で OFF の右などに隣の文字の白い縦線が見える。切り抜きを丸めた描画原点から計算。
- 調査: 起動時の ERRORS と ReMOD 未適用。ランタイム更新直後の最初のキャッシュ作成で「container #N: cannot read」により失敗することがある（12/4 のログにも同じもの。既存の不安定さ）。作成に失敗すると ReMOD の適用もしない。次回の起動では正常に作成され、ReMOD も適用される。原因（読み込みの失敗）は未解決。
- 確認: スクラッチの PCSX2 で FLIP 列の巡回（OFF → FLIP → DOUBLE BATTLE → OFF、ほかの値は保持）と、配置の SYM → SYNC → MIRROR → SYNC → SYM → OFF → (L だけ) RANDOM を確認。実際の譜面の並び（同じ／左右対称）はユーザーが確認。

## 2026-12-08（続き 2）: DOUBLE BATTLE でも TARGET SCORE と詳細オプション切替の表示
- 要望: DOUBLE BATTLE でも詳細オプション（DETAIL）へ移れるので画面下の「セレクトボタンで切替」を出す。TARGET SCORE も設定できるように。
- 原因: オプションを開くときの処理（0x207ad0〜）がプレイスタイル 3/4（`style-3 < 2`）でグラフ選択枠のフラグ 0x7a97bc を 0 にしていた。描画（0x2092e0 → 0x20ee40）とターンテーブル入力（0x20e9cc）はこのフラグを見る。
- 修正: `build_vdisc.py` の WORDS で 0x207b00 / 0x207b04 を `style-4 < 1` に（スタイル 4 だけ従来どおり出さない）。`reference-words.json` に元の値を登録。
- 確認: スクラッチの PCSX2 で DOUBLE BATTLE のオプション画面に TARGET SCORE の一覧と切替の枠が出て、ターンテーブルでスクロール、SELECT で DETAIL との往復ができることを確認。
- プレイ画面（ユーザー依頼で対応）: 当初 DOUBLE BATTLE ではスコアグラフが出なかった。原因は 2 つ。
  - DOUBLE BATTLE のままオプションを開く経路（0x20afa0〜）にも同じスタイル 3/4 の除外があり、TARGET SCORE の選択が保存されなかった。0x20afc0 / 0x20afc4 も同様に書き換え。
  - プレイ開始時の 0x203810 がグラフの対象（prefs `*(0x7945e0)+4`）を gp-0x75a8 へ写す際、バトルフラグ 0x7a3294 が立っていると 0 にする。0x203904 の `beqz` を `b` にしてバトルの判定を飛ばす。2P BATTLE は直後の人数の判定（0x206060 == 1）で従来どおり 0。描画（0x1fb950）は gp-0x75a8 と側のマスク（DOUBLE BATTLE は 2）を見るだけで、DOUBLE と同じ右側の枠に出る。
- 確認: スクラッチの PCSX2 で 1 PLAYER DOUBLE BATTLE を開始し、オプションで PACEMAKER AAA を選んでプレイ → 右側に SCORE DATA（YOU / PACE / グラフ）が DOUBLE と同じく表示、曲の最後まで流してリザルトまで正常。

## 2026-12-08（続き 3）: 曲開始前に START を押している間は READY! を出さない
- 要望: 曲開始前に START を押している最中（ハイスピードやシャッター調整中）に曲が始まらないように。START を離すまで READY!（ユーザーの言う MUSIC START）を出さない。
- 調査: 曲決定後の phase（0x2ad534）は 3（曲名表示、約 2 秒）→ 4（READY!、約 1 秒）→ 5（演奏）。0x1f2170（演奏の毎フレーム処理）内で 64bit カウンタ gp-0x7638（0x2ad5b8）が phase 3 では 120（0x1f2968）、phase 4 では 60（0x1f2aa4）に達すると次へ進む。
- 実装: `quick_retry.c` の `qr_play_call`（0x1f2170 の呼び出しを既に包んでいる）から `qr_hold_ready()` を呼び、phase 3 で演奏中の側の START が押されていればカウンタを 118 に留める。離すと READY! → 約 1 秒で演奏開始。最初は phase 4（READY! 表示中）で止める実装にしたが、ユーザーの指摘で phase 3 に変更。
- 確認: スクラッチの PCSX2 で phase 3 から START を押し続け、曲名表示のまま（ハイスピードの一覧が出た状態で）待機、離した直後に READY! が出て約 1 秒後に演奏開始、譜面・BGA も通常どおり。

## 2026-12-08（続き 4）: macOS のテストが失敗してもリリースする
- 経緯: タグ `v1.2-setsuna` の CI で macOS のテスト 2 本が「ランナーを確保できない」（GitHub の容量不足）で 15 分後に失敗し、builder / release が実行されなかった。再実行は権限不足で不可。
- 変更: `.github/workflows/build.yml` の `tests` を Ubuntu / Windows だけにし、macOS は別ジョブ `tests-macos`（timeout 30 分）に分けて builder の `needs` から外した。macOS の結果は参考として残る。

## 2026-12-09: プレイ後のオートセーブをリザルト表示中にバックグラウンドで
- 要望: プレイ後のオートセーブで毎回セーブ画面が出てテンポが悪い。リザルト画面の表示中にバックグラウンドで保存する。
- 調査: これまではリザルトの state 5（フェード後）で書き込み用アセットに差し替え、ネイティブのオートセーブ（0x1d50e8、セーブ画面の UI 付き）を回していた。ネイティブの状態機械は UI オブジェクト（gp-0x7e00）を前提にしており、UI なしでは使えない。実際のカード書き込みは MEGAMIX の `save_write()`（compact は `pc_write`、旧形式は checkpoint）で、ネイティブの UI に依存しない。
- 実装（`save_runtime.c`）: リザルトの更新（`save_result_exit`）で state != 5 の間に、従来のオートセーブと同じ条件（FREE、`savebatch 1`、ゲーム内 AUTOSAVE ON、プレイ後）なら `ps_bg_start()`（集約の確保 → `ps_pack` → `ps_collect` → `ps_mc_init`）し、以降毎フレーム `save_write()` を 1 ステップ進める。リザルトの描画・操作はそのまま。成功すると `ps_after_play` が 0 になり、state 5 ではセーブ画面を出さずに選曲へ戻る。失敗したら `ps_bg_failed` を立て、state 5 で従来のセーブ画面（エラー表示つき）で再試行。state 5 に着いた時点で書き込み中なら終わるまで待つ。
- 確認: スクラッチの PCSX2 で 22DUNK を無操作で流し、リザルト表示開始から約 8 秒で書き込み完了（エラーなし、リザルト画面は通常どおり）。リザルトを抜けるとセーブ画面なしで MUSIC SELECT に戻った。再起動後に PLAY COUNT 1 / MISS COUNT 265 が読み込まれることを確認。

## 2026-12-09（続き）: FHS の START＋ターンテーブルで緑数字も変えられるように
- 要望: FHS 有効時、緑数字を変えるには HI-SPEED のボタン切り替えしかない。SELECT でシャッター位置と緑数字のどちらを変えるか切り替えたい。
- 調査（ReMOD v0.5 の FHS）: 側ごとに 0xf7f00 有効、0xf7f08 HS、0xf7fa0 緑数字の目標（float）。SUDDEN+ 表示中（gp-0x768c+s）は START＋ターンテーブルでネイティブがカバーを動かし（0x1f3f90 / 0x1f40b0 でターンテーブルを読む）、ReMOD（0xf4a0c → 0xf44d4）が緑数字を保つよう HS を計算し直す。SUDDEN+ なしでは ReMOD（0xf4858）がターンテーブルで HS を ±10 ずつ変え、0xf4508 で緑数字の目標を更新する。
- 実装（`floating_hispeed.c`）: プレイ中（phase 3〜5）に SELECT を押すとその側（DP は両側）の調整対象を切り替える。緑数字モードで START を押している間は、カバー用のターンテーブル読み取り 2 か所をフックして 0 を返し（カバーは動かない）、`fht_frame` が ReMOD と同じ刻み・加速で HS を変えて 0xf4508 を呼ぶ。START 押下中はレーン上部に TT: SHUTTER / TT: GREEN を表示。SUDDEN+ なし・FHS なし・ReMOD なしでは何もしない。
- 確認: スクラッチの PCSX2 で 22DUNK（FHS ON・SUDDEN+）をプレイ。シャッターモードでは START＋UP（ターンテーブル）でカバー 40→78、HS は緑数字を保つ値へ。緑数字モードではカバーは 40 のまま HS 5708→5428 で緑数字が変化。START を押したまま SELECT を 4 回押しても曲は中断せず、表示が交互に切り替わることを確認。実機・DP・2P は未確認。
- 追加（ユーザー指定）: 表示をレーン上ではなくシャッターの上へ。HIDDEN+ と LIFT でも同じく切り替えられるように。HIDDEN+ はネイティブのカバー調整（SUDDEN+ と同じ読み取り）なので既存のフックで対応。ReMOD の LIFT 調整（0xfa5c8、カバーなし・START 押下時にターンテーブルで 0xfa7f0 を ±1）は ReMOD 内のターンテーブル読み取り 0xfa618 / 0xfa624 を `REMOD_CHAIN` で同じフックへ。表示は SUDDEN+ はカバー下端の数字の上（薄いときは 7 割の大きさ）、HIDDEN+ はカバー上端の数字の下、LIFT は LIFT 部分の数字の下に TT: SHUTTER / TT: LIFT / TT: GREEN。
- 確認（スクラッチの PCSX2、22DUNK）: HIDDEN+ ではシャッターモードでカバー 280→294、緑数字モードでカバーは動かず HS 9154→8904。LIFT 80 ではシャッター（LIFT）モードで LIFT 80→64（HS は緑数字を保つ値へ）、緑数字モードで LIFT は動かず HS 6865→6615。SUDDEN+ の薄いカバー（40）と厚いカバー（108）、HIDDEN+、LIFT の各表示位置をスクリーンショットで確認。
- 備考: スクラッチの PCSX2 が起動直後の操作で終了することが何度かあった（クラッシュダンプなし、再現せず）。ユーザーの PCSX2 は PINE 無効で、操作は届いていない。
- 調整（ユーザー指定）: 表示と数字の行間を詰めた（SUDDEN+ はカバー下端−26）。緑数字モードの変化が最初の 24 フレームは毎フレーム ±10、その後 8 フレームごとで「いきなり速く」感じたため、カバーを d 動かしたときと同じ割合（毎フレーム hs×d/L、L は見える長さ）で一定に変えるよう変更。スクラッチでは DualShock の DOWN 押しっぱなしで HS 8302→8750→9223→9722（0.25 秒ごと、一定の割合）。
- 調整（ユーザー指定）: SUDDEN+ の行間は詰めすぎ、HIDDEN+ / LIFT は広いとのことで、数字との間をどれも画面上 5px（818x647 のウィンドウで計測）にそろえた。変更前は SUDDEN+ 4px、HIDDEN+ 6px、LIFT 5px。
- 修正（ユーザー指定）: プレイ中に START を押したまま SELECT を押すと緑数字・ハイスピードの表示が消えていた。ネイティブの START 押下フラグ（gp-0x76a8+s）の更新 0x1f4ca8 が SELECT 押下中（0x13ad30）の側を飛ばしてフラグを 0 のままにするため。`fht_select_skip_hook` で、FHS の切り替えが使える側は START 押下中なら SELECT を押していない扱いにした。スクラッチで START→START+SELECT→START の間フラグが 1 のまま（14 回、曲の中断なし）。START+SELECT 長押しの途中終了は意図どおり（ユーザー確認）。
- 修正（不具合）: 前回の READY! 待ち（`qr_hold_ready`）がデモ再生中も働き、デモの曲名表示中に START を押すと EE が止まる/落ちることがあった（スクラッチで起動直後に何度か落ちていた原因）。通常プレイ（kind 4）だけに限定し、`fht_frame` も同様に。デモの曲名表示中に START を 1.5 秒押してもタイトルへ戻ることを確認。

## 2026-12-10: EX-HARD CLEAR フォルダのランプ

- 依頼: EX-HARD CLEAR フォルダのフォルダ側ランプが HARD の白で点灯している。フォルダ内の曲に従って点灯させる。
- 原因: バーを赤で静止させるため、ReMOD のフォルダ行の点滅フラグ設定（`0xfc160`、フラグ 0xff060）を無効化していた。このフラグはランプの黄/赤点滅にも使われるため、ランプ値 5（HARD）がそのまま白で描かれていた。
- 修正: `REMOD_FOLDER_FLASH` から `0xfc160` を外し、ReMOD の判定（EX-HARD CLEAR フォルダかつフォルダランプ 5 → EX-HARD 点滅）を戻した。フォルダランプは中の曲の最小ランプ（`fold_lamp`）なので、EX-HARD 以上の曲だけのこのフォルダでは EX-HARD になる。バーの交互表示の無効化（`0xfc218`）と赤着色（`remod_exh_bar_hook`）はそのまま。
- 検証: ビルドは成功。実機での表示確認はユーザーが手動で EX-HARD クリアして行う。

## 2026-12-10: ゲージオートシフト中の EX-HARD クリアが FAILED になる

- 報告: ゲージオートシフトが有効なとき、EX-HARD でクリアすると FAILED 扱いになる。
- 原因: ネイティブはプレイ開始時のオプション取り込み（0x2035d0 → 0x2037c4）で、保存値の EX-HARD（3）をプレイ中の HARD オプション 1 にし、EX-HARD はゲージ種別 5 で区別する。`gauge_shift.c` は EX-HARD 段のオプションを 3 で公開していた。ステージのクリア判定 0x203d60（FREE）は 1/2 だけを生存ゲージとして扱い、それ以外はゲージ 80% 以上を要求する（ReMOD の 0xee080 も同じ）。そのため EX-HARD を 80% 未満で終えると FAILED になっていた。
- 修正: `gsm_o8` の EX-HARD を 1 に変更（ネイティブと同じ）。ReMOD のリザルト処理が見る `gsm_hard_raw()`（0x1d9f30）は、EX-HARD のとき 3 を返すようにした。ランプの EX-HARD ビットはゲージ種別 5（ReMOD の 0xff300）で付くので変わらない。
- 検証: ビルドは成功。実機での確認はユーザーが行う。

## 2026-12-10: FHS 時のシャッター位置を全曲共通に

- 報告: 緑数字は保存されているが、シャッターの値が保存されていない。依頼: FHS 時は全曲共通のシャッター位置・緑数字でよい。
- 原因: ネイティブはカバー位置を曲ごとにセーブへ保存し、枠は曲番号 0..98 だけ（0x19b530 / 0x19b620 などが `slti a1,0x63` で範囲外を弾き、読み出しは既定値 40）。MEGAMIX の追加曲（曲番号 104 以降）と EMPRESS の 99..103 は毎回 40 に戻っていた。
- 修正: ReMOD の FHS（0xf7f00+4s）が有効な側は、`fhs_commit`（0x1f06f0）でカバー位置を launcher.cfg の `fhsc1..4`（SP 1P/2P・DP 左/右。旧 FHS の保存キーを再利用、MOD MENU 項目は復活させない）に記録し、`fhs_restore`（0x1f5850）の後で全曲共通の値を書き戻す。設定ファイルへの書き込みは次の選曲画面（既存の `fhs.dirty` の経路）。
- 検証 (PCSX2 スクラッチ): FHS を有効にして EMPRESS 曲（曲番号 53）で SUDDEN+ を 40 → 16 に動かし、選曲画面に戻ると launcher.cfg に `fhsc1 16`。続けて追加曲（曲番号 105）を始めるとカバー位置 16 で開始。FHS を切ったときの確認は未実施（処理は FHS 有効の側だけ）。

## 2026-12-12: 曲開始前の START 2 回押しで曲が始まる

- 報告: 曲開始前に START 2 回押しで SUDDEN+ を切り替えると曲が始まってしまう。猶予を伸ばしてほしい。
- 原因: ネイティブの 2 回押し判定（0x1f4cd8）は 1 回目から 30 フレーム以内の 2 回目で切り替える。一方、曲名表示の前半（phase 2）は START を離して約 8 フレームで終わり、カウンタが 120 以上なら READY! へ進む。また曲名表示の後半（phase 3）の `qr_hold_ready` も押している間しか止めない。そのため 2 回押しの間に曲が始まることがあった。
- 修正: `quick_retry.c` の `qr_hold_ready` で、2 回押しの窓（gp-0x76a4+2s が 1..29）が開いている間も START 押下中と同じに扱う（phase 2 は離した後の待ち gp-0x7694+2s を 4 以上に保ち、phase 3 はカウンタを 118 に留める）。
- 検証 (PCSX2 スクラッチ): 曲名表示中に 0.1 秒押し・0.25 秒あけて 0.1 秒押しで SUDDEN+ が ON → OFF に切り替わり、曲は始まらなかった（その後通常どおり READY!）。曲名表示の後半で 1 回だけ押すと窓が閉じる約 0.5 秒後に READY! へ進み、止まったままにはならない。

- 追加報告: まだ READY に進む。曲名表示の後半でも 30 フレーム待ってほしい。→ 窓の判定（gp-0x76a4+2s）をやめ、phase 2 / 3 とも START を離してから 30 フレームは押下中と同じに扱うよう変更（2 回押しで切り替えた直後も 30 フレーム待つ）。
- 再検証 (PCSX2 スクラッチ): 曲名表示の後半（カウンタ 101）から 0.08 秒押し・0.25 秒あけての 2 回押しを 0.3 秒あけて 2 セット。SUDDEN+ が ON → OFF → ON と切り替わり、最後に離してから約 0.5 秒後に READY!。

## 2026-12-12: 追加曲の MY BEST、EX-HARD CLEAR の文字、SCORE RATE の並び順

### 自己ベストがあるのにスコアグラフの MY BEST が FIRST TRY
- 原因: ネイティブのスコア推移グラフ（0x177750 で読み出し、0x1778c0 で書き込み。プレイ終了時に 0x1e4eb0 から）はセーブ内の曲番号 0..98 の枠にしかない。MEGAMIX の RESOURCE_RIVAL フック（`songdb.S`）は曲番号 99 以上を「なし」（読み出しは合計 -1 = FIRST TRY、書き込みは捨てる）にしていたので、追加曲は常に FIRST TRY だった。
- 修正: 曲番号 99 以上はグラフを MEGAMIX のセーブ（compact 形式）の新しいセクション `MP_GRAPHS`（版 1、1 件 80 バイト: 譜面 ID 16 + 予備 2 + 自己ベスト合計 2 + 区間ごとの増分 60）に保存する（`save_compact.c` の `pg_*`、`songdb.S` の `resource_graph_a_extra` / `resource_graph_write_extra`）。セクションはプロファイルの未知セクション（`pc_domains`）としてそのまま読み書きされるので、古い版のランチャー／ランタイムでも消えない。書き込みはネイティブと同じく新しい合計が保存値以上のときだけ。セーブ処理中（`pc_job` が書き込み中）に来た 1 件は保留し、処理が終わったら反映する。`profile_transaction.c` の `editable()` に `MP_GRAPHS`（stride 80）を追加（追加しないと変更が衝突扱いになる）。旧セーブ形式（`saveformat 1`）では保存されない（メモリ上だけ）。EMPRESS 曲 99..103 は従来どおり「なし」。
- 検証 (PCSX2 スクラッチ): 追加曲（22DUNK、曲番号 104）を最後までプレイすると `MP_GRAPHS` が 1 件作られ、リザルト中のバックグラウンド保存後に PCSX2 を再起動しても読み込まれた。同じ曲をもう一度始めるとペースメーカーの MY BEST の合計は -1（FIRST TRY）ではなく保存値（今回は 0 点のプレイなので 0）。スクラッチはグラフ非表示設定のため、画面上の表示はユーザーの環境で確認する。

### EX-HARD CLEAR の「EX」に黒縁がない・「-」が長い
- 原因: ReMOD（0xff500）はネイティブの HARD CLEAR の文字の前に FONT452 の 10x12 の文字（E・X・長いダッシュ）を加算で描いており、ネイティブの文字にある黒い縁がない。
- 修正: ReMOD の文字描画（0xff588 から）を `exh_label_hook`（`songdb.S`）→ `exh_label_call`（`songdb.c`）に置き換えた（`build_vdisc.py` の `REMOD_EXH_LABEL`、L 行で照合して適用）。同じ文字と色（ReMOD の点滅色、上側の灰色の帯）のまま、1px の黒い縁（8 方向に通常の合成で描く。同じ段では先に描いたものが手前なので最後に描く）を付け、ハイフンは横 50% にした。間隔は「EX-HARD」と続いて読めるように詰めた（E −24 / X −14 / - −5。−4 ではハイフンが H に食い込んだ）。その後は ReMOD の続き（0xff740: スタックの復元・点滅・ネイティブの HARD CLEAR）へ戻る。
- 検証 (PCSX2 スクラッチ): EX-HARD CLEAR フォルダーの曲で「EX-HARD CLEAR」と続いて表示。縁は一時的に色を変えて描かれていることを確認した。
- 補足: 縁を足した後、PCSX2 のビルド検査で `pg_domain` の短いループ（EE の不具合回避の対象）が見つかったので、戻り値の分岐を組み替えた。

### SCORE RATE の並び順
- 依頼: 未プレイ → … → AAA の順。
- 修正: `song_window.c` の `sort_key()` case 7 を昇順に変更（未プレイは -1 で先頭、以降 EX スコア率の低い順）。ガイドと README の説明も更新。

## 2026-12-12: 追加曲のカバー位置を曲ごとに保存、FHS の保存は曲開始前の変更だけ

### 依頼
- FHS を使わない場合のカバー位置も、追加曲を曲ごとに保存してほしい。
- FHS のシャッター位置と緑数字は、プレイ中の変更を保存しないでほしい（曲開始前の変更だけ保存）。

### 調査（ネイティブのカバー位置の保存）
- カバーを動かすたびにコミット 0x1f06f0 が呼ばれ、カバーの種類で保存先が変わる:
  - SUDDEN+ だけ → 0x19b620（曲ごと。読み出し 0x19b530）。
  - SUDDEN+ と HIDDEN+ → 0x19ae20（読み出し 0x19ad50）。
  - HIDDEN+ → 0x19afe0（読み出し 0x19af10）。
- 曲ごとなのは SUDDEN+ だけ（スタイル区分 0/1。区分 2 は全曲共通）。後の 2 つは曲番号を使わないスタイル・側ごとの値。それでも全部に曲番号 0..98 の判定（`bltz a1` / `slti a1,99`）があるので、追加曲はどれも既定値 40 で、保存もされなかった。
- 追加曲の曲番号は別名（`song_catalog_row` が u8 として扱う）で、負の値になることもある（22DUNK が -114 だった起動もある）。
- ReMOD の緑数字は、変更のたびに 0xf4384 → ネイティブ 0x19b450 へ保存される。保存先はスタイル・側ごとの 1 つの値で、曲ごとではない。プレイ開始ごとにフラグ 0xf7f10 を立て、0x19b3a0 から読み直す。
- そのため、演奏中に緑数字を変えるとその場で保存され、次の曲にも持ち越されていた。FHS のシャッター位置（launcher.cfg の `fhsc*`）も、コミットのたびに記録していたので同じだった。

### 修正
- **追加曲の SUDDEN+**
  - 0x19b530 / 0x19b620 の入口を `cover_song_read_entry` / `cover_song_write_entry`（`songdb.S`）にした。曲番号 0..98 はネイティブのまま。
  - それ以外は `cv_read_call` / `cv_write_call`（`save_compact.c`）が compact セーブの新しいセクション `MP_COVERS` に保存する。セクションは type 7、版 1、1 件 20 バイト（曲キー 16 + スタイル区分 + 側 + 位置）。
  - 曲キーは、その曲の最初の譜面の譜面 ID。別名の番号は起動ごとに変わるので使わない。
  - スタイル区分 2（全曲共通の値）はネイティブの枠へそのまま渡す。
  - セーブ処理中に来た書き込みは保留し、処理後に反映する。
  - `profile_transaction.c` の `editable()` に `MP_COVERS` を追加した。
  - `MP_GRAPHS` と共通の処理は `pd_*` にまとめた。
- **全曲共通のカバー位置**: SUDDEN+ と HIDDEN+ の両方、HIDDEN+ のもの（0x19ad50 / 0x19ae20 / 0x19af10 / 0x19afe0）は、`build_vdisc.py` の WORDS で曲番号の判定を外した。追加曲も EMPRESS 曲と同じ値を読み書きする。
- **FHS は曲開始前の変更だけ保存**
  - `fht_frame`（`qr_play_call` から毎フレーム）が phase を記録する。演奏中（phase 5 以降）は次の 2 つを保存しない。
    - シャッター位置の記録（`fhc_store`）。
    - ReMOD の緑数字の保存。0xf444c の `jal 0x19b450` を `fhg_store_hook` に差し替えた（`REMOD_CHAIN`）。
  - ReMOD はプレイ開始ごとにセーブから緑数字を読み直すので、演奏中の変更はそのプレイだけになる。
  - FHS を使わないときのカバー位置は、ゲーム本来と同じく演奏中の変更も保存する（EMPRESS 曲と揃える）。

### 検証 (PCSX2 スクラッチ)
- **FHS 有効（22DUNK）**
  - 曲名表示中に SUDDEN+ を 16 → 30 に動かすと、launcher.cfg が `fhsc1 30` になった。
  - 演奏中に 60 / 44 へ動かしても、次のプレイは 30 で始まった。
  - 緑数字は、演奏中に 137 → 155.8 に変えても、次のプレイは 137 だった。
  - 曲名表示中に 123.8 に変えると、次のプレイは 124.0 だった（ReMOD の保存で丸められる）。
- **FHS 無効（ReMOD のオプションのビットを切って確認）**
  - 22DUNK で 40 → 48（曲開始前）→ 50（演奏中）と動かすと、次のプレイは 50 で始まった。
  - 別の追加曲（5.I.I.）は 40 のままだった。
  - 54 にして最後まで演奏し、リザルト中の自動保存（世代 24 → 25）の後に PCSX2 を再起動すると、`MP_COVERS` が読み込まれ、22DUNK は 54 で始まった。
- 途中で抜けた（START+SELECT）プレイは自動保存されないので、その後の再起動では残らない（従来どおり）。
- 未確認: HIDDEN+ と、SUDDEN+ と HIDDEN+ の両方（全曲共通の値）、DP、2P。

## 2026-12-17: ReMOD の判定タイミング調整（1P/2P）の調査、EX-HARD CLEAR の黒縁

### 調査: 判定タイミング調整は 1P/2P で別々に効くか
- 値はセーブのオプション `*(0x7945b4)+0x97` の 1 バイト（符号付き、−100..100）で、1P/2P 共通の 1 つだけ。
- ReMOD はプレイ開始時にこれを 0xf7c00（1P）と 0xf7c04（2P）の両方へ写し、0xf5310 で側ごとに適用する。
- 1P / 2P どちらのパネルの DETAIL OPTION で変えても同じ値が変わり、両側に同じだけ効く。側ごとに別の値にはできない。
- 判定タイミング自動調整（オプション +0x37 の bit 3）も同じ値を書く。
- 1 回の操作は 1 単位 = 0.05 フレーム（60fps で約 0.83ms）、範囲は ±5 フレーム。刻みの変更は見送り（ユーザー判断）。

### 修正: EX-HARD CLEAR の黒縁
- `exh_label_call`（`songdb.c`）の黒縁を、斜めを含む 8 方向から上下左右の 4 方向（1px）にし、不透明度を 30%（0x12fdd0 の第 8 引数）にした。
- FONT452 の文字は隙間が 1px しかなく、不透明の 1px の黒縁だと隙間が黒く埋まって、ゲームの文字（NO PLAY など）の柔らかい縁より太く見えた（4 方向にした後もユーザーから「まだ太い」との指摘）。
- 文字セル（FONT452）の周りの薄い暗部が 8 回重なり、選曲画面の EXTREME VIEW（SETTINGS フォルダで切り替え）で「EX-」の周りが黒い箱に見えていた。
- スクラッチの実機メモリで不透明度 15 / 30 / 50 / 100% と描画モードを比べ、30% が NO PLAY の縁に近かった。

### 変更: 判定タイミング調整を 1P/2P 別に（ユーザー要望）
- 1P は従来のバイト `*(0x7945b4)+0x97`、2P は compact セーブの新セクション `MP_JUDGE`（type 8、stride 4）。2P の値が無いセーブでは 1P の値を引き継ぐ。
- ReMOD の DETAIL の読み出し（0xe0740）・書き込み（0xe06b0）、プレイ開始時の写し（0xf511c）、自動調整（0xf5434）を `jt_*_hook`（`songdb.S`）→ `jt_*_call`（`save_compact.c`）に通す（`build_vdisc.py` の `REMOD_JUDGE`）。
- 自動調整の蓄積値（0xf7c28 / 0xf7c30）は両側で共有されていたので、側 1 は未使用の 0xf7c2c / 0xf7c34 を使うように書き換えた（`REMOD_JUDGE_WORDS`）。自動調整の有効・無効は元から側ごと。
- DP は 1 つの値（1P の値で演奏し、どちらで変えても両側に書く）。
- ゲーム本体のシステムオプションの判定タイミング調整は同じバイト（1P の値）を読み書きする。ゲーム本体の判定処理はこの値を読んでおらず、演奏に反映しているのは ReMOD（RAM 上で +0x97 を読むのはオプション画面の 0x16a3c0 経由だけ）。

### 検証 (PCSX2, スクラッチ)
- 2 PLAYERS: DETAIL で 1P +0.10 / 2P −0.20 が別々に表示・保持された。演奏中の 0xf7c00 / 0xf7c04 は 1P / 2P の値（+1 / −5）。
- 2P だけ自動調整 ON でオートプレイ: 2P のオフセットだけ −5 → +15 と変わり、1P（+1）とネイティブのバイトは変わらなかった。終了後の DETAIL は 1P +0.05 / 2P +0.75。
- 通常プレイ後のバックグラウンド保存のあと PCSX2 を再起動し、1P +0.05 / 2P +0.75 が読み込まれることを確認。
- 未確認: DP、旧セーブ形式、実機。EX-HARD の 30% の黒縁はメモリ書き換えでの比較のみで、ビルドしたものの見た目は未確認。

### 変更: 本体オプションを標準値、ReMOD を個別調整に（ユーザー要望）
- ゲーム本体のシステムオプションの判定タイミング調整（`+0x97`）をゲーム全体の標準値にし、ReMOD の DETAIL の値は 1P/2P それぞれの個別調整にした。DETAIL は個別値を表示する（ユーザー指定）。
- 演奏で効く値は 標準値＋個別値（±100 で止める）。自動調整は 新しいオフセット − 標準値 を個別値として保存し、標準値は変えない。DP は 1P の個別値を両側に使う。
- `MP_JUDGE` の項目に `JT_REL`（3 バイト目）を付けた。付いていない項目（前の版の 2P の絶対値）はロード直後に 値−標準値 へ変換し、移行前後で効く値を変えない。前の版の 1P の値（このバイト）はそのまま標準値になり、1P の個別値は 0。
- 変換をロード直後にしたのは、読むたびに変換すると、本体オプションで標準値を変えたときに 2P の値までずれるため（スクラッチで +0.70 → +0.25 になるのを確認して修正）。

### 検証 (PCSX2, スクラッチ)
- 前の版のセーブ（標準値 +1、2P の絶対値 +15）を読み込むと、DETAIL は 1P +0.00 / 2P +0.70 になった。
- メモリで標準値を +10 に変えても DETAIL の表示は変わらず、1P の個別値を +3 にして演奏すると 0xf7c00 / 0xf7c04 は 13 / 24（標準値＋個別値）。
- 未確認: この版での自動調整（計算は 新しいオフセット − 標準値 だけで、フックの経路は前の版で確認済み）、DP、本体オプション画面からの変更、実機。

### 変更: EXTREME VIEW のフォルダのクリア状況に EX-HARD CLEAR（ユーザー要望）
- 選曲画面のフォルダの集計パネル（EXTREME VIEW）のランプ行に EX-HARD CLEAR を追加。位置は FULL COMBO と HARD CLEAR の間（ユーザー指定）。ReMOD なしでは従来の 6 行。
- 判定は EX-HARD CLEAR フォルダと同じ（ランプ 5 かつセーブ `+0x1b` bit7）。その数は HARD CLEAR から引く（HARD CLEAR の行は EX-HARD を含まない）。
- 数え方: 1 列目（このフォルダ）は `fold_stats` の集計（自前のフォルダは `tally`、ネイティブのフォルダは 0x210d80 のランプ取得 0x2111d0 を `exh_lamp_hook` で数える）。2 列目（全体）はネイティブの HARD CLEAR の総数（0x19190c → `ftl_hook`）から、ReMOD の HARD CLEAR リスト（ctx+72000+1000）の EX-HARD 分を引く。
- 描画: ネイティブのランプ行ループ（0x22ac78..0x22ad44）を `lamp_rows_hook` → `lamp_rows_call` に置き換え、7 行を同じ 14px 間隔で描く。EX-HARD の行は HARD CLEAR のスプライトの前に「EX-」を置く。文字はパネル自身のラベルのスプライト（同じ書体）から切り抜く（下の「ラベルの文字」）。
- 0x12fdd0 の第 11 引数（切り抜き矩形）はネイティブでは 0x2a9d98（`lui 0x2b` + `addiu -0x6268`）。0x2b9d98 と読み違えるとラベルが 1 つも出ない（数字は 0x21c4f0 なので出る）。
- FONT452 の文字は縦 100 を超えると下端が隣の文字を拾う。ハイフン（0x1c40054）は余白が大きく、横の倍率と見える幅が比例しない（26 で 1.5px、40 で 7px）。

### 変更: ラベルの文字（ユーザー要望「E は EASY から、X はいい感じに」）
- 最初は FONT452 の E / X / - を使っていたが、ランプ名（細身の角ばった書体）と形が違ったので、パネルのラベルのスプライトから切り抜く方式に変更。
- E は EASY CLEAR（0xa3）、X は同じ書体の EX SCORE（0xad。0xa2 は別の太い書体）、ハイフンは単独の「-」（0xce、E の中の横棒と同じ太さ・高さ）。どれもスプライト番号はこのパネルの組（0x261540 と同じ、バンクなし）。
- 切り抜きは 0x12fdd0 の第 11 引数に自前の矩形 {x, y, w, h}（描画と同じ座標）を渡す。y と高さはネイティブの矩形（0x2a9d98 = {0, 0, 640, 415}）のまま。
- これらのスプライトは最初の文字が描画 x の 1.5px 右から始まり、文字幅 5.5px、文字間 2px。HARD CLEAR の描画位置を 0 として E を −21、X を −19（切り抜き 6..13）、ハイフンを −7 に置く。
- ランプ名の書体は縦横の線だけで、Y も u 字にしっぽの形なので、Y から X は作れない。同じ書体の X は EX SCORE（0xad）と MAX COMBO（0xa8）にあり、0xad の方が整っている。
- 0x261540 のラベル表（データ）を PINE で書き換えると、ほかのスプライトを同じ位置に並べて確認できる（0x80..0xdf: 難易度数字、ランプ名の色違い、PLAY COUNT / MISS COUNT / MAX COMBO / EX SCORE、単独の A〜F・0〜9・+ - /、バージョン名）。

### 検証 (PCSX2, スクラッチ, EXTREME VIEW, 全曲フォルダ)
- ユーザーのカード（EX-HARD 1 件）で、1 列目 EX-HARD 001 / HARD 000、ほかの行はネイティブのループで描いたときと同じ値。
- 「EX-」の 3 文字がランプ名と同じ書体で並び、文字間はほかのラベルと同じ 4〜5 画素（2 倍表示）。
- 前回の画像で背景が崩れて見えたのは、選曲画面の途中で PINE から EXTREME VIEW を立てたため通常表示の左パネルが残ったもので、ネイティブの 6 行でも同じになる。選曲画面に入る前に立てた状態（実際の使い方）では重ならず、7 行目も枠内に収まる。
### 変更: ラベルを「EXHARD CLEAR」に（ユーザー要望）
- 「EX-HARD CLEAR」はパネル内の左の枠線より左へはみ出していたので、ハイフンをやめて「EXHARD CLEAR」にした。E を −15、X を −13（HARD CLEAR の描画位置基準、X と H の間は文字間 2px）。スクラッチで枠線の内側に収まることを確認。
- 未確認: ReMOD なしでの 6 行表示、全体列の EX-HARD が 1 以上になる状態、日本語以外の表示設定、実機。

## 2026-12-17: 判定内訳（JUDGE 表示）に FAST / SLOW（ユーザー要望）

### 変更
- ユーザーの手元の新しい ReMOD（通常 EMPRESS 用の pnach）が、判定内訳の POOR と CBRK の間に「FAST : n」（青）と「SLOW : n」（赤）を足していたので、MEGAMIX でも同じ表示にした。ReMOD ありのときだけ（ReMOD なしは従来どおり）。
- ReMOD の変更内容（機械語はリポジトリに置かない）: 判定内訳 FUN_001f6600 の 5 行の y（0x166..0x196）を 0x20 上げ、0x218 レイアウトの s3/s5 を 7/9 → 0x20/−16、CBRK の呼び出し 0x1f68b4 の前に FAST / SLOW 行（y = s3 + 0x18a + s5/2 と +0x196、見出しは色付き、数字は `"%s : %04d"` を白で同じ位置に重ねる）。見出しは文字セット 0 で「  FAST」「  SLOW」、1 で「FA」「SL」。
- MEGAMIX 側の実装: ReMOD の書き換えはネイティブの命令なので、ランチャーの L 行（ReMOD 領域だけ）では条件付きにできない。そこで `jfs_pos_hook`（0x1f66f4）で ReMOD ありのときだけ s3 −= 0x20 / s5 += 0x20（行が上がり、CBRK = s3+0x1aa+s5 は元の位置）、FAST / SLOW は CBRK の描画フック（0x1f6900 → `fs_counts_single`）の中の `jfs_draw` で描く。
- 数は ReMOD 0.5 のカウンター（0xf9710 + 側×8 が FAST、+4 が SLOW。DP は両側の和）。新しい ReMOD は常に両側を足すが、リザルトの TIMING STATUS（0xf9c18）と同じ読み方にした（SP の 1 人プレイでは同じ値）。その側の判定数（0x7a3300+側×0x90 の 5 語）がすべて 0 のときはカウンターを 0 にする（新しい ReMOD と同じ。リトライ対策）。

### 検証 (PCSX2, スクラッチ)
- 通常プレイで判定内訳に PGREAT..POOR、空けて FAST（青）/ SLOW（赤）、CBRK の順で表示。POOR 205 / SLOW 205 / CBRK 205 と一致。
- 未確認: 判定数がある状態の FAST、DP / 2 人プレイ、ほかのレイアウト（0x218 など）、ReMOD なし、実機。

## 2026-12-18: プレイ中に気づいた点（MY BEST、DJ LEVEL / クリア別フォルダ、フォルダの見出し、判定調整の単位）

### DJ LEVEL 別・クリアランプ別フォルダに追加曲が入らない
- 原因: これらのフォルダはゲーム本来のリスト（FUN_00213550 が EMPRESS / PREMIUM BEST の曲だけで作る）をそのまま使っていて、追加曲は最初から入っていなかった（以前から。最近の変更で壊れたものではない）。
- 修正: `songdb.c` に仮想フォルダ `VF_GRADE`（8）/ `VF_LAMP`（6）を足し、EMPRESS 分はネイティブのリスト、追加曲はセーブの DJ LEVEL（+0xb>>4）とランプ（+0xf>>5）で振り分ける。件数・ランプは `pool_t` の外の配列（ランチャーと共有の構造体は変えない）。EXTREME VIEW の HARD CLEAR 行から引く EX-HARD 数（全体列）にも追加曲を含めた。
### フォルダの見出し
- 追加フォルダ（DistorteD など、ID 59 以上）は「バージョン別選択」、EX-HARD CLEAR は「プレーデータ選択」を出す（`fcat_hook`、0x190c60）。
### 判定調整の単位（前回の説明の訂正）
- 本体の値（+0x97）は −50..50 で 1 = 0.1 フレーム（表示は /10、ネイティブの判定処理 0x1e7c28 も 0.1 フレーム）。ReMOD は 1 = 0.05 フレームだが表示は 0.1 刻みなので、両画面とも同じ数字なら同じタイミング（ユーザーの確認どおり）。前回の「ReMOD の値 ×2 を本体に」は誤り。MEGAMIX の標準値の換算も 2 倍していなかったので本体側が半分しか効いていなかった → `jt_base()` で 2 倍。
### MY BEST
- スクラッチ（ユーザーのカードの写し）では、追加曲（321 STARS NORMAL）の最後まで演奏したプレイで MP_GRAPHS が作られ、再起動後もグラフとベストが出ることを確認。再現しなかった。
- 修正: 累積値の数 56 → 60、ライバル表の読み出しには答えない。
- ネイティブがグラフを保存しない条件（オートプレイ、2P / DOUBLE BATTLE / バトル、一部の RANDOM、ASSIST 系、途中終了、前のベスト未満など）に当たっていた可能性があるので、ユーザーに曲・スタイル・オプションを確認中。

### 検証 (PCSX2, スクラッチ)
- FULL COMBO / DJ LEVEL AAA フォルダに 321 STARS（NORMAL、FC / AAA）が入り、MUSIC NUMBER 1。EX-HARD CLEAR は「プレーデータ選択」、DistorteD は「バージョン別選択」。
- 未確認: 判定調整の実際のずれ（耳・目での確認）、DP / 2P の DJ LEVEL・ランプフォルダ、実機。

## 2026-12-18: MY BEST が出ない（追加曲）、判定内訳の PGREAT が GREAT と同じ値

### MY BEST（ユーザー情報: LIFT + SUD+、EX-HARD（GAS あり）、RANDOM）
- このオプションでもグラフは保存されていた（スクラッチで MP_GRAPHS が増え、リザルトのグラフも出る）。保存条件の問題ではなかった。
- 原因: グラフ表（`*(0x7945e0)+8`）のレコードのうち、追加曲はグラフ本体（0x177750 / 0x1778c0）しか答えていなかった。ベストスコア（0x177ad0、+0x10）は -1（なし）、+0x0e の読み書き（0x177a60 / 0x1779f0）とリセット（0x177970）は何もしていなかった。プレイ画面（0x203b68 など）はベストを 0x177ad0 で見るので、追加曲は毎回「初プレイ」扱いになり、MYBEST の行・自己ベストのバーが出なかった。
- 修正: `save_compact.c` の `pg_score_call` / `pg_lamp_call` / `pg_lamp_write_call` / `pg_reset_call`（`songdb.S` の `resource_*_extra` → `pg_*_hook`）。MP_GRAPHS の項目（stride 80 のまま）の +16 に +0x0e のバイト、+18 にベストを持つ。版は変えない（+16 は以前から 0 だった）。
- 検証: ALFARSHEAR（NORMAL）をグラフ対象 13 で演奏し、プレイ中に MYBEST 行と自己ベスト（緑）のバーが出ることを確認。

### 判定内訳の PGREAT
- 原因: FAST / SLOW 対応で 0x1f66f4 に入れた `jfs_pos_hook` の `j` が、元の遅延スロット 0x1f66f8（`move a1,zero` = PGREAT の番号）を消していた。a1 に前の値（GREAT の番号）が残り、PGREAT に GREAT の数が出ていた。
- 修正: フックの戻りの遅延スロットで `move a1,zero` をやり直す。
- 検証: 演奏中に判定数（0x7a3300 + 側×0x90 + 種類×4）へ 11 / 22 / 33 / 44 を書き、PGREAT 11、GREAT 22 と別々に出ることを確認。

## 2026-12-18: v1.3.5 で判定が大きくずれた（本体の判定調整だけ設定）

- 原因: v1.3.5 で `jt_base()` が本体の値を 2 倍にしていた。根拠にした「本体は 1 = 0.1 フレーム、ReMOD は 1 = 0.05 フレーム」は ReMOD なしのネイティブの話で、ReMOD ありではネイティブの判定はこのバイトを使わない（PCSX2 のメモリで、ReMOD 導入後の 0x1e7c3c が `addiu s0,v0,10` → `addiu s0,zero,10` に書き換わっていることを確認）。効くのは ReMOD のオフセットだけで、元の ReMOD は自分の値を同じバイト（+0x97）に置いていた。つまり本体の値はもともと ReMOD の単位で、1 倍が正しかった（ユーザーの「ReMOD と同じ値で大丈夫」もこれと一致）。
- 修正: `jt_base()` を 1 倍に戻した。README の「0.1 = 1/10 フレーム」の記述も削除。
- 2026-12-18 の「判定調整の単位（前回の説明の訂正）」は誤り（このセクションで訂正）。v1.3.5 で自動調整を使った場合、その個別値は 2 倍の標準値を基準に保存されている。

