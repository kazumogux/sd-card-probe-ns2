# ConsoleInfoProbe — 設計メモ

> v3.2（2026-12-24）: カードラベルを [9] 内にも記録し、ログ冒頭からは
> 外した（画面表示は維持）。[9] に 4 KiB ランダム読みレイテンシ測定を
> 追加。結果画面にスクロール可能なビューアを追加。詳細は
> 「v3.2変更点」の章を参照。
>
> v3.1（2026-12-24）: カードラベルを起動時のソフトウェアキーボード入力で
> 決める方式に拡張。詳細は「v3.1変更点」の章を参照。
>
> v3（2026-12-24）: [9] の速度測定方式を刷新（256 MiB ベンチファイル方式）
> し、ログファイル名を「日時＋カードラベル＋総容量」の生成名に変更。
> 詳細は「v3変更点」の章を参照。カードラベルはユーザー設定ファイル
> `card.txt` から読む。
>
> v2（2026-12-24）: SDカード診断セクション（[9]）を追加。項目・判定方法・
> 確度は「SDカード診断（v2追加）」の章に記載。書き込み速度測定のため、
> 読み取り専用方針に1つだけ例外（自アプリフォルダ内の一時ファイル）を
> 追加した。詳細は「読み取り専用の根拠（v2改訂）」を参照。

## 目的

kaiHEN環境で起動するSwitch 2 homebrew（NRO）が、本体自身について
「何の情報が、どのサービス経由で読み取れるか」を探査する読み取り専用ツール。
取れない項目は `unavailable` と記録すること自体が成果であり、失敗ではない。

ベースは実証済みの `~/workspace/friendcache-dumper/friend-cache-enum/`。
同じビルド環境（ounce-devkit、libounce/libkaihen、DEVKITPRO=
`/home/hatch/workspace/devkitpro`）、同じMakefile構成、同じログ方式
（画面表示＋ `sdmc:/switch/ConsoleInfoProbe.log`、終了は + ボタン）を踏襲する。

配置先: `sdmc:/switch/console-info-probe/console-info-probe.nro`

## 探査項目と利用可否の判定方法

各項目は「サービス初期化 → Result確認 → 取得API呼び出し → Result確認」の
順でガードし、どこかで失敗したらその項目を `unavailable (rc=0x...)` と
記録して次へ進む。無いサービスで落ちないことが要件。

| # | 項目 | サービス / API | 備考 |
|---|------|----------------|------|
| 1 | FWバージョン・機種モデル・シリアル・テーマ色・シェル色・本体ニックネーム | set:sys（`setsysGetFirmwareVersion` / `setsysGetProductModel` / `setsysGetSerialNumber` / `setsysGetColorSetId` / `setsysGetHomeMenuScheme` / `setGetDeviceNickname`） | モデル列挙子はSwitch 1世代の定義のみのため、Switch 2では数値＋「unknown」表示になり得る |
| 1 | リージョン・言語 | set（`setGetRegionCode` / `setGetLanguageCode`） | |
| 2 | 充電率%（整数・小数）・充電器タイプ・充電有効フラグ・供給電力十分フラグ・電圧状態 | psm（`psmGetBatteryChargePercentage` / `psmGetRawBatteryChargePercentage` / `psmGetChargerType` / `psmIsBatteryChargingEnabled` / `psmIsEnoughPowerSupplied` / `psmGetBatteryVoltageState`） | 「充電状態」は充電器タイプ＋充電有効フラグ＋電圧状態の組み合わせで表す |
| 3 | SDカード総容量・空き容量 | newlib `statvfs("sdmc:/")` ＋ fsp-srv（`fsOpenSdCardFileSystem` + `fsFsGetTotalSpace` / `fsFsGetFreeSpace`）の二重確認 | NAND（BIS）パーティションはユーザーランドhomebrewに公開されていないため `unavailable` と明記する |
| 4 | 現在時刻（POSIX・現地時刻）・タイムゾーン名・UTCオフセット | time（`timeGetCurrentTime` / `timeToCalendarTimeWithMyRule` / `timeGetDeviceLocationName`） | |
| 5 | ユーザー数・各ユーザーのニックネーム | acc（`accountInitialize(Application)` → `accountGetUserCount` / `accountListAllUsers` / `accountGetProfile` + `accountProfileGet`） | acc:u1/acc:suではなくhomebrewが通常使える acc:u0 を使う |
| 6 | タイトル別プレイ時間・起動回数（最近遊んだ最大16タイトル） | pdm:qry（`pdmqryQueryRecentlyPlayedApplication` → `pdmqryQueryPlayStatisticsByApplicationIdAndUserAccountId`） | 項目5でユーザーが取れなければ unavailable。タイトル名の解決（ns経由の control data取得）は行わず ApplicationId のみ記録 |
| 7 | 接続タイプ・Wi-Fi強度・接続状態・ローカルIP | nifm:u（`nifmGetInternetConnectionStatus` / `nifmGetCurrentIpConfigInfo`） | 状態を読むだけ。接続要求（NifmRequest）は一切発行しない |
| 7 | WLAN MACアドレス | set:cal（`setcalGetWirelessLanMacAddress`） | キャリブレーション読み取り |
| 8 | セーブデータ総数・タイプ別件数 | fsp-srv（`fsOpenSaveDataInfoReader` + `fsSaveDataInfoReaderRead`） | FriendCacheEnumと同じ列挙。ただしセーブは一切開かず、中身は読まない。件数だけ数える |

