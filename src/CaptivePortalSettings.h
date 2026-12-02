/*
 * Copyright 2026 ksasao
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * CaptivePortalSettings
 *
 * Edit the settings of an ESP32 / M5Stack device from a smartphone, with no app.
 *
 * The device has two modes, and switches between them by restarting:
 *
 *   Normal mode   : Your sketch runs with the saved settings. Wi-Fi is NOT started
 *                   by this library, so it costs no power and no memory.
 *   Settings mode : The device starts a Wi-Fi access point. When a phone joins it,
 *                   the phone's "sign in to network" screen opens the settings page
 *                   automatically (captive portal). After "Save", the device restarts
 *                   into normal mode. It also goes back after an idle timeout.
 *
 * How the captive portal works:
 *   - A DNS server answers every name with the device's own IP (192.168.4.1).
 *   - The web server redirects every unknown URL (the phone's connectivity checks,
 *     such as /generate_204 or /hotspot-detect.html) to the settings page.
 *   - The phone sees that it cannot reach the Internet normally, decides that the
 *     network needs a login, and opens the page. It also keeps the connection
 *     instead of switching to another Wi-Fi.
 *   - The web server is asynchronous (ESPAsyncWebServer). iPhones open several
 *     connections at once right after joining, and a synchronous server answers
 *     too slowly, so the iPhone gives up and switches to another network.
 *
 * The mode flag that survives the restart is kept in RTC memory. It is kept over a
 * software reset (ESP.restart()) but not over a power cycle, so a power cycle always
 * starts in normal mode.
 */
#pragma once

#include <Arduino.h>
#include <functional>
#include <vector>

#include <DNSServer.h>
#include <ESPAsyncWebServer.h>

class CaptivePortalSettings {
public:
    // prefsNamespace: the name of the NVS (Preferences) namespace that holds the
    // values. At most 15 characters. Use different names for different libraries.
    explicit CaptivePortalSettings(const char *prefsNamespace = "portal");

    // ------------------------------------------------------------ configuration
    // Call these before begin().

    // The access point of settings mode. With no ssid, "esp32-setup-XXXXXX" is used
    // (XXXXXX = the end of the MAC address). A password must be 8 characters or
    // longer to be used (WPA2). With no password, the network is open.
    void setAccessPoint(const char *ssid, const char *password = nullptr,
                        uint8_t channel = 1, uint8_t maxClients = 4);

    // Settings mode ends (restarts into normal mode) after this much time with no
    // request from a browser. 0 = never. Default: 10 minutes.
    void setIdleTimeout(uint32_t ms);

    // Optional button: hold it for longPressMs and RELEASE it to switch the mode
    // (normal -> settings, settings -> normal). The restart happens on release,
    // because an ESP32 that resets while GPIO0 (BOOT) is held enters download mode.
    //   ESP32 DevKit BOOT: 0, ESP32-C3 BOOT: 9, M5Stack Basic/Gray/Fire button A: 39
    void setButton(int8_t pin, uint32_t longPressMs = 1500, bool activeLow = true);

    // Text of the settings page.
    void setPageTitle(const char *title);
    void setLabels(const char *saveButton, const char *exitButton,
                   const char *savedMessage, const char *exitMessage);

    // Your own CSS for the settings page and the message pages. It is added after
    // the built-in style, so it can override any rule. With replaceDefault = true,
    // the built-in style is not sent at all and only your CSS is used.
    // Elements you can target: h1, h2 (headings), label (one per field,
    // id="f-<key>"), label.cb (checkbox), input, select, button#save, button#exit,
    // p.msg (text of the page shown after Save / Exit).
    void setCustomCss(const char *css, bool replaceDefault = false);

    // Extra HTML placed in <head> (for example a <link> or <meta> tag).
    void setCustomHead(const char *html);

    // Print progress to Serial (default: true).
    void setVerbose(bool verbose);

    // Called from loop() after the values have been saved, just before the restart.
    void onSave(std::function<void()> callback);

    // ------------------------------------------------------------ fields
    // Add the fields shown on the settings page, in this order.
    // key: name used in getString()/getInt()/getBool() and in NVS. At most 15 characters.

