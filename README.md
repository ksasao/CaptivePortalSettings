# CaptivePortalSettings

English | [日本語](README.ja.md)

A library for changing the settings of an ESP32 or M5Stack from a smartphone. You can change the device settings easily, without downloading an app or anything else to the phone.

Hold a button, join the device's Wi-Fi network with your phone, and the settings page opens by itself. It uses the same mechanism (a captive portal) as the login page that opens when you join the free Wi-Fi of a hotel or train station. Press **Save**, and the device restarts with the new values.

```cpp
#include <CaptivePortalSettings.h>

CaptivePortalSettings portal;

void setup() {
  Serial.begin(115200);
  portal.setAccessPoint("my-device-setup");   // SSID shown on the phone (default: esp32-setup-XXXXXX)
  portal.addText("message", "Message", "Hello, world!");
  portal.setButton(0);          // long-press the BOOT button to open the settings page
  portal.begin();
}

void loop() {
  portal.loop();
  if (portal.isSettingsMode()) return;

  Serial.println(portal.getString("message"));
  delay(3000);
}
```

## Features

- **No extra app needed.** Works with the standard "sign in to network" screen of iPhone, Android, Windows and macOS.
- **Settings other than Wi-Fi, too.** Text, password, number, checkbox and drop-down fields are available. Values are saved to flash (NVS / `Preferences`) and survive power-off.
- **No Wi-Fi in normal mode.** The access point runs only in settings mode. The device enters settings mode when it restarts.
- **The connection stays up, even on iPhone.** The library uses an asynchronous web server, so the phone does not jump back to another Wi-Fi network on its own.
- **Safe by default.** Settings mode ends by itself after 10 minutes without access. You can also set a password for the access point (WPA2) in one line.

## How it works

```
 Normal mode                         Settings mode
 (your sketch runs)                  (Wi-Fi access point + settings page)

 long-press the button  ──restart──▶  phone joins "esp32-setup-XXXXXX"
 or rebootIntoSettingsMode()          settings page opens automatically
                                      │
               ◀──restart── Save / Exit / 10 min idle / long-press again
```

When a phone joins a Wi-Fi network, it loads a known URL (for example `http://captive.apple.com/hotspot-detect.html` or `http://connectivitycheck.gstatic.com/generate_204`) to check whether the Internet can be reached. In settings mode, the device does these three things:

1. Starts a Wi-Fi access point (SoftAP) at `192.168.4.1`.
2. Runs a DNS server that answers `192.168.4.1` **for every host name**.
3. Runs a web server that redirects **every request for an unknown URL** to the settings page.

The phone gets a redirect instead of the expected answer. It decides that the network needs a login, and opens the settings page in its login screen. Without this, many phones decide that "this Wi-Fi has no Internet" and switch to another network.

The two modes are switched by restarting. A flag is kept in RTC memory. Values in RTC memory survive `ESP.restart()`, but are lost when the power is turned off. So turning the power off and on always starts normal mode.