## SDカード診断（v2追加、セクション[9]）

| 項目 | 方法 | 確度 |
|------|------|------|
| フォーマット形式（FAT32 / exFAT） | 直接判定は**不可**（下記の理由）。傍証として「4 GiB−1 を超える単一ファイルの存在」（FAT32では保持不可能）と「ボリューム容量 2 TiB 超」（FAT32上限超）を `sdmc:/` と `sdmc:/switch` の非再帰スキャンで確認し、見つかれば exFAT の強い傍証として記録する。見つからなければ `unavailable` | 直接判定: 不可。傍証ありの場合のみ exFAT 推定（根拠を併記し、断定表現は避ける） |
| クラスタサイズ | statvfs の `f_frsize` が 1 より大きい場合のみ採用。それ以外は `unavailable` | 現行スタックでは取得不可（下記） |
| ボリュームラベル | — | 取得不可（ユーザーランドに読み取りAPIなし） |
| 総容量・空き容量（要約） | fs API（`fsFsGetTotalSpace` / `fsFsGetFreeSpace`）を診断セクションにも再掲し、使用率も出す。[3] と同じ経路 | 確定（API値そのまま） |
| 読み取り速度 | 自アプリのNRO自身（argv[0]、取れなければ既定パス）を 1 MiB バッファで繰り返し読み、累計 約32 MiB 以上（最大64パス）まで計測。時刻は `armGetSystemTick` / `armTicksToNs` | 概算（キャッシュ・他処理の影響を受ける） |
| 書き込み速度（例外項目） | **SDへの自己フォルダ内書き込みあり**。自アプリのフォルダ（argv[0]から導出、取れなければ `sdmc:/switch/console-info-probe/`）内に `speedtest.tmp` を作り、16 MiB を 1 MiB チャンクで書いて fsync＋close までを計測。**測定後は成功・失敗を問わず必ず削除**し、削除結果もログに残す | 概算（fsync込みの実効値） |

> 注: 上表の読み取り速度・書き込み速度の2行は v2 方式の記録であり、
> v3 で 256 MiB ベンチファイル方式に置き換えた（「v3変更点」参照）。
> 判定系の項目（フォーマット/クラスタ/ラベル/容量）は v3 でも不変。

### フォーマット／クラスタサイズが取れない理由（実バイナリで確認済み）

- ユーザーランドからブートセクタを直接読む経路がない（fsサービスはファイル単位のアクセスのみ）。
- libnx / libounce の fs API にファイルシステム種別を取得する関数がない
  （`fs.h` に Label / FileSystemType 取得系が存在しないことも確認）。
- statvfs は傍証にならない: 同梱 libounce の `fsdev_statvfs` を逆アセンブルで
  確認したところ、`f_bsize` / `f_frsize` は **1 固定**（ブロック数ではなく
  バイト数で `f_blocks` / `f_bfree` を返す実装）であり、実クラスタサイズは
  含まれない。v1 の ELF 内の同関数でも同一だった。
  また `f_namemax` は fsdev が書き込まないため不定値であり、証拠として使わない
  （ログには raw 値と併せて「unreliable」と明記する）。
- したがって「statvfs のクラスタサイズから判定する」当初案は成立せず、
  判定系2項目は `unavailable`（理由付き）が正直な成果とする。

## v3変更点（2026-12-24）

### 1. 速度測定方式の刷新（[9]、v2方式を置き換え）

**変更理由**: v2 の読み取り測定は自アプリの NRO（約400 KB）を最大64回
繰り返し読む方式で、2回目以降はファイルキャッシュ（RAM）から読むため、
実測値（約1,900〜2,000 MiB/s）はカードではなくキャッシュの速度だった。
2026-12-24 夜の実機ログ2件（Hi-Disk 128GB / 任天堂ライセンス Samsung
256GB）で両カードとも読み約2,000 MiB/s とほぼ同値になり、方式の欠陥が
確定した。v2 の書き込み測定（16 MiB）も小さすぎてキャッシュ・制御側の
影響が大きい。

**v3 方式**:

