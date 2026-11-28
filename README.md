# TriviaPOD_CLock
M5StackのTriviaPODで秒まで正確な時間を表示します.

# Device
M5Stack TriviaPOD
　https://docs.m5stack.com/en/core/TriviaPOD

これはM5StackのStopWatchの姉妹機です。
調べたところ、ほぼ同様の製品です。

Arduinoで開発してください。

# 表示
時：分：秒　で中央に表示してください。フォントはかわいいのが良いです。テーマを定義し、変更できるように出来たら良いです。テーマはdefineで定義できるようにしてください。
次までの更新をディスプレイの端の円周に線で描いてください。前回成功しているときは青、失敗しているときは赤色にしてください。

# 時刻取得の方法
1時間ごとにNTPで取得してください。使うNTPは ntp.nict.jp　です。一応defineで定義し、変更可能として下さ。
毎時50分に取得するようにしてください。ただしこれもdefineで定義し，変更可能としてください。

# 開発環境

このプロジェクトはArduinoフレームワークで実装しています。
`TriviaPOD_CLock.ino`をArduino IDEで開くか、PlatformIOでビルドできます。

## PlatformIO

```bash
pio run
pio run -t upload
```

PlatformIOはArduinoフレームワークで `src/main.cpp` をビルドします。

## 設定

ビルドする前に `include/config_default.h` を `include/config.h` にコピーし、
コピー先の `WIFI_SSID` と `WIFI_PASSWORD` を使用するWi-Fiの情報に書き換えてください。
PowerShellでは次のコマンドでコピーできます。

```powershell
Copy-Item include\config_default.h include\config.h
```

既に `include/config.h` がある場合、上記のコマンドはその内容を上書きします。
このファイルは認証情報を含むためGit管理対象外です。サンプルには認証情報を書かないでください。

`include/config.h`で以下をdefineできます。

* `WIFI_SSID`
* `WIFI_PASSWORD`
* `NTP_SERVER`（既定値: `ntp.nict.jp`）
* `NTP_SYNC_MINUTE`（既定値: `50`）
* `NTP_COMPENSATE_ROUNDTRIP`（既定値: `1`、往復遅延を補正。`0` で従来のSNTP方式）
* `TIMEZONE`（既定値: `JST-9`）
* `THEME`（`THEME_DARK` または `THEME_LIGHT`）
* `CLOCK_BRIGHTNESS`（起動時の明るさ。既定値: `128`）
* `CLOCK_BRIGHTNESS_STEP`（既定値: `32`）
* `CLOCK_CPU_FREQUENCY_MHZ`（既定値: `80`）
* `CLOCK_BUTTON_CHECK_INTERVAL_MS`（ボタン確認間隔。既定値: `50`）
* `CLOCK_LIGHT_SLEEP`（Wi-Fi停止中の待ち時間にライトスリープ。既定値: `1`）

`CLOCK_LIGHT_SLEEP` が有効な場合、時計表示中でWi-Fiが停止している間は
USBシリアル接続が切れることがあります。シリアルログを確認するときは `0` にしてください。

表示は中央の時刻と、ディスプレイ端の円周進捗です。
円周は前回の更新から次の更新までの経過を示します。省電力のため、
直近の取得に成功している間の青い円周は既定で非表示です
（`CLOCK_SHOW_SUCCESS_RING` を `1` にすると表示）。取得失敗時は暗めの細い赤線
（`CLOCK_RING_FAILURE_WIDTH`、既定値: `2`px）で表示します。起動時には即時同期を試みます。

往復遅延の補正では、測定した往復時間からサーバーの処理時間を引き、
残りの半分を応答時刻に加えます。初回起動時に時計が未設定でも使用できます。
送受信の経路が非対称な場合やパケット処理時間などによる誤差は残ります。

画面状態は次のとおりです。

* 起動中: 「Starting...」→「WiFi Connecting...」→「WiFi Connected」→「NTP Connecting...」を表示
* Wi-Fi接続失敗: 赤い「Wi-Fi Failed」画面
* NTP取得失敗: 赤い「NTP Failed」画面
* 正常時: 大きい時：分：秒、上部のバッテリーアイコン（同期失敗時、または `CLOCK_SHOW_SUCCESS_RING` 有効時に円周進捗バー）

「Starting...」を表示してから約100ms後にWi-Fi接続を開始します。
接続またはNTP取得に失敗した場合は失敗画面を表示し、
前回の試行開始から約30秒後に再試行します。Wi-Fiが先に復旧した場合は、
接続成功画面に進みます。SSIDが未設定の場合は設定が必要です。
画面はスプライトに描画してから表示するため、時計や円周のチラつきを抑えます。
時刻の変化は約10msごとに確認し、秒が変わったときだけ描画します。
円周やバッテリー表示に変化がなければ、時刻部分だけをディスプレイへ転送します。

省電力のため、初回同期の成功後はWi-Fiを停止し、毎時の同期予定時刻の
約30秒前に再接続します。同期後は成功・失敗にかかわらずWi-Fiを停止します。
接続できない場合は予定時刻から15秒後に同期失敗とし、次の定期同期で再試行します。
初回同期に失敗した場合は、従来どおり約30秒ごとに再試行します。
時計に使わない内蔵IMUも初期化しません。
初めて時計画面を表示した後、PM_Status_LEDを消灯します。
消灯操作に失敗した場合はシリアルログに出力し、次の時計描画時に再試行します。

左右のボタンで明るさを変更できます。
左ボタンで暗く、右ボタンで明るくします。
既存の `include/config.h` がある場合、起動時の明るさはその
`CLOCK_BRIGHTNESS` の値で設定してください。