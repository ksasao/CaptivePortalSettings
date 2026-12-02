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

#include "CaptivePortalSettings.h"

#include <WiFi.h>
#include <Preferences.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// ---------------------------------------------------------------- mode flag over a restart
// RTC_NOINIT_ATTR memory keeps its value over ESP.restart(). After a power cycle it
// holds random data, so the reset reason (software reset) is checked as well.
RTC_NOINIT_ATTR uint32_t g_cpsBootMagic;
static const uint32_t CPS_MAGIC_SETTINGS = 0x5345544EUL;   // "SETN"

static const uint32_t CPS_RESTART_DELAY_MS = 800;           // let the response reach the phone
static const size_t   CPS_MAX_KEY = 15;                     // NVS key / namespace limit

#define CPS_LOG(...) do { if (_verbose) Serial.printf(__VA_ARGS__); } while (0)

// ---------------------------------------------------------------- construction / configuration

CaptivePortalSettings::CaptivePortalSettings(const char *prefsNamespace)
    : _namespace(prefsNamespace ? prefsNamespace : "portal"), _server(80)
{
}

void CaptivePortalSettings::setAccessPoint(const char *ssid, const char *password,
                                           uint8_t channel, uint8_t maxClients)
{
    _apSsid       = ssid ? ssid : "";
    _apPassword   = password ? password : "";
    _apChannel    = channel;
    _apMaxClients = maxClients;
}

void CaptivePortalSettings::setIdleTimeout(uint32_t ms) { _idleTimeoutMs = ms; }

void CaptivePortalSettings::setButton(int8_t pin, uint32_t longPressMs, bool activeLow)
{
    _buttonPin       = pin;
    _longPressMs     = longPressMs;
    _buttonActiveLow = activeLow;
}

void CaptivePortalSettings::setPageTitle(const char *title) { _title = title; }

void CaptivePortalSettings::setLabels(const char *saveButton, const char *exitButton,
                                      const char *savedMessage, const char *exitMessage)
{
    if (saveButton)   _saveLabel    = saveButton;
    if (exitButton)   _exitLabel    = exitButton;
    if (savedMessage) _savedMessage = savedMessage;
    if (exitMessage)  _exitMessage  = exitMessage;
}

void CaptivePortalSettings::setCustomHead(const char *html) { _customHead = html ? html : ""; }

void CaptivePortalSettings::setCustomCss(const char *css, bool replaceDefault)
{
    _customCss         = css ? css : "";
    _replaceDefaultCss = replaceDefault;
}
void CaptivePortalSettings::setVerbose(bool verbose) { _verbose = verbose; }
void CaptivePortalSettings::onSave(std::function<void()> callback) { _onSave = callback; }

// ---------------------------------------------------------------- fields

void CaptivePortalSettings::addField(FieldType type, const char *key, const char *label,
                                     const String &defaultValue)
{
    Field f;
    f.type         = type;
    f.key          = key ? key : "";
    f.label        = label ? label : "";
    f.defaultValue = defaultValue;
    f.value        = defaultValue;
    f.minValue     = 0;
    f.maxValue     = 0;
    f.maxLength    = 64;
    if (type != HEADING && (f.key.length() == 0 || f.key.length() > CPS_MAX_KEY)) {
        Serial.printf("[portal] ERROR: key \"%s\" must be 1 to %u characters\n",
                      f.key.c_str(), (unsigned)CPS_MAX_KEY);
    }
    _fields.push_back(f);
}

void CaptivePortalSettings::addHeading(const char *text)
{
    addField(HEADING, "", text, "");
}

void CaptivePortalSettings::addText(const char *key, const char *label,
                                    const char *defaultValue, uint16_t maxLength)
{
    addField(TEXT, key, label, defaultValue ? defaultValue : "");
    _fields.back().maxLength = maxLength;
}

void CaptivePortalSettings::addPassword(const char *key, const char *label, uint16_t maxLength)
{
    addField(PASSWORD, key, label, "");
    _fields.back().maxLength = maxLength;
}

void CaptivePortalSettings::addNumber(const char *key, const char *label, long defaultValue,
                                      long minValue, long maxValue)
{
    addField(NUMBER, key, label, String(defaultValue));
    _fields.back().minValue = minValue;
    _fields.back().maxValue = maxValue;
}

void CaptivePortalSettings::addCheckbox(const char *key, const char *label, bool defaultValue)
{
    addField(CHECKBOX, key, label, defaultValue ? "1" : "0");
}