- 自フォルダ `sdmc:/switch/console-info-probe/` 内に `bench.tmp` を作る
- **書き**: 256 MiB を 1 MiB バッファでシーケンシャル書き込み、
  fsync＋close まで含めて計測（1回）
- **読み**: 同じファイルをシーケンシャルに読み戻し ×3回、各回の速度と
  **中央値** を記録
- ベンチファイルは成功・失敗を問わず必ず削除し、削除結果をログに残す
  （v2 の一時ファイルと同じ作法。置き場所も自フォルダ内のみ）
- 空き容量が 300 MiB 未満の場合は測定をスキップして unavailable と記録
- 画面・ログに方式（ファイルサイズ・回数）を明記し、「概算」表記は維持

### 2. ログファイル名の生成名化

- 形式: `ConsoleInfoProbe_YYYYMMDD-HHMMSS_<カードラベル>_<総容量GiB>.log`
- 配置場所: 自フォルダ `sdmc:/switch/console-info-probe/` 内
  （v2 の `sdmc:/switch/ConsoleInfoProbe.log` 固定名から変更）
- 日時: 本体のローカル時刻（time サービス）から取得。取得失敗時は
  `00000000-000000`
- 総容量: statvfs の total を GiB に換算し、最も近い整数に丸めて付加
- 画面表示とログ冒頭にも、カードラベルと生成したログファイル名を出す

### card.txt の仕様（カードラベル）

- カード名/ブランドの自動検出 API は存在しないため、ユーザーが置く
  設定ファイルから読む
- 置き場所: `sdmc:/switch/console-info-probe/card.txt`、**1行目** を
  ラベルとして使う
- ファイル名に使える文字（英数字・ハイフン・アンダースコア）以外は
  除去し、最大 **24文字** に切る
- card.txt が無い/空/除去後に空の場合は `unknown`
- 記入例: `SanDisk-512G`、`Samsung-256G-licensed`、`Hi-Disk-128G`

生成例（2026-12-24 20:30:15 実行と仮定）:

- card.txt に `SanDisk-512G`、512GB級カード（約477 GiB）:
  `ConsoleInfoProbe_20261224-203015_SanDisk-512G_477.log`
- card.txt 無し、同カード:
  `ConsoleInfoProbe_20261224-203015_unknown_477.log`

### 読み取り専用の根拠への影響

例外は v2 から実質不変で、対象ファイルが変わるだけ:

1. ログファイル（自フォルダ内、生成名）への書き出し
2. ベンチファイル `bench.tmp`（256 MiB、測定後必ず削除）

本体データへの書き込み系サービス API を使わない点、マスク方針、
シンボルチェックの観点は v2 のまま。

## v3.1変更点（2026-12-24）

### カードラベルの入力方式（card.txt 読み取りのみ → キーボード入力併用）

v3 ではラベルは `card.txt` の読み取りのみで決めていた。v3.1 では
起動直後（ログファイル生成前）にソフトウェアキーボードを開いて
ユーザーに入力してもらう方式に拡張した。

**決定フロー（優先順位）**:

1. まず `card.txt`（自フォルダ内、v3 と同じ仕様）を読んでプリセットとする
2. libnx の swkbd（`swkbdCreate` → `swkbdConfigMakePresetDefault`、
   ガイド文「SDカード名・ブランドを入力してください (例: SanDisk-512G)」、
   初期値＝プリセット、最大24文字）で入力を促す
3. **確定入力があればそれがラベル**。サニタイズは card.txt と共通
   （英数字・ハイフン・アンダースコア以外を除去、最大24文字。
   `sanitizeLabel` に一元化）。確定したラベルは `card.txt` に
   保存し、次回起動時のプリセットにする
4. **フォールバック**: キーボードのキャンセル、空入力、サニタイズ後に
   空、`swkbdCreate` / `swkbdShow` のエラー時は、card.txt の値 →
   それも無ければ `unknown`。swkbd が開けない環境でも落ちずに続行する
   （`promptCardLabel` は失敗をすべて 0 返しに畳み、呼び出し側が
   フォールバック分岐に入る）

ログ冒頭と画面には、最終ラベルとその出所（`software keyboard input
(saved to card.txt)` / `card.txt (keyboard cancelled, empty or
unavailable)` / `none (no keyboard input, no card.txt)`）を併記する。

### 読み取り専用の根拠への影響

例外に **card.txt への保存** が1件増えるが、自フォルダ内・本ツール
自身の設定ファイルであり、本体データへの書き込みではない:

1. ログファイル（自フォルダ内、生成名）への書き出し
2. card.txt（自フォルダ内。キーボードで確定したラベルの保存）
3. ベンチファイル `bench.tmp`（256 MiB、測定後必ず削除）

