# CaptivePortalSettings

[English](README.md) | 日本語

ESP32 や M5Stack の設定を、スマホから書き換えるためのライブラリです。スマホにアプリ等をダウンロードすることなく簡単にデバイスの変更が可能となります。

ボタンを長押しして、スマホでデバイスの Wi-Fi に接続すると、設定ページが自動で開きます。ホテルや駅の無料 Wi-Fi に接続したときに開くログイン画面と同じしくみ（キャプティブポータル, キャプティブWi-Fiなど）です。**Save** を押すと、デバイスは新しい値で再起動します。

```cpp
#include <CaptivePortalSettings.h>

CaptivePortalSettings portal;

void setup() {
  Serial.begin(115200);
  portal.addText("message", "Message", "Hello, world!");
  portal.setButton(0);          // 長押しで設定ページを開くGPIOピン番号を指定
  portal.setAccessPoint("my-device-setup");   // スマホに表示される SSID（省略時は esp32-setup-XXXXXX）
  portal.begin();
}

void loop() {
  portal.loop();
  if (portal.isSettingsMode()) return;

  Serial.println(portal.getString("message"));
  delay(3000);
}
```

## 特徴

- **追加のアプリが不要** 
  - iPhone、Android、Windows、macOS で標準で利用できる「ネットワークにログイン」の画面で動きます。
- **Wi-Fi 以外の設定も変更可能**
  - テキスト、パスワード、数値、チェックボックス、選択肢の項目を使えます。値はフラッシュ（NVS / `Preferences`）に保存され、電源を切っても残ります。
- **通常モードでは Wi-Fi を使わない**
  - アクセスポイントは設定モードのときのみ動作します。設定モードへは再起動のタイミングで移行します。
- **iPhone でも接続が切れない**
  -  非同期の Web サーバを使っているので、スマホが別の Wi-Fi へ勝手に戻ってしまうことがありません。
- **安全な初期設定**
  - 設定モードは、アクセスがないまま 10 分経過すると自動で終了します。アクセスポイントのパスワード（WPA2）も設定可能です。

## しくみ

```
 通常モード                           設定モード
 (スケッチが動く)                     (Wi-Fi アクセスポイント + 設定ページ)

 ボタンを長押し          ──再起動──▶  スマホが "esp32-setup-XXXXXX" に接続
 または rebootIntoSettingsMode()      設定ページが自動で開く
                                      │
               ◀──再起動── 保存 / 終了 / 10 分間アクセスなし / もう一度長押し
```

スマホは Wi-Fi に接続すると、決まった URL（`http://captive.apple.com/hotspot-detect.html` や `http://connectivitycheck.gstatic.com/generate_204` など）を読み込んで、インターネットにつながるかを確認します。設定モードのデバイスは、次の 3 つを行います。

1. Wi-Fi のアクセスポイント（SoftAP）を `192.168.4.1` で起動する
2. DNS サーバを動作させ、**どんな名前を聞かれても** `192.168.4.1` と答える
3. Web サーバを動作させ、**知らない URL へのアクセスは全て** 設定ページへ転送する

スマホは、期待した応答の代わりに転送を受け取るので、「ログインが必要なネットワーク」と判断して、ログイン画面で設定ページを開きます。このようにしないと、多くのスマホは「この Wi-Fi はインターネットにつながらない」と判断して、別のネットワークへ切り替えてしまいます。

2 つのモードは、再起動で切り替えます。目印は RTC メモリに置きます。RTC メモリの値は `ESP.restart()` では残りますが、電源を切ると消えます。そのため、電源を入れ直すと、必ず通常モードで起動します。