    void addHeading(const char *text);
    void addText(const char *key, const char *label, const char *defaultValue = "",
                 uint16_t maxLength = 64);
    // A password field is shown empty. Leaving it empty keeps the saved value.
    void addPassword(const char *key, const char *label, uint16_t maxLength = 64);
    void addNumber(const char *key, const char *label, long defaultValue,
                   long minValue, long maxValue);
    void addCheckbox(const char *key, const char *label, bool defaultValue = false);
    // options: "value1|value2|value3". To show a different label, use "value:Label",
    // for example "0:Off|1:Slow|2:Fast". The value is what getString()/getInt() return.
    void addSelect(const char *key, const char *label, const char *options,
                   const char *defaultValue);

    // ------------------------------------------------------------ run

    // Loads the saved values and decides the mode. In settings mode, starts the
    // access point, the DNS server, and the web server. Call once from setup().
    // Returns true in settings mode.
    bool begin();

    // Call from loop() every time, in both modes.
    void loop();

    bool isSettingsMode() const { return _settingsMode; }

    // Restart into the given mode. These do not return.
    void rebootIntoSettingsMode();
    void rebootIntoNormalMode();

    // ------------------------------------------------------------ values
    String getString(const char *key) const;
    long   getInt(const char *key) const;
    bool   getBool(const char *key) const;

    // Change a value from the sketch and save it to NVS. Returns false for an unknown key.
    bool setValue(const char *key, const String &value);

    // Erase all saved values (back to the defaults).
    void resetToDefaults();

    // ------------------------------------------------------------ extras

    // The web server, to add your own pages in settings mode. Add handlers
    // before begin(). It is only started in settings mode.
    AsyncWebServer &server() { return _server; }

    String apSsid() const;
    String portalUrl() const { return _portalUrl; }  // "http://192.168.4.1/" (settings mode)

    // Text for a Wi-Fi QR code: scanning it with a phone camera joins the access point.
    String wifiQrString() const;

private:
    enum FieldType : uint8_t { HEADING, TEXT, PASSWORD, NUMBER, CHECKBOX, SELECT };

    struct Field {
        FieldType type;
        String    key;
        String    label;
        String    defaultValue;
        String    value;
        String    options;
        long      minValue;
        long      maxValue;
        uint16_t  maxLength;
    };

    Field       *findField(const char *key);
    const Field *findField(const char *key) const;
    void addField(FieldType type, const char *key, const char *label, const String &defaultValue);
    String normalize(const Field &f, const String &raw) const;

    void load();
    void saveAll();
    void startPortal();
    void rebootInto(bool settings);
    void pollButton(uint32_t nowMs);
    void touch();
    void lock() const;
    void unlock() const;

    String buildPage();
    void   appendHead(String &s) const;
    String buildMessagePage(const String &message) const;
    void handleRoot(AsyncWebServerRequest *req);
    void handleSave(AsyncWebServerRequest *req);
    void handleExit(AsyncWebServerRequest *req);
    void handleNotFound(AsyncWebServerRequest *req);

    static String escapeHtml(const String &s);

    String   _namespace;
    String   _apSsid;
    String   _apPassword;
    uint8_t  _apChannel   = 1;
    uint8_t  _apMaxClients = 4;
    uint32_t _idleTimeoutMs = 10UL * 60UL * 1000UL;

    int8_t   _buttonPin = -1;
    bool     _buttonActiveLow = true;
    uint32_t _longPressMs = 1500;
    bool     _buttonWasDown = false;
    uint32_t _buttonDownAt = 0;

    String   _title        = "Settings";
    String   _saveLabel    = "Save";
    String   _exitLabel    = "Exit without saving";
    String   _savedMessage = "Saved. The device is restarting.";
    String   _exitMessage  = "Closed without saving. The device is restarting.";
    String   _customHead;
    String   _customCss;
    bool     _replaceDefaultCss = false;
    bool     _verbose = true;

    std::function<void()> _onSave;
    std::vector<Field>    _fields;

    bool     _began = false;
    bool     _settingsMode = false;
    String   _portalUrl;

    AsyncWebServer _server;
    DNSServer      _dns;
    void          *_mutex = nullptr;   // SemaphoreHandle_t

    // Written by the web server task, read by loop()
    volatile uint32_t _lastActivityMs = 0;
    volatile bool     _restartPending = false;
    volatile bool     _savePending    = false;
    volatile uint32_t _restartAtMs    = 0;
};