シンボルチェック（v3.1 ビルドで確認済み）: 自作コードの未定義
シンボルに危険な書き込み系サービス API は無く、v3 からの新規分は
swkbd 系（`swkbdCreate` / `swkbdShow` / `swkbdClose` /
`swkbdConfigMakePresetDefault` / `swkbdConfigSetGuideText` /
`swkbdConfigSetInitialText`）のみ。ELF 全体の fs/fsdev 系シンボル
セットは v3 と完全同一（65 個）。

## v3.2変更点（2026-12-24）

### 1. カードラベルの記録場所を [9] に集約

v3.1 ではラベルはログ冒頭とファイル名にのみ出ていた。しかし実際に
共有されるのは [9] SD診断セクションの抜粋であり、抜粋だけでは
どのカードの測定か分からなかった。v3.2 では:

- [9] の先頭付近に `Card label (user input): <ラベル> (source: <出所>)`
  の行を追加（出所文字列は v3.1 の `resolveCardLabel` のものをそのまま
  使用。画面表示にも [9] 内に出る）
- 代わりに**ログ冒頭のラベル行と生成ファイル名行は削除**した
  （かずまの判断:「冒頭にはいらない、[9] にあれば十分」。ファイル名自体が
  ラベルと日時を含んでおり重複するため）。**画面表示は従来どおり**
  ラベルとログファイル名を出す（削除対象はログ側のみで、画面専用の
  printf に切り替えた）
- ログファイルの命名規則自体は v3.1 から変更なし

### 2. ランダム読みレイテンシ測定の追加（[9]、シーケンシャル測定の後）

**狙い**: v3.1 の実機測定で、シーケンシャル速度では起動率の違う
カードを区別できなかった（任天堂ライセンス Samsung 読み中央値
592.44 MiB/s に対し、起動率60%側の Hi-Disk は読み 599.91 MiB/s・
書き 201.46 MiB/s と同等以上）。一方で FS レースの本質は大きな
ファイルの流し読みではなく、小さなファイルを精密なタイミングで
読む処理であり、効くのはスループットより1回ごとの応答レイテンシ
とそのばらつきだと考えられる。そこでレイテンシそのものを測る。

**方式**:

- 既存の `bench.tmp`（256 MiB、自フォルダ）を再利用し、
  シーケンシャル読み戻し（×3）の後に、同じファイル記述子で実施。
  ベンチファイルの削除は全測定の最後（従来どおり成功・失敗を問わず
  必ず削除し、結果をログに残す）
- 4 KiB ランダム読み ×2000 回。オフセットは固定シードの LCG
  （Knuth MMIX 定数、上位ビットをブロック番号に使用）でファイル
  全域（4 KiB アライン）から選び、再現性を確保
- 1回ごとに seek+read し、`armGetSystemTick` / `armTicksToNs` で
  個別に計測。レイテンシ配列をソートして中央値・95パーセンタイル
  を算出
- 記録項目: 回数、平均レイテンシ（µs）、中央値（µs）、
  95パーセンタイル（µs）、最大（µs）、IOPS（平均レイテンシから算出）
- 画面・ログに `Random read (4 KiB, approx.)` として出し、方式
  （回数・ブロックサイズ・オフセット生成方法）を明記する

### 3. 結果画面のスクロール表示（ビューア）

全セクションの出力は画面の高さ（45行）を超えるため、従来は先頭の
セクションが画面から流れて見えなくなっていた。v3.2 では画面表示
専用のビューアを追加した（かずまの要望「ログ出た時、上にスクロール
してみれたらいいな」）。

- `P()` マクロを改修し、整形済み文字列を画面とログファイルに出す
  前にメモリ上の行バッファにも流す。テキストは `\n` で分割し、
  コンソール幅（`consoleGetDefault()` の windowWidth、標準80桁）に
  合わせて折り返して1行＝1画面行として保持する。末尾の未完行は
  次の出力で継続する
- 安全策: バッファ上限は 1024 行×128 バイト（想定出力は数百行）。
  満杯時は最古の 128 行をまとめて捨てる
- 全プローブ完了後（ログファイルを閉じた後）にビューアモードへ
  入る。開始位置は出力の末尾（ライブ実行の続き）。操作は
  十字キー上下＝1行スクロール（長押しでオートリピート: 初期遅延
  約25フレーム後、3フレーム間隔）、L/R・ZL/ZR＝ページ送り、
  +＝終了
- 最下行に操作ガイドと現在位置を表示する:
  `-- Up/Down scroll / L R page / + exit -- <表示末尾行>/<全行数>`
  （ガイドは libnx 標準フォントで確実に表示できる ASCII のみ）
- 表示行数は `consoleGetDefault()` の windowHeight − 1（標準45行
  なら44行＋ステータス1行）
