# AGENTS.md

他エージェントと共同作業するためのプロジェクト方針・作業メモ。

## リポジトリ構成と検証ルール
- Python 実行環境（ローカル Windows）: `C:\Users\rucon\AppData\Local\Python\bin\python.exe` (Python 3.14.3)
- ソースコードや `release-inputs/` を変更した後は、必ず以下を実行して整合性を検証すること:
  1. `python ci/seal_source.py`（`source-files.json` の更新）
  2. `python ci/audit.py`（リテールペイロード混入チェック・マニフェスト検証）
  3. `python ci/render_guides.py --check`（ガイドの同期チェック）
  4. `python -m unittest discover -s tools/release -p "test_*.py"`
- PS2 ランチャー / ランタイム（`tools/offdisc/` の C/ASM）を変更した場合、リリース用 ZIP 組み立て（`ci/build_builder.py`）は Linux + Docker (`ps2dev/ps2dev`) で実行し、`ci/launcher-resources.json` のテンプレートハッシュを更新する必要がある。
- ローカル PS2 ISO 解析用ディレクトリ: `F:\Games\ISO\PS2\BEATMANIAIIDX*`（3rd〜15 DJ TROOPERS, 16 EMPRESS / PREMIUM BEST 全15ディスク）。

## 最近の修正状況（GitHub Issues #1〜#7・機能追加）
- 詳細は `REPORTS.md` を参照。
- 修正済み: Issue #1, #2, #3 (METALLIC MIND およびマルチ D スロット曲), #4 (BAD BOY BASS!! + CROSSROAD 分岐), #7。
- 調査済み・継続確認項目: Issue #5 (`Our Song` の ISO/レシピ整合性は確認済み・実機再現情報待ち)、Issue #6 (5KEYS 専用21曲および 2P DJT/8th フレームパックの機能要望)。
- 機能追加済み: 2P BATTLE 難易度別プレイ (`tools/offdisc/battle_diff.c`)。**常時有効**（MOD MENU 項目は削除済み）。FREE / STANDARD の選曲画面で 1P / 2P がそれぞれ SELECT で選択。BGM / WVB が異なる・譜面なし・STANDARD のステージ制限外の難易度は組み合わせ不可で、選べる別難易度が無い場合はどちらの SELECT でも両者が連動。1P / 2P タグはダイヤの左上 / 右上。追加曲の `MS_STATE+0x28` は負値なので「曲なし」判定に `<0` を使わないこと。決定後は phase が 1/3 以外になるため、その間は選択状態を更新しない。
- 機能追加済み: 選曲リストの難易度フォールバック表示 (`tools/offdisc/song_fallback.c`, `progre/iidx-cs-archive` 由来)。1楽曲ごとのフォルダ（ALL VERSION / EMPRESS / 各バージョン / CUSTOM / A-Z / FAVORITE）で選択中の難易度（N/H/A/B）の譜面が無い曲も、下方向で最も近い譜面（無ければ上方向で最も近い譜面）でリストに表示し、フォルダ終了・演奏復帰時の元難易度復元、復帰時カーソル照合、SELECT の存在譜面巡回に対応。
- 機能追加済み: ReMOD 取り込み (`tools/release/remod.py`, `tools/offdisc/launcher/remod.h`)。`megamix.py remod <ReMOD パッチャーのフォルダ> <MEGAMIX>` が手元の `SLPM-55221_44111A43.pnach` (v0.5, SHA-256 固定) から `launcher/remod.bin` を生成する。**ReMOD の機械語・pnach・元ワードはリポジトリに置かない**。ランチャーはキャッシュ復元後に `vdisc*.txt` の `remod`/`K`/`X`/`L` 行で全期待値を照合してから一括適用する（不一致なら何も書かず ReMOD なしで起動）。
- 重複していた MOD MENU 項目（FHS / LOCK COVER / LIFT / R-RAN / ADJUSTMENT TIMING / FAST/SLOW / F/S COUNTERS / GHOST）は削除済み。該当フックは素通しとして残っている（BPM notice・プレビュー等と境界を共有するため）。`launcher.cfg` の旧キーは読み書きを維持するが適用しない。復活させないこと。
- ReMOD が触れるアドレスに新しいフックを足すときは `build_vdisc.py` の `REMOD_KEEP` / `REMOD_SKIP` / `REMOD_CHAIN` を更新すること（衝突はランチャー起動時に検出される）。ReMOD の使用領域は `0xD0000..0x100000`、スプライト色ワードは `0xFF000`。
- ランチャー (`launcher/*.c,*.h`) を変更したら `ci/launcher-resources.json` の template / spans.at / unpacked / memory / output を再計算する（スパン位置はシンボル `usb_ioprp`, `mmce_ioprp`, `logo_px`）。