> [!NOTE]
> **Column: What is RTC memory?**
>
> RTC memory is a small memory (a few KB) built into the ESP32. It is in the low-power circuit (the RTC domain) that handles the clock and Deep Sleep, and it behaves differently from normal RAM.
>
> | Event | Normal RAM | RTC memory | NVS (flash) |
> | --- | --- | --- | --- |
> | `ESP.restart()` | Lost | **Kept** | Kept |
> | Wake-up from Deep Sleep | Lost | **Kept** | Kept |
> | Power cycle | Lost | Lost | Kept |
>
> Right after power-on, RTC memory contains random values.
>
> This library writes a "start in settings mode" flag to a variable marked `RTC_NOINIT_ATTR` (it is not set to 0 at startup), and then restarts. On startup, it reads the flag and clears it at once. To avoid mistaking the random values after power-on for the flag, it also checks that the reset reason is a software reset. Because nothing is written to flash (NVS), you do not need to worry about the number of write cycles, and turning the power off and on always returns to normal mode.
>
> For details, see the Espressif documentation: [ESP-IDF Programming Guide: Memory Types — RTC Slow Memory](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/memory-types.html#rtc-slow-memory)

### Why switch by restarting?

The library switches modes by restarting, instead of starting and stopping the access point while the sketch runs, for these reasons:

- **No Wi-Fi at all in normal mode.** Wi-Fi draws bursts of a few hundred mA when it transmits. If it is never started, it uses no battery and causes no supply voltage drops, and the memory of the Wi-Fi stack stays free.
- **A reliably clean state.** Stopping the access point, the DNS server and the web server at run time does not always give back all memory and tasks. A restart always starts from the initial state.
- **No conflicts over the radio.** In normal mode you can use the radio for a router connection, ESP-NOW, BLE and so on, without conflicts with the access point of settings mode.
- **Simple to apply settings.** Reading the saved values in `setup()` applies every setting. There is no need to write code that swaps each value while the sketch runs.
- **Normal-mode work is not disturbed.** Starting Wi-Fi uses the CPU and power for a few hundred milliseconds. Sketches that measure or control things at a fixed interval do not have to deal with that.
- **A power cycle always recovers.** The flag in RTC memory is lost when the power is turned off, so turning the power off and on always starts normal mode.

## Installation

### Arduino IDE

1. Install the ESP32 board package (**Tools > Board > Boards Manager**, search for `esp32` by Espressif).
2. Install these two libraries from the Library Manager:
   - **ESP Async WebServer** by ESP32Async
   - **Async TCP** by ESP32Async
3. Install this library: **Sketch > Include Library > Add .ZIP Library...** and choose the ZIP of this repository, or copy this folder into your `Arduino/libraries` folder.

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

## Examples

| Example | What it shows |
|---|---|
| [Minimal](examples/Minimal/Minimal.ino) | The smallest sketch, with only one setting field |
| [CustomFields](examples/CustomFields/CustomFields.ino) | Every field type, headings, connecting to a Wi-Fi router in normal mode, an access point password, changing the page text, `onSave()`, entering settings mode automatically on the first start, and more |
| [M5Stack](examples/M5Stack/M5Stack.ino) | Shows a Wi-Fi QR code on the M5Stack screen. Just scan it with the phone camera to join. Button A is read with M5Unified |

### Trying it

1. Upload an example and open the Serial Monitor at 115200 bps.
2. Hold the button for 1.5 seconds and **release** it. The board restarts in settings mode and prints:
   ```
   [portal] settings mode: access point started (open, no password)
   [portal]   SSID     : esp32-setup-A1B2C3
   [portal]   URL      : http://192.168.4.1/
   [portal]   QR code  : WIFI:T:nopass;S:esp32-setup-A1B2C3;;
   ```
3. Join `esp32-setup-XXXXXX` from your phone. The settings page opens.
4. Change the values and press **Save**.

## Usage

### 1. Describe the fields

Call these in `setup()`, before `begin()`. The fields are shown in this order.

```cpp
portal.addHeading("Wi-Fi");                                   // a heading
portal.addText("ssid", "Network name", "", 32);               // key, label, default, max length
portal.addPassword("pass", "Password", 63);                   // empty input keeps the saved value
portal.addNumber("interval", "Interval [s]", 10, 1, 3600);    // key, label, default, min, max
portal.addCheckbox("debug", "Debug output", false);
portal.addSelect("led", "LED", "off:Off|slow:Slow|fast:Fast", "slow");  // "value:Label|..."
```

A **key** is used both as the name for reading the value and as the NVS key. It must be 1 to 15 characters long and unique. Labels and button texts are UTF-8, so you can use Japanese and other languages too.

### 2. Start

```cpp
bool settingsMode = portal.begin();   // loads the saved values, starts the portal in settings mode
```

### 3. Call `loop()` and read the values

```cpp
void loop() {
  portal.loop();                         // always, in both modes
  if (portal.isSettingsMode()) return;   // skip your normal work while the page is open

  long interval = portal.getInt("interval");
  bool debug    = portal.getBool("debug");
  String led    = portal.getString("led");
  ...
}
```

### Entering settings mode

- **Button:** `portal.setButton(pin)` makes a long press (1.5 s by default) followed by a release switch between the modes. The restart happens on release because an ESP32 that resets while GPIO 0 is held low starts in download mode.
- **From code:** `portal.rebootIntoSettingsMode()`. For example, when no Wi-Fi network is configured yet:
  ```cpp
  if (!portal.isSettingsMode() && portal.getString("ssid").length() == 0) {
    portal.rebootIntoSettingsMode();
  }
  ```
- **Other buttons and so on** (M5Stack Core2 touch buttons, a sensor, a serial command, etc.): read them yourself and call `rebootIntoSettingsMode()` / `rebootIntoNormalMode()`. See the M5Stack example.

| Board | BOOT / main button pin |
|---|---|
| ESP32 DevKit | 0 |
| ESP32-C3 / ESP32-C6 DevKit | 9 |
| ESP32-S3 DevKit | 0 |
| M5Stack Basic / Gray / Fire (button A) | 39 |
| M5Stack Core2 / CoreS3 | touch button: use M5Unified |

### Custom CSS

Change the look of the page with `setCustomCss()`. Your CSS comes after the built-in style, so you only need to write the rules you want to change:

```cpp
portal.setCustomCss(
    "body{background:#f4f7fb}"
    "h1{color:#0a5bd8}"
    "button#save{background:#0a5bd8;color:#fff;border:0;border-radius:8px}");
```

To start from nothing, pass `true` as the second argument: `portal.setCustomCss(myCss, true);`

| Selector | Element |
|---|---|
| `h1` | The page title |
| `h2` | A heading added with `addHeading()` |
| `label`, `#f-<key>` | One field (label and input). For example `#f-ssid` for the field with key `ssid`. |
| `label.cb` | A checkbox field |
| `input`, `select` | The inputs |
| `button#save`, `button#exit` | The Save and Exit buttons |
| `p.msg` | The text of the page shown after Save / Exit |

The page is served by the device itself and the phone has no Internet while connected, so keep the CSS inline: external fonts or stylesheets cannot be loaded.

## API reference

### Configuration (before `begin()`)

| Method | Description |
|---|---|
| `CaptivePortalSettings(const char* ns = "portal")` | `ns` is the NVS namespace that stores the values (max 15 characters). |
| `setAccessPoint(ssid, password = nullptr, channel = 1, maxClients = 4)` | Access point of settings mode. Default SSID: `esp32-setup-XXXXXX`. The password is used only if it has 8 or more characters (WPA2); otherwise the network is open. |
| `setIdleTimeout(ms)` | Return to normal mode after `ms` with no request from a browser. `0` = never. Default: 10 minutes. |
| `setButton(pin, longPressMs = 1500, activeLow = true)` | Long-press and release to switch modes. |
| `setPageTitle(title)` | Title of the page. Default: `Settings`. |
| `setLabels(save, exit, savedMessage, exitMessage)` | Text of the buttons and of the page shown after them. Pass `nullptr` to keep a default. |
| `setCustomCss(css, replaceDefault = false)` | Your own CSS. Added after the built-in style; with `replaceDefault = true` the built-in style is removed. See [Custom CSS](#custom-css). |
| `setCustomHead(html)` | Extra HTML inside `<head>`, for example a `<meta>` or `<link>` tag. |
| `setVerbose(bool)` | Log to `Serial`. Default: `true`. |
| `onSave(callback)` | Called from `loop()` after Save, just before the restart. |

### Fields (before `begin()`)

| Method | Stored value |
|---|---|
| `addHeading(text)` | (none) |
| `addText(key, label, defaultValue = "", maxLength = 64)` | the text, trimmed |
| `addPassword(key, label, maxLength = 64)` | the text. The saved value is never sent to the browser; an empty input keeps it. |
| `addNumber(key, label, default, min, max)` | the number, clamped to min..max |
| `addCheckbox(key, label, default = false)` | `"1"` or `"0"` |
| `addSelect(key, label, options, default)` | the value of the selected option. `options` = `"a|b|c"` or `"a:Label A|b:Label B"` |

### Running

| Method | Description |
|---|---|
| `bool begin()` | Loads the values, decides the mode, starts the portal in settings mode. Returns `true` in settings mode. |
| `void loop()` | Call every time from `loop()`. Handles DNS, the button, the restart after Save, and the idle timeout. |
| `bool isSettingsMode()` | `true` in settings mode. |
| `rebootIntoSettingsMode()` / `rebootIntoNormalMode()` | Restart into that mode. Do not return. |

### Values

| Method | Description |
|---|---|
| `String getString(key)` | The value as text. |
| `long getInt(key)` | The value as a number. |
| `bool getBool(key)` | `true` for a checked checkbox. |
| `bool setValue(key, value)` | Change a value from the sketch and save it. |
| `void resetToDefaults()` | Erase the saved values and return to the defaults. |

### Extras

| Method | Description |
|---|---|
| `AsyncWebServer& server()` | The web server. Add your own pages with `server().on(...)` before `begin()`. |
| `String apSsid()` | The SSID of the access point. |
| `String portalUrl()` | `http://192.168.4.1/` (in settings mode). |
| `String wifiQrString()` | Text for a QR code that joins the access point (e.g. `WIFI:T:nopass;S:esp32-setup-A1B2C3;;`). Handy to print on a label. |

## Notes on differences between phones, PCs and other client devices

Captive portals behave differently on each OS.

**All devices**

- ESP32 supports **2.4 GHz only** (except a few chips such as ESP32-C5). If you let users enter a Wi-Fi router in the settings, it must be a 2.4 GHz network.
- Open the page with **`http://`**. HTTPS pages cannot be redirected because of certificate checks. If the login screen does not appear, type `http://192.168.4.1/` explicitly; some browsers try HTTPS when you type only `192.168.4.1`.
- While the phone is connected to the device, it has **no Internet** through Wi-Fi.

**iPhone / iPad / Mac**

- The page opens in a small dedicated browser (Captive Network Assistant), not in Safari. It **cannot download files**.
- iOS **remembers** its judgment of a network. When you change how the device answers and test again, first choose **Forget This Network** in the iPhone's Wi-Fi settings.
- A synchronous web server (the standard `WebServer`) cannot handle the several connections an iPhone opens right after joining, so the iPhone switches to another network. This is why the library uses ESPAsyncWebServer.
- Do not answer the iPhone's check with `Success` from the start: iOS checks again with another host, sees the portal, and drops the connection.
- The login screen may not open by itself, depending on the state of the iPhone and the iOS version. In that case, open ⓘ for this network in the Wi-Fi settings and check that "Auto-Login" is on. Even if it does not open, you can open `http://192.168.4.1/` in Safari to change the settings.

**Android**

- A notification such as "Sign in to network" appears; tap it to open the page (some phones open it automatically). The page is shown in a WebView.
- Chrome may try to open `http://192.168.4.1/` over **mobile data** instead of Wi-Fi. Turn mobile data off for a moment if the page does not load.
- Features such as "Switch to mobile data" or Samsung's "Smart network switch" can move the phone to another network. Turn them off while configuring.
- If asked "This network has no Internet access. Stay connected?", choose **Yes**.

**Windows**

- The default browser opens the login page after the `msftconnecttest.com` check. If it does not, open `http://192.168.4.1/` manually. If you use a VPN, you may not be able to reach the page.
- If the PC is also connected to another network (for example wired LAN), "Open browser and connect" may open MSN or another page. The page Windows opens (`www.msftconnecttest.com/redirect`) reaches the Internet through the other connection instead of the device. The same can happen when "Secure DNS" is on in Edge. In that case, open `http://192.168.4.1/` directly.

## Security

- **Without an access point password, anyone nearby can join** while settings mode is on, and the form (including any router password) is sent unencrypted. To reduce the risk, set a password with `setAccessPoint(ssid, "8+ characters")`, keep the timeout short, or enter settings mode only when needed.
- Values, including passwords, are stored in NVS **as plain text**. Consider [NVS encryption](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/storage/nvs_encryption.html) for sensitive data.

## Thread safety

ESPAsyncWebServer runs its handlers in a separate FreeRTOS task. The library protects the stored values with a mutex, and the `onSave()` callback and the restart run in your `loop()` task. Handlers you add with `server()` run in the web server task.

## Requirements

- ESP32 family (ESP32, ESP32-S2, ESP32-S3, ESP32-C3, ESP32-C6, ...) with the Arduino core (2.x or 3.x)
- [ESP Async WebServer](https://github.com/ESP32Async/ESPAsyncWebServer) and [Async TCP](https://github.com/ESP32Async/AsyncTCP) by ESP32Async

### Flash size

A sketch that uses Wi-Fi is large: the examples use about 950 KB on ESP32 (core 3.3.12), most of it the Wi-Fi and TCP/IP stack. That is about 72% of the 1.25 MB app area of the default partition scheme. If you need more room, choose a larger app partition in **Tools > Partition Scheme**, for example **Minimal SPIFFS (1.9MB APP with OTA)** (about 48%) or **Huge APP (3MB No OTA)** (about 30%).

## Background

This library was extracted from the settings mode of [pressure-monitor](https://github.com/ksasao/pressure-monitor), a barometric pressure sensor that shows tiny air pressure changes with LEDs. The original firmware has been tested with ESP32-C3, Arduino ESP32 core 3.3.8, ESPAsyncWebServer 3.6.0 and AsyncTCP 3.3.2.

## License

Copyright 2026 ksasao

Licensed under the [Apache License, Version 2.0](LICENSE).