- **ログファイルの内容は従来どおり**（ビューアは画面表示専用の
  追加機能で、ファイル出力経路には影響しない）。追加ライブラリは
  使わず libnx 標準コンソールの範囲で実装

### 読み取り専用の根拠への影響

なし。書き込み対象は従来どおり自フォルダ内（ログ、card.txt、
bench.tmp）のみで、ランダム読みは読み取り専用。ビューアは画面
表示のみで書き込みを伴わない。

## 未確認ターゲット（実装しない）

以下は現時点で既知の公開読み取りAPIが確認できていないため、無理に実装しない。
ログには `unavailable (no known public API; unconfirmed target)` と記録するに留める。

- **電源投入回数**（ブートカウンタ）: homebrewから読める公開カウンタは未確認。
- **バッテリー劣化率**（満充電容量の初期値比など）: 公開APIは未確認。
  将来の探査候補としては、ファームウェア解析やサービス呼び出しの実地確認が前提になる。

## 読み取り専用の根拠（v2改訂）

- 本体データ（セーブ・システム領域・設定）に対しては、ソース上で
  書き込み・作成・削除・リネーム・コミット・セッター系APIを一切
  呼び出さない。使うのは Get / Query / Read / Open(ReadOnly相当) 系のみ。
  - セーブ列挙ではセーブを開くAPI自体を使わない（件数のみ）。
  - SDは `fsOpenSdCardFileSystem` で開くが、容量取得（Get系）のみ。
  - psmの Enable/Disable 系（充電制御）は呼ばない。
  - nifmの Request 系（接続要求）や Set 系は呼ばない。
  - timeの Set 系、set:sysの Set 系は呼ばない。
- **例外は自アプリ所有ファイルのみ、2点だけ**:
  1. ログファイルへの書き出し（本ツール自身の出力。v2 は
     `sdmc:/switch/ConsoleInfoProbe.log` 固定名、v3 は自フォルダ
     `sdmc:/switch/console-info-probe/` 内の生成名。「v3変更点」参照）。
  2. 速度測定用のベンチファイル（v2 は `speedtest.tmp` 16 MiB、
     v3 は `bench.tmp` 256 MiB。「v3変更点」参照）。
     **SDへの自己フォルダ内書き込みあり**。置き場所は自アプリの
     フォルダ内のみ（パスはコード内の単一定数＋argv[0]由来の自フォルダに
     限定）、測定後は必ず削除する。自作コードから使うのは POSIX の
     `open` / `write` / `fsync` / `close` / `remove` のみで、fsサービスへの
     直接の作成・削除呼び出し（`fsFsCreateFile` 等）は自作コードからは
     行わない（実処理は stdio/POSIX を受ける fsdev 側が担う）。
- ビルド後にELFのシンボルを `nm` で検査する。観点は v1 と同じ:
  - 自作コード（build/main.o）の未定義シンボルに、危険なサービスレベル
    書き込み（`fsCreateSaveData*` / `fsCommit*` / `setsysSet*` /
    `timeSet*` / `nifmSet*` / `psmEnable*` / `psmDisable*` /
    `fsOpenSaveDataFileSystem`（非ReadOnly版）等）が無いこと。
  - ELF全体でも上記の危険シンボルが無いこと。
  - fsdev由来の汎用FSラッパー（`fsFileWrite` / `fsFsCreateFile` /
    `fsFsDeleteFile` 等）は v1 の ELF にも含まれていたもので、内訳を
    v1 と比較して報告する（自作コードが直接呼ぶものではない）。
  結果は納品報告に含める。

## マスク方針（識別子は生値を出さない）

| 識別子 | 出力形式 |
|--------|----------|
| シリアル番号 | 下4桁のみ表示、それ以外は `*`（例: `************1234`） |
| ユーザーID（AccountUid） | 下位16ビットのみ `...XXXX` 形式（FriendCacheEnum方式） |
| WLAN MACアドレス | 先頭3オクテット（ベンダ部）のみ表示、残りは `**:**:**` |
| ローカルIPアドレス | 最終オクテットを `***` に置換 |
| FW version_hash | 出力しない |

ニックネーム（本体・ユーザー）とタイトルID（ApplicationId）は公開性の高い
表示名・公開IDのためそのまま記録する。prod.keys等の秘密情報には一切触れない。

## オンライン通信について

ネットワーク項目は nifm / set:cal からの状態読み取りのみで、
ソケットを開かず、接続要求も発行せず、いかなる通信も行わない。

## SD専用版（SDCardProbe、`sd-only/`）

ConsoleInfoProbe v3.2 から SD 診断だけを切り出した別ビルド。
`~/workspace/console-info-probe/sd-only/` にコピーして作り、
元のプロジェクトには手を入れていない。

### 目的