void CaptivePortalSettings::addSelect(const char *key, const char *label, const char *options,
                                      const char *defaultValue)
{
    addField(SELECT, key, label, defaultValue ? defaultValue : "");
    _fields.back().options = options ? options : "";
}

CaptivePortalSettings::Field *CaptivePortalSettings::findField(const char *key)
{
    for (auto &f : _fields) if (f.type != HEADING && f.key == key) return &f;
    return nullptr;
}

const CaptivePortalSettings::Field *CaptivePortalSettings::findField(const char *key) const
{
    for (auto &f : _fields) if (f.type != HEADING && f.key == key) return &f;
    return nullptr;
}

// Bring a value from the form or from NVS into the allowed range of the field
String CaptivePortalSettings::normalize(const Field &f, const String &raw) const
{
    switch (f.type) {
        case NUMBER: {
            long v = raw.toInt();
            if (v < f.minValue) v = f.minValue;
            if (v > f.maxValue) v = f.maxValue;
            return String(v);
        }
        case CHECKBOX:
            return (raw == "1" || raw == "on" || raw == "true") ? "1" : "0";
        case TEXT:
        case PASSWORD: {
            String s = raw;
            if (f.type == TEXT) s.trim();
            if (s.length() > f.maxLength) s = s.substring(0, f.maxLength);
            return s;
        }
        case SELECT: {
            // Accept only one of the listed values
            int pos = 0;
            const int n = f.options.length();
            while (pos <= n) {
                int bar = f.options.indexOf('|', pos);
                if (bar < 0) bar = n;
                String item = f.options.substring(pos, bar);
                const int colon = item.indexOf(':');
                if (colon >= 0) item = item.substring(0, colon);
                if (item == raw) return raw;
                pos = bar + 1;
            }
            return f.defaultValue;
        }
        default:
            return raw;
    }
}

// ---------------------------------------------------------------- values

void CaptivePortalSettings::lock() const
{
    if (_mutex) xSemaphoreTake((SemaphoreHandle_t)_mutex, portMAX_DELAY);
}

void CaptivePortalSettings::unlock() const
{
    if (_mutex) xSemaphoreGive((SemaphoreHandle_t)_mutex);
}

String CaptivePortalSettings::getString(const char *key) const
{
    lock();
    const Field *f = findField(key);
    String v = f ? f->value : String();
    unlock();
    if (!f) CPS_LOG("[portal] unknown key \"%s\"\n", key);
    return v;
}

long CaptivePortalSettings::getInt(const char *key) const
{
    return getString(key).toInt();
}

bool CaptivePortalSettings::getBool(const char *key) const
{
    const String v = getString(key);
    return v == "1" || v == "true" || v == "on";
}

bool CaptivePortalSettings::setValue(const char *key, const String &value)
{
    lock();
    Field *f = findField(key);
    if (f) f->value = normalize(*f, value);
    const String stored = f ? f->value : String();
    unlock();
    if (!f) return false;

    Preferences p;
    if (p.begin(_namespace.c_str(), false)) {
        p.putString(key, stored);
        p.end();
    }
    return true;
}

void CaptivePortalSettings::resetToDefaults()
{
    Preferences p;
    if (p.begin(_namespace.c_str(), false)) {
        p.clear();
        p.end();
    }
    lock();
    for (auto &f : _fields) f.value = f.defaultValue;
    unlock();
    CPS_LOG("[portal] settings reset to defaults\n");
}

void CaptivePortalSettings::load()
{
    Preferences p;
    // Read-only open fails when the namespace does not exist yet (first boot)
    if (!p.begin(_namespace.c_str(), true)) return;
    for (auto &f : _fields) {
        if (f.type == HEADING) continue;
        if (p.isKey(f.key.c_str())) f.value = normalize(f, p.getString(f.key.c_str(), f.defaultValue));
    }
    p.end();
}

void CaptivePortalSettings::saveAll()
{
    Preferences p;
    if (!p.begin(_namespace.c_str(), false)) {
        CPS_LOG("[portal] ERROR: cannot open NVS namespace \"%s\"\n", _namespace.c_str());
        return;
    }
    lock();
    for (auto &f : _fields) {
        if (f.type == HEADING) continue;
        p.putString(f.key.c_str(), f.value);
    }
    unlock();
    p.end();
}

// ---------------------------------------------------------------- run

