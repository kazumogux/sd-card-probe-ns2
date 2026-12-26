# SDCardProbe

![SDCardProbe icon](icon.jpg)

[English README](README.en.md)

Nintendo Switch 2（kaiHEN 環境）用の microSD カード速度計測ツールです。
本体情報は一切読まない、SD カード専用のビルドです。

## 測れるもの

- 容量 / 空き容量 / 使用率
- 書き込み速度（自分のフォルダ内に 256MiB のベンチファイルを作成して測定）
- シーケンシャル読み速度（3 回測定の中央値）
- ランダム読み応答（4KiB × 2000 回、avg / median / p95 / max / IOPS）

## 使い方

1. リリースの zip を SD カードのルートに解凍します（`switch/sd-card-probe/sd-card-probe.nro` が配置されます）
2. hbmenu から SDCardProbe を起動します
3. カード名・ブランドをソフトウェアキーボードで入力します（案内文・UI 言語は、本体言語が日本語なら日本語、それ以外は英語で自動切替されます。前回の入力は `card.txt` に保存され、次回の初期値になります）
4. 測定中はステップ進捗・リアルタイム速度／レイテンシ波形が表示されます
5. 測定完了後、グラフィカルな結果ダッシュボードが表示され、自分のフォルダ内のログファイル `SDCardProbe_YYYYMMDD-HHMMSS_<カード名>_<容量GiB>.log` にも従来と同一形式で出力されます

### 操作方法（結果画面）

- `L` / `R`（またはタッチ）: **ダッシュボード** ↔ **詳細ログ** の切替
- `↑` / `↓`・`ZL` / `ZR`（詳細ログ画面）: スクロール・ページ送り
- `Y`: 同じカード名で再測定
- `X`: カード名を変更して再測定
- `-`: 日本語 / English の表示切替
- `+`: 終了

## スクリーンショット

ダッシュボード（実機、v2.0.0）

![ダッシュボード実機](docs/screenshot-v2-dashboard-live.jpg)

ランダム読み測定中（実機）

![ランダム測定中](docs/screenshot-v2-random-live.jpg)

シーケンシャル読み測定中（実機）

![シーケンシャル測定中](docs/screenshot-v2-seqread-live.jpg)

ダッシュボード（日本語／良好カード例）

![ダッシュボード](docs/screenshot-v2-dashboard-ja.png)

測定中のライブ波形表示

![測定中](docs/screenshot-v2-progress-ja.png)

詳細ログビューア

![詳細ログ](docs/screenshot-v2-rawlog-ja.png)

ダッシュボード（英語環境例）

![英語ダッシュボード](docs/screenshot-v2-dashboard-en.png)

hbmenu での表示（アイコン・表示名・作者・バージョン）

![hbmenu](docs/screenshot-hbmenu.jpg)

カード名の入力（起動時にキーボードで入力）

![カード名入力](docs/screenshot-keyboard-input.jpg)

## kaiHEN 起動率との関係（2026-12-24 の検証結果）

Civ7 経由の kaiHEN 起動率と SD カードの関係を実測したところ、**ランダム読みの平均応答時間と起動率に相関の傾向**が見られました。

| ランダム読み avg | 起動率の傾向 |
|---|---|
| 300µs 以下 | 良好 |
| 400µs 前後 | 境界 |
| 600µs 以上 | 不利 |

- これは**あくまで傾向であり、保証ではありません**。試行回数も各カード 5〜10 回程度と少ない段階の結果です
- シーケンシャル読み速度（約 600MiB/s 級で各カードほぼ同等）は、起動率とは無関係でした

## 安全性

- 書き込みは、自分のフォルダ内のベンチファイル（256MiB）・ログファイル・`card.txt` に対してのみ行い、ベンチファイルは測定後（成功・失敗・中断にかかわらず）必ず自動削除します
- 本体設定・セーブデータ・システムデータには一切書き込みません（書き込み系 API をリンクしていないことをシンボルチェックで確認しています）

## 取れないもの

ユーザーランド向け API が存在しないため、以下は取得できません。

- フォーマット形式（FAT32 / exFAT）の直接判定
- クラスタサイズ
- ボリュームラベル
- microSD Express かどうかの直接判定

## ビルド方法

devkitPro + ounce-devkit（libounce）が必要です。追加の portlibs（SDL2 等）は不要で、libnx 標準のフレームバッファ描画と RomFS フォントのみでビルドできます。

```sh
export DEVKITPRO=<path to devkitPro>
make
```

Linux 上での UI プレビュー生成（追加依存なし、`cc` のみ）：

```sh
./desktop.sh
./sd-card-probe-preview --preview ./preview_out
```

## 更新履歴

- **v2.0.0**: グラフィカル UI を全面導入（1280×720 ダークネイビー×シアン基調、円弧スピードメーターゲージ、kaiHEN 起動率目安バッジ、レイテンシ分布ヒストグラム、測定中ライブ波形・進捗表示、詳細ログビューア切替、再測定／カード名変更、日本語・英語 UI 自動切替＆トグル、タッチ操作対応）。測定ロジック・ログ出力形式・安全性ポリシーは v1.2.0 と完全互換
- **v1.2.0**（正式リリース）: アプリアイコンを追加（hbmenu に表示）。hbmenu の表示名・作者・バージョン（SDCardProbe / kazumogux / 1.2.0）を設定。英語キーボード案内の実機確認済み
- **v1.1**（プレリリース）: キーボード案内文の日本語／英語切り替え、ランダム応答の表示ブロック追加

## 謝辞

- libnx / ounce-devkit（libounce）の開発者の皆さま
- 検証データを提供してくださった にわっちさん

## ライセンス・サードパーティ

本体コードは GPL-2.0（[LICENSE](LICENSE) を参照）。同梱リソースのライセンスは `vendor/` を参照してください：

- `stb_truetype.h`（Public Domain / MIT）
- `romfs/Outfit.ttf`（SIL Open Font License 1.1、`vendor/OUTFIT-LICENSE`）
- `romfs/ipagp.ttf`（IPA Font License v1.0、`vendor/IPA-FONT-LICENSE`）