かずまの同一本体カード差し替え実験（ゼルダ機にライセンス Samsung と
Hi-Disk を差し替えて Civ/kaiHEN 起動率の SD 依存を検証する）用。
フル版は [1]〜[8] の実行に時間がかかるため、カードを替えるたびの
測定を [9] だけに絞って短くする。

### 残した項目（v3.2 と同一仕様）

- 起動時の swkbd カードラベル入力（card.txt プリセット、確定時に
  card.txt へ保存、キャンセル時は card.txt → `unknown` フォールバック）
- [9] SD card diagnostics の全内容: Card label 行、statvfs 生値、
  容量サマリ、シーケンシャル書き×1（fsync+close 込み）／読み×3 の
  中央値、ランダム読み 4KiB×2000（avg/median/p95/max/IOPS）、
  bench.tmp の必ず削除、cluster / format / volume label の
  unavailable 記載と理由
- 結果画面のスクロールビューア（v3.2 と同一）
- ログファイル出力

### 外した項目

- セクション [1]〜[8]（本体情報、バッテリー、ストレージ概要、時計、
  ユーザー、プレイ履歴、ネットワーク、セーブ数）は一切実行しない。
  関連サービス（set:sys/set、psm、acc、pdm:qry、nifm、set:cal）の
  初期化も行わない。残るサービス初期化は、ログ名の日時スタンプ用の
  time のみ（v3.1 以降のフル版と同じ）。
- セクション番号は既存ログとの比較のため [9] のまま変えていない。

### 配置とファイル名

- NRO 名: `sd-card-probe.nro`
- 標準配置: `sdmc:/switch/sd-card-probe/sd-card-probe.nro`
- 自フォルダ（card.txt / bench.tmp / ログの置き場所）は固定文字列では
  なく **argv[0]（自NROのパス）から導出**する。フォルダ名とNRO名を
  揃えてリネームしてもそのまま動く。固定パス
  `sdmc:/switch/sd-card-probe` は argv[0] にパスが含まれない場合の
  フォールバックとしてのみ残る。
- ログファイル名: `SDCardProbe_YYYYMMDD-HHMMSS_<カードラベル>_<総容量GiB>.log`
  （日時・容量の付け方は v3.1 と同一）

### 書き込み制約

フル版と不変。本体データへの書き込み API は使わず、書き込みは
自フォルダ内のログ / card.txt / bench.tmp（測定後必ず削除）のみ。
ビルド後のシンボルチェックでは、危険な書き込み系サービス API が
無いことに加えて、外したセクション由来のサービス参照
（setsys / account / pdmqry / nifm / psm / setcal 等）が消えている
ことも確認する。

## SD専用版 v1.1変更点（2026-12-24、公開リリース準備）

かずま承認の修正3件＋バージョン表記を SDCardProbe に適用した。
測定方式・項目・書き込み制約は v1.0（= フル版 v3.2 の SD 切り出し）
から不変で、表示と案内文のみの変更。

### 1. キーボード案内文を本体言語で切替

- 従来は swkbd のガイド文が日本語のみだった
  （「SDカード名・ブランドを入力してください (例: SanDisk-512G)」）。
  公開先の海外ユーザーが読めないため、本体言語で切り替える。
- 起動時に set を読み取り専用で初期化し
  （`setInitialize` → `setGetSystemLanguage` → `setMakeLanguage`
  → `setExit`。libounce には `setsysGetLanguage` は無く、この
  set 側 Get 系が言語取得の標準経路。列挙子は `SetLanguage_JA`）、
  日本語（`SetLanguage_JA`）なら日本語文、それ以外は英語
  "Enter SD card name / brand (e.g. SanDisk-512G)" を使う。
  取得失敗時は英語にフォールバックする。
- `setsysSet*` は一切使わない。SD専用版のサービス初期化は
  「time のみ」から「time ＋ 言語判定のためだけの set（読み取り
  専用、キーボードを開く前に exit 済み）」に変わる。

### 2. 見出しから [9] を除去

- セクション見出しを `[9] SD card diagnostics` から
  `SD card diagnostics` に変更（画面・ログ両方）。SD専用版には
  [1]〜[8] が存在しないため、番号だけが残るのは初見のユーザーに
  意味不明というかずまの指摘による。
- `Card label (user input):` 行はそのまま残す。

### 3. ランダム応答を専用ブロック表示に

- 従来の1行サマリ
  `Random read (4 KiB, approx.): 2000 reads, avg=... us, ...`
  を、画面・ログ両方で下記のブロック形式に置き換えた。
  メソッド説明行（`Random read method: ...`）は直前にそのまま残る。

```
Random read response (4 KiB x 2000):
  avg:    278.6 us   <- key figure (lower = faster response)
  median: 265.6 us
  p95:    392.0 us
  max:    758.8 us
  IOPS:   3589
  Reference (boot-rate tendency, not a guarantee): <=300us good / ~400us borderline / >=600us poor
```

