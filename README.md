# ToriviaPOD_CLock
M5StackのToriviaPODで秒まで正確な時間を表示します.

# Device
M5Stack ToriviaPOD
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
`ToriviaPOD_CLock.ino`をArduino IDEで開くか、PlatformIOでビルドできます。

## PlatformIO

```bash
pio run
pio run -t upload
```

PlatformIOはArduinoフレームワークで `ToriviaPOD_CLock.ino` をビルドします。

## 設定

`include/config.h`で以下をdefineできます。

* `WIFI_SSID`
* `WIFI_PASSWORD`
* `NTP_SERVER`（既定値: `ntp.nict.jp`）
* `NTP_SYNC_MINUTE`（既定値: `50`）
* `TIMEZONE`（既定値: `JST-9`）
* `THEME`（`THEME_DARK` または `THEME_LIGHT`）

表示は中央の時刻と、ディスプレイ端の円周進捗です。
円周は前回の更新から次の更新までの経過を示し、青は直近の取得成功、
赤は取得失敗です。起動時には即時同期を試みます。