bool CaptivePortalSettings::begin()
{
    if (_began) return _settingsMode;
    _began = true;
    if (!_mutex) _mutex = (void *)xSemaphoreCreateMutex();

    if (_namespace.length() > CPS_MAX_KEY) {
        Serial.printf("[portal] ERROR: namespace \"%s\" is longer than %u characters\n",
                      _namespace.c_str(), (unsigned)CPS_MAX_KEY);
    }

    // The flag is used only once: the next restart is normal mode again
    _settingsMode  = (esp_reset_reason() == ESP_RST_SW && g_cpsBootMagic == CPS_MAGIC_SETTINGS);
    g_cpsBootMagic = 0;

    load();

    if (_buttonPin >= 0) {
        pinMode(_buttonPin, _buttonActiveLow ? INPUT_PULLUP : INPUT_PULLDOWN);
        // A button held since power-on (or since the restart) must be released first
        _buttonWasDown = true;
    }

    if (_settingsMode) startPortal();
    else CPS_LOG("[portal] normal mode%s\n",
                 _buttonPin >= 0 ? " (long-press the button to enter settings mode)" : "");
    return _settingsMode;
}

void CaptivePortalSettings::startPortal()
{
    WiFi.persistent(false);                 // do not write Wi-Fi settings to flash
    WiFi.mode(WIFI_AP);

    const String ssid   = apSsid();
    const bool   useWpa = _apPassword.length() >= 8;
    if (_apPassword.length() > 0 && !useWpa) {
        CPS_LOG("[portal] WARNING: the password is shorter than 8 characters; the network is open\n");
    }
    const bool ok = WiFi.softAP(ssid.c_str(), useWpa ? _apPassword.c_str() : nullptr,
                                _apChannel, 0, _apMaxClients);

    const IPAddress ip = WiFi.softAPIP();
    _portalUrl = String("http://") + ip.toString() + "/";
    // Keep the DNSServer's default reply for queries it does not answer (AAAA, HTTPS, ...).
    // This matches the pressure-monitor firmware, whose portal was tested with iPhones.
    _dns.start(53, "*", ip);                // every name -> this device

    _server.on("/", HTTP_GET, [this](AsyncWebServerRequest *r) { handleRoot(r); });
    _server.on("/save", HTTP_POST, [this](AsyncWebServerRequest *r) { handleSave(r); });
    _server.on("/exit", HTTP_POST, [this](AsyncWebServerRequest *r) { handleExit(r); });
    // The phone's connectivity checks (generate_204, hotspot-detect.html, ...) land here
    _server.onNotFound([this](AsyncWebServerRequest *r) { handleNotFound(r); });
    _server.begin();
    touch();

    CPS_LOG("[portal] settings mode: access point %s %s\n", ok ? "started" : "FAILED",
            useWpa ? "(WPA2)" : "(open, no password)");
    CPS_LOG("[portal]   SSID     : %s\n", ssid.c_str());
    if (useWpa) CPS_LOG("[portal]   password : %s\n", _apPassword.c_str());
    CPS_LOG("[portal]   URL      : %s\n", _portalUrl.c_str());
    CPS_LOG("[portal]   QR code  : %s\n", wifiQrString().c_str());
    if (_idleTimeoutMs > 0) {
        CPS_LOG("[portal]   returns to normal mode after %lu s with no access\n",
                (unsigned long)(_idleTimeoutMs / 1000));
    }
}

void CaptivePortalSettings::loop()
{
    if (!_began) return;
    const uint32_t now = millis();

    if (_buttonPin >= 0) pollButton(now);
    if (!_settingsMode) return;

    _dns.processNextRequest();

    if (_restartPending && (int32_t)(now - _restartAtMs) >= 0) {
        if (_savePending && _onSave) _onSave();   // in the loop() task, not the web server task
        rebootInto(false);
    }

    // The web server task can update _lastActivityMs after `now` was taken, so the
    // difference is taken as signed (unsigned would wrap to a huge value).
    if (_idleTimeoutMs > 0 && (int32_t)(now - _lastActivityMs) >= (int32_t)_idleTimeoutMs) {
        CPS_LOG("[portal] idle timeout\n");
        rebootInto(false);
    }

    // The web server runs in its own task. Give other tasks (and the idle task of a
    // single-core ESP32-C3) time to run even if the sketch calls loop() in a tight loop.
    delay(1);
}

void CaptivePortalSettings::rebootIntoSettingsMode() { rebootInto(true); }
void CaptivePortalSettings::rebootIntoNormalMode()   { rebootInto(false); }

void CaptivePortalSettings::rebootInto(bool settings)
{
    g_cpsBootMagic = settings ? CPS_MAGIC_SETTINGS : 0;
    CPS_LOG("[portal] restarting into %s mode\n", settings ? "settings" : "normal");
    if (_verbose) Serial.flush();
    delay(100);
    ESP.restart();
}