- avg / median / p95 / max は小数1桁、IOPS は整数で実測値を整形。
  Reference 行の目安は 2026-12-24 のカード別起動率実測
  （255µs→5/5、280〜400µs→5〜6/10、623µs→4/10）に基づく傾向で、
  保証ではないことを文面にも明記した。
- サンプルが1件も取れなかった場合は
  `Random read response (4 KiB): unavailable (no completed samples)`
  と出す。ベンチファイルの削除処理・削除結果ログは従来どおり。

### バージョン表記

- ログ／画面ヘッダーを `SDCardProbe v1.1 (SD-only build of
  ConsoleInfoProbe v3.2; ...)` に更新（SDCardProbe 自体の
  バージョンとして v1.1 を付与。系統表記の v3.2 は残した）。

### ビルドとシンボルチェック（v1.1）

- NRO: 395,461 バイト（v1.0 と同サイズ。NRO はページ単位で
  切り上げられるため）、SHA-256
  `24e15e6409278c10b69da4e87ff4bd58b784f2403529871b86026bd4f090a7b5`。
  ビルド警告 0。
- `build/main.o` の新規未定義シンボルは読み取り系のみ:
  `setInitialize` / `setExit` / `setGetSystemLanguage` /
  `setMakeLanguage`（＋従来からの swkbd 系）。
- 危険な書き込み系シンボル（`fsCreateSaveData*` / `fsCommit*` /
  `setsysSet*` / `timeSet*` / `nifmSet*` / `psmEnable*` /
  `psmDisable*` 等）は main.o・ELF 全体のどちらにも無い。
  fsdev 由来の汎用ラッパー（`fsFileWrite` / `fsFsCreateFile` 等）は
  従来ビルドと同様に libnx 側からリンクされるもので、自作コードは
  直接呼ばない。
- 実機確認はかずま側で実施（本章の数値・文言はビルド成果物と
  バイナリ内文字列で確認済み。言語切替の実挙動は未確認）。

## SD専用版 v1.2変更点（2026-12-25）

- 変更点は **hbmenu アイコンの追加のみ**。機能・測定方法・ログ形式は
  v1.1 から変更なし。
- アイコンは当初パターンD（基板・診断デザイン）で一度ビルドしたが、
  かずまが最終的に **パターンA（最初に作った紺色＋メーター＋波形
  デザイン、`icon/media-generation-sd-card-probe-icon-0-*.webp`、
  1600×1600）に選び直した**ため、そちらを 256×256 JPEG に変換して
  プロジェクトルートの `icon.jpg` に差し替えた（9,728 バイト、
  SHA-256 `02aba47760277094b0b1870bc81a6065e84265aab6022d8f9420dee195a3a82e`）。
  Makefile は既存の devkitPro テンプレート
  作法により `icon.jpg` を自動検出して `--icon` に渡すため、
  Makefile 自体の変更は不要だった。
- ログ／画面ヘッダーの表記を `SDCardProbe v1.2` に更新。
- ログ／画面ヘッダーの表記を `SDCardProbe v1.2` に更新。

### ビルドとシンボルチェック（v1.2）

- NRO: 398,904 バイト（v1.1 の 395,461 バイトから +3,443。
  アイコン 9,728 バイトぶんアセット部が増えた）、SHA-256
  `889a6045de64c221bee70e6987ee36fc9d8229d33bf022b5c67baed06aad9257`。
  ビルド警告 0。
  （差し替え前のパターンD版ビルドは 415,674 バイト、
  SHA-256 `b0a93329fe8568687e3ea1c3dd2f84e71244669be564ca67e294be98b1b18f19`。
  リリース zip もパターンA版で作り直し済み: SHA-256
  `29c424a8abea82671f27e2d856fb9fc2a873107da8846a56894a3683cf078df9`）
- アイコン埋め込み確認: NRO 末尾の ASET ヘッダを解析し、
  icon 領域（相対オフセット 56、サイズ 9,728）が新しい `icon.jpg` と
  バイト単位で一致すること、256×256 JPEG として復号できることを
  確認した。
- シンボルチェック: 危険な書き込み系シンボル（`fsCreateSaveData*` /
  `fsCommit*` / `setsysSet*` / `timeSet*` / `nifmSet*` /
  `psmEnable*` / `psmDisable*` 等）は main.o・ELF 全体のどちらにも
  無い（v1.1 から変化なし）。
- 実機確認はかずま側で実施。

## SD専用版 v2.0.0 変更点（2026-12-25、グラフィカル UI 化）

