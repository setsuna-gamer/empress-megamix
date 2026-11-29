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
- 機能追加済み: 2P BATTLE 難易度別プレイ (`tools/offdisc/battle_diff.c`, MOD MENU -> GAME OPTIONS -> `SPLIT BATTLE DIFF: ON/OFF`)。ON 時は選曲画面で 1P / 2P がそれぞれ SELECT ボタンで NORMAL/HYPER/ANOTHER/BLACK を独立選択でき、難易度枠に 1P/2P の `DECIDE?` を表示。BGM / WVB が難易度で異なる楽曲は自動で同一難易度へフォールバック。
- 機能追加済み: 選曲リストの難易度フォールバック表示 (`tools/offdisc/song_fallback.c`, `progre/iidx-cs-archive` 由来)。1楽曲ごとのフォルダ（ALL VERSION / EMPRESS / 各バージョン / CUSTOM / A-Z / FAVORITE）で選択中の難易度（N/H/A/B）の譜面が無い曲も、下方向で最も近い譜面（無ければ上方向で最も近い譜面）でリストに表示し、フォルダ終了・演奏復帰時の元難易度復元、復帰時カーソル照合、SELECT の存在譜面巡回に対応。