// Long press, then release -> switch the mode
void CaptivePortalSettings::pollButton(uint32_t nowMs)
{
    const bool down = (digitalRead(_buttonPin) == LOW) == _buttonActiveLow;
    if (down && !_buttonWasDown) _buttonDownAt = nowMs | 1;   // 0 means "not pressed"
    if (!down && _buttonWasDown) {
        // Ignore a release of a button that was already held at begin() (_buttonDownAt == 0)
        if (_buttonDownAt != 0 && nowMs - _buttonDownAt >= _longPressMs) rebootInto(!_settingsMode);
        _buttonDownAt = 0;
    }
    _buttonWasDown = down;
}

void CaptivePortalSettings::touch() { _lastActivityMs = millis(); }

String CaptivePortalSettings::apSsid() const
{
    if (_apSsid.length() > 0) return _apSsid;
    const uint64_t mac = ESP.getEfuseMac();   // bytes in little-endian order
    char buf[32];
    snprintf(buf, sizeof(buf), "esp32-setup-%02X%02X%02X",
             (uint8_t)(mac >> 24), (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
    return String(buf);
}

// Escape ; , : \ " for the WIFI: QR code format
static String cpsQrEscape(const String &s)
{
    String o;
    for (size_t i = 0; i < s.length(); i++) {
        const char c = s[i];
        if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') o += '\\';
        o += c;
    }
    return o;
}

String CaptivePortalSettings::wifiQrString() const
{
    if (_apPassword.length() >= 8) {
        return "WIFI:T:WPA;S:" + cpsQrEscape(apSsid()) + ";P:" + cpsQrEscape(_apPassword) + ";;";
    }
    return "WIFI:T:nopass;S:" + cpsQrEscape(apSsid()) + ";;";
}

// ---------------------------------------------------------------- web pages

String CaptivePortalSettings::escapeHtml(const String &s)
{
    String o;
    o.reserve(s.length() + 8);
    for (size_t i = 0; i < s.length(); i++) {
        const char c = s[i];
        if      (c == '&')  o += F("&amp;");
        else if (c == '<')  o += F("&lt;");
        else if (c == '>')  o += F("&gt;");
        else if (c == '"')  o += F("&quot;");
        else if (c == '\'') o += F("&#39;");
        else                o += c;
    }
    return o;
}

static const char CPS_STYLE[] PROGMEM =
    "<style>"
    ":root{color-scheme:light}"
    "body{font-family:-apple-system,system-ui,sans-serif;margin:0 auto;padding:16px;max-width:480px;color:#222;background:#fff}"
    "h1{font-size:1.4em}h2{font-size:1.1em;margin:24px 0 0;border-bottom:1px solid #ccc}"
    "label{display:block;margin-top:14px}"
    "input,select{display:block;width:100%;font-size:1em;padding:8px;margin-top:4px;box-sizing:border-box}"
    "label.cb{display:flex;align-items:center;gap:8px}label.cb input{display:inline;width:auto;margin:0}"
    "input,select,button{color:#222;background:#fff;border:1px solid #aaa;border-radius:6px;font-family:inherit}"
    "button{-webkit-appearance:none;appearance:none;width:100%;padding:12px;font-size:1em;margin-top:24px;cursor:pointer}"
    "button#save{background:#1f6feb;border-color:#1f6feb;color:#fff}"
    "button#exit{margin-top:8px}"
    "</style>";

// Built-in style (unless replaced), then the custom CSS, then the custom <head> HTML
void CaptivePortalSettings::appendHead(String &s) const
{
    if (!_replaceDefaultCss) s += FPSTR(CPS_STYLE);
    if (_customCss.length() > 0) {
        s += F("<style>");
        s += _customCss;
        s += F("</style>");
    }
    s += _customHead;
}

String CaptivePortalSettings::buildPage()
{
    String s;
    s.reserve(2048 + _fields.size() * 200);
    s += F("<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
           "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>");
    s += escapeHtml(_title);
    s += F("</title>");
    appendHead(s);
    s += F("</head><body><h1>");
    s += escapeHtml(_title);
    s += F("</h1><form method=\"post\" action=\"/save\">");

    lock();
    for (const auto &f : _fields) {
        const String key   = escapeHtml(f.key);
        const String label = escapeHtml(f.label);
        switch (f.type) {
            case HEADING:
                s += "<h2>" + label + "</h2>";
                break;
            case TEXT:
                s += "<label id=\"f-" + key + "\">" + label + "<input name=\"" + key + "\" maxlength=\"" +
                     String(f.maxLength) + "\" value=\"" + escapeHtml(f.value) + "\"></label>";
                break;
            case PASSWORD:
                // The saved password is never sent to the browser
                s += "<label id=\"f-" + key + "\">" + label + "<input name=\"" + key + "\" type=\"password\" maxlength=\"" +
                     String(f.maxLength) + "\" autocomplete=\"new-password\" placeholder=\"" +
                     (f.value.length() ? "(unchanged)" : "") + "\"></label>";
                break;
            case NUMBER:
                s += "<label id=\"f-" + key + "\">" + label + "<input name=\"" + key + "\" type=\"number\" min=\"" +
                     String(f.minValue) + "\" max=\"" + String(f.maxValue) + "\" value=\"" +
                     escapeHtml(f.value) + "\"></label>";
                break;
            case CHECKBOX:
                s += "<label class=\"cb\" id=\"f-" + key + "\"><input name=\"" + key + "\" type=\"checkbox\" value=\"1\"" +
                     (f.value == "1" ? " checked" : "") + ">" + label + "</label>";
                break;
            case SELECT: {
                s += "<label id=\"f-" + key + "\">" + label + "<select name=\"" + key + "\">";
                int pos = 0;
                const int n = f.options.length();
                while (pos <= n) {
                    int bar = f.options.indexOf('|', pos);
                    if (bar < 0) bar = n;
                    const String item  = f.options.substring(pos, bar);
                    const int    colon = item.indexOf(':');
                    const String v     = colon >= 0 ? item.substring(0, colon) : item;
                    const String text  = colon >= 0 ? item.substring(colon + 1) : item;
                    if (item.length() > 0) {
                        s += "<option value=\"" + escapeHtml(v) + "\"" +
                             (v == f.value ? " selected" : "") + ">" + escapeHtml(text) + "</option>";
                    }
                    pos = bar + 1;
                }
                s += "</select></label>";
                break;
            }
        }
    }
    unlock();

    s += "<button id=\"save\" type=\"submit\">" + escapeHtml(_saveLabel) + "</button></form>";
    s += "<form method=\"post\" action=\"/exit\"><button id=\"exit\" type=\"submit\">" +
         escapeHtml(_exitLabel) + "</button></form></body></html>";
    return s;
}

String CaptivePortalSettings::buildMessagePage(const String &message) const
{
    String s;
    s += F("<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
           "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">");
    appendHead(s);
    s += F("</head><body><p class=\"msg\">");
    s += escapeHtml(message);
    s += F("</p></body></html>");
    return s;
}

void CaptivePortalSettings::handleRoot(AsyncWebServerRequest *req)
{
    touch();
    AsyncWebServerResponse *res = req->beginResponse(200, "text/html; charset=utf-8", buildPage());
    res->addHeader("Cache-Control", "no-store");   // always show the current values
    req->send(res);
}

void CaptivePortalSettings::handleSave(AsyncWebServerRequest *req)
{
    touch();
    if (_restartPending) { req->send(204); return; }

    lock();
    for (auto &f : _fields) {
        if (f.type == HEADING) continue;
        const bool has = req->hasParam(f.key.c_str(), true);
        if (f.type == CHECKBOX) {
            // A checkbox that is not checked is not sent by the browser at all
            f.value = has ? "1" : "0";
            continue;
        }
        if (!has) continue;
        const String raw = req->getParam(f.key.c_str(), true)->value();
        if (f.type == PASSWORD && raw.length() == 0) continue;   // empty = keep
        f.value = normalize(f, raw);
    }
    unlock();
    saveAll();
    CPS_LOG("[portal] settings saved\n");

    req->send(200, "text/html; charset=utf-8", buildMessagePage(_savedMessage));
    _savePending    = true;
    _restartAtMs    = millis() + CPS_RESTART_DELAY_MS;
    _restartPending = true;
}

void CaptivePortalSettings::handleExit(AsyncWebServerRequest *req)
{
    touch();
    CPS_LOG("[portal] exit without saving\n");
    req->send(200, "text/html; charset=utf-8", buildMessagePage(_exitMessage));
    _restartAtMs    = millis() + CPS_RESTART_DELAY_MS;
    _restartPending = true;
}

void CaptivePortalSettings::handleNotFound(AsyncWebServerRequest *req)
{
    touch();
    CPS_LOG("[portal] %s%s -> redirect\n", req->host().c_str(), req->url().c_str());
    req->redirect(_portalUrl);
}