コンソールテキスト出力ベースだった v1.2.0 の画面表示を、libnx 標準のフレームバッファ（1280×720 RGBA8888）を用いたネイティブ 2D グラフィカル UI に刷新した。測定条件（ベンチサイズ・回数・fsync 込み計測・固定シード LCG・ベンチファイルの削除保証・空き容量不足時のスキップ条件）と安全性ポリシー（読み取り専用＋自フォルダのみ書き込み）は v1.2.0 と同一で、ログ出力フォーマットも同一。ただしシーケンシャル書込/読込の計測では進捗描画に要した tick を除外するため（下記「計測精度の保全」参照）、シーケンシャル速度は v1.2.0 の値と単純比較できない。ランダム読込の計測方法は v1.2.0 から変更していない。

### アーキテクチャとモジュール分割

- `source/gfx.h`, `source/gfx.c`: 1280×720 ソフトウェア 2D レンダラ。SDF ベースのアンチエイリアス角丸矩形・円弧ゲージ・太線・ベクターアイコン（microSD / ロゴ）およびグリフキャッシュ付き `stb_truetype` UTF-8 テキスト描画。追加の portlibs（SDL2 等）は一切不要で `-lnx -lm` のみでリンク可能。
- `source/probe.h`, `source/probe.c`: 既存の SD 診断・256 MiB 書込/連続読込×3/4 KiB ランダム読込×2000 測定ロジックを構造化結果 (`ProbeResult`) とライブ進捗コールバック (`ProbeProgress`) に分離。
  - **計測精度の保全**: 書込・連続読込中の進捗描画に要した tick 数は I/O 計測時間から除外。ランダム読込は各サンプル個別計測 (`armGetSystemTick`) の外側で描画するため、1 ナノ秒も計測に影響しない。
  - **ヒストグラム集計**: 4 KiB × 2000 サンプルを 40 µs 刻み・25 ビン（0〜1000+ µs）に集計。
  - **中断時の安全性**: 測定中にホームボタン終了 (`!appletMainLoop()`) が起きた場合も即中断して `bench.tmp` を必ず削除する。
- `source/ui.h`, `source/ui.c`: アイコン (`icon.jpg`) 準拠のダークネイビー×シアン基調 UI。
  - 起動画面（`swkbd` 背後表示）、ライブ測定画面（4 ステップインジケータ＋リアルタイム数値＋パルス波形＋途中経過タイル）、結果ダッシュボード（円弧スピードメーターゲージ、kaiHEN 起動率目安バッジ、2×2 メトリクス、25 ビンヒストグラム、シーケンシャル速度バー＆P1–P3、SD 容量＆メタ情報カード）、詳細ログビューア（ハイライト・スクロールバー付き）。
  - 本体言語（読取専用 `set`）に応じて日本語 / 英語を自動選択、結果画面から `-` ボタンまたはタッチで切替可能。
  - 結果画面から `Y` 再測定、`X` カード名変更＋再測定、`L/R` タブ切替、`+` 終了、およびタッチ操作に対応。
  - **起動画面の表示保持**: 起動時は起動画面（プロンプト画面）を描画してから約5秒間そのまま表示し、その後に `swkbd` を開く（従来は描画直後にキーボードが開き、起動画面がほぼ見えなかった）。待機中はフレームバッファへの描画を継続し、任意のボタン押下またはタッチで即座にキーボードへ進む。hbmenu 起動時のボタン長押しはスキップ扱いにしない。カード名変更（`X`）時は保持せず従来通り即キーボードを開く。
- `romfs/Outfit.ttf`（OFL 1.1）+ `romfs/ipagp.ttf`（IPA Font License v1.0、未改変同梱）を `Makefile` の `ROMFS := romfs` で NRO に同梱。
- `desktop.sh`: 追加ライブラリ不要の Linux プレビュービルド（`--preview` で全画面 BMP 出力、`--real-bench` でローカルベンチ＆自動削除検証）。

### 書き込み制約・シンボル確認（v2.0.0）

- 新規追加の Switch サービス呼び出しは `romfsInit/Exit`、`nwindowGetDefault`、`framebuffer*`、`hidInitializeTouchScreen` / `hidGetTouchScreenStates`、`padConfigureInput` / `padInitializeDefault` / `padUpdate` / `padGetButtons*`（入力読み取り）、`svcSleepThread` のみ。
- 危険な書き込み系サービス API（`setsysSet*` / `fsCreateSaveData*` / `fsCommit*` / `timeSet*` / `nifmSet*` / `psmEnable*` / `psmDisable*` 等）は一切参照していないことを、ビルド成果物（ELF および各オブジェクト）の `nm -u` チェックで確認済み。なお同梱 Makefile の CFLAGS は `-Wall` のみで、`-Wextra` / `-Werror` は使っていない（以前の版の本項にあったコンパイルフラグの記述は実態に合わせて修正した）。