> [!NOTE]
> **RTC メモリとは**
>
> RTC メモリは、ESP32 に内蔵された小さなメモリです（数 KB）。時計や Deep Sleep を受け持つ低消費電力の回路（RTC ドメイン）にあり、通常の RAM とは扱いが異なります。
>
> | 操作 | 通常の RAM | RTC メモリ | NVS（フラッシュ） |
> | --- | --- | --- | --- |
> | `ESP.restart()` | 消える | **残る** | 残る |
> | Deep Sleep からの復帰 | 消える | **残る** | 残る |
> | 電源の入れ直し | 消える | 消える | 残る |
>
> 電源を入れた直後の RTC メモリには、でたらめな値が入っています。
>
> このライブラリでは、`RTC_NOINIT_ATTR` を付けた変数（起動時に 0 に初期化されない）に「設定モードで起動して」という目印を書いてから再起動します。起動したら目印を読んで、すぐに消します。電源投入直後のでたらめな値を目印と取り違えないよう、リセットの理由がソフトウェアのリセットであることも確認するようにしています。フラッシュ（NVS）に書かないので、書き込みの回数を気にする必要がなく、電源を入れ直せば必ず通常モードに戻ります。
>
> 詳しくは Espressif の解説（英語）を参照してください: [ESP-IDF Programming Guide: Memory Types — RTC Slow Memory](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/memory-types.html#rtc-slow-memory)

### なぜ再起動で切り替えるのか

実行中にアクセスポイントを起動・停止するのではなく、再起動で切り替えているのには、次のような理由があります。

- **通常モードで Wi-Fi を一切使わずに済む**
  - Wi-Fi は、送信のたびに瞬間的に数百 mA の電流を使います。起動しなければ、電池の消費も、電源電圧の落ち込みもありません。Wi-Fi のスタックが使うメモリも空いたままです。
- **確実にきれいな状態に戻る**
  - アクセスポイント、DNS サーバ、Web サーバを実行中に止めても、メモリやタスクが完全には元に戻らないことがあります。再起動なら、毎回、初期状態から始められます。
- **無線をほかの用途と取り合わない**
  - 通常モードで、ルーターへの接続、ESP-NOW、BLE などに無線を使っても、設定モードのアクセスポイントとぶつかりません。
- **設定の反映が簡単**
  - 保存した値を `setup()` で読み込むだけで、全ての設定が反映されます。動作中に値を差し替える処理を、項目ごとに書かなくて済みます。
- **通常モードの処理を乱さない**
  - Wi-Fi の起動には、数百 ms 程度、CPU と電源を使います。一定の間隔で計測や制御をしているときも、その影響を考えなくて済みます。
- **困ったときは電源を入れ直せばよい**
  - RTC メモリの目印は電源を切ると消えるので、電源を入れ直せば、必ず通常モードで起動します。

## インストール

### Arduino IDE

1. ESP32 のボードパッケージを追加します（**ツール > ボード > ボードマネージャ** で `esp32`（Espressif 製）を検索）。
2. ライブラリマネージャから、次の 2 つを追加します。
   - **ESP Async WebServer**（ESP32Async 製）
   - **Async TCP**（ESP32Async 製）
3. このライブラリを追加します。**スケッチ > ライブラリをインクルード > .ZIP 形式のライブラリをインストール** で、このリポジトリの ZIP を選ぶか、このフォルダを `Arduino/libraries` フォルダにコピーしてください。

### PlatformIO

```ini
[env:esp32dev]
platform = espressif32
board = esp32dev
framework = arduino
lib_deps =
    ESP32Async/ESPAsyncWebServer
    ESP32Async/AsyncTCP
    https://github.com/ksasao/CaptivePortalSettings.git
```

## サンプル

| サンプル | 内容 |
|---|---|
| [Minimal](examples/Minimal/Minimal.ino) | 設定項目が 1 つのみの、一番小さなスケッチ |
| [CustomFields](examples/CustomFields/CustomFields.ino) | 全ての種類の項目、見出し、通常モードでのルーターへの接続、アクセスポイントのパスワード、ページの文言の変更、`onSave()`、初回起動時に自動で設定モードに入る、など |
| [M5Stack](examples/M5Stack/M5Stack.ino) | M5Stack の画面に Wi-Fi の QR コードを表示します。スマホのカメラで読むだけで接続できます。ボタン A は M5Unified で読みます |

### 試し方

1. サンプルを書き込んで、シリアルモニタを 115200bps で開きます。
2. ボタンを 1.5 秒以上押して、**離します**。再起動して設定モードに入り、次のように表示されます。
   ```
   [portal] settings mode: access point started (open, no password)
   [portal]   SSID     : esp32-setup-A1B2C3
   [portal]   URL      : http://192.168.4.1/
   [portal]   QR code  : WIFI:T:nopass;S:esp32-setup-A1B2C3;;
   ```
3. スマホで `esp32-setup-XXXXXX` に接続します。設定ページが開きます。
4. 値を変えて **Save** を押します。

## 使い方

### 1. 項目を決める

`setup()` の中で、`begin()` より前に呼びます。項目は、記述した順に表示されます。

```cpp
portal.addHeading("Wi-Fi");                                   // 見出し
portal.addText("ssid", "Network name", "", 32);               // キー、表示名、初期値、最大の長さ
portal.addPassword("pass", "Password", 63);                   // 空欄のまま保存すると、今の値を残す
portal.addNumber("interval", "Interval [s]", 10, 1, 3600);    // キー、表示名、初期値、最小、最大
portal.addCheckbox("debug", "Debug output", false);
portal.addSelect("led", "LED", "off:Off|slow:Slow|fast:Fast", "slow");  // "値:表示名|..."
```

**キー** は、値を読むときの名前と、NVS のキーを兼ねます。1〜15 文字で、重ならないようにしてください。表示名やボタンの文言は UTF-8 なので、日本語も使えます。

### 2. 開始する

```cpp
bool settingsMode = portal.begin();   // 保存した値を読み込み、設定モードならポータルを起動する
```

### 3. `loop()` を呼んで、値を読む

```cpp
void loop() {
  portal.loop();                         // どちらのモードでも、毎回呼ぶ
  if (portal.isSettingsMode()) return;   // ページを開いている間は、ふだんの処理をしない

  long interval = portal.getInt("interval");
  bool debug    = portal.getBool("debug");
  String led    = portal.getString("led");
  ...
}
```

### 設定モードに入る方法

- **ボタン:** `portal.setButton(pin)` を呼ぶと、長押し（初期値 1.5 秒）して離したときに、モードが切り替わります。離したときに再起動するのは、ESP32 は GPIO 0 を押したままリセットすると、書き込みモード（ダウンロードモード）で起動してしまうためです。
- **コードから:** `portal.rebootIntoSettingsMode()` を呼びます。たとえば、接続する Wi-Fi がまだ設定されていないとき:
  ```cpp
  if (!portal.isSettingsMode() && portal.getString("ssid").length() == 0) {
    portal.rebootIntoSettingsMode();
  }
  ```
- **ほかのボタンなど**（M5Stack Core2 のタッチボタン、センサ、シリアルのコマンドなど）: 自分で読んで、`rebootIntoSettingsMode()` / `rebootIntoNormalMode()` を呼んでください。M5Stack のサンプルを参考にしてください。

| ボード | BOOT ボタン / メインのボタンのピン |
|---|---|
| ESP32 DevKit | 0 |
| ESP32-C3 / ESP32-C6 DevKit | 9 |
| ESP32-S3 DevKit | 0 |
| M5Stack Basic / Gray / Fire（ボタン A） | 39 |
| M5Stack Core2 / CoreS3 | タッチボタン: M5Unified で読む |

### CSS のカスタマイズ

`setCustomCss()` で、ページの見た目を変えられます。指定した CSS は組み込みのスタイルのあとに置かれるので、変えたいところだけを書けば済みます。

```cpp
portal.setCustomCss(
    "body{background:#f4f7fb}"
    "h1{color:#0a5bd8}"
    "button#save{background:#0a5bd8;color:#fff;border:0;border-radius:8px}");
```

一から作りたいときは、2 番目の引数を `true` にします: `portal.setCustomCss(myCss, true);`

| セレクタ | 対象 |
|---|---|
| `h1` | ページのタイトル |
| `h2` | `addHeading()` で追加した見出し |
| `label`, `#f-<キー>` | 項目 1 つ（表示名と入力欄）。たとえば、キーが `ssid` の項目は `#f-ssid` |
| `label.cb` | チェックボックスの項目 |
| `input`, `select` | 入力欄 |
| `button#save`, `button#exit` | 保存と終了のボタン |
| `p.msg` | 保存・終了のあとに表示するページの文 |

ページはデバイスから送られ、接続中のスマホはインターネットにつながらないので、CSS はスケッチの中に書いてください。外部のフォントやスタイルシートは読み込めません。

## API

### 設定（`begin()` より前に呼ぶ）

| メソッド | 説明 |
|---|---|
| `CaptivePortalSettings(const char* ns = "portal")` | `ns` は、値を保存する NVS の名前空間（15 文字まで） |
| `setAccessPoint(ssid, password = nullptr, channel = 1, maxClients = 4)` | 設定モードのアクセスポイント。SSID の初期値は `esp32-setup-XXXXXX`。パスワードは 8 文字以上のときだけ使われ（WPA2）、それ以外はパスワードなしになる |
| `setIdleTimeout(ms)` | ブラウザからのアクセスがないまま `ms` たつと、通常モードに戻る。`0` なら戻らない。初期値は 10 分 |
| `setButton(pin, longPressMs = 1500, activeLow = true)` | 長押しして離すと、モードを切り替える |
| `setPageTitle(title)` | ページのタイトル。初期値は `Settings` |
| `setLabels(save, exit, savedMessage, exitMessage)` | ボタンの文言と、押したあとに表示する文。`nullptr` なら初期値のまま |
| `setCustomCss(css, replaceDefault = false)` | 独自の CSS。組み込みのスタイルのあとに追加される。`replaceDefault = true` なら、組み込みのスタイルを使わない。[CSS のカスタマイズ](#css-のカスタマイズ) を参照 |
| `setCustomHead(html)` | `<head>` に追加する HTML（`<meta>` や `<link>` など） |
| `setVerbose(bool)` | `Serial` へのログ。初期値は `true` |
| `onSave(callback)` | 保存したあと、再起動の直前に `loop()` の中から呼ばれる |

### 項目（`begin()` より前に呼ぶ）

| メソッド | 保存される値 |
|---|---|
| `addHeading(text)` | （なし） |
| `addText(key, label, defaultValue = "", maxLength = 64)` | 前後の空白を除いたテキスト |
| `addPassword(key, label, maxLength = 64)` | テキスト。保存した値はブラウザに送られず、空欄なら今の値を残す |
| `addNumber(key, label, default, min, max)` | min〜max に収めた数値 |
| `addCheckbox(key, label, default = false)` | `"1"` または `"0"` |
| `addSelect(key, label, options, default)` | 選ばれた選択肢の値。`options` は `"a|b|c"` または `"a:表示名A|b:表示名B"` |

### 実行

| メソッド | 説明 |
|---|---|
| `bool begin()` | 値を読み込み、モードを決め、設定モードならポータルを起動する。設定モードなら `true` を返す |
| `void loop()` | `loop()` から毎回呼ぶ。DNS、ボタン、保存後の再起動、タイムアウトを処理する |
| `bool isSettingsMode()` | 設定モードなら `true` |
| `rebootIntoSettingsMode()` / `rebootIntoNormalMode()` | そのモードで再起動する。戻ってこない |

### 値

| メソッド | 説明 |
|---|---|
| `String getString(key)` | 値をテキストで返す |
| `long getInt(key)` | 値を数値で返す |
| `bool getBool(key)` | チェックボックスがオンなら `true` |
| `bool setValue(key, value)` | スケッチから値を変えて、保存する |
| `void resetToDefaults()` | 保存した値を消して、初期値に戻す |

### その他

| メソッド | 説明 |
|---|---|
| `AsyncWebServer& server()` | Web サーバ。`begin()` より前に `server().on(...)` で、独自のページを追加できる |
| `String apSsid()` | アクセスポイントの SSID |
| `String portalUrl()` | `http://192.168.4.1/`（設定モードのとき） |
| `String wifiQrString()` | アクセスポイントに接続するための QR コードの文字列（例: `WIFI:T:nopass;S:esp32-setup-A1B2C3;;`）。ラベルに印刷しておくと便利 |

## スマホや PC など接続元デバイスの違いの注意点

キャプティブポータルは、OS ごとに挙動が異なります。

**共通**

- ESP32 は **2.4GHz のみ** です（ESP32-C5 などの一部を除く）。接続するルーターを設定させる場合は、2.4GHz のネットワークを指定してください。
- ページは **`http://`** で開いてください。HTTPS のページは証明書の確認があるため、転送できません。ログイン画面が開かないときは、`http://192.168.4.1/` と明示して入力してください。`192.168.4.1` とだけ入力すると、HTTPS で開こうとするブラウザがあります。
- デバイスに接続している間、スマホは Wi-Fi 経由では **インターネットにつながりません**。

**iPhone / iPad / Mac**

- ページは Safari ではなく、専用の小さなブラウザ（Captive Network Assistant）で開きます。**ファイルのダウンロードはできません**。
- iOS は、ネットワークの判定を **覚えています**。デバイスの応答を変えて試し直すときは、iPhone の Wi-Fi 設定で、先に **このネットワーク設定を削除** してください。
- 同期の Web サーバ（標準の `WebServer`）では、iPhone が接続直後に開く複数の接続を処理することができず、iPhone が別のネットワークへ切り替えてしまいます。このライブラリが ESPAsyncWebServer を利用しているのは、このためです。
- iPhone の確認に、最初から `Success` と答えないでください。iOS は別のホストでもう一度確認し、ポータルを見つけると、接続をやめてしまいます。
- ログイン画面が自動で開かないことがあります（iPhone の状態や iOS のバージョンによります）。その場合は、Wi-Fi 設定でこのネットワークの ⓘ を開き、「自動ログイン」がオンになっているか確認してください。開かなくても、Safari で `http://192.168.4.1/` を開けば設定できます。

**Android**

- 「ネットワークにログイン」のような通知が出るので、タップしてページを開きます（自動で開く機種もあります）。ページは WebView で表示されます。
- Chrome で `http://192.168.4.1/` を開くと、Wi-Fi ではなく **モバイルデータ通信** で開こうとすることがあります。ページが開かない場合は、モバイルデータ通信を一時的にオフにしてください。
- 「モバイルデータへの自動切り替え」や、Samsung の「スマートネットワークスイッチ」などの機能が、別のネットワークへ切り替えてしまうことがあります。設定中は、オフにしてください。
- 「このネットワークはインターネットにアクセスできません。接続を維持しますか？」と聞かれたら、**はい** を選んでください。

**Windows**

- `msftconnecttest.com` の確認のあと、既定のブラウザでログインページが開きます。開かない場合は、`http://192.168.4.1/` を手で開いてください。VPN を使用している場合、アクセスできないことがあります。
- PC が有線 LAN などでほかのネットワークにもつながっていると、「ブラウザーを開いて接続」で MSN などのページが開くことがあります。Windows が開くページ（`www.msftconnecttest.com/redirect`）へのアクセスが、デバイスではなく、ほかの経路でインターネットに届いてしまうためです。Edge の「セキュア DNS」が有効な場合も同じです。この場合は、`http://192.168.4.1/` を直接開いてください。

## セキュリティ

- **アクセスポイントにパスワードを付けていない場合、設定モードの間は近くにいる誰でも接続できます。** また、フォームの内容（ルーターのパスワードを含む）は暗号化されずに送られます。`setAccessPoint(ssid, "8 文字以上")` でパスワードを付ける、タイムアウトを短くする、必要なときだけ設定モードに入る、などで対策してください。
- パスワードを含む値は、NVS に **平文で** 保存されます。大事な情報を扱う場合は、[NVS の暗号化](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/storage/nvs_encryption.html) を検討してください。

## スレッドセーフ

ESPAsyncWebServer のハンドラは、`loop()` とは別の FreeRTOS のタスクで動きます。このライブラリは、保存する値を mutex で守っていて、`onSave()` のコールバックと再起動は、`loop()` のタスクで実行します。`server()` で追加したハンドラは、Web サーバのタスクで動きます。

## 動作環境

- ESP32 シリーズ（ESP32、ESP32-S2、ESP32-S3、ESP32-C3、ESP32-C6 など）と Arduino core（2.x または 3.x）
- [ESP Async WebServer](https://github.com/ESP32Async/ESPAsyncWebServer) と [Async TCP](https://github.com/ESP32Async/AsyncTCP)（ESP32Async 製）

### フラッシュの使用量

Wi-Fi を使うスケッチは大きくなります。サンプルは ESP32（core 3.3.12）で約 950KB を使い、そのほとんどは Wi-Fi と TCP/IP のスタックです。既定のパーティション（アプリ領域 1.25MB）の約 72% にあたります。足りないときは、**ツール > Partition Scheme** でアプリ領域の大きいもの、たとえば **Minimal SPIFFS (1.9MB APP with OTA)**（約 48%）や **Huge APP (3MB No OTA)**（約 30%）を選んでください。

## 経緯

このライブラリは、小さな気圧の変化を LED で表示する気圧センサ [pressure-monitor](https://github.com/ksasao/pressure-monitor) の設定モードを、取り出したものです。元のファームウェアは、ESP32-C3、Arduino ESP32 core 3.3.8、ESPAsyncWebServer 3.6.0、AsyncTCP 3.3.2 で動作を確認しています。

## ライセンス

Copyright 2026 ksasao

[Apache License, Version 2.0](LICENSE) で公開しています。